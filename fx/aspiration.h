#pragma once
#include <algorithm>
#include <cmath>

class Aspiration
{
    struct Path { float low{}, pulse{}, soft{}, power{}; } paths[2];
    float pitchPole{}, colourPole{}, softPole{}, tracking{}, colour{}, drift{}, turbulence{};
    float lastLevel{}, motion{};

public:
    void tune(float radians, float note, float open, float front, float amount)
    {
        const auto pole = [radians](float hz) { return -std::expm1(-2.f * radians * hz); };
        const float hz = note > 0.f ? 440.f * std::exp2((note - 69.f) / 12.f) : 120.f;
        pitchPole = pole(hz);
        tracking += pole(125.f) * (float(note > 0.f) - tracking);
        colourPole = pole(850.f + 2100.f * open + 1750.f * front);
        softPole = pole(3700.f - 3100.f * amount);
        motion = pole(12.f);
    }

    void advance(float random, float level, float onset, float friction)
    {
        colour += colourPole * (random - colour);
        drift += motion * (random - drift);
        lastLevel += motion * .18f * (level - lastLevel);
        const float release = std::clamp((lastLevel - level) / (lastLevel + .001f), 0.f, 1.f);
        const float pressure = 1.f + .45f * onset + .75f * release + friction;
        turbulence = colour * level * pressure * std::clamp(1.f + 4.f * drift, .7f, 1.3f);
    }

    float excite(int channel, float input, float voiced, float amount, float noiseGain)
    {
        auto& p = paths[channel];
        p.low += pitchPole * (input - p.low);
        p.pulse += pitchPole * (p.low - p.pulse);
        p.power += motion * (p.pulse * p.pulse - p.power);
        const float flow = std::tanh(p.pulse / std::sqrt(p.power + .00001f));
        const float opening = 1.f + tracking * (.94f - .42f * amount) * flow;
        p.soft += softPole * (voiced - p.soft);
        const float tone = voiced + amount * (p.soft - voiced);
        const float air = turbulence * opening * noiseGain;
        return tone * (1.f - .97f * amount * amount) + air * amount * (.3f + 1.65f * amount);
    }
};
