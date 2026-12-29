#include "Plugin.h"

SampleManagerProcessor::SampleManagerProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    readAhead.startThread();
}

SampleManagerProcessor::~SampleManagerProcessor()
{
    transport.setSource (nullptr);
    readAhead.stopThread (2000);
}

void SampleManagerProcessor::prepareToPlay (double sampleRate, int blockSize)
{
    temp.setSize (2, blockSize);
    transport.prepareToPlay (blockSize, sampleRate);
}

void SampleManagerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    buffer.clear();
    const int total = buffer.getNumSamples();
    if (temp.getNumSamples() == 0) return;
    for (int done = 0; done < total;)
    {
        const int n = juce::jmin (total - done, temp.getNumSamples());
        juce::AudioSourceChannelInfo info (&temp, 0, n);
        transport.getNextAudioBlock (info);
        for (int c = 0; c < juce::jmin (2, buffer.getNumChannels()); ++c)
            buffer.copyFrom (c, done, temp, c, 0, n);
        done += n;
    }
}

void SampleManagerProcessor::play (const juce::File& file)
{
    transport.setSource (nullptr);
    source.reset();

    // Los samples cortos se cargan en memoria: suenan desde el primer instante, sin cortar el ataque
    juce::AudioFormatReader* reader = nullptr;
    const bool small = file.getSize() < 40 * 1024 * 1024;
    juce::MemoryBlock data;
    if (small && file.loadFileAsData (data))
        reader = library.formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (std::move (data)));
    else
        reader = library.formats.createReaderFor (file);

    if (reader != nullptr)
    {
        const auto rate = reader->sampleRate;
        source = std::make_unique<juce::AudioFormatReaderSource> (reader, true);
        transport.setSource (source.get(), small ? 0 : 32768, small ? nullptr : &readAhead, rate, 2);
        transport.start();
        streaming = ! small;
    }
}

void SampleManagerProcessor::stop() { transport.stop(); }

void SampleManagerProcessor::release()
{
    // Los samples cortos se escuchan desde memoria: no hace falta cortar el sonido
    if (! streaming) return;
    streaming = false;
    transport.stop();
    transport.setSource (nullptr);
    source.reset();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleManagerProcessor(); }
