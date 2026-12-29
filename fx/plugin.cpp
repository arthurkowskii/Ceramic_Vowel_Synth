#include <juce_audio_processors/juce_audio_processors.h>
#include "mouth.h"
#include "follower.h"
#if CERAMIC_FM
#include "modulator.h"
#endif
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

    static constexpr auto rightId = "breath";
    State state{ *this, nullptr, "CeramicFX", State::ParameterLayout{
        parameter("morph", "Morph", .48f),
        parameter(rightId, "Breath", .12f)
#if CERAMIC_FM
        , std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("wave",1), "FM Wave",
            juce::StringArray{"Sine","Triangle","Saw","Square","S&H"}, 0)
        , std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("target",1), "FM Target",
            juce::StringArray{"Formants","Openness","Position"}, 0)
        , std::make_unique<juce::AudioParameterFloat>(juce::ParameterID("rate",1), "FM Rate",
            juce::NormalisableRange<float>(.1f, 20000.f,
                [](float a,float b,float t){return a * std::pow(b/a,t);},
                [](float a,float b,float v){return std::log(v/a)/std::log(b/a);}), 220.f)
        , parameter("shape","FM Shape",0.f)
#if CERAMIC_MODES
        , parameter("depth","FM Amount",.25f)
#else
        , parameter("depth","FM Amount",0.f)
#endif
        , std::make_unique<juce::AudioParameterBool>(juce::ParameterID("bipolar",1),"Bipolar",true)
#if CERAMIC_MODES
        , std::make_unique<juce::AudioParameterChoice>(juce::ParameterID("eyeMode",1), "Right Eye",
            juce::StringArray(Eye::names, Eye::Count), Eye::Breath)
        , parameter("model","Model",.33f), parameter("snap","Snap",1.f)
        , parameter("glide","Glide",.6f), parameter("focus","Focus",.5f)
        , parameter("bite","Bite",.5f), parameter("throat","Throat",.5f)
        , parameter("mirror","Mirror",1.f), parameter("breath2","Breath II",.55f)
#endif
#endif
    } };
#if CERAMIC_FM
    Modulator oscillator;
    std::atomic<float> *wave = state.getRawParameterValue("wave"), *target = state.getRawParameterValue("target"),
        *rateHz = state.getRawParameterValue("rate"), *form = state.getRawParameterValue("shape"),
        *depth = state.getRawParameterValue("depth"), *bipolar = state.getRawParameterValue("bipolar");
#endif
    std::atomic<float>* morph = state.getRawParameterValue("morph");
    std::atomic<float>* rightControl = state.getRawParameterValue(rightId);
#if CERAMIC_MODES
    std::atomic<float>* mode = state.getRawParameterValue("eyeMode");
    std::atomic<float>* levels[Eye::Count]{};
#endif
    std::atomic<float> activity{ 0.f };
#if CERAMIC_FOLLOW
    FollowMonitor monitor;
    Diction diction;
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
        .withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {
#if CERAMIC_MODES
        for (int i = 0; i < Eye::Count; ++i)
            levels[i] = state.getRawParameterValue(Eye::ids[i]);
#endif
    }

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
#if CERAMIC_FM
        oscillator.prepare(rate);
#endif
        follower.prepare(rate);
#if CERAMIC_FOLLOW
        diction.prepare(rate);
#endif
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
        const float m = morph->load(), rightValue = rightControl->load();
#if CERAMIC_FM
        const int waveform = int(wave->load()), destination = int(target->load());
        const float hz = rateHz->load(), shape = form->load();
#if CERAMIC_MODES
        const int selected = int(mode->load());
        const float level = levels[selected]->load();
        const float amount = selected == Eye::FM ? level : 0.f;
#else
        const float amount = depth->load();
#endif
        const bool bi = bipolar->load() > .5f;
#endif
        const double step = CERAMIC_FOLLOW ? 0. : bpm / (60. * getSampleRate());
        for (int i = 0; i < main.getNumSamples(); ++i)
        {
#if CERAMIC_FOLLOW
            const float left = main.getSample(0, i), right = main.getSample(main.getNumChannels() - 1, i);
            follower.push(left, right);
            diction.push(left, right);
#if CERAMIC_MODES
            mouth.setEye(selected, level);
            mouth.advance(0., m, selected == Eye::BreathII ? 0.f : rightValue, 0.f,
                          peak(main, i), follower.jaw(), follower.front(), &diction);
#else
            mouth.advance(0., m, rightValue, 0.f, peak(main, i), follower.jaw(), follower.front(), &diction);
#endif
#if CERAMIC_FM
            mouth.modulate(oscillator.next(waveform, hz, shape, amount, bi), destination);
#endif
#else
            mouth.advance(beat, m, rightValue, peak(side, i), peak(main, i));
#endif
            for (int c = 0; c < main.getNumChannels(); ++c)
                main.setSample(c, i, mouth.process(c, main.getSample(c, i)));
            beat += step;
        }
        activity.store(CERAMIC_FOLLOW ? follower.jaw() : mouth.accent());
#if CERAMIC_FOLLOW
        auto frame = mouth.response();
        frame.midi = diction.midi();
        frame.attack = diction.flash();
        monitor.publish(frame);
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
