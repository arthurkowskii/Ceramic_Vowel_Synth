#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

class Modulator
{
    double phase{}, rate{};
    float sample{}, held{}, depth{}, speed{}, shape{}, slew{}, polarity{};
    uint32_t seed{ 12345 };

    static float edge(float x, float dt)
    {
        if (x < dt) { x = x / dt - 1.f; return -x * x; }
        if (x > 1.f - dt) { x = (x - 1.f) / dt + 1.f; return x * x; }
        return 0.f;
    }

public:
    void prepare(double sr)
    {
        *this = {};
        rate = sr;
        slew = float(-std::expm1(-200. / sr));
    }

    float next(int wave, float hz, float form, float amount, bool bipolar)
    {
        if (!speed) speed = hz;
        speed += slew * (hz - speed);
        shape += slew * (form - shape);
        depth += slew * (amount - depth);
        polarity += slew * (float(bipolar) - polarity);
        const float delta = std::min(.45f, float(speed / rate));
        float p = float(phase);
        phase += delta;
        if (phase >= 1.)
        {
            phase -= 1.;
            seed = 1664525u * seed + 1013904223u;
            held = float(seed >> 8) / 8388608.f - 1.f;
        }
        float s = std::sin(6.283185307f * p);
        float pivot = std::clamp(.05f + .9f * shape, delta, 1.f - delta);
        float v = s;
        switch (wave)
        {
            case 0: v = s * (1.f + 5.f * shape) / (1.f + 5.f * shape * std::abs(s)); break;
            case 1: v = 2.f * (p < pivot ? p / pivot : (1.f - p) / (1.f - pivot)) - 1.f; break;
            case 2: v = -s + shape * (2.f * p - 1.f - edge(p, delta) + s); break;
            case 3: v = (p < pivot ? 1.f : -1.f) + edge(p, delta)
                        - edge(p < pivot ? p - pivot + 1.f : p - pivot, delta); break;
            case 4: sample += (held - sample) * (delta / (delta + shape * shape)); v = sample; break;
        }
        if (amount == 0.f && depth < 1.e-6f) depth = 0.f;
        return depth * (v + .5f * (1.f - polarity) * (1.f - v));
    }
};
