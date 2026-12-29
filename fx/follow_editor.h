#pragma once
#include <complex>
#include <array>
#if CERAMIC_FM
#include "fm_panel.h"
#endif

class FollowMonitor
{
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
    Mouth::Response current;
public:
    void publish(const Mouth::Response& response)
    {
        if (busy.test_and_set(std::memory_order_acquire)) return;
        current = response;
        busy.clear(std::memory_order_release);
    }

    void read(Mouth::Response& frame)
    {
        if (busy.test_and_set(std::memory_order_acquire)) return;
        frame = current;
        busy.clear(std::memory_order_release);
    }
};

class FollowEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
    inline static const juce::Colour text{ 0xffedece6 }, muted{ 0xffa4a6a7 }, accent{ 0xfff2a361 };

    struct Dial final : juce::Slider
    {
        explicit Dial(const juce::String& name) : Slider(name)
        {
            setSliderStyle(RotaryVerticalDrag);
            setTextBoxStyle(NoTextBox, false, 0, 0);
            setMouseDragSensitivity(180);
            setWantsKeyboardFocus(true);
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        }

        void paint(juce::Graphics& g) override
        {
            const float value = float(getValue());
            const float x = getWidth() * .5f, y = 67.f;
            constexpr float sweep = juce::MathConstants<float>::pi * .77f;
            const float angle = (2.f * value - 1.f) * sweep;
            const bool hot = isMouseOverOrDragging() || hasKeyboardFocus(false);
            auto arc = [&](float end, juce::Colour colour) {
                juce::Path p;
                p.addCentredArc(x, y, 52.f, 52.f, 0.f, -sweep, end, true);
                g.setColour(colour);
                g.strokePath(p, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
            };
            arc(sweep, juce::Colour(0xff434548));
            if (value > 0.f) arc(angle, accent);
            g.setColour(juce::Colour(0xff0e0f10));
            g.fillEllipse(x - 44.f, y - 42.f, 88.f, 88.f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff414346), x, y - 43.f,
                                                   juce::Colour(0xff27292c), x, y + 43.f, false));
            g.fillEllipse(x - 43.f, y - 43.f, 86.f, 86.f);
            g.setColour(hot ? muted : juce::Colour(0xff525457));
            g.drawEllipse(x - 43.f, y - 43.f, 86.f, 86.f, 1.f);
            g.setColour(text);
            juce::Point<float> centre(x, y);
            g.drawLine({ centre.getPointOnCircumference(24.f, angle),
                         centre.getPointOnCircumference(38.f, angle) }, 3.f);
            g.setFont(juce::FontOptions(15.f, juce::Font::bold).withKerningFactor(.06f));
            g.drawText(getName(), 0, 128, getWidth(), 20, juce::Justification::centred);
            g.setColour(hot ? accent : muted);
            g.setFont(juce::FontOptions("Consolas", 15.f, juce::Font::plain));
            auto label = juce::String(juce::roundToInt(value * 100.f)) + "%";
#if CERAMIC_MODES
            if (getName() == "MODEL")
            {
                constexpr const char* models[] = { "Man", "Woman", "Child", "Alien" };
                label = juce::String(models[juce::roundToInt(value * 3.f)]) + " " + label;
            }
#endif
            g.drawText(label, 0, 151,
                       getWidth(), 19, juce::Justification::centred);
        }
    };

    Dial morph{ "MORPH" }, breath{ "BREATH" };
    using State = juce::AudioProcessorValueTreeState;
    State::SliderAttachment morphLink;
    std::unique_ptr<State::SliderAttachment> rightLink;
#if CERAMIC_MODES
    juce::ComboBox selector;
    std::unique_ptr<State::ComboBoxAttachment> selectorLink;
#endif
    std::atomic<float>& input;
    FollowMonitor& monitor;
    Mouth::Response frame;
    int meter{};
#if CERAMIC_FM
    std::unique_ptr<FMPanel> fm;
#endif
    static constexpr int offset = 360;
    using Point = juce::Point<float>;
    std::array<Point, 15> trail{};
    int trailLength{};

    static Point vowelPoint(float x, float y)
    {
        const float front = 72.f + 77.f * y;
        const float back = 306.f - 9.f * y;
        return { back + x * (front - back), 144.f + 280.f * y };
    }

    void drawVowels(juce::Graphics& g)
    {
        g.setColour(juce::Colour(0xff121315));
        g.fillRoundedRectangle(20.f, 91.f, 340.f, 386.f, 5.f);
        g.setFont(juce::FontOptions(11.f, juce::Font::bold).withKerningFactor(.08f));
        g.setColour(muted);
        g.drawText("CLOSED", 134, 101, 110, 17, juce::Justification::centred);
        g.drawText("OPEN", 168, 449, 110, 17, juce::Justification::centred);
        for (int i = 0; i <= 4; ++i)
        {
            float t = .25f * i;
            g.setColour(text.withAlpha(i % 2 == 0 ? .18f : .07f));
            g.drawLine({ vowelPoint(t, 0), vowelPoint(t, 1) });
            g.drawLine({ vowelPoint(0, t), vowelPoint(1, t) });
        }
        const char* names[] = { "OU", "O", "A", "AE", "E", "I" };
        for (int i = 0; i < 6; ++i)
        {
            const bool back = i < 3;
            const float row = float(back ? i : 5-i);
            const auto p = vowelPoint(back ? 0.f : 1.f, row * .5f);
            const float mix = frame.radians > 0.f
                ? std::max(0.f, 1.f - std::abs(frame.y * 2.f - row)) * (back ? 1.f-frame.x : frame.x)
                : 0.f;
            const auto colour = muted.interpolatedWith(accent, std::min(1.f, mix * 2.f));
            g.setColour(colour.withAlpha(.17f));
            g.fillEllipse(juce::Rectangle<float>(14.f + 24.f * mix, 14.f + 24.f * mix).withCentre(p));
            g.setColour(colour);
            g.fillEllipse(p.x-3.f, p.y-3.f, 6.f, 6.f);
            g.setFont(juce::FontOptions(18.f, juce::Font::bold));
            g.drawText(names[i], int(p.x) + (back ? 11 : -45), int(p.y)-12, 34, 24,
                       juce::Justification::centred);
        }
        if (trailLength == 0) return;
        for (int i = 1; i < trailLength; ++i)
        {
            const float strength = 1.f - float(i) / float(trail.size());
            g.setColour(accent.withAlpha(.72f * strength));
            g.drawLine({ trail[i-1], trail[i] }, 1.f + 2.f * strength);
        }
        const auto p = trail.front();
        g.setColour(accent.withAlpha(.16f));
        g.fillEllipse(p.x-14.f, p.y-14.f, 28.f, 28.f);
        g.setColour(accent);
        g.fillEllipse(p.x-6.f, p.y-6.f, 12.f, 12.f);
        g.setColour(text);
        g.drawEllipse(p.x-6.f, p.y-6.f, 12.f, 12.f, 1.5f);
    }

    float magnitude(float hz) const
    {
        const float w = std::tan(hz * frame.radians);
        std::complex<float> total{};
        for (int k = 0; k < 4; ++k)
        {
            const float a = frame.g[k];
            const std::complex<float> bw(0.f, frame.damping[k] * a * w);
            const auto band = bw / (a * a - w * w + bw);
            total += frame.level[k] * band * (1.f - frame.cascade + frame.cascade * band);
        }
        return juce::Decibels::gainToDecibels(std::abs(total), -48.f);
    }

    void drawResponse(juce::Graphics& g)
    {
        g.setColour(juce::Colour(0xff121315));
        g.fillRoundedRectangle(20.f, 91.f, 480.f, 169.f, 5.f);
        if (frame.radians <= 0.f) return;
        constexpr float left = 58.f, right = 482.f, top = 103.f, bottom = 232.f;
        const float octaves = std::log2(std::min(10000.f, 1.5f / frame.radians) / 100.f);
        auto x = [&](float hz) { return left + (right-left) * std::log2(hz / 100.f) / octaves; };
        auto y = [&](float db) { return top + (bottom-top) * (6.f - std::clamp(db, -42.f, 6.f)) / 48.f; };
        g.setFont(juce::FontOptions("Consolas", 12.f, juce::Font::plain));
        for (int db : { 0, -12, -24, -36 })
        {
            g.setColour(muted);
            g.drawText(juce::String(db), 23, int(y(float(db)))-8, 26, 16, juce::Justification::centredRight);
            g.setColour(text.withAlpha(.10f));
            g.drawHorizontalLine(int(y(float(db))), left, right);
        }
        for (int hz : { 100, 200, 500, 1000, 2000, 5000, 10000 })
        {
            int px = juce::roundToInt(x(float(hz)));
            if (px > int(right)) continue;
            g.setColour(text.withAlpha(.07f));
            g.drawVerticalLine(px, top, bottom);
            g.setColour(muted);
            g.drawText(hz < 1000 ? juce::String(hz) : juce::String(hz/1000) + "k",
                       px-16, 236, 32, 16, juce::Justification::centred);
        }
        juce::Path curve;
        for (int i = 0; i <= 848; ++i)
        {
            const float py = y(magnitude(100.f * std::exp2(octaves * i / 848.f)));
            if (i == 0) curve.startNewSubPath(left, py);
            else curve.lineTo(left + .5f * i, py);
        }
        g.setColour(accent);
        g.strokePath(curve, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved));
        curve.lineTo(right, bottom);
        curve.lineTo(left, bottom);
        curve.closeSubPath();
        g.setGradientFill(juce::ColourGradient(accent.withAlpha(.24f), left, top,
                                                accent.withAlpha(.01f), left, bottom, false));
        g.fillPath(curve);
        for (int k = 0; k < 4; ++k)
        {
            const float hz = std::atan(frame.g[k]) / frame.radians;
            g.setColour(text);
            g.fillEllipse(x(hz)-2.5f, y(magnitude(hz))-2.5f, 5.f, 5.f);
            int pos = 22 + k * 122;
            g.setColour(accent);
            g.drawText("F" + juce::String(k+1), pos, 268, 22, 17, juce::Justification::centredLeft);
            g.setColour(text);
            g.drawText(juce::String(juce::roundToInt(hz)) + " Hz", pos+24, 268, 78, 17, juce::Justification::centredLeft);
            g.setColour(muted);
            g.drawText("Q " + juce::String(1.f / frame.damping[k], 1), pos+24, 286, 80, 16, juce::Justification::centredLeft);
        }

        g.setFont(juce::FontOptions("Consolas", 14.f, juce::Font::plain));
        g.setColour(text);
        g.drawText("DRIVE  +" + juce::String(juce::Decibels::gainToDecibels(frame.drive), 1) + " dB",
                   321, 52, 177, 27, juce::Justification::centredRight);
    }

    void timerCallback() override
    {
        monitor.read(frame);

        if (frame.radians > 0.f)
        {
            std::move_backward(trail.begin(), trail.end()-1, trail.end());
            trail[0] = vowelPoint(frame.x, frame.y);
            trailLength = std::min(int(trail.size()), trailLength+1);
        }
        repaint(20, 52, 340, 425);
        repaint(offset+20, 45, 480, 261);
        const int next = juce::roundToInt(52.f * juce::jlimit(0.f, 1.f, input.load()));
        if (next != meter)
        {
            meter = next;
            repaint(offset+447, 19, 52, 4);
        }
    }

public:
    FollowEditor(juce::AudioProcessor& fx, juce::AudioProcessorValueTreeState& state,
                 std::atomic<float>& activity, FollowMonitor& source)
        : AudioProcessorEditor(fx), morphLink(state, "morph", morph),
          input(activity), monitor(source)
    {
        setOpaque(true);
        addAndMakeVisible(morph);
        addAndMakeVisible(breath);
#if !CERAMIC_MODES
        rightLink = std::make_unique<State::SliderAttachment>(state, "breath", breath);
#endif
        monitor.read(frame);
        timerCallback();
        morph.setBounds(offset+62, 315, 152, 174);
        breath.setBounds(offset+306, 315, 152, 174);
#if CERAMIC_FM
        fm = std::make_unique<FMPanel>(state);
        addAndMakeVisible(*fm);
#if CERAMIC_MODES
        morph.setTopLeftPosition(offset+62, 348);
        breath.setTopLeftPosition(offset+306, 348);
        fm->setBounds(0, 528, 880, 100);
        selector.addItemList(state.getParameter("eyeMode")->getAllValueStrings(), 1);
        selector.setBounds(offset+299, 320, 166, 28);
        selector.setJustificationType(juce::Justification::centred);
        selector.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff292b2e));
        selector.setColour(juce::ComboBox::arrowColourId, accent);
        selector.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff55585c));
        addAndMakeVisible(selector);
        selectorLink = std::make_unique<State::ComboBoxAttachment>(state, "eyeMode", selector);
        selector.onChange = [this, &state] {
            const int mode = juce::jlimit(0, int(Eye::Count)-1, selector.getSelectedItemIndex());
            rightLink.reset();
            breath.setName(juce::String(Eye::names[mode]).toUpperCase());
            rightLink = std::make_unique<State::SliderAttachment>(state, Eye::ids[mode], breath);
            fm->setVisible(mode == Eye::FM);
            setSize(880, mode == Eye::FM ? 628 : 528);
            repaint();
        };
        selector.onChange();
#else
        fm->setBounds(0, 498, 880, 100);
        setSize(880, 598);
#endif
#else
        setSize(offset+520, 500);
#endif
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff1a1b1d));
        g.setColour(text);
        g.setFont(juce::FontOptions(16.f, juce::Font::bold));
        g.drawText(JucePlugin_Name, 21, 0, 190, 42, juce::Justification::centredLeft);
#if CERAMIC_MODES
        g.setColour(accent);
        g.setFont(juce::FontOptions(12.f, juce::Font::bold));
        g.drawText("1.9", 148, 0, 42, 42, juce::Justification::centredLeft);
        g.setColour(muted);
        g.drawText("RIGHT EYE", 568, 320, 82, 28, juce::Justification::centredRight);
        g.setFont(juce::FontOptions(13.f));
        g.drawText(Eye::hints[std::max(0,selector.getSelectedItemIndex())],
                   380, 0, 344, 42, juce::Justification::centredLeft);
#endif
        drawVowels(g);
        g.setFont(juce::FontOptions(12.f, juce::Font::bold).withKerningFactor(.09f));
        g.setColour(text);
        g.drawText("VOWELS", 21, 52, 150, 27, juce::Justification::centredLeft);
        g.setColour(muted);
        g.drawText("ATTACK", 108, 52, 66, 27, juce::Justification::centredRight);
        g.setColour(juce::Colour(0xff434548).interpolatedWith(accent, frame.attack));
        g.fillEllipse(183.f, 61.f, 9.f, 9.f);
        g.setColour(text);
        g.setFont(juce::FontOptions("Consolas", 14.f, juce::Font::plain));
        auto note = frame.midi > 0.f
            ? juce::MidiMessage::getMidiNoteName(juce::roundToInt(frame.midi), true, true, 4)
              + "   " + juce::String(440.f * std::exp2((frame.midi - 69.f) / 12.f), 1) + " Hz"
            : juce::String("--");
        g.drawText(note, 194, 52, 165, 27, juce::Justification::centredRight);
        g.setFont(juce::FontOptions(12.f, juce::Font::bold).withKerningFactor(.09f));
        g.setOrigin(offset, 0);
        g.drawText("FORMANTS", 21, 52, 150, 27, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(juce::FontOptions(11.f, juce::Font::bold).withKerningFactor(.08f));
        g.drawText("INPUT", 380, 0, 57, 42, juce::Justification::centredRight);
        g.setColour(juce::Colour(0xff383a3c));
        g.fillRect(447, 19, 52, 4);
        g.fillRect(21-offset, 42, 478+offset, 1);
        g.fillRect(21, 311, 478, 1);
        g.setColour(accent);
        g.fillRect(447, 19, meter, 4);
        drawResponse(g);
    }
};
