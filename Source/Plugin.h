#pragma once
#include "Library.h"

class SampleManagerProcessor : public juce::AudioProcessor
{
public:
    SampleManagerProcessor();
    ~SampleManagerProcessor() override;

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override { transport.releaseResources(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sample Manager"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    void play (const juce::File&);
    void stop();
    void release();   // suelta el archivo que se estaba leyendo, para poder escribirlo
    bool streaming = false;

    Library library;
    juce::AudioTransportSource transport;

private:
    juce::TimeSliceThread readAhead { "Preview" };
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    juce::AudioBuffer<float> temp;
};
