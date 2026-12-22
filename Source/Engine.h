#pragma once

#include "Modules.h"

// Moteur audio : recoit les blocs de la carte son, fait tourner le circuit, renvoie le resultat.
// Les modules Entree/Sortie lisent et ecrivent dans deviceBus().

namespace pb
{
class Engine : public juce::AudioIODeviceCallback
{
public:
    explicit Engine (Graph& g) : graph (g) {}

    // Un bloc complet : carte son -> circuit -> carte son. Utilise aussi par l'auto-test.
    static void renderBlock (Graph& graph, juce::AudioBuffer<float>& scratch, juce::MidiBuffer& midi,
                             const float* const* inData, int nIn, float* const* outData, int nOut, int n)
    {
        auto& hub = Hub::get();
        auto& busIn = hub.masterIn;
        auto& busOut = hub.masterOut;

        if (busIn.block.getNumChannels() < nIn || busIn.block.getNumSamples() < n)
            busIn.block.setSize (juce::jmax (nIn, busIn.block.getNumChannels()), juce::jmax (n, busIn.block.getNumSamples()), false, false, true);
        if (busOut.block.getNumChannels() < nOut || busOut.block.getNumSamples() < n)
            busOut.block.setSize (juce::jmax (nOut, busOut.block.getNumChannels()), juce::jmax (n, busOut.block.getNumSamples()), false, false, true);
        if (scratch.getNumSamples() < n)
            scratch.setSize (2, n, false, false, true);

        busIn.numCh.store (nIn);
        busOut.numCh.store (nOut);

        for (int c = 0; c < nIn; ++c)
        {
            if (inData[c] != nullptr)
                busIn.block.copyFrom (c, 0, inData[c], n);
            else
                busIn.block.clear (c, 0, n);
        }

        busOut.block.clear (0, n);
        hub.beginBlock (n);

        juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), 2, n);
        view.clear();
        graph.processBlock (view, midi);

        hub.endBlock (n);

        for (int c = 0; c < nOut; ++c)
        {
            if (outData[c] == nullptr)
                continue;

            if (c < busOut.block.getNumChannels())
            {
                const float* src = busOut.block.getReadPointer (c);
                for (int i = 0; i < n; ++i)
                    outData[c][i] = juce::jlimit (-1.0f, 1.0f, src[i]);
            }
            else
            {
                juce::FloatVectorOperations::clear (outData[c], n);
            }
        }
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        ready = false;

        const double sampleRate = device->getCurrentSampleRate();
        preparedBlock = juce::jmax (2048, device->getCurrentBufferSizeSamples());

        const int nIn = device->getActiveInputChannels().countNumberOfSetBits();
        const int nOut = device->getActiveOutputChannels().countNumberOfSetBits();

        auto& hub = Hub::get();
        hub.masterRate.store (sampleRate);
        hub.masterBlock.store (device->getCurrentBufferSizeSamples());
        hub.maxBlock.store (preparedBlock);

        hub.masterIn.block.setSize (juce::jmax (nIn, 2), preparedBlock);
        hub.masterOut.block.setSize (juce::jmax (nOut, 2), preparedBlock);
        hub.masterIn.block.clear();
        hub.masterOut.block.clear();
        hub.masterIn.numCh.store (nIn);
        hub.masterOut.numCh.store (nOut);
        scratch.setSize (2, preparedBlock);

        graph.setPlayConfigDetails (2, 2, sampleRate, preparedBlock);
        graph.prepareToPlay (sampleRate, preparedBlock);
        ready = true;
    }

    void audioDeviceStopped() override
    {
        ready = false;
        graph.releaseResources();
    }

    void audioDeviceError (const juce::String&) override {}

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override
    {
        if (! ready.load() || numSamples > preparedBlock)
        {
            for (int c = 0; c < numOutputChannels; ++c)
                if (outputChannelData[c] != nullptr)
                    juce::FloatVectorOperations::clear (outputChannelData[c], numSamples);
            return;
        }

        juce::ScopedNoDenormals noDenormals;
        renderBlock (graph, scratch, midi, inputChannelData, numInputChannels, outputChannelData, numOutputChannels, numSamples);
    }

private:
    Graph& graph;
    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer midi;
    std::atomic<bool> ready { false };
    int preparedBlock = 2048;
};

} // namespace pb
