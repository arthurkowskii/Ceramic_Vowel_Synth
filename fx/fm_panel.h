#pragma once

class FMPanel final : public juce::Component, private juce::Timer
{
    using State = juce::AudioProcessorValueTreeState;
    juce::ComboBox wave, target;
    juce::Slider rate, shape, amount;
    juce::ToggleButton bipolar{ "Bipolar" };
    juce::TextButton copy{ "Copy settings" };
    std::unique_ptr<State::ComboBoxAttachment> waveLink, targetLink;
    std::unique_ptr<State::SliderAttachment> rateLink, shapeLink, amountLink;
    std::unique_ptr<State::ButtonAttachment> polarityLink;

    void timerCallback() override
    {
        stopTimer();
        copy.setButtonText("Copy settings");
    }

public:
    explicit FMPanel(State& state)
    {
        auto combo = [&](juce::ComboBox& box, const char* id, int x) {
            box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
            box.setBounds(x, 54, 118, 30);
            box.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff292b2e));
            addAndMakeVisible(box);
            return std::make_unique<State::ComboBoxAttachment>(state, id, box);
        };
        waveLink = combo(wave, "wave", 20);
        targetLink = combo(target, "target", 150);
        wave.onChange = [this]{ repaint(); };
        auto control = [&](juce::Slider& slider, const char* id, int x, int w, bool hz) {
            slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, hz ? 93 : 59, 24);
            slider.setBounds(x, 54, w, 30);
            slider.setColour(juce::Slider::thumbColourId, juce::Colour(0xfff2a361));
            slider.setColour(juce::Slider::trackColourId, juce::Colour(0xffdf995a));
            slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            addAndMakeVisible(slider);
            auto link = std::make_unique<State::SliderAttachment>(state, id, slider);
            slider.textFromValueFunction = [hz](double v) {
                return hz ? juce::String(v, 2) + " Hz" : juce::String(v * 100., 1) + "%";
            };
            slider.valueFromTextFunction = [hz](const juce::String& s) {
                return s.replaceCharacter(',', '.').getDoubleValue() / (hz ? 1. : 100.);
            };
            slider.updateText();
            return link;
        };
        rateLink = control(rate, "rate", 282, 200, true);
        shapeLink = control(shape, "shape", 490, 170, false);
        amountLink = control(amount, "depth", 672, 184, false);
        bipolar.setBounds(636, 5, 96, 25);
        addAndMakeVisible(bipolar);
        polarityLink = std::make_unique<State::ButtonAttachment>(state, "bipolar", bipolar);
        copy.setBounds(735, 5, 123, 25);
        copy.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff383a3c));
        addAndMakeVisible(copy);
        copy.onClick = [this, &state] {
            juce::String result = "Ceramic FM";
            for (auto id : {"morph","breath","wave","target","rate","shape","depth","bipolar"})
            {
                auto* param = state.getParameter(id);
                result += "\n" + param->getName(64) + ": ";
                if (param->isDiscrete()) result += param->getCurrentValueAsText();
                else if (juce::String(id) == "rate") result += juce::String(rate.getValue(), 3) + " Hz";
                else result += juce::String(100.f * param->getValue(), 2) + "%";
            }
            juce::SystemClipboard::copyTextToClipboard(result);
            copy.setButtonText("Copied");
            startTimer(1200);
        };
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(juce::Colour(0xff383a3c));
        g.fillRect(20, 0, 839, 1);
        g.setColour(juce::Colour(0xfff2a361));
        g.setFont(juce::FontOptions(13.f, juce::Font::bold));
        g.drawText("FM OSCILLATOR", 20, 4, 170, 28, juce::Justification::centredLeft);
        const char* shapes[] = {"DRIVE","SYMMETRY","BRIGHTNESS","DUTY","SMOOTH"};
        const char* labels[] = {"WAVE","TARGET","RATE",shapes[juce::jlimit(0,4,wave.getSelectedItemIndex())],"AMOUNT"};
        const int xs[] = {20,150,290,498,680};
        g.setColour(juce::Colour(0xffb5b6b7));
        g.setFont(juce::FontOptions(11.f, juce::Font::bold).withKerningFactor(.06f));
        for (int i=0; i<5; ++i)
            g.drawText(labels[i], xs[i], 32, 125, 22, juce::Justification::centredLeft);
    }
};
