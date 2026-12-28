#include "mouth.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

static bool checkRouting(int channels, int keyChannels)
{
    std::unique_ptr<juce::AudioProcessor> fx(createPluginFilter());
    auto layout = fx->getBusesLayout();
    layout.getChannelSet(true, 0) = layout.getChannelSet(false, 0) =
        juce::AudioChannelSet::canonicalChannelSet(channels);
    layout.getChannelSet(true, 1) = juce::AudioChannelSet::canonicalChannelSet(keyChannels);
    if (!fx->setBusesLayout(layout) || fx->getParameters().size() != 2)
        return false;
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

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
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
