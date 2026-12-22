#pragma once

#include "Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

// Entrees / sorties audio du logiciel.
//
// - L'"appareil principal" (choisi dans Reglages audio) cadence tout le circuit : ses canaux arrivent dans
//   masterIn et repartent par masterOut.
// - Chaque module Entree / Sortie peut aussi viser un AUTRE appareil Windows (micro USB, Voicemeeter Out B2, ...).
//   Cet appareil est alors ouvert a part ("Endpoint") et relie au circuit par une file d'attente (DriftRing) qui
//   rattrape la difference d'horloge entre les deux cartes son (sinon ca finit par craquer).

namespace pb
{
// Petit journal de diagnostic (%APPDATA%\PatchbayAudio\diagnostic.txt) : ouvertures d'appareils lentes ou en echec.
inline void diagLog (const juce::String& text)
{
    static juce::CriticalSection lock;
    const juce::ScopedLock sl (lock);
    auto f = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("PatchbayAudio").getChildFile ("diagnostic.txt");
    if (f.getSize() > 200 * 1024)
        f.deleteFile();
    f.getParentDirectory().createDirectory();
    f.appendText (juce::Time::getCurrentTime().toString (true, true, true, true) + "  " + text + "\n");
}

//==============================================================================
// File d'attente audio (un producteur, un consommateur) avec reechantillonnage adaptatif.
// Le consommateur lit a un rythme "ratio" (images lues par image produite) corrige en douceur
// pour garder la file a peu pres au meme niveau malgre la derive des horloges.
class DriftRing
{
public:
    void prepare (int channels, int capacityFrames, int targetFrames)
    {
        numCh = juce::jmax (1, channels);
        cap = capacityFrames;
        target = juce::jmax (64, targetFrames);
        buf.setSize (numCh, cap);
        buf.clear();
        reset();
    }

    void reset()
    {
        writePos.store (0);
        readPos = 0.0;
        primed = false;
        smooth = (double) target;
        underruns.store (0);
    }

    // Change le niveau de remplissage vise (images), sans toucher au reste : utilisable pendant la lecture.
    void setTarget (int frames) { target.store (juce::jmax (64, frames)); }

    int getChannels() const { return numCh; }
    int getUnderruns() const { return underruns.load(); }
    double getFill() const { return (double) writePos.load() - readPos; }

    // Producteur.
    void push (const float* const* src, int nCh, int n) noexcept
    {
        const std::int64_t wp = writePos.load (std::memory_order_relaxed);
        for (int c = 0; c < numCh; ++c)
        {
            float* d = buf.getWritePointer (c);
            const float* s = (c < nCh) ? src[c] : nullptr;
            int idx = (int) (wp % cap);
            for (int i = 0; i < n; ++i)
            {
                d[idx] = (s != nullptr) ? s[i] : 0.0f;
                if (++idx == cap)
                    idx = 0;
            }
        }
        writePos.store (wp + n, std::memory_order_release);
    }

    // Consommateur : remplit dst (nCh canaux, n images). Renvoie false (et du silence) si la file est vide.
    bool pull (float* const* dst, int nCh, int n, double ratio) noexcept
    {
        const std::int64_t wp = writePos.load (std::memory_order_acquire);
        double fill = (double) wp - readPos;

        if (! primed)
        {
            if (fill < (double) target)
                return silence (dst, nCh, n);
            primed = true;
            smooth = fill;
        }

        if (fill > (double) cap * 0.75)           // trop plein : on saute en avant
        {
            readPos = (double) wp - (double) target;
            fill = (double) target;
            smooth = fill;
        }

        smooth += 0.02 * (fill - smooth);
        const double corr = juce::jlimit (-0.005, 0.005, 0.01 * (smooth - (double) target) / (double) target);
        const double r = ratio * (1.0 + corr);

        if (fill < (double) n * r + 4.0)          // file vide : on attend de se remplir a nouveau
        {
            underruns.fetch_add (1);
            primed = false;
            return silence (dst, nCh, n);
        }

        for (int c = 0; c < nCh; ++c)
        {
            if (dst[c] == nullptr)
                continue;
            if (c >= numCh)
            {
                juce::FloatVectorOperations::clear (dst[c], n);
                continue;
            }

            const float* s = buf.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                const double pos = readPos + (double) i * r;
                const std::int64_t i0 = (std::int64_t) std::floor (pos);
                const float t = (float) (pos - (double) i0);
                const float p0 = s[wrap (i0 - 1)], p1 = s[wrap (i0)], p2 = s[wrap (i0 + 1)], p3 = s[wrap (i0 + 2)];
                dst[c][i] = p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
            }
        }

        readPos += (double) n * r;
        return true;
    }

private:
    int wrap (std::int64_t i) const noexcept
    {
        const int m = (int) (i % cap);
        return m < 0 ? m + cap : m;
    }

    bool silence (float* const* dst, int nCh, int n) noexcept
    {
        for (int c = 0; c < nCh; ++c)
            if (dst[c] != nullptr)
                juce::FloatVectorOperations::clear (dst[c], n);
        return false;
    }

    juce::AudioBuffer<float> buf;
    std::atomic<std::int64_t> writePos { 0 };
    std::atomic<int> underruns { 0 };
    double readPos = 0.0, smooth = 0.0;
    int numCh = 1, cap = 1 << 16;
    std::atomic<int> target { 1024 };              // modifiable pendant la lecture (setTarget)
    bool primed = false;
};

//==============================================================================
class Hub;

struct Endpoint : public juce::AudioIODeviceCallback
{
    Endpoint (bool input, bool isMaster) : isInput (input), master (isMaster) {}

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override;
    void audioDeviceStopped() override { numCh.store (0); }
    void audioDeviceError (const juce::String&) override { numCh.store (0); }
    void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut,
                                           int n, const juce::AudioIODeviceCallbackContext&) override;

    juce::String name;                          // nom Windows de l'appareil ("" pour l'appareil principal)
    const bool isInput, master;
    juce::AudioBuffer<float> block;             // donnees du bloc en cours (entree : lues, sortie : additionnees)
    std::atomic<int> numCh { 0 };               // canaux disponibles (0 = appareil absent ou ferme)
    std::atomic<bool> running { false };
    std::atomic<double> deviceRate { 48000.0 };
    std::atomic<juce::uint32> nextTry { 0 };    // apres un echec d'ouverture : pas de nouvel essai avant cette heure
    int failures = 0;
    DriftRing ring;
    std::unique_ptr<juce::AudioIODevice> device;
    juce::String error;
};

//==============================================================================
class Hub
{
public:
    static Hub& get()
    {
        static Hub h;
        return h;
    }

    Endpoint masterIn { true, true }, masterOut { false, true };
    std::atomic<double> masterRate { 48000.0 };
    std::atomic<int> masterBlock { 480 };       // taille de bloc de l'appareil principal
    std::atomic<int> maxBlock { 2048 };         // taille maximale preparee pour le circuit

    // Listes de noms d'appareils (thread de l'interface uniquement).
    juce::StringArray inputNames, outputNames;
    juce::String masterInName, masterOutName;
    juce::String defaultInName, defaultOutName;   // appareils par defaut de Windows

    //--- thread de l'interface ---------------------------------------------------------
    void scanDevices (juce::AudioDeviceManager& dm)
    {
        if (auto* type = dm.getCurrentDeviceTypeObject())
        {
            type->scanForDevices();
            inputNames = type->getDeviceNames (true);
            outputNames = type->getDeviceNames (false);

            const int di = type->getDefaultDeviceIndex (true), dout = type->getDefaultDeviceIndex (false);
            defaultInName = (di >= 0 && di < inputNames.size()) ? inputNames[di] : juce::String();
            defaultOutName = (dout >= 0 && dout < outputNames.size()) ? outputNames[dout] : juce::String();
        }

        const auto setup = dm.getAudioDeviceSetup();
        masterInName = setup.inputDeviceName;
        masterOutName = setup.outputDeviceName;
    }

    Endpoint* acquire (const juce::String& name, bool input)
    {
        const int n = numExtras.load();
        for (int i = 0; i < n; ++i)
            if (extras[(size_t) i]->isInput == input && extras[(size_t) i]->name == name)
                return extras[(size_t) i].get();

        if (n >= (int) extras.size())
            return nullptr;

        auto e = std::make_unique<Endpoint> (input, false);
        e->name = name;
        extras[(size_t) n] = std::move (e);
        numExtras.store (n + 1, std::memory_order_release);
        return extras[(size_t) n].get();
    }

    int getNumExtras() const { return numExtras.load(); }
    Endpoint* getExtra (int i) const { return extras[(size_t) i].get(); }

    bool open (Endpoint& e, juce::AudioDeviceManager& dm)
    {
        if (e.running.load())
            return true;

        // un appareil qui n'arrive pas a s'ouvrir (casque Bluetooth occupe, appareil exclusif...) ne doit pas etre re-essaye 4 fois par seconde :
        // chaque essai peut bloquer l'interface pendant plusieurs secondes
        const auto t0 = juce::Time::getMillisecondCounter();
        if (t0 < e.nextTry.load())
            return false;

        auto fail = [&] (const juce::String& why)
        {
            e.error = why;
            e.device.reset();
            ++e.failures;
            e.nextTry.store (juce::Time::getMillisecondCounter() + (juce::uint32) juce::jmin (30000, 4000 * e.failures));
            diagLog ((e.isInput ? "Entree " : "Sortie ") + e.name + " : ouverture impossible (" + why + "), "
                     + juce::String (juce::Time::getMillisecondCounter() - t0) + " ms, nouvel essai dans " + juce::String (juce::jmin (30, 4 * e.failures)) + " s");
            return false;
        };

        auto* type = dm.getCurrentDeviceTypeObject();
        if (type == nullptr)
            return fail (fr ("pas de pilote audio"));

        e.device.reset (e.isInput ? type->createDevice ({}, e.name) : type->createDevice (e.name, {}));
        if (e.device == nullptr)
            return fail (fr ("appareil introuvable"));

        const auto chNames = e.isInput ? e.device->getInputChannelNames() : e.device->getOutputChannelNames();
        juce::BigInteger bits;
        bits.setRange (0, juce::jmin (16, chNames.size()), true);

        const auto err = e.isInput ? e.device->open (bits, {}, masterRate.load(), masterBlock.load())
                                   : e.device->open ({}, bits, masterRate.load(), masterBlock.load());
        if (err.isNotEmpty())
            return fail (err);

        e.error.clear();
        e.failures = 0;
        e.device->start (&e);
        e.running.store (true);
        const auto took = juce::Time::getMillisecondCounter() - t0;
        if (took > 500)
            diagLog ((e.isInput ? "Entree " : "Sortie ") + e.name + " : ouverte en " + juce::String (took) + " ms (lent)");
        return true;
    }

    void close (Endpoint& e)
    {
        e.nextTry.store (0);                     // nouvel essai immediat au prochain « Marche »
        e.failures = 0;
        if (e.device == nullptr)
            return;

        e.running.store (false);
        e.numCh.store (0);
        e.device->stop();
        e.device->close();
        e.device.reset();
    }

    void closeAll()
    {
        for (int i = 0; i < numExtras.load(); ++i)
            close (*extras[(size_t) i]);
    }

    //--- thread audio --------------------------------------------------------------------
    // Avant le circuit : recupere les blocs des appareils d'entree supplementaires, vide les blocs de sortie.
    void beginBlock (int n) noexcept
    {
        const int cnt = numExtras.load (std::memory_order_acquire);
        for (int i = 0; i < cnt; ++i)
        {
            auto* e = extras[(size_t) i].get();
            const int ch = e->numCh.load();
            if (! e->running.load() || ch <= 0 || n > e->block.getNumSamples())
                continue;

            if (e->isInput)
                e->ring.pull (e->block.getArrayOfWritePointers(), juce::jmin (ch, e->block.getNumChannels()), n,
                              e->deviceRate.load() / masterRate.load());
            else
                e->block.clear (0, n);
        }
    }

    // Apres le circuit : envoie les blocs de sortie vers leurs appareils.
    void endBlock (int n) noexcept
    {
        const int cnt = numExtras.load (std::memory_order_acquire);
        for (int i = 0; i < cnt; ++i)
        {
            auto* e = extras[(size_t) i].get();
            const int ch = e->numCh.load();
            if (e->isInput || ! e->running.load() || ch <= 0 || n > e->block.getNumSamples())
                continue;

            for (int c = 0; c < juce::jmin (ch, e->block.getNumChannels()); ++c)
            {
                float* d = e->block.getWritePointer (c);
                for (int k = 0; k < n; ++k)
                    d[k] = juce::jlimit (-1.0f, 1.0f, d[k]);
            }
            e->ring.push (e->block.getArrayOfReadPointers(), juce::jmin (ch, e->block.getNumChannels()), n);
        }
    }

private:
    std::array<std::unique_ptr<Endpoint>, 64> extras;
    std::atomic<int> numExtras { 0 };
};

//==============================================================================
inline void Endpoint::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    auto& hub = Hub::get();
    deviceRate.store (d->getCurrentSampleRate());

    const int ch = isInput ? d->getActiveInputChannels().countNumberOfSetBits()
                           : d->getActiveOutputChannels().countNumberOfSetBits();
    const int nd = d->getCurrentBufferSizeSamples();
    const int target = (int) (1.5 * (double) (hub.masterBlock.load() + nd)) + 16;

    ring.prepare (juce::jmax (1, ch), 1 << 16, target);
    block.setSize (juce::jmax (1, ch), hub.maxBlock.load());
    block.clear();
    numCh.store (ch);
}

inline void Endpoint::audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut,
                                                        int n, const juce::AudioIODeviceCallbackContext&)
{
    if (isInput)
    {
        ring.push (in, nIn, n);
        for (int c = 0; c < nOut; ++c)
            if (out[c] != nullptr)
                juce::FloatVectorOperations::clear (out[c], n);
    }
    else
    {
        const double ratio = Hub::get().masterRate.load() / juce::jmax (1.0, deviceRate.load());
        ring.pull (out, nOut, n, ratio);
    }
}

} // namespace pb
