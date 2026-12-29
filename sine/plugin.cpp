#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

struct SineMeter
{
    std::array<std::atomic<float>,16> hz{}, amp{};
    std::atomic<float> input{0}, pitch{0};
};

#include "engine.h"
#include "editor.h"

class CeramicSine final : public juce::AudioProcessor
{
    using State = juce::AudioProcessorValueTreeState;
    State state{ *this, nullptr, "CeramicSine", State::ParameterLayout{
        std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("algorithm",1), "Algorithm",
            juce::StringArray{"Speech 1970s", "Spectral", "Ceramic", "Hybrid"}, 0),
        std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("articulation",1), "Articulation", 0.f, 1.f, .5f),
        std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("harmonicity",1), "Harmonicity", 0.f, 1.f, 0.f) } };
    std::atomic<float>* algorithm = state.getRawParameterValue("algorithm");
    std::atomic<float>* articulation = state.getRawParameterValue("articulation");
    std::atomic<float>* harmonicity = state.getRawParameterValue("harmonicity");
    SineMeter meter;
    SineEngine engine[2];
public:
    CeramicSine() : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override
    {
        auto in = l.getMainInputChannelSet();
        return l.inputBuses.size()==1 && l.outputBuses.size()==1 && in==l.getMainOutputChannelSet()
            && (in==juce::AudioChannelSet::mono() || in==juce::AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate, int) override
    {
        for (auto& e : engine) e.prepare(rate);
    }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals guard;
        const int mode = int(algorithm->load());
        const float a = articulation->load(), h = harmonicity->load();
        for (int c=0; c<buffer.getNumChannels(); ++c)
            engine[c].process(buffer.getWritePointer(c), buffer.getNumSamples(), mode, a, h);
        engine[buffer.getNumChannels()==2 && engine[1].level > engine[0].level ? 1 : 0].publish(meter);
    }
    void getStateInformation(juce::MemoryBlock& b) override
    {
        copyXmlToBinary(*state.copyState().createXml(), b);
    }
    void setStateInformation(const void* data, int bytes) override
    {
        if (auto xml=getXmlFromBinary(data, bytes); xml && xml->hasTagName("CeramicSine"))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }
    juce::AudioProcessorEditor* createEditor() override { return new SineEditor(*this, state, meter); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    double getTailLengthSeconds() const override { return .1; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CeramicSine(); }
