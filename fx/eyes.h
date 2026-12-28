#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>

class Eyes final : public juce::AudioProcessorEditor, private juce::Timer
{
    inline static const juce::Colour ink        { 0xff1c1725 };
    inline static const juce::Colour inkDeep    { 0xff110e17 };
    inline static const juce::Colour paper      { 0xfff4e9d8 };
    inline static const juce::Colour morphTint  { 0xff8fd2cf };
    inline static const juce::Colour breathTint { 0xfff0a0a2 };

    static float clampActivity (float value)
    {
        return std::isfinite (value) ? juce::jlimit (0.0f, 1.0f, value) : 0.0f;
    }

    class EyeDial final : public juce::Slider
    {
    public:
        EyeDial (const juce::String& name,
                 juce::Colour accentColour, juce::Colour irisBrightColour,
                 juce::Colour irisMidColour, juce::Colour irisDarkColour,
                 float socketTilt)
            : juce::Slider (name),
              accent (accentColour), irisBright (irisBrightColour),
              irisMid (irisMidColour), irisDark (irisDarkColour), tilt (socketTilt)
        {
            setTitle (name);
            setDescription (name + " amount, from 0 to 1");
            setTooltip (name + ": drag up or down, double-click to reset");
            setSliderStyle (juce::Slider::RotaryVerticalDrag);
            setRotaryParameters (arcStart, arcStart + arcSweep, true);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setPopupDisplayEnabled (false, false, nullptr);
            setScrollWheelEnabled (true);
            setWantsKeyboardFocus (true);
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        void setActivity (float next)
        {
            next = clampActivity (next);
            if (next != activity && (std::abs (next - activity) >= 0.005f || next == 0.0f))
            {
                activity = next;
                repaint();
            }
        }

        void valueChanged() override { repaint(); }
        void focusGained (juce::Component::FocusChangeType) override { repaint(); }
        void focusLost (juce::Component::FocusChangeType) override { repaint(); }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds().toFloat();
            const auto centre = bounds.getCentre();
            const float half = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 4.0f;
            const float ring = half - 4.0f;
            const float value = juce::jlimit (0.0f, 1.0f, float (getValue()));
            const float angle = arcStart + arcSweep * value;
            const juce::Point<float> gaze (std::sin (angle), -std::cos (angle));
            const bool hot = isMouseOverOrDragging (true) || hasKeyboardFocus (true);

            const float socketRx = half * 0.885f;
            const float socketRy = half * 0.80f;
            const float scleraRx = socketRx * 0.80f;
            const float scleraRy = socketRy * 0.83f;
            const float irisR = scleraRx * 0.45f;
            const float irisOrbit = scleraRx * 0.25f;

            auto disc = [] (juce::Point<float> at, float r)
            {
                return juce::Rectangle<float> (at.x - r, at.y - r, r * 2.0f, r * 2.0f);
            };
            auto ellipse = [&] (float rx, float ry, juce::Point<float> at, float rotation)
            {
                juce::Path p;
                p.addEllipse (juce::Rectangle<float> (at.x - rx, at.y - ry, rx * 2.0f, ry * 2.0f));
                if (rotation != 0.0f)
                    p.applyTransform (juce::AffineTransform::rotation (rotation, at.x, at.y));
                return p;
            };

            if (hot)
            {
                juce::ColourGradient halo (accent.withAlpha (0.11f), centre.x, centre.y,
                                           accent.withAlpha (0.0f), centre.x + half, centre.y, true);
                g.setGradientFill (halo);
                g.fillEllipse (bounds);
            }

            g.setColour (inkDeep.withAlpha (0.32f));
            g.fillPath (ellipse (socketRx * 1.03f, socketRy * 1.03f,
                                 centre.translated (0.0f, half * 0.045f), tilt));

            const auto socketPath = ellipse (socketRx, socketRy, centre, tilt);
            const auto scleraPath = ellipse (scleraRx, scleraRy, centre, tilt);

            juce::Path track;
            track.addCentredArc (centre.x, centre.y, ring, ring, 0.0f, arcStart, arcStart + arcSweep, true);
            g.setColour (paper.withAlpha (0.13f));
            g.strokePath (track, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (value > 0.0005f)
            {
                juce::Path progress;
                progress.addCentredArc (centre.x, centre.y, ring, ring, 0.0f, arcStart, angle, true);
                if (hot)
                {
                    g.setColour (accent.withAlpha (0.15f));
                    g.strokePath (progress, juce::PathStrokeType (7.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                g.setColour (accent.withAlpha (hot ? 0.98f : 0.86f));
                g.strokePath (progress, juce::PathStrokeType (hot ? 3.2f : 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            const auto bead = centre + gaze * ring;
            g.setColour (inkDeep.withAlpha (0.60f));
            g.fillEllipse (disc (bead.translated (0.0f, 1.2f), hot ? 5.2f : 5.0f));
            g.setColour (accent);
            g.fillEllipse (disc (bead, hot ? 4.7f : 4.3f));
            g.setColour (paper.withAlpha (0.72f));
            g.fillEllipse (disc (bead.translated (-1.4f, -1.5f), 1.4f));

            juce::ColourGradient clay (juce::Colour (0xffd39b90),
                                       centre.x - socketRx * 0.65f, centre.y - socketRy * 0.95f,
                                       juce::Colour (0xff673845),
                                       centre.x + socketRx * 0.65f, centre.y + socketRy * 0.95f, false);
            clay.addColour (0.52, juce::Colour (0xffaa686c));
            g.setGradientFill (clay);
            g.fillPath (socketPath);
            g.setColour (inkDeep.withAlpha (0.82f));
            g.strokePath (socketPath, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::Path rimLight;
            rimLight.addCentredArc (centre.x, centre.y, socketRx - 5.0f, socketRy - 5.0f, tilt, 5.12f, 5.98f, true);
            g.setColour (paper.withAlpha (0.32f));
            g.strokePath (rimLight, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (inkDeep.withAlpha (0.38f));
            g.strokePath (scleraPath, juce::PathStrokeType (half * 0.085f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            juce::ColourGradient scleraGrad (juce::Colour (0xfffbf2e3),
                                             centre.x - scleraRx * 0.55f, centre.y - scleraRy * 0.85f,
                                             juce::Colour (0xffcbb09e),
                                             centre.x + scleraRx * 0.70f, centre.y + scleraRy * 0.95f, false);
            scleraGrad.addColour (0.55, juce::Colour (0xffeedcc7));
            g.setGradientFill (scleraGrad);
            g.fillPath (scleraPath);

            g.saveState();
            g.reduceClipRegion (scleraPath);

            juce::ColourGradient underglow (juce::Colour (0xffd39b90).withAlpha (0.0f),
                                            centre.x, centre.y + scleraRy * 0.30f,
                                            juce::Colour (0xffd39b90).withAlpha (0.30f),
                                            centre.x, centre.y + scleraRy, false);
            g.setGradientFill (underglow);
            g.fillRect (scleraPath.getBounds());

            const auto irisCentre = centre + gaze * irisOrbit;
            const float pupilR = irisR * (0.44f + 0.08f * activity);

            g.setColour (inkDeep.withAlpha (0.22f));
            g.fillEllipse (disc (irisCentre.translated (0.0f, irisR * 0.10f), irisR * 1.06f));

            g.setColour (juce::Colour (0xff172432));
            g.fillEllipse (disc (irisCentre, irisR + 1.2f));

            juce::ColourGradient irisGrad (irisBright, irisCentre.x, irisCentre.y,
                                           irisDark, irisCentre.x, irisCentre.y + irisR, true);
            irisGrad.addColour (0.50, irisMid);
            g.setGradientFill (irisGrad);
            g.fillEllipse (disc (irisCentre, irisR));

            g.saveState();
            juce::Path irisClip;
            irisClip.addEllipse (disc (irisCentre, irisR));
            g.reduceClipRegion (irisClip);
            for (int i = 0; i < 30; ++i)
            {
                const float wobble = std::sin (float (i) * 2.37f);
                const float fibreAngle = juce::MathConstants<float>::twoPi * float (i) / 30.0f + wobble * 0.04f;
                const float inner = irisR * (0.39f + 0.10f * (0.5f + 0.5f * std::sin (float (i) * 4.1f)));
                const float outer = irisR * (0.85f + 0.08f * wobble);
                const juce::Point<float> dir (std::sin (fibreAngle), -std::cos (fibreAngle));
                g.setColour (i % 3 == 0 ? paper.withAlpha (0.25f)
                                        : (i % 3 == 1 ? irisDark.withAlpha (0.38f) : paper.withAlpha (0.11f)));
                g.drawLine (juce::Line<float> (irisCentre + dir * inner, irisCentre + dir * outer),
                            i % 3 == 0 ? 1.1f : 0.8f);
            }
            g.restoreState();

            g.setColour (paper.withAlpha (0.15f));
            g.drawEllipse (disc (irisCentre, irisR * 0.68f), 1.0f);

            g.setColour (inkDeep.withAlpha (0.28f));
            g.fillEllipse (disc (irisCentre, pupilR + 1.4f));
            g.setColour (juce::Colour (0xff0b0811));
            g.fillEllipse (disc (irisCentre, pupilR));

            g.setColour (paper.withAlpha (0.93f));
            g.fillEllipse (disc (irisCentre.translated (-irisR * 0.31f, -irisR * 0.34f), irisR * 0.19f));
            g.setColour (paper.withAlpha (0.55f));
            g.fillEllipse (disc (irisCentre.translated (irisR * 0.30f, irisR * 0.25f), irisR * 0.06f));

            juce::ColourGradient lidShade (inkDeep.withAlpha (0.42f), centre.x, centre.y - scleraRy,
                                           inkDeep.withAlpha (0.0f), centre.x, centre.y - scleraRy * 0.42f, false);
            g.setGradientFill (lidShade);
            g.fillRect (scleraPath.getBounds());

            g.restoreState();

            g.setColour (inkDeep.withAlpha (0.62f));
            g.strokePath (scleraPath, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

    private:
        static constexpr float arcStart = juce::MathConstants<float>::pi * 1.25f;
        static constexpr float arcSweep = juce::MathConstants<float>::pi * 1.5f;

        juce::Colour accent, irisBright, irisMid, irisDark;
        float tilt;
        float activity = 0.0f;
    };

    static constexpr int canvasWidth = 480;
    static constexpr int canvasHeight = 456;

    EyeDial morph;
    EyeDial breath;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> morphAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> breathAttachment;
    std::atomic<float>& activitySource;
    std::atomic<float>& jawSource;
    std::atomic<float>& widthSource;
    float jaw{}, width{};
    float activityShown;
    float paintedActivity = -1.0f;

    void timerCallback() override
    {
        const float target = clampActivity (activitySource.load (std::memory_order_relaxed));
        activityShown += (target - activityShown) * (target > activityShown ? 0.55f : 0.16f);
        if (std::abs (target - activityShown) < 0.002f)
            activityShown = target;

        morph.setActivity (activityShown);
        breath.setActivity (activityShown);
        jaw += (jawSource.load() - jaw) * .63f;
        width += (widthSource.load() - width) * .58f;
        repaint (55, 274, 370, 181);

        if (activityShown != paintedActivity
            && (std::abs (activityShown - paintedActivity) >= 0.003f || activityShown == target))
        {
            paintedActivity = activityShown;
            repaint (298, 8, 164, 30);
        }
    }

public:
    Eyes (juce::AudioProcessor& processor,
          juce::AudioProcessorValueTreeState& state,
          std::atomic<float>& activity, std::atomic<float>& opening, std::atomic<float>& spread)
        : juce::AudioProcessorEditor (processor),
          morph ("Morph", morphTint, juce::Colour (0xff7fc4c1), juce::Colour (0xff3d8d97), juce::Colour (0xff1c4a5b), -0.13f),
          breath ("Breath", breathTint, juce::Colour (0xff85bdcc), juce::Colour (0xff347b95), juce::Colour (0xff173a55), 0.085f),
          activitySource (activity),
          jawSource (opening), widthSource (spread),
          activityShown (clampActivity (activity.load (std::memory_order_relaxed)))
    {
        setOpaque (true);

        addAndMakeVisible (morph);
        addAndMakeVisible (breath);
        morph.setBounds (44, 38, 180, 180);
        breath.setBounds (239, 45, 198, 198);

        auto refreshLegends = [this] { repaint (44, 244, 394, 30); };
        morph.onValueChange = refreshLegends;
        breath.onValueChange = refreshLegends;

        morphAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "morph", morph);
        breathAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "breath", breath);

        paintedActivity = activityShown;
        morph.setActivity (activityShown);
        breath.setActivity (activityShown);
        jaw = jawSource.load();
        width = widthSource.load();

        setSize (canvasWidth, canvasHeight);
        startTimerHz (30);
    }

    ~Eyes() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        const auto area = getLocalBounds().toFloat();
        g.fillAll (ink);

        juce::ColourGradient glaze (juce::Colour (0xff231b31), area.getCentreX(), area.getY(),
                                    inkDeep, area.getCentreX(), area.getBottom(), false);
        glaze.addColour (0.58, juce::Colour (0xff171321));
        g.setGradientFill (glaze);
        g.fillRect (area);

        auto radial = [&] (juce::Colour colour, float cx, float cy, float radius, float alpha)
        {
            juce::ColourGradient glow (colour.withAlpha (alpha), cx, cy,
                                       colour.withAlpha (0.0f), cx + radius, cy, true);
            g.setGradientFill (glow);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
        };
        radial (juce::Colour (0xff37616d), 129.0f, 118.0f, 164.0f, 0.20f);
        radial (juce::Colour (0xff6a3344), 349.0f, 147.0f, 172.0f, 0.25f);

        for (int i = 0; i < 20; ++i)
        {
            const float x = 22.0f + std::fmod (float (i * 197 + 31), 436.0f);
            const float y = 12.0f + std::fmod (float (i * 89 + 47), 256.0f);
            const float r = 0.55f + 0.85f * (0.5f + 0.5f * std::sin (float (i) * 1.7f));
            g.setColour (paper.withAlpha (0.018f + 0.028f * (0.5f + 0.5f * std::sin (float (i) * 2.3f))));
            g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
        }

        const juce::Font brandFont (juce::FontOptions ("Georgia", 13.0f, juce::Font::bold).withKerningFactor (0.12f));
        const juce::Font tagFont (juce::FontOptions ("Consolas", 9.5f, juce::Font::bold).withKerningFactor (0.14f));
        g.setColour (morphTint.withAlpha (0.92f));
        g.fillEllipse (28.5f, 18.5f, 5.0f, 5.0f);
        g.setColour (paper.withAlpha (0.55f));
        g.fillEllipse (29.8f, 19.2f, 1.3f, 1.3f);
        g.setColour (paper.withAlpha (0.74f));
        g.setFont (brandFont);
        g.drawText (CERAMIC_FOLLOW ? "CERAMIC FOLLOW  1.2" : "CERAMIC FX   1.0", juce::Rectangle<float> (40.0f, 12.0f, 220.0f, 18.0f), juce::Justification::centredLeft, false);

        const float meterX = 412.0f, meterY = 20.6f, meterWidth = 38.0f, meterHeight = 2.8f;
        g.setFont (tagFont);
        g.setColour (paper.withAlpha (0.42f));
        g.drawText (CERAMIC_FOLLOW ? "INPUT" : "SIDECHAIN", juce::Rectangle<float> (298.0f, 13.0f, 108.0f, 16.0f), juce::Justification::centredRight, false);

        g.setColour (paper.withAlpha (0.11f));
        g.fillRoundedRectangle (meterX, meterY, meterWidth, meterHeight, meterHeight * 0.5f);
        const float lit = meterWidth * activityShown;
        if (lit > 1.0f)
        {
            g.setColour (paper.withAlpha (0.62f));
            g.fillRoundedRectangle (meterX, meterY, lit, meterHeight, meterHeight * 0.5f);
        }
       #if !CERAMIC_FOLLOW
        const float tipX = meterX + lit;
        const float tipY = meterY + meterHeight * 0.5f;
        const float halo = 4.0f + 1.2f * activityShown;
        g.setColour (morphTint.withAlpha (0.09f + 0.24f * activityShown));
        g.fillEllipse (tipX - halo, tipY - halo, halo * 2.0f, halo * 2.0f);
        const float tipR = 2.0f + 0.35f * activityShown;
        g.setColour (morphTint.withAlpha (0.48f + 0.50f * activityShown));
        g.fillEllipse (tipX - tipR, tipY - tipR, tipR * 2.0f, tipR * 2.0f);
       #endif

        auto legend = [&] (const EyeDial& dial, const juce::String& name, juce::Colour tint,
                           juce::Rectangle<float> row)
        {
            g.setColour (paper.withAlpha (0.11f));
            g.fillRect (row.getX() + 2.0f, row.getY() - 4.0f, row.getWidth() - 4.0f, 1.0f);
            g.setColour (paper.withAlpha (0.80f));
            g.setFont (juce::Font (juce::FontOptions ("Consolas", 11.0f, juce::Font::bold).withKerningFactor (0.18f)));
            g.drawText (name, row, juce::Justification::centredLeft, false);
            g.setColour (tint);
            g.setFont (juce::Font (juce::FontOptions ("Consolas", 14.0f, juce::Font::bold)));
            g.drawText (juce::String (juce::jlimit (0.0, 1.0, dial.getValue()), 2),
                        row, juce::Justification::centredRight, false);
        };
        legend (morph, "MORPH", morphTint, { 50.0f, 250.0f, 168.0f, 19.0f });
        legend (breath, "BREATH", breathTint, { 245.0f, 250.0f, 186.0f, 19.0f });
        paintMouth (g);
    }

    void paintMouth (juce::Graphics& g)
    {
        juce::Graphics::ScopedSaveState save (g);
        const float w = 77.f + 73.f * width;
        const float h = 17.f + 48.f * jaw;
        g.addTransform (juce::AffineTransform::rotation (.046f).translated (233.f, 344.f + jaw * 18.f));
        juce::Path lip;
        lip.startNewSubPath (-w, 0.f);
        lip.cubicTo (-w, -h * 1.43f, -.34f * w, -h, -7.f, -h);
        lip.cubicTo (.6f * w, -h, w, -.94f * h, w, 3.f);
        lip.cubicTo (.99f * w, h * 1.28f, .52f * w, h, 5.f, h);
        lip.cubicTo (-.58f * w, h, -w, h * 1.13f, -w, 0.f);
        lip.closeSubPath();
        g.setColour (juce::Colour (0xff622938));
        g.strokePath (lip, juce::PathStrokeType (24.f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffefbbaa), 0.f, -h,
                                                   juce::Colour (0xffbd666b), 0.f, h, false));
        g.strokePath (lip, juce::PathStrokeType (19.f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff090610), 0.f, -h,
                                                   juce::Colour (0xff411627), 0.f, h, false));
        g.fillPath (lip);
        g.reduceClipRegion (lip);
        for (int i = -5; i <= 5; ++i)
        {
            float x = float (i) * w * .123f;
            g.setColour (paper.withAlpha (.9f));
            g.fillRoundedRectangle (x - 3.f, -h - 6.f, 8.f, 13.f + float ((i + 5) % 4), 3.f);
            g.setColour (juce::Colour (0xffd1ab99));
            g.fillRoundedRectangle (x, h - 6.f - float ((i + 5) % 3), 7.f, 14.f, 3.f);
        }
    }
};
