#pragma once
#if CERAMIC_MODES
#include "eye_modes.h"
#include "aspiration.h"
#endif
#include "diction.h"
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
        Band filters[4][2];
        Band sub;
    } channels[2]{};

    enum Vowel { U, O, A, E, I, Uh, Eh, Ae, Count };
    float logHz[Count][4]{};
    float g[4]{}, scale[4]{};
    float radians{}, smooth{}, attack{}, release{}, low{}, lowScale{}, noiseGain{};
    float shape{}, air{}, envelope{}, keyEnv{}, noise{}, keyRelease{}, keyFloor{};
    float inPower{}, outPower{}, lastVoice{}, gain{ 4.f }, meterRate{};
    float openness{}, front{};
    float vowelX{}, vowelY{};
    static constexpr float weight[] = { 1.f, .98f, .81f, .37f };
    int counter{};
    uint32_t seed = 193431u;
    static constexpr float baseDamping[4] = { .19f, .122f, .091f, .10f };
    float damping[4] = { baseDamping[0], baseDamping[1], baseDamping[2], baseDamping[3] };
    float colour[4] = { 1.f, 1.f, 1.f, 1.f };
    float drive{ 1.45f }, voiceFade{ .82f }, airGain{ 1.f }, bassGain{ .94f };
    static float blend(float a, float b, float t) { return a + t * (b - a); }

    void setFormant(int k, float target)
    {
        if (k == 0) openness = std::clamp((target - 8.1f) / 1.6f, 0.f, 1.f);
        if (k == 1) front = std::clamp((target - 9.55f) / 1.7f, 0.f, 1.f);
        float coeff = std::tan(std::min(1.3f, radians * std::exp2(target)));
        g[k] = blend(g[k], coeff, smooth);
        scale[k] = 1.f / (1.f + g[k] * (g[k] + damping[k]));
#if CERAMIC_FM
        audioG[k] = g[k];
        audioScale[k] = scale[k];
#endif
    }

    float vowel(int k, float spread, float open) const
    {
        const float closed = blend(logHz[U][k], logHz[I][k], spread);
        const float mid = blend(logHz[O][k], logHz[E][k], spread);
        const float wide = blend(logHz[A][k], logHz[Ae][k], spread);
        return open < .5f ? blend(closed, mid, open * 2.f) : blend(mid, wide, open * 2.f - 1.f);
    }

    float gate{ 1.f }, friction{};
#if CERAMIC_MODES
    Aspiration aspiration;
    float eye[Eye::Count]{}, glideX{}, glideY{}, modelMix{};
    float modelShift(int k) const
    {
        constexpr float profiles[][4] = {
            {-.2f,-.2f,-.18f,-.16f}, {.12f,.18f,.2f,.18f},
            {.48f,.5f,.45f,.42f}, {-.65f,.14f,.78f,1.12f}
        };
        const float pos = eye[Eye::Model] * 3.f;
        const int i = std::min(2, int(pos));
        return blend(profiles[i][k], profiles[i+1][k], pos-i);
    }
#endif
    void follow(float opening, float brightness, const Diction* diction)
    {
        const float middle = 4.f * shape * (1.f - shape);
        float spread = .66f * shape + .34f * brightness;
        float open = opening * (.48f + .52f * middle)
                         + .45f * middle * opening * (1.f - opening);
        if (diction) diction->gesture(spread, open, shape, air, gate, friction);
#if CERAMIC_MODES
        const float glide = eye[Eye::Glide];
        const float lag = 1.f - std::exp(-8.f * radians / (3.14159265f * (.001f + .32f * glide * glide)));
        glideX = blend(glideX, spread, lag);
        glideY = blend(glideY, open, lag);
        spread = blend(spread, glideX, std::min(1.f, glide * 6.f));
        open = blend(open, glideY, std::min(1.f, glide * 6.f));
        spread = blend(spread, std::round(spread), eye[Eye::Snap]);
        open = blend(open, .5f * std::round(open * 2.f), eye[Eye::Snap]);
        spread = blend(spread, 1.f - spread, eye[Eye::Mirror]);
        open *= 1.f - .95f * eye[Eye::Throat];
        if (eye[Eye::BreathII] > 0.f)
            aspiration.tune(radians, diction ? diction->midi() : 0.f, open, spread, eye[Eye::BreathII]);
#endif
        vowelX = spread;
        vowelY = open;
        const float shift = (shape - .5f) * .78f;
        float width = 1.32f - .72f * shape + .40f * air;
        const float tilt = .72f * (shape - .5f) + .58f * air;
        drive = 1.12f + 2.45f * shape * shape;
        voiceFade = .70f + .29f * air;
        airGain = (2.35f - 1.10f * air) * (1.f + .85f * opening * opening);
        bassGain = .94f - .26f * air * air;
#if CERAMIC_MODES
        width /= 1.f + 3.f * eye[Eye::Focus];
        drive *= 1.f + 14.f * eye[Eye::Bite];
#endif
        for (int k = 0; k < 4; ++k)
        {
            damping[k] = baseDamping[k] * width;
            colour[k] = 1.f + tilt * (.55f * k - .68f);
            float hzLog = vowel(k, spread, open) + shift;
#if CERAMIC_MODES
            hzLog += modelMix * modelShift(k) - .65f * eye[Eye::Throat];
            colour[k] *= 1.f + (.75f * k - .55f) * eye[Eye::Bite];
#endif
            setFormant(k, hzLog);
        }
    }

    void articulate(double beat)
    {
        static constexpr Vowel round[] = { U,O,A,O,U,Uh,O,A,U,A,O,U,O,Eh,A,O };
        static constexpr Vowel orbit[] = { A,I,U,O,Eh,A,U,I,A,E,O,A,I,Uh,A,U };
        static constexpr Vowel sharp[] = { I,A,I,E,U,I,Ae,I,E,Ae,E,U,I,A,E,I };
        static constexpr Vowel inserts[] = { O,E,I,Ae,U,Eh,O,A,E,U,A,I,E,Ae,O,I };
        double position = (beat - 8. * std::floor(beat / 8.)) * 4.;
        int step = int(position) & 31;
        float t = std::min(1.f, float(position - std::floor(position)) / (1.f - .89f * shape));
        t = t * t * (3.f - 2.f * t);
        float extra = std::clamp((shape - .48f) * 2.2f, 0.f, 1.f);
        for (int k = 0; k < 4; ++k)
        {
            auto vowel = [this, k](int n) {
                return shape < .5f ? blend(logHz[round[n]][k], logHz[orbit[n]][k], shape * 2.f)
                                   : blend(logHz[orbit[n]][k], logHz[sharp[n]][k], shape * 2.f - 1.f);
            };
            auto point = [&](int i) {
                int n = i / 2;
                float v = vowel(n);
                if ((i & 1) == 0) return v;
                float between = blend(v, vowel((n + 1) & 15), .5f * (1.f - shape));
                return blend(between, logHz[inserts[n]][k], extra);
            };
            float freq = blend(point(step), point((step + 1) & 31), t);
            float target = blend(freq, logHz[shape < .55f ? A : Ae][k], .93f * accent());
            setFormant(k, target);
        }
    }

public:
#if CERAMIC_MODES
    void setEye(int mode, float amount)
    {
        const float speed = attack * .25f;
        const bool wasBreathing = eye[Eye::BreathII] > 0.f;
        modelMix = blend(modelMix, float(mode == Eye::Model), speed);
        if (modelMix < .0001f) modelMix = 0.f;
        for (int i = Eye::Model; i < Eye::Count; ++i)
        {
            if (i == Eye::Model && mode != i) continue;
            const float target = mode == i ? amount : 0.f;
            eye[i] = blend(eye[i], target, speed);
            if (std::abs(eye[i] - target) < .0001f) eye[i] = target;
        }
        if (wasBreathing && eye[Eye::BreathII] == 0.f) aspiration = {};
    }
#endif
#if CERAMIC_FM
    float audioG[4]{}, audioScale[4]{}, audioX{}, audioY{};
    void modulate(float value, int destination)
    {
        audioX = std::clamp(vowelX - (destination == 2 ? value : 0.f), 0.f, 1.f);
        audioY = std::clamp(vowelY + (destination == 1 ? value : 0.f), 0.f, 1.f);
        for (int k = 0; k < 4; ++k)
        {
            float delta = destination == 0 ? value
                        : vowel(k, audioX, audioY) - vowel(k, vowelX, vowelY);
            audioG[k] = delta == 0.f ? g[k] : std::tan(std::min(1.3f, std::atan(g[k]) * std::exp2(delta)));
            audioScale[k] = 1.f / (1.f + audioG[k] * (audioG[k] + damping[k]));
        }
    }
#endif
    struct Response
    {
        float radians{}, x{}, y{}, drive{}, cascade{};
        float g[4]{}, damping[4]{}, level[4]{};
        float midi{}, attack{};
    };

    Response response() const
    {
        Response frame{ radians, vowelX, vowelY, drive, .78f + .20f * shape };
#if CERAMIC_FM
        frame.x = audioX;
        frame.y = audioY;
#endif
        for (int k = 0; k < 4; ++k)
        {
#if CERAMIC_FM
            frame.g[k] = audioG[k];
#else
            frame.g[k] = g[k];
#endif
            frame.damping[k] = damping[k];
            frame.level[k] = weight[k] * colour[k];
        }
        return frame;
    }

    void prepare(double rate)
    {
        *this = Mouth{};
        constexpr float hz[Count][4] = {
            { 300, 780, 2240, 3320 }, { 470, 940, 2510, 3390 },
            { 820, 1330, 2680, 3530 }, { 530, 1930, 2540, 3480 },
            { 280, 2330, 3070, 3720 }, { 610, 1160, 2430, 3380 },
            { 470, 2110, 2720, 3520 }, { 740, 1770, 2550, 3470 }
        };
        for (int v = 0; v < Count; ++v)
            for (int k = 0; k < 4; ++k)
                logHz[v][k] = std::log2(hz[v][k]);
        radians = float(3.141592653589793 / rate);
        noiseGain = 1.45f * float(std::sqrt(rate / 48000.));
        low = std::tan(118.f * radians);
        lowScale = 1.f / (1.f + low * (low + 1.414214f));
        attack = float(-std::expm1(-1. / (.002 * rate)));
        release = float(-std::expm1(-1. / (.021 * rate)));
        keyRelease = float(-std::expm1(-1. / (.052 * rate)));
        meterRate = float(-std::expm1(-1. / (.036 * rate)));
        smooth = 1.f;
        articulate(0.);
        smooth = float(-std::expm1(-8. / (.003 * rate)));
    }

    float accent() const { return std::clamp((keyEnv - .76f * keyFloor) * 6.f, 0.f, 1.f); }
    float jaw() const { return openness; }
    float tonguePosition() const { return front; }

    void advance(double beat, float morph, float breath, float key, float level,
                 float opening = -1.f, float brightness = 0.f, const Diction* diction = nullptr)
    {
        shape = blend(shape, morph, attack * .2f);
        air = blend(air, breath, attack * .2f);
        keyEnv = blend(keyEnv, key, key > keyEnv ? attack : keyRelease);
        keyFloor = blend(keyFloor, keyEnv, keyRelease * .45f);
        envelope = blend(envelope, level, level > envelope ? attack : release);
        inPower = blend(inPower, level * level, meterRate);
        outPower = blend(outPower, lastVoice * lastVoice, meterRate);
        lastVoice = 0.f;
        seed = 1664525u * seed + 1013904223u;
        noise = (float(seed >> 8) / 8388608.f - 1.f) * envelope * air * (.35f + .65f * air + friction);
#if CERAMIC_MODES
        if (eye[Eye::BreathII] > 0.f)
            aspiration.advance(float(seed >> 8) / 8388608.f - 1.f, envelope, diction ? diction->flash() : 0.f, friction);
#endif
        if (++counter == 8)
        {
            counter = 0;
            float target = std::sqrt((.56f * inPower + .000016f) / (outPower + .000001f));
            gain = blend(gain, std::clamp(target, .7f, 9.f), std::min(1.f, 8.f * meterRate));
            if (opening >= 0.f) follow(opening, brightness, diction);
            else articulate(beat);
        }
    }

    float process(int index, float input)
    {
        auto& ch = channels[index];
        ch.sub.tick(input, low, 1.414214f, lowScale);
        float x = std::tanh(input * drive) * (1.f - voiceFade * air) * gate + noise * noiseGain * airGain;
#if CERAMIC_MODES
        if (eye[Eye::BreathII] > 0.f)
            x = aspiration.excite(index, input, x, eye[Eye::BreathII], noiseGain);
#endif
        float voice = 0.f;
        for (int k = 0; k < 4; ++k)
        {
#if CERAMIC_FM
            float coeff = audioG[k], norm = audioScale[k];
#else
            float coeff = g[k], norm = scale[k];
#endif
            float first = ch.filters[k][0].tick(x, coeff, damping[k], norm);
            float second = ch.filters[k][1].tick(first, coeff, damping[k], norm);
            voice += weight[k] * colour[k] * blend(first, second, .78f + .20f * shape);
        }
        lastVoice = std::max(lastVoice, std::abs(voice));
        float y = bassGain * ch.sub.s2 + gain * (1.f + .22f * accent()) * voice;
        return std::tanh(y);
    }
};
