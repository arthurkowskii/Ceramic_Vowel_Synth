#include <juce_audio_processors/juce_audio_processors.h>
#include "mouth.h"
#include "follower.h"
#if CERAMIC_FOLLOW
#include "follow_editor.h"
#else
#include "eyes.h"
#endif

class CeramicFX final : public juce::AudioProcessor
{
    using State = juce::AudioProcessorValueTreeState;
    static std::unique_ptr<juce::AudioParameterFloat> parameter(const char* id, const char* name, float value)
    {
        return std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(id, 1), name, juce::NormalisableRange<float>(0.f, 1.f), value);
    }

    State state{ *this, nullptr, "CeramicFX", State::ParameterLayout{
        parameter("morph", "Morph", .48f), parameter("breath", "Breath", .12f) } };
    std::atomic<float>* morph = state.getRawParameterValue("morph");
    std::atomic<float>* breath = state.getRawParameterValue("breath");
    std::atomic<float> activity{ 0.f };
#if CERAMIC_FOLLOW
    FollowMonitor monitor;
#else
    std::atomic<float> jaw{ 0.f }, width{ 0.f };
#endif
    Mouth mouth;
    Follower follower;
    double beat = 0., bpm = 140.;

public:
    CeramicFX() : AudioProcessor(BusesProperties()
        .withInput("Source", juce::AudioChannelSet::stereo(), true)
#if !CERAMIC_FOLLOW
        .withInput("Articulation", juce::AudioChannelSet::stereo(), false)
#endif
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        auto valid = [](auto set) { return set == juce::AudioChannelSet::mono()
                                        || set == juce::AudioChannelSet::stereo(); };
        auto in = layout.getMainInputChannelSet();
        if (!valid(in) || in != layout.getMainOutputChannelSet() || layout.outputBuses.size() != 1)
            return false;
        if constexpr (CERAMIC_FOLLOW)
            return layout.inputBuses.size() == 1;
        if (layout.inputBuses.size() != 2) return false;
        auto key = layout.getChannelSet(true, 1);
        return key.isDisabled() || valid(key);
    }

    void prepareToPlay(double rate, int) override
    {
        beat = 0.;
        bpm = 140.;
        mouth.prepare(rate);
        follower.prepare(rate);
        activity.store(0.f);
    }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals guard;
        if constexpr (!CERAMIC_FOLLOW)
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
            {
                if (auto tempo = pos->getBpm(); tempo && *tempo > 0.)
                    bpm = *tempo;
                if (auto ppq = pos->getPpqPosition(); ppq && pos->getIsPlaying())
                    beat = *ppq;
            }
        auto main = getBusBuffer(buffer, true, 0);
        auto side = !CERAMIC_FOLLOW && getChannelCountOfBus(true, 1) > 0 ? getBusBuffer(buffer, true, 1)
                                                     : juce::AudioBuffer<float>{};
        const auto peak = [](const auto& audio, int i) {
            float value = 0.f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                value = std::max(value, std::abs(audio.getSample(c, i)));
            return value;
        };
        const float m = morph->load(), b = breath->load();
        const double step = CERAMIC_FOLLOW ? 0. : bpm / (60. * getSampleRate());
        for (int i = 0; i < main.getNumSamples(); ++i)
        {
            if constexpr (CERAMIC_FOLLOW)
                follower.push(main.getSample(0, i), main.getSample(main.getNumChannels() - 1, i));
            mouth.advance(beat, m, b, CERAMIC_FOLLOW ? 0.f : peak(side, i), peak(main, i),
                          CERAMIC_FOLLOW ? follower.jaw() : -1.f, follower.front());
            for (int c = 0; c < main.getNumChannels(); ++c)
                main.setSample(c, i, mouth.process(c, main.getSample(c, i)));
            beat += step;
        }
        activity.store(CERAMIC_FOLLOW ? follower.jaw() : mouth.accent());
#if CERAMIC_FOLLOW
        monitor.publish(mouth.response());
#else
        jaw.store(mouth.jaw());
        width.store(mouth.tonguePosition());
#endif
    }

    void getStateInformation(juce::MemoryBlock& data) override
    {
        copyXmlToBinary(*state.copyState().createXml(), data);
    }
    void setStateInformation(const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary(data, size); xml && xml->hasTagName("CeramicFX"))
            state.replaceState(juce::ValueTree::fromXml(*xml));
    }
    juce::AudioProcessorEditor* createEditor() override
    {
#if CERAMIC_FOLLOW
        return new FollowEditor(*this, state, activity, monitor);
#else
        return new Eyes(*this, state, activity, jaw, width);
#endif
    }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    double getTailLengthSeconds() const override { return .5; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CeramicFX(); }
