#pragma once
#include <algorithm>
#include <cmath>
#include <memory>

class SineEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
    inline static const juce::Colour text{ 0xffedece6 }, muted{ 0xffa4a6a7 }, accent{ 0xfff2a361 };

    struct Dial final : juce::Slider
    {
        explicit Dial(const juce::String& name) : Slider(name)
        {
            setSliderStyle(RotaryVerticalDrag); setTextBoxStyle(NoTextBox, false, 0, 0);
            setMouseDragSensitivity(180); setWantsKeyboardFocus(true);
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        }

        void paint(juce::Graphics& g) override
        {
            const float value = float(getValue()), x = getWidth() * .5f, y = 67.f;
            constexpr float sweep = juce::MathConstants<float>::pi * .77f;
            const float angle = (2.f * value - 1.f) * sweep;
            const bool hot = isMouseOverOrDragging() || hasKeyboardFocus(false);
            auto arc = [&](float end, juce::Colour colour)
            {
                juce::Path p; p.addCentredArc(x, y, 52.f, 52.f, 0.f, -sweep, end, true);
                g.setColour(colour);
                g.strokePath(p, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            arc(sweep, juce::Colour(0xff434548));
            if (value > 0.f) arc(angle, accent);
            g.setColour(juce::Colour(0xff0e0f10)); g.fillEllipse(x - 44.f, y - 42.f, 88.f, 88.f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff414346), x, y - 43.f, juce::Colour(0xff27292c), x, y + 43.f, false));
            g.fillEllipse(x - 43.f, y - 43.f, 86.f, 86.f);
            g.setColour(hot ? muted : juce::Colour(0xff525457)); g.drawEllipse(x - 43.f, y - 43.f, 86.f, 86.f, 1.f);
            g.setColour(text);
            const juce::Point<float> centre(x, y);
            g.drawLine({ centre.getPointOnCircumference(24.f, angle), centre.getPointOnCircumference(38.f, angle) }, 3.f);
            g.setFont(juce::FontOptions(15.f, juce::Font::bold).withKerningFactor(.06f));
            g.drawText(getName(), 0, 128, getWidth(), 20, juce::Justification::centred);
            g.setColour(hot ? accent : muted); g.setFont(juce::FontOptions("Consolas", 15.f, juce::Font::plain));
            g.drawText(juce::String(juce::roundToInt(value * 100.f)) + "%", 0, 151, getWidth(), 19, juce::Justification::centred);
        }
    };

    struct Trace { std::array<float, 16> hz{}, amp{}; };
    static constexpr int columns = 228;
    Dial articulation{ "ARTICULATION" }, harmonicity{ "HARMONICITY" };
    juce::ComboBox algorithm;
    juce::AudioProcessorValueTreeState::SliderAttachment articulationLink, harmonicityLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> algorithmLink;
    SineMeter& meter;
    std::array<Trace, columns> traces{};
    int head{}, filled{}, inputPixels{};
    float pitch{};

    static juce::Colour partialColour(int i)
    { return juce::Colour::fromHSV(std::fmod(.08f + .618034f * float(i), 1.f), .58f, 1.f, 1.f); }

    static float frequencyY(float hz)
    { return 340.f - 252.f * std::log(juce::jlimit(20.f, 20000.f, hz) / 20.f) / std::log(1000.f); }

    void drawHistory(juce::Graphics& g)
    {
        g.setColour(juce::Colour(0xff121315)); g.fillRoundedRectangle(20.f, 52.f, 520.f, 308.f, 5.f);
        g.setFont(juce::FontOptions(11.f, juce::Font::bold).withKerningFactor(.08f));
        g.setColour(text); g.drawText("SINE FREQUENCIES", 34, 61, 180, 18, juce::Justification::centredLeft);
        g.setColour(muted); g.drawText("20 Hz - 20 kHz", 366, 61, 160, 18, juce::Justification::centredRight);
        g.setFont(juce::FontOptions("Consolas", 11.f, juce::Font::plain));
        static constexpr const char* marks[] = { "100", "1k", "10k" };
        for (int i = 0; i < 3; ++i)
        {
            const float y = frequencyY(i == 0 ? 100.f : i == 1 ? 1000.f : 10000.f);
            g.setColour(text.withAlpha(.07f)); g.drawHorizontalLine(int(y), 68.f, 526.f);
            g.setColour(muted); g.drawText(marks[i], 26, int(y) - 8, 34, 16, juce::Justification::centredRight);
        }
        constexpr float step = 458.f / float(columns - 1);
        std::array<juce::Path, 16> paths;
        std::array<bool, 16> open{}; std::array<float, 16> peak{};
        for (int n = 0; n < filled; ++n)
        {
            const auto& f = traces[(head - n + columns) % columns];
            for (int i = 0; i < 16; ++i)
            {
                if (f.amp[i] <= .0005f || f.hz[i] <= 0.f) { open[i] = false; continue; }
                peak[i] = std::max(peak[i], f.amp[i]);
                const float x = 526.f - n * step, y = frequencyY(f.hz[i]);
                if (open[i]) paths[i].lineTo(x, y); else { paths[i].startNewSubPath(x, y); open[i] = true; }
            }
        }
        for (int i = 0; i < 16; ++i)
        {
            g.setColour(partialColour(i).withAlpha(.3f + .65f * std::sqrt(std::min(1.f, peak[i]))));
            g.strokePath(paths[i], juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const auto& newest = traces[head];
        for (int i = 0; i < 16; ++i)
        {
            const float a = newest.amp[i]; if (a <= .0005f || newest.hz[i] <= 0.f) continue;
            const float y = frequencyY(newest.hz[i]), r = 1.5f + 3.5f * std::sqrt(std::min(a, 1.f));
            g.setColour(partialColour(i).withAlpha(.2f)); g.fillEllipse(526.f - 2.f * r, y - 2.f * r, 4.f * r, 4.f * r);
            g.setColour(partialColour(i)); g.fillEllipse(526.f - r, y - r, 2.f * r, 2.f * r);
        }
    }

    void timerCallback() override
    {
        head = (head + 1) % columns;
        for (int i = 0; i < 16; ++i)
        {
            traces[head].hz[i] = meter.hz[i].load();
            traces[head].amp[i] = meter.amp[i].load();
        }
        filled = std::min(columns, filled + 1);
        pitch = meter.pitch.load();
        const float rms = juce::jlimit(0.f, 1.f, meter.input.load());
        const float db = juce::Decibels::gainToDecibels(rms, -60.f);
        const int next = juce::roundToInt(52.f * juce::jlimit(0.f, 1.f, (db + 60.f) / 60.f));
        if (next != inputPixels) { inputPixels = next; repaint(803, 15, 60, 12); }
        repaint(20, 52, 520, 308); repaint(560, 306, 300, 42);
    }

public:
    SineEditor(juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& state, SineMeter& source)
        : AudioProcessorEditor(processor), articulationLink(state, "articulation", articulation),
          harmonicityLink(state, "harmonicity", harmonicity), meter(source)
    {
        setOpaque(true);
        for (const char* mode : { "Speech 1970s", "Spectral", "Ceramic", "Hybrid" })
            algorithm.addItem(mode, algorithm.getNumItems() + 1);
        algorithmLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(state, "algorithm", algorithm);
        algorithm.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff121315));
        algorithm.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff434548));
        algorithm.setColour(juce::ComboBox::textColourId, text); algorithm.setColour(juce::ComboBox::arrowColourId, muted);
        algorithm.setColour(juce::ComboBox::focusedOutlineColourId, accent);
        addAndMakeVisible(articulation); addAndMakeVisible(harmonicity); addAndMakeVisible(algorithm);
        algorithm.setBounds(560, 72, 300, 30);
        articulation.setBounds(560, 120, 145, 174); harmonicity.setBounds(715, 120, 145, 174);
        setSize(880, 380);
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff1a1b1d));
        g.setColour(text); g.setFont(juce::FontOptions(16.f, juce::Font::bold));
        g.drawText("Ceramic Sine", 21, 0, 190, 42, juce::Justification::centredLeft);
        g.setColour(muted); g.setFont(juce::FontOptions(11.f, juce::Font::bold).withKerningFactor(.08f));
        g.drawText("INPUT", 740, 0, 57, 42, juce::Justification::centredRight);
        g.drawText("ALGORITHM", 560, 50, 120, 18, juce::Justification::centredLeft); g.drawText("PITCH", 560, 312, 60, 24, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff383a3c));
        g.fillRect(807, 19, 52, 4); g.fillRect(21, 42, 838, 1); g.fillRect(560, 303, 300, 1);
        g.setColour(accent); g.fillRect(807, 19, inputPixels, 4);
        g.setColour(pitch > 0.f ? text : muted); g.setFont(juce::FontOptions("Consolas", 15.f, juce::Font::plain));
        g.drawText(pitch > 0.f ? juce::String(pitch, 1) + " Hz" : juce::String("--"), 620, 309, 240, 30, juce::Justification::centredRight);
        drawHistory(g);
    }
};
