#include "mouth.h"
#include "follower.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#ifndef CERAMIC_FM
#define CERAMIC_FM 0
#endif
#ifndef CERAMIC_MODES
#define CERAMIC_MODES 0
#endif

static bool checkRouting(int channels, int keyChannels)
{
    std::unique_ptr<juce::AudioProcessor> fx(createPluginFilter());
    auto layout = fx->getBusesLayout();
    layout.getChannelSet(true, 0) = layout.getChannelSet(false, 0) =
        juce::AudioChannelSet::canonicalChannelSet(channels);
    if constexpr (CERAMIC_FOLLOW)
    {
        if (fx->getBusCount(true) != 1 || fx->getBusCount(false) != 1) return false;
        if (keyChannels)
        {
            layout.inputBuses.add(juce::AudioChannelSet::canonicalChannelSet(keyChannels));
            return !fx->checkBusesLayoutSupported(layout);
        }
    }
    else
        layout.getChannelSet(true, 1) = juce::AudioChannelSet::canonicalChannelSet(keyChannels);
    if (!fx->setBusesLayout(layout) || fx->getParameters().size() != (CERAMIC_MODES ? 17 : CERAMIC_FM ? 8 : 2))
        return false;
    fx->setRateAndBufferSizeDetails(48000., 256);
    fx->prepareToPlay(48000., 256);
    juce::MemoryBlock state;
    auto* param = fx->getParameters()[0];
    auto* breath = fx->getParameters()[1];
    param->setValueNotifyingHost(.72f);
    breath->setValueNotifyingHost(.36f);
    fx->getStateInformation(state);
    param->setValueNotifyingHost(.1f);
    breath->setValueNotifyingHost(.1f);
    fx->setStateInformation(state.getData(), int(state.getSize()));
    if (std::abs(param->getValue() - .72f) > .001f || std::abs(breath->getValue() - .36f) > .001f)
        return false;
    juce::AudioBuffer<float> buffer(channels + keyChannels, 256);
    juce::MidiBuffer midi;
    buffer.clear();
    if (keyChannels)
        buffer.setSample(channels, 0, 1.f);
    fx->processBlock(buffer, midi);
    if (buffer.getMagnitude(0, 0, 256) != 0.f)
        return false;
    auto render = [&](bool keyed) {
        fx->releaseResources();
        fx->prepareToPlay(48000., 256);
        buffer.clear();
        for (int i = 0; i < 256; ++i)
        {
            buffer.setSample(0, i, float(i % 48) / 48.f - .5f);
            if (keyed && keyChannels)
                buffer.setSample(channels + keyChannels - 1, i, .4f);
        }
        fx->processBlock(buffer, midi);
    };
    render(false);
    juce::AudioBuffer<float> reference(buffer);
    render(true);
    fx->releaseResources();
    buffer.addFrom(0, 0, reference, 0, 0, 256, -1.f);
    return reference.getMagnitude(0, 0, 256) > .001f
        && (buffer.getMagnitude(0, 0, 256) > .001f) == (keyChannels != 0);
}

struct Transport final : juce::AudioPlayHead
{
    PositionInfo position;
    juce::Optional<PositionInfo> getPosition() const override { return position; }
};

static bool checkSync()
{
    Transport head;
    std::unique_ptr<juce::AudioProcessor> fx(createPluginFilter());
    fx->setPlayHead(&head);
    auto render = [&](double ppq, double tempo, int block) {
        head.position.setIsPlaying(true);
        head.position.setBpm(tempo);
        fx->setRateAndBufferSizeDetails(48000., block);
        fx->prepareToPlay(48000., block);
        juce::AudioBuffer<float> output(2, 48000);
        juce::MidiBuffer midi;
        for (int i = 0; i < 48000; ++i)
            for (int c = 0; c < 2; ++c)
                output.setSample(c, i, float(i % 300) / 600.f - .25f);
        for (int i = 0; i < 48000; i += block)
        {
            head.position.setPpqPosition(ppq + i * tempo / 2880000.);
            juce::AudioBuffer<float> chunk(output.getArrayOfWritePointers(), 2, i, std::min(block, 48000 - i));
            fx->processBlock(chunk, midi);
        }
        fx->releaseResources();
        return output;
    };
    auto reference = render(-.25, 137., 127);
    auto delta = [&](double ppq, double tempo) {
        auto output = render(ppq, tempo, 512);
        output.addFrom(0, 0, reference, 0, 0, 48000, -1.f);
        return output.getRMSLevel(0, 0, 48000);
    };
    float loop = delta(7.75, 137.), seek = delta(6.75, 137.), tempo = delta(-.25, 115.);
    std::cout << "Transport RMS delta (loop/seek/tempo): " << loop << " / " << seek << " / " << tempo << '\n';
    if constexpr (CERAMIC_FOLLOW)
        return loop == 0.f && seek == 0.f && tempo == 0.f;
    return loop < .0001f && seek > .01f && tempo > .01f;
}

static bool checkFollower(double rate)
{
    Follower follower;
    follower.prepare(rate);
    auto hold = [&](double hz, float amplitude, double duration) {
        for (int i = 0; i < int(rate * duration); ++i)
        {
            float s = amplitude * float(std::sin(6.283185307 * hz * i / rate));
            follower.push(s, -s);
        }
    };
    hold(110., .25f, .02);
    float onset = follower.jaw();
    hold(110., .25f, .98);
    float stable = follower.jaw(), dark = follower.front();
    hold(110., .25f, .5);
    if (std::abs(stable - follower.jaw()) > .025f) return false;
    hold(2500., .25f, .25);
    float bright = follower.front();
    hold(0., 0.f, .2);
    std::cout << rate << " attack/hold/release, dark/bright: " << onset << " / "
              << stable << " / " << follower.jaw() << ", " << dark << " / " << bright << '\n';
    return onset > stable + .25f && follower.jaw() < .02f && bright > dark + .65f;
}

static bool checkDiction(double rate)
{
    Diction d;
    d.prepare(rate);
    auto play = [&](double hz, double seconds) {
        for (int n = 0; n < int(rate * seconds); ++n)
        {
            float s = .25f * float(std::sin(n * 6.283185307 * hz / rate));
            d.push(s, -s);
        }
    };
    play(55., .6);
    float low = d.midi();
    auto first = d.count();
    play(110., .3);
    auto second = d.count();
    float mid = d.midi();
    play(0., .15);
    float silence = d.midi();
    for (int i = 0; i < 4; ++i)
    {
        play(220., .1);
        play(0., .07);
    }
    std::cout << rate << " notes " << low << " " << mid << " silence " << silence
              << " events " << first << "/" << second << "/" << d.count() << '\n';
    return std::abs(low - 33.f) < .3f && std::abs(mid - 45.f) < .3f && silence == 0.f
        && first == 1 && second == 2 && d.count() == 6;
}

static bool checkMacros(double rate)
{
    for (float brightness : { 0.f, 1.f })
    {
        float previous = -1.f;
        for (int step = 0; step <= 4; ++step)
        {
            Mouth mouth;
            mouth.prepare(rate);
            for (int i = 0; i < int(rate * .15); ++i)
            {
                float input = .2f * std::sin(float(i * 690. / rate));
                mouth.advance(0., step * .25f, .12f, 0.f, std::abs(input), .5f, brightness);
                if (!std::isfinite(mouth.process(0, input))) return false;
            }
            if (mouth.tonguePosition() <= previous + .035f) return false;
            previous = mouth.tonguePosition();
        }
    }
    Mouth mouth;
    mouth.prepare(rate);
    for (int i = 0; i < int(rate); ++i)
    {
        float m = (i / 317) % 2 ? 1.f : 0.f;
        float input = i < rate * .5 ? 2.f * std::sin(float(i * 1270. / rate)) : 0.f;
        mouth.advance(0., m, 1.f - m, 0.f, std::abs(input), m, 1.f - m);
        float output = mouth.process(0, input);
        if (!std::isfinite(output) || std::abs(output) > 1.f
            || (i > rate * .95 && std::abs(output) > .0001f)) return false;
    }
    return true;
}

#if CERAMIC_MODES
static bool checkAspiration(double rate)
{
    for (float note : { 0.f, 45.f })
    {
        Aspiration air;
        double energy = 0., real = 0., imag = 0.;
        uint32_t seed = 193431u;
        for (int i = 0; i < int(rate); ++i)
        {
            double phase = i * 6.283185307 * 110. / rate;
            if (i % 8 == 0) air.tune(float(3.141592653 / rate), note, .5f, .5f, .6f);
            seed = 1664525u * seed + 1013904223u;
            air.advance(float(seed >> 8) / 8388608.f - 1.f, .2f, 0.f, 0.f);
            float y = air.excite(0, .2f * float(std::sin(phase)), 0.f, .6f, 1.f);
            if (i < rate * .2) continue;
            energy += y*y;
            real += y*y * std::cos(phase);
            imag += y*y * std::sin(phase);
        }
        const double pulse = std::hypot(real, imag) / energy;
        if (!(note ? pulse > .25 : pulse < .1)) return false;
    }
    return true;
}
#endif

static bool checkEditor(bool snapshot)
{
    std::unique_ptr<juce::AudioProcessor> fx(createPluginFilter());
    fx->setRateAndBufferSizeDetails(48000., 256);
    fx->prepareToPlay(48000., 256);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    buffer.clear();
    fx->getParameters()[0]->setValueNotifyingHost(.27f);
    fx->getParameters()[1]->setValueNotifyingHost(.77f);
    for (int i = 0; i < 30; ++i)
    {
        for (int n = 0; n < 256; ++n)
            for (int c = 0; c < 2; ++c)
                buffer.setSample(c, n, float((i * 256 + n) % 180) / 360.f - .25f);
        fx->processBlock(buffer, midi);
    }
    std::unique_ptr<juce::AudioProcessorEditor> editor(fx->createEditorAndMakeActive());
    if (!editor || editor->getNumChildComponents() != (CERAMIC_MODES ? 4 : CERAMIC_FM ? 3 : 2))
        return false;
    for (int i = 0; i < 2; ++i)
    {
        auto* dial = dynamic_cast<juce::Slider*>(editor->getChildComponent(i));
        if (!dial) return false;
        dial->setValue(.33 + i * .5, juce::sendNotificationSync);
        if (std::abs(fx->getParameters()[i]->getValue() - dial->getValue()) > .001)
            return false;
        dial->setValue(.27 + i * .5, juce::sendNotificationSync);
    }
#if CERAMIC_MODES
    auto* selector = dynamic_cast<juce::ComboBox*>(editor->getChildComponent(3));
    auto* right = dynamic_cast<juce::Slider*>(editor->getChildComponent(1));
    if (!selector || selector->getNumItems() != Eye::Count || !right) return false;
    for (int i = 1; i < Eye::Count; ++i)
    {
        selector->setSelectedItemIndex(i, juce::sendNotificationSync);
        right->setValue(.55, juce::sendNotificationSync);
        const int index = i == Eye::FM ? 6 : 7 + i;
        if (std::abs(fx->getParameters()[index]->getValue() - .55f) > .001f
            || editor->getChildComponent(2)->isVisible() != (i == Eye::FM)) return false;
    }
#endif
    auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    fx->releaseResources();
    if (snapshot)
    {
        juce::FileOutputStream stream(juce::File::getCurrentWorkingDirectory().getChildFile("build/eyes.png"));
        if (!stream.openedOk() || !stream.setPosition(0) || stream.truncate().failed()
            || !juce::PNGImageFormat().writeImageToStream(image, stream))
            return false;
    }
    return image.isValid();
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
#if CERAMIC_MODES
    for (double rate : { 22050., 44100., 48000., 96000., 192000. })
        if (!checkAspiration(rate)) return 8;
#endif
    if constexpr (CERAMIC_FOLLOW)
        for (double rate : { 22050., 44100., 48000., 96000., 192000. })
            if (!checkFollower(rate) || !checkMacros(rate) || !checkDiction(rate)) return 6;
    if (!checkSync())
    {
        std::cerr << "Transport sync failed\n";
        return 5;
    }
    if (!checkEditor(argc == 2 && juce::String(argv[1]) == "--snapshot"))
    {
        std::cerr << "Editor or parameter binding failed\n";
        return 4;
    }
    for (int channels : { 1, 2 })
        for (int key : { 0, 1, 2 })
            if (!checkRouting(channels, key))
            {
                std::cerr << "Routing/state failed: " << channels << " + " << key << '\n';
                return 3;
            }
    for (double rate : { 22050., 44100., 48000., 96000., 192000. })
    {
        Mouth mouth[6];
        for (auto& m : mouth)
            m.prepare(rate);
        double energy[6]{};
        for (int i = 0; i < int(rate * 4); ++i)
        {
            double beat = i * 140. / (60. * rate);
            float input = float(std::fmod(i * 110. / rate, 1.) - .5);
            float key = std::fmod(beat, .5) < .04 ? .4f : 0.f;
            float output[6]{};
            for (int j = 0; j < 6; ++j)
            {
                mouth[j].advance(j == 5 ? 0. : beat, j == 1 ? 1.f : 0.f, j == 2 || j == 4 ? 1.f : 0.f,
                                 j == 3 || j == 4 ? key : 0.f, j == 4 ? 0.f : std::abs(input));
                output[j] = mouth[j].process(0, j == 4 ? 0.f : input);
                if (!std::isfinite(output[j]) || std::abs(output[j]) > 1.f)
                    return 1;
                double delta = j == 0 || j == 4 ? output[j] : output[j] - output[0];
                energy[j] += delta * delta;
            }
        }
        std::cout << rate << " RMS / morph / breath / key / bleed / motion:";
        for (double e : energy)
            std::cout << ' ' << std::sqrt(e / (rate * 4));
        std::cout << '\n';
        if (energy[4] != 0. || energy[5] < rate * .0001 || *std::min_element(energy, energy + 4) < rate * .0001)
            return 2;
    }
}
