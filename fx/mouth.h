#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

class Mouth
{
    struct Band
    {
        float s1{}, s2{};
        float tick(float x, float g, float damping, float scale)
        {
            float band = (s1 + g * (x - s2)) * scale;
            s1 = 2.f * band - s1;
            s2 += 2.f * g * band;
            return damping * band;
        }
    };
    struct Channel
    {
        Band filters[4];
        float bass{};
    } channels[2]{};

    enum Vowel { U, O, A, E, I, Count };
    float logHz[Count][4]{};
    float g[4]{}, scale[4]{};
    float radians{}, smooth{}, attack{}, release{}, low{}, noiseGain{};
    float shape{}, air{}, envelope{}, keyEnv{}, noise{};
    int counter{};
    uint32_t seed = 193431u;
    static constexpr float damping[4] = { .18f, .115f, .105f, .12f };
    static float blend(float a, float b, float t) { return a + t * (b - a); }

    void articulate(double beat)
    {
        static constexpr Vowel round[] = { U,O,A,O,U,E,O,A,U,A,O,U,O,E,A,O };
        static constexpr Vowel sharp[] = { I,A,I,E,U,I,A,I,E,E,A,U,I,A,E,I };
        double position = (beat - 8. * std::floor(beat / 8.)) * 2.;
        int next = int(position) & 15, last = (next + 15) & 15;
        float t = std::min(1.f, float(position - std::floor(position)) / (1.f - .92f * shape));
        t = t * t * (3.f - 2.f * t);
        for (int k = 0; k < 4; ++k)
        {
            auto point = [this, k](int n) {
                return blend(logHz[round[n]][k], logHz[sharp[n]][k], shape);
            };
            float freq = blend(point(last), point(next), t);
            float target = blend(freq, logHz[k == 0 ? A : I][k], .91f * accent());
            float coeff = std::tan(std::min(1.3f, radians * std::exp2(target)));
            g[k] = blend(g[k], coeff, smooth);
            scale[k] = 1.f / (1.f + g[k] * (g[k] + damping[k]));
        }
    }

public:
    void prepare(double rate)
    {
        *this = Mouth{};
        constexpr float hz[Count][4] = {
            { 300, 780, 2240, 3320 }, { 470, 940, 2510, 3390 },
            { 820, 1330, 2680, 3530 }, { 530, 1930, 2540, 3480 },
            { 280, 2330, 3070, 3720 }
        };
        for (int v = 0; v < Count; ++v)
            for (int k = 0; k < 4; ++k)
                logHz[v][k] = std::log2(hz[v][k]);
        radians = float(3.141592653589793 / rate);
        noiseGain = 1.65f * float(std::sqrt(rate / 48000.));
        low = 1.f - std::exp(-260.f * radians);
        attack = float(-std::expm1(-1. / (.002 * rate)));
        release = float(-std::expm1(-1. / (.065 * rate)));
        smooth = 1.f;
        articulate(0.);
        smooth = float(-std::expm1(-8. / (.003 * rate)));
    }

    float accent() const { return std::min(1.f, keyEnv * 5.f); }

    void advance(double beat, float morph, float breath, float key, float level)
    {
        shape = blend(shape, morph, attack * .2f);
        air = blend(air, breath, attack * .2f);
        keyEnv = blend(keyEnv, key, key > keyEnv ? attack : release);
        envelope = blend(envelope, level, level > envelope ? attack : release);
        seed = 1664525u * seed + 1013904223u;
        noise = (float(seed >> 8) / 8388608.f - 1.f) * envelope * air;
        if (++counter == 8)
        {
            counter = 0;
            articulate(beat);
        }
    }

    float process(int index, float input)
    {
        auto& ch = channels[index];
        ch.bass = blend(ch.bass, input, low);
        float x = (input - ch.bass) * (1.f - .65f * air) + noise * noiseGain;
        float voice = 0.f;
        constexpr float gain[] = { 1.f, .82f, .52f, .32f };
        for (int k = 0; k < 4; ++k)
            voice += gain[k] * ch.filters[k].tick(x, g[k], damping[k], scale[k]);
        float y = .8f * ch.bass + .12f * input + (2.2f + .5f * accent()) * voice;
        return std::tanh(y);
    }
};
