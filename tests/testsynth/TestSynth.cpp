// A tiny VST3 instrument for the tests: a sine for every held note, one "level" setting.
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

class TestSynth : public juce::AudioProcessor
{
public:
    TestSynth() : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo()))
    {
        addParameter (level = new juce::AudioParameterFloat ({ "level", 1 }, "Level", 0.0f, 1.0f, 1.0f));
    }

    const juce::String getName() const override              { return "44beats test synth"; }
    void prepareToPlay (double newRate, int) override        { rate = newRate; held.fill (false); phase.fill (0.0); }
    void releaseResources() override                         {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        buffer.clear();
        auto next = midi.begin();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            for (; next != midi.end() && (*next).samplePosition <= i; ++next)
            {
                const auto message = (*next).getMessage();

                if (message.isNoteOnOrOff())
                {
                    held[(size_t) message.getNoteNumber()] = message.isNoteOn();

                    if (message.isNoteOn())
                        phase[(size_t) message.getNoteNumber()] = 0.25;       // starts at the crest
                }
            }

            float sum = 0.0f;

            for (int note = 0; note < 128; ++note)
                if (held[(size_t) note])
                {
                    sum += (float) std::sin (juce::MathConstants<double>::twoPi * phase[(size_t) note]);
                    phase[(size_t) note] += juce::MidiMessage::getMidiNoteInHertz (note) / rate;
                }

            for (int c = 0; c < buffer.getNumChannels(); ++c)
                buffer.setSample (c, i, 0.25f * level->get() * sum);
        }
    }

    bool acceptsMidi() const override                        { return true; }
    bool producesMidi() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0.0; }
    juce::AudioProcessorEditor* createEditor() override      { return nullptr; }
    bool hasEditor() const override                          { return false; }
    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& out) override
    {
        juce::MemoryOutputStream (out, false).writeFloat (level->get());
    }

    void setStateInformation (const void* data, int size) override
    {
        *level = juce::MemoryInputStream (data, (size_t) size, false).readFloat();
    }

private:
    juce::AudioParameterFloat* level = nullptr;
    double rate = 44100.0;
    std::array<bool, 128> held {};
    std::array<double, 128> phase {};
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()   { return new TestSynth(); }
