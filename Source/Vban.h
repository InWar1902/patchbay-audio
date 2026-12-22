#pragma once

#include "Effects.h"
#include "Hub.h"
#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <cstring>
#include <functional>

// VBAN : transport audio par le reseau (UDP), protocole public de VB-Audio (Voicemeeter).
// Deux modules :
//  - VBAN Entree : recoit un flux (un telephone avec OpenTalkie, Voicemeeter sur un autre PC, un autre PC...) et le met dans le circuit.
//  - VBAN Sortie : envoie le son du circuit vers une adresse IP (telephone, Voicemeeter, autre PC).
// Format d'un paquet : 28 octets d'en-tete ("VBAN", format de frequence + protocole, nombre d'echantillons - 1, nombre de canaux - 1,
// format de bits + codec, nom du flux sur 16 octets, compteur de paquets) puis les echantillons PCM.

namespace pb
{
// Demande a Windows d'autoriser le logiciel dans le pare-feu (fenetre d'autorisation de Windows). Defini dans Main.cpp.
inline std::function<void()>& firewallHook() { static std::function<void()> f; return f; }

namespace vban
{
constexpr int headerSize = 28;
constexpr int maxFrames = 256;

inline int sampleRateOf (int index)
{
    static const int rates[21] = { 6000, 12000, 24000, 48000, 96000, 192000, 384000, 8000, 16000, 32000, 64000, 128000, 256000, 512000,
                                   11025, 22050, 44100, 88200, 176400, 352800, 705600 };
    return index >= 0 && index < 21 ? rates[index] : 0;
}

inline int indexOfRate (double sr)
{
    for (int i = 0; i < 21; ++i)
        if (std::abs ((double) sampleRateOf (i) - sr) < 1.0)
            return i;
    return -1;
}

// 0 = 8 bits entier, 1 = 16, 2 = 24, 3 = 32 entier, 4 = 32 flottant, 5 = 64 flottant (les formats 10 et 12 bits ne sont pas geres)
inline int bytesPerSample (int bitFmt)
{
    static const int b[8] = { 1, 2, 3, 4, 4, 8, 0, 0 };
    return b[bitFmt & 7];
}

struct Header
{
    int sampleRate = 0, frames = 0, channels = 0, bitFmt = 0, codec = 0, protocol = 0;
    char name[17] = {};
    std::uint32_t counter = 0;
};

inline bool parseHeader (const std::uint8_t* d, int size, Header& h)
{
    if (size < headerSize || d[0] != 'V' || d[1] != 'B' || d[2] != 'A' || d[3] != 'N')
        return false;
    h.protocol = d[4] & 0xE0;
    h.sampleRate = sampleRateOf (d[4] & 0x1F);
    h.frames = (int) d[5] + 1;
    h.channels = (int) d[6] + 1;
    h.bitFmt = d[7] & 0x07;
    h.codec = d[7] & 0xF0;
    std::memcpy (h.name, d + 8, 16);
    h.name[16] = 0;
    h.counter = (std::uint32_t) d[24] | ((std::uint32_t) d[25] << 8) | ((std::uint32_t) d[26] << 16) | ((std::uint32_t) d[27] << 24);
    return h.sampleRate > 0;
}

// Decode un paquet audio PCM en deux canaux (un flux mono est copie a gauche et a droite). Renvoie false si le format n'est pas gere.
inline bool decodeAudio (const Header& h, const std::uint8_t* payload, int payloadSize, float* L, float* R)
{
    const int bps = bytesPerSample (h.bitFmt);
    if (h.protocol != 0 || h.codec != 0 || bps == 0 || h.frames > maxFrames)
        return false;
    if (payloadSize < h.frames * h.channels * bps)
        return false;

    auto sample = [&] (const std::uint8_t* p) -> float
    {
        switch (h.bitFmt)
        {
            case 0: return ((float) p[0] - 128.0f) / 128.0f;
            case 1: return (float) (std::int16_t) (p[0] | (p[1] << 8)) / 32768.0f;
            case 2: return (float) (((std::int32_t) (p[0] << 8 | p[1] << 16 | (std::uint32_t) p[2] << 24)) >> 8) / 8388608.0f;
            case 3: { std::int32_t v; std::memcpy (&v, p, 4); return (float) ((double) v / 2147483648.0); }
            case 4: { float v; std::memcpy (&v, p, 4); return std::isfinite (v) ? v : 0.0f; }
            default: { double v; std::memcpy (&v, p, 8); return std::isfinite (v) ? (float) v : 0.0f; }
        }
    };

    for (int i = 0; i < h.frames; ++i)
    {
        const std::uint8_t* f = payload + (size_t) i * (size_t) h.channels * (size_t) bps;
        L[i] = sample (f);
        R[i] = h.channels > 1 ? sample (f + bps) : L[i];
    }
    return true;
}

// Ecrit un paquet stereo (en-tete + echantillons). Renvoie la taille, ou 0 si la frequence n'existe pas en VBAN.
inline int buildPacket (std::uint8_t* out, double sampleRate, const char* streamName, std::uint32_t counter, int bitFmt,
                        const float* L, const float* R, int frames)
{
    const int srIdx = indexOfRate (sampleRate);
    const int bps = bytesPerSample (bitFmt);
    if (srIdx < 0 || bps == 0 || frames < 1 || frames > maxFrames)
        return 0;

    out[0] = 'V'; out[1] = 'B'; out[2] = 'A'; out[3] = 'N';
    out[4] = (std::uint8_t) srIdx;
    out[5] = (std::uint8_t) (frames - 1);
    out[6] = 1;
    out[7] = (std::uint8_t) bitFmt;
    std::memset (out + 8, 0, 16);
    std::strncpy (reinterpret_cast<char*> (out + 8), streamName, 16);
    out[24] = (std::uint8_t) (counter & 0xff);
    out[25] = (std::uint8_t) ((counter >> 8) & 0xff);
    out[26] = (std::uint8_t) ((counter >> 16) & 0xff);
    out[27] = (std::uint8_t) ((counter >> 24) & 0xff);

    std::uint8_t* p = out + headerSize;
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
        {
            const float v = juce::jlimit (-1.0f, 1.0f, c == 0 ? L[i] : R[i]);
            switch (bitFmt)
            {
                case 1: { const std::int16_t s = (std::int16_t) juce::roundToInt (v * 32767.0f); p[0] = (std::uint8_t) (s & 0xff); p[1] = (std::uint8_t) ((s >> 8) & 0xff); break; }
                case 2: { const std::int32_t s = juce::roundToInt (v * 8388607.0f); p[0] = (std::uint8_t) (s & 0xff); p[1] = (std::uint8_t) ((s >> 8) & 0xff); p[2] = (std::uint8_t) ((s >> 16) & 0xff); break; }
                default: std::memcpy (p, &v, 4); break;                      // 32 bits flottant
            }
            p += bps;
        }
    return (int) (p - out);
}

// Adresses IPv4 de ce PC sur le reseau local (a donner au telephone).
inline juce::String localAddresses()
{
    // la liste des cartes reseau est lue au plus une fois toutes les 10 s (la lire est lent et l'ecran la demande 4 fois par seconde)
    static juce::String cached;
    static juce::uint32 at = 0;
    const auto now = juce::Time::getMillisecondCounter();
    if (at != 0 && now - at < 10000u)
        return cached;
    at = now;

    juce::Array<juce::IPAddress> all;
    juce::IPAddress::findAllAddresses (all, false);
    juce::StringArray out;
    for (auto& a : all)
    {
        const auto s = a.toString();
        if (s.startsWith ("127.") || s.startsWith ("169.254.") || s == "0.0.0.0")
            continue;
        out.add (s);
    }
    cached = out.joinIntoString (", ");
    return cached;
}
} // namespace vban

//==============================================================================
// Reglages communs aux deux modules VBAN (nom du flux, port, adresse) : textes saisis dans la boite, enregistres avec le circuit.
class VbanBase : public ModuleBase
{
public:
    VbanBase (juce::String name, Role r, Family f) : ModuleBase (std::move (name), r, f)
    {
        addParameter (gainDb = makeGainParam());
    }

    virtual bool isSender() const = 0;
    virtual juce::String statusText() const = 0;
    virtual bool statusIsGood() const = 0;
    virtual bool statusIsError() const { return false; }

    juce::String getStreamName() const { const juce::SpinLock::ScopedLockType l (lock); return streamName; }
    juce::String getHost() const { const juce::SpinLock::ScopedLockType l (lock); return host; }
    void setStreamName (const juce::String& s) { const juce::SpinLock::ScopedLockType l (lock); streamName = s.substring (0, 16); }
    void setHost (const juce::String& s) { const juce::SpinLock::ScopedLockType l (lock); host = s.trim(); }
    int getPort() const { return port.load(); }
    void setPort (int p) { port.store (juce::jlimit (1, 65535, p)); }

    void saveExtra (juce::XmlElement& e, bool) override
    {
        e.setAttribute ("vbanName", getStreamName());
        e.setAttribute ("vbanHost", getHost());
        e.setAttribute ("vbanPort", getPort());
    }

    void loadExtra (const juce::XmlElement& e) override
    {
        if (e.hasAttribute ("vbanName")) setStreamName (e.getStringAttribute ("vbanName"));
        if (e.hasAttribute ("vbanHost")) setHost (e.getStringAttribute ("vbanHost"));
        if (e.hasAttribute ("vbanPort")) setPort (e.getIntAttribute ("vbanPort", 6980));
    }

    std::unique_ptr<ModulePanel> createPanel() override;
    int preferredBodyWidth (int w) const override { return juce::roundToInt ((float) w * 1.15f); }

    juce::AudioParameterFloat* gainDb = nullptr;

protected:
    GainStage stage;
    mutable juce::SpinLock lock;
    juce::String streamName { "Stream1" }, host { "127.0.0.1" };
    std::atomic<int> port { 6980 };
};

//==============================================================================
class VbanInModule : public VbanBase
{
public:
    VbanInModule() : VbanBase (fr ("VBAN Entrée"), Role::source, Family::input), rx (*this)
    {
        addParameter (bufMs = new juce::AudioParameterFloat (juce::ParameterID { "buf", 1 }, fr ("Tampon"),
                                                             juce::NormalisableRange<float> (10.0f, 500.0f, 1.0f, 0.5f), 60.0f,
                                                             juce::AudioParameterFloatAttributes().withLabel ("ms")));
        ring.prepare (2, 1 << 16, 2880);
        setStreamName ({});                       // vide = accepte le premier flux qui arrive
    }

    ~VbanInModule() override { rx.stop(); }

    const char* kindId() const override { return "vbanin"; }
    bool isSender() const override { return false; }

    void prepareToPlay (double sampleRate, int) override
    {
        engineRate = sampleRate;
        stage.prepare (sampleRate, GainStage::dbToGain (gainDb->get()));
        rx.start();
    }

    void releaseResources() override { rx.stop(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        const int nc = buffer.getNumChannels();
        if (nc >= 2)
        {
            const double ratio = (double) rate.load() / juce::jmax (1.0, engineRate);
            ring.pull (buffer.getArrayOfWritePointers(), 2, n, ratio);
        }
        else
            buffer.clear();

        stage.apply (buffer, GainStage::dbToGain (gainDb->get()));
        raisePeak (peak, buffer.getMagnitude (0, n));
    }

    juce::String statusText() const override
    {
        if (state.load() == 2)
            return fr ("Port occupé : ferme l'autre programme qui l'utilise, ou change de port.");
        if (state.load() == 0)
            return fr ("Arrêté : clique sur Marche pour écouter le réseau.");
        if (! receiving())
        {
            if (recent (wrongName.load()))
            {
                juce::String seen;
                { const juce::SpinLock::ScopedLockType l (infoLock); seen = lastSeenName; }
                return fr ("Un flux arrive mais il s'appelle « ") + seen + fr (" » : écris ce nom ci-dessus, ou vide le champ.");
            }
            if (recent (badFormat.load()))
                return fr ("Un flux arrive mais son format n'est pas géré (seul le PCM 8 / 16 / 24 / 32 bits est accepté).");
            return fr ("Écoute le port ") + juce::String (getPort()) + fr (", rien reçu. Adresse de ce PC : ") + vban::localAddresses()
                 + fr (". Si le téléphone envoie bien : autorise le réseau (bouton ci-dessous).");
        }

        juce::String bits = rxBits.load() == 1 ? "16" : rxBits.load() == 2 ? "24" : rxBits.load() == 4 ? "32f" : rxBits.load() == 3 ? "32" : rxBits.load() == 0 ? "8" : "64f";
        juce::String from;
        { const juce::SpinLock::ScopedLockType l (infoLock); from = senderIp; }
        return fr ("Reçoit ") + juce::String (rate.load()) + " Hz, " + juce::String (rxCh.load()) + (rxCh.load() > 1 ? fr (" canaux, ") : fr (" canal, "))
             + bits + " bits · " + from + fr (" · perdus : ") + juce::String (lost.load());
    }

    bool statusIsGood() const override { return receiving(); }
    bool statusIsError() const override { return state.load() == 2; }

    // Pour l'auto-test : n'ecoute que la boucle locale (pas de fenetre du pare-feu Windows).
    void setLocalOnly (bool b) { localOnly = b; }
    bool receiving() const { return (juce::Time::getMillisecondCounter() - lastRx.load()) < 1500u && packets.load() > 0; }
    int packetCount() const { return packets.load(); }

    juce::AudioParameterFloat* bufMs = nullptr;

private:
    struct Rx : public juce::Thread
    {
        explicit Rx (VbanInModule& o) : juce::Thread ("VBAN in"), owner (o) {}
        void start() { if (! isThreadRunning()) startThread(); }
        void stop() { stopThread (1500); }
        void run() override { owner.receiveLoop (*this); }
        VbanInModule& owner;
    };

    void receiveLoop (juce::Thread& t)
    {
        std::unique_ptr<juce::DatagramSocket> socket;
        int boundPort = -1;
        std::uint8_t buf[2048];
        float L[vban::maxFrames], R[vban::maxFrames];
        juce::String current;                       // flux adopte quand le nom est laisse vide
        std::uint32_t lastCounter = 0;
        bool haveCounter = false;
        packets.store (0);
        lost.store (0);

        while (! t.threadShouldExit())
        {
            const int wanted = getPort();
            if (socket == nullptr || boundPort != wanted)
            {
                socket.reset (new juce::DatagramSocket (false));
                const bool ok = localOnly ? socket->bindToPort (wanted, "127.0.0.1") : socket->bindToPort (wanted);
                if (! ok)
                {
                    socket.reset();
                    state.store (2);
                    t.wait (400);
                    continue;
                }
                boundPort = wanted;
                state.store (1);
            }

            const int ready = socket->waitUntilReady (true, 100);
            if (ready < 0) { socket.reset(); continue; }
            if (ready == 0) continue;

            juce::String ip;
            int senderPort = 0;
            const int size = socket->read (buf, (int) sizeof (buf), false, ip, senderPort);
            vban::Header h;
            if (size < vban::headerSize || ! vban::parseHeader (buf, size, h) || h.protocol != 0)
                continue;

            const juce::String name (juce::CharPointer_UTF8 (h.name));
            const auto filter = getStreamName();
            const auto now = juce::Time::getMillisecondCounter();
            lastAny.store (now);
            { const juce::SpinLock::ScopedLockType l (infoLock); lastSeenName = name; senderIp = ip; }
            if (filter.isNotEmpty())
            {
                if (name != filter)
                {
                    wrongName.store (now);
                    continue;
                }
            }
            else
            {
                if (current.isEmpty() || (now - lastRx.load()) > 3000u)
                    current = name;
                if (name != current)
                    continue;
            }

            if (! vban::decodeAudio (h, buf + vban::headerSize, size - vban::headerSize, L, R))
            {
                badFormat.store (now);
                continue;
            }

            if (haveCounter && h.counter != lastCounter + 1u)
            {
                const auto gap = h.counter - lastCounter - 1u;
                if (gap > 0u && gap < 1000u)
                    lost.fetch_add ((int) gap);
            }
            lastCounter = h.counter;
            haveCounter = true;

            rate.store (h.sampleRate);
            rxCh.store (h.channels);
            rxBits.store (h.bitFmt);
            ring.setTarget ((int) ((double) bufMs->get() * 0.001 * (double) h.sampleRate));
            const float* src[2] = { L, R };
            ring.push (src, 2, h.frames);
            packets.fetch_add (1);
            lastRx.store (now);
            { const juce::SpinLock::ScopedLockType l (infoLock); senderIp = ip; }
        }
        state.store (0);
    }

    Rx rx;
    DriftRing ring;
    double engineRate = 48000.0;
    bool localOnly = false;
    std::atomic<int> state { 0 };                  // 0 arrete, 1 ecoute, 2 port occupe
    std::atomic<int> rate { 48000 }, rxCh { 1 }, rxBits { 1 }, lost { 0 }, packets { 0 };
    std::atomic<std::uint32_t> lastRx { 0 }, lastAny { 0 }, wrongName { 0 }, badFormat { 0 };
    mutable juce::SpinLock infoLock;
    juce::String senderIp, lastSeenName;
    bool recent (std::uint32_t t) const { return t != 0u && (juce::Time::getMillisecondCounter() - t) < 2000u; }
};

//==============================================================================
class VbanOutModule : public VbanBase
{
public:
    VbanOutModule() : VbanBase (fr ("VBAN Sortie"), Role::sink, Family::output), tx (*this), fifo (fifoFrames), data ((size_t) fifoFrames * 2, 0.0f)
    {
        addParameter (format = new juce::AudioParameterChoice (juce::ParameterID { "fmt", 1 }, fr ("Format"),
                                                               juce::StringArray { fr ("16 bits"), fr ("24 bits"), fr ("32 bits flottants") }, 0));
        setPort (6980);
    }

    ~VbanOutModule() override { tx.stop(); }

    const char* kindId() const override { return "vbanout"; }
    bool isSender() const override { return true; }

    void prepareToPlay (double sampleRate, int) override
    {
        engineRate = sampleRate;
        stage.prepare (sampleRate, GainStage::dbToGain (gainDb->get()));
        fifo.reset();
        tx.start();
    }

    void releaseResources() override { tx.stop(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();
        stage.apply (buffer, GainStage::dbToGain (gainDb->get()));
        raisePeak (peak, buffer.getMagnitude (0, n));

        if (buffer.getNumChannels() < 2 || ! tx.isThreadRunning())
            return;

        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        const float* l = buffer.getReadPointer (0);
        const float* r = buffer.getReadPointer (1);
        int k = 0;
        for (int i = 0; i < n1; ++i, ++k) { data[(size_t) (s1 + i) * 2] = l[k]; data[(size_t) (s1 + i) * 2 + 1] = r[k]; }
        for (int i = 0; i < n2; ++i, ++k) { data[(size_t) (s2 + i) * 2] = l[k]; data[(size_t) (s2 + i) * 2 + 1] = r[k]; }
        fifo.finishedWrite (n1 + n2);
        if (n1 + n2 < n)
            dropped.fetch_add (1);
        tx.wake.signal();
    }

    juce::String statusText() const override
    {
        if (! tx.isThreadRunning())
            return fr ("Arrêté : clique sur Marche pour envoyer.");
        if (vban::indexOfRate (engineRate) < 0)
            return fr ("Fréquence non gérée par VBAN : utilise 44100 ou 48000 Hz.");
        return fr ("Envoi vers ") + getHost() + ":" + juce::String (getPort()) + " · " + fr ("paquets : ") + juce::String (sent.load());
    }

    bool statusIsGood() const override { return tx.isThreadRunning() && vban::indexOfRate (engineRate) >= 0 && sent.load() > 0; }
    bool statusIsError() const override { return tx.isThreadRunning() && vban::indexOfRate (engineRate) < 0; }

    int sentCount() const { return sent.load(); }

    juce::AudioParameterChoice* format = nullptr;

private:
    static constexpr int fifoFrames = 1 << 14;
    static constexpr int packetFrames = 128;

    struct Tx : public juce::Thread
    {
        explicit Tx (VbanOutModule& o) : juce::Thread ("VBAN out"), owner (o) {}
        void start() { if (! isThreadRunning()) startThread(); }
        void stop() { signalThreadShouldExit(); wake.signal(); stopThread (1500); }
        void run() override { owner.sendLoop (*this); }
        VbanOutModule& owner;
        juce::WaitableEvent wake;
    };

    void sendLoop (juce::Thread& t)
    {
        juce::DatagramSocket socket (false);
        std::uint8_t pkt[vban::headerSize + packetFrames * 2 * 4];
        float L[packetFrames], R[packetFrames];
        std::uint32_t counter = 0;
        sent.store (0);

        while (! t.threadShouldExit())
        {
            tx.wake.wait (20);
            while (fifo.getNumReady() >= packetFrames && ! t.threadShouldExit())
            {
                int s1, n1, s2, n2;
                fifo.prepareToRead (packetFrames, s1, n1, s2, n2);
                int k = 0;
                for (int i = 0; i < n1; ++i, ++k) { L[k] = data[(size_t) (s1 + i) * 2]; R[k] = data[(size_t) (s1 + i) * 2 + 1]; }
                for (int i = 0; i < n2; ++i, ++k) { L[k] = data[(size_t) (s2 + i) * 2]; R[k] = data[(size_t) (s2 + i) * 2 + 1]; }
                fifo.finishedRead (n1 + n2);

                const int fmt = format->getIndex() == 0 ? 1 : format->getIndex() == 1 ? 2 : 4;
                const auto name = getStreamName().toRawUTF8();
                const int size = vban::buildPacket (pkt, engineRate, name, counter++, fmt, L, R, packetFrames);
                if (size > 0)
                {
                    const auto dest = getHost();
                    if (dest.isNotEmpty() && socket.write (dest, getPort(), pkt, size) > 0)
                        sent.fetch_add (1);
                }
            }
        }
    }

    Tx tx;
    juce::AbstractFifo fifo;
    std::vector<float> data;
    double engineRate = 48000.0;
    std::atomic<int> sent { 0 }, dropped { 0 };
};

//==============================================================================
class VbanPanel : public ModulePanel, private juce::Timer
{
public:
    explicit VbanPanel (VbanBase& m) : mod (m), params (m)
    {
        const bool sender = mod.isSender();
        addAndMakeVisible (params);
        addAndMakeVisible (status);
        status.setInterceptsMouseClicks (false, false);
        status.setJustificationType (juce::Justification::topLeft);
        status.setMinimumHorizontalScale (1.0f);

        auto setup = [this] (juce::Label& cap, juce::TextEditor& ed, const juce::String& text, const juce::String& value, const juce::String& hint, bool numeric)
        {
            addAndMakeVisible (cap);
            addAndMakeVisible (ed);
            cap.setText (text, juce::dontSendNotification);
            cap.setInterceptsMouseClicks (false, false);
            ed.setText (value, juce::dontSendNotification);
            ed.setTextToShowWhenEmpty (hint, theme().textDim);
            ed.setMultiLine (false);
            ed.setSelectAllWhenFocused (true);
            ed.setIndents (6, 0);
            ed.setInputRestrictions (numeric ? 5 : 16, numeric ? "0123456789" : juce::String());
        };

        if (sender)
        {
            setup (hostCap, hostEd, fr ("Adresse IP"), mod.getHost(), "192.168.1.20", false);
            hostEd.setInputRestrictions (64, "0123456789.abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-");
            hostEd.onTextChange = [this] { mod.setHost (hostEd.getText()); };
        }
        setup (portCap, portEd, fr ("Port"), juce::String (mod.getPort()), "6980", true);
        setup (nameCap, nameEd, fr ("Nom du flux"), mod.getStreamName(), sender ? "Stream1" : fr ("(tous les flux)"), false);
        if (! sender)
        {
            addAndMakeVisible (fwButton);
            fwButton.setButtonText (fr ("Autoriser le réseau (pare-feu Windows)"));
            fwButton.onClick = [this]
            {
                if (firewallHook())
                    firewallHook()();
            };
        }
        portEd.onTextChange = [this] { const int p = portEd.getText().getIntValue(); if (p >= 1 && p <= 65535) mod.setPort (p); };
        nameEd.onTextChange = [this] { mod.setStreamName (nameEd.getText()); };

        setMetrics (22, 12.0f);
        startTimerHz (4);
        timerCallback();
    }

    ~VbanPanel() override { stopTimer(); }

    int heightForWidth (int w) const override { return rowsCount() * rowH + statusH() + 4 + (mod.isSender() ? 0 : rowH + 4) + params.heightForWidth (w); }

    void setMetrics (int rowHeight, float fontSize) override
    {
        rowH = rowHeight;
        font = fontSize;
        params.setMetrics (rowHeight, fontSize);
        const auto& t = theme();
        for (auto* l : { &hostCap, &portCap, &nameCap, &status })
        {
            l->setFont (juce::Font (juce::FontOptions (l == &status ? fontSize - 1.0f : fontSize)));
            l->setColour (juce::Label::textColourId, l == &status ? t.textDim : t.text);
        }
        for (auto* e : { &hostEd, &portEd, &nameEd })
        {
            e->applyFontToAllText (juce::Font (juce::FontOptions (fontSize)));
            e->setColour (juce::TextEditor::backgroundColourId, juce::Colours::black.withAlpha (t.dark ? 0.35f : 0.08f));
            e->setColour (juce::TextEditor::textColourId, t.text);
            e->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
            e->setColour (juce::TextEditor::focusedOutlineColourId, t.accent);
            e->setColour (juce::CaretComponent::caretColourId, t.accent);
        }
        resized();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        auto row = [&] (juce::Label& cap, juce::TextEditor& ed)
        {
            auto r = b.removeFromTop (rowH);
            cap.setBounds (r.removeFromLeft (juce::roundToInt ((float) r.getWidth() * 0.40f)));
            ed.setBounds (r.reduced (0, 1));
        };
        if (mod.isSender()) row (hostCap, hostEd);
        row (portCap, portEd);
        row (nameCap, nameEd);
        status.setBounds (b.removeFromTop (statusH()).reduced (2, 2));
        if (! mod.isSender())
        {
            fwButton.setBounds (b.removeFromTop (rowH).reduced (0, 1));
            b.removeFromTop (4);
        }
        b.removeFromTop (4);
        params.setBounds (b);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto c = mod.statusIsError() ? t.meterHot : mod.statusIsGood() ? t.meterOk : t.textDim;
        g.setColour (c);
        auto r = status.getBounds();
        g.fillEllipse ((float) r.getX() - 6.0f, (float) r.getY() + 6.0f, 5.0f, 5.0f);
    }

private:
    int rowsCount() const { return mod.isSender() ? 3 : 2; }
    int statusH() const { return (int) std::ceil ((mod.isSender() ? 2.6f : 4.6f) * (float) rowH); }

    void timerCallback() override
    {
        const auto s = mod.statusText();
        if (s != status.getText())
        {
            status.setText (s, juce::dontSendNotification);
            repaint();
        }
    }

    VbanBase& mod;
    ParameterPanel params;
    juce::Label hostCap, portCap, nameCap, status;
    juce::TextEditor hostEd, portEd, nameEd;
    juce::TextButton fwButton;
    int rowH = 22;
    float font = 12.0f;
};

inline std::unique_ptr<ModulePanel> VbanBase::createPanel() { return std::make_unique<VbanPanel> (*this); }

} // namespace pb
