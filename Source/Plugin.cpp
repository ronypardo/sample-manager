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
    transport.stop();
    transport.setSource (nullptr);
    source.reset();
    if (auto* reader = library.formats.createReaderFor (file))
    {
        const auto rate = reader->sampleRate;
        source = std::make_unique<juce::AudioFormatReaderSource> (reader, true);
        transport.setSource (source.get(), 32768, &readAhead, rate, 2);
        transport.start();
    }
}

void SampleManagerProcessor::stop() { transport.stop(); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SampleManagerProcessor(); }
