#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

class Diction
{
    struct Channel
    {
        float low{}, filtered{}, power{};
        float history[512]{};
    } channels[2];
    int write{}, divisor{}, ticks{}, hop{}, confirmations{}, misses{};
    float dt{}, analysisRate{}, pole{}, fast{}, baseline{}, pitch{}, candidate{}, centre{};
    float lastNote{}, bend{}, interval{}, age{ 10.f }, duration{ .16f }, strength{};
    bool armed{ true }, linked{};
    uint32_t events{};

    static float unit(float x) { return std::clamp(x, 0.f, 1.f); }
    static float ease(float x)
    {
        x = unit(x);
        return x * x * (3.f - 2.f * x);
    }

    void trigger(bool legato)
    {
        duration = std::clamp(age * .78f, .065f, .22f);
        age = 0.f;
        strength = legato ? .62f : .45f + .55f * unit(fast * 5.f);
        linked = legato;
        armed = false;
        ++events;
    }

    float estimate() const
    {
        const auto& c = channels[channels[1].power > channels[0].power ? 1 : 0];
        if (c.power < 1.e-6f || fast < .001f) return 0.f;
        const int limit = int(analysisRate / 38.f);
        const int window = int(analysisRate * .023f);
        float sum = 0.f, previous = 1.f, before = 1.f;
        for (int lag = 1; lag <= limit; ++lag)
        {
            float diff = 0.f;
            for (int i = 0; i < window; ++i)
            {
                int n = write + 511 - i;
                float d = c.history[n & 511] - c.history[(n - lag) & 511];
                diff += d * d;
            }
            sum += diff;
            float score = sum > 1.e-10f ? diff * lag / sum : 1.f;
            if (lag > 4 && previous < .16f && previous < before && previous <= score)
            {
                float offset = .5f * (before - score) / (before + score - 2.f * previous + 1.e-9f);
                float hz = analysisRate / (lag - 1.f + offset);
                if (hz <= 1250.f) return 69.f + 12.f * std::log2(hz / 440.f);
            }
            before = previous;
            previous = score;
        }
        return 0.f;
    }

    void trackPitch()
    {
        float note = estimate();
        if (note == 0.f)
        {
            confirmations = 0;
            if (++misses >= 6)
            {
                pitch = 0.f;
                bend *= .84f;
                if (misses >= 100) lastNote = centre = 0.f;
                misses = std::min(misses, 100);
            }
            return;
        }
        misses = 0;
        confirmations = std::abs(note - candidate) < .55f ? std::min(3, confirmations + 1) : 1;
        candidate = note;
        if (confirmations < 2) return;
        if (!centre) centre = note;
        if (!lastNote || std::abs(note - lastNote) > .84f)
        {
            interval = lastNote ? std::clamp((note - lastNote) / 7.f, -1.f, 1.f) : 0.f;
            if (lastNote && age > .07f && fast > .004f) trigger(true);
            lastNote = note;
        }
        pitch = note;
        centre += .003f * (note - centre);
        bend += .38f * (std::tanh((note - centre) / 6.f) - bend);
    }

public:
    void prepare(double rate)
    {
        *this = {};
        dt = float(1. / rate);
        divisor = std::max(1, int(std::round(rate / 6000.)));
        analysisRate = float(rate / divisor);
        pole = float(-std::expm1(-12566.37 / rate));
    }

    void push(float left, float right)
    {
        age = std::min(10.f, age + dt);
        float level = std::max(std::abs(left), std::abs(right));
        fast += (level - fast) * std::min(1.f, dt * (level > fast ? 750.f : 90.f));
        baseline += (fast - baseline) * dt * 30.f;
        if (fast < .002f || fast < baseline * 1.08f) armed = true;
        if (armed && age > .046f && fast > baseline * 1.48f + .003f) trigger(false);
        for (int i = 0; i < 2; ++i)
        {
            auto& c = channels[i];
            c.low += pole * ((i ? right : left) - c.low);
            c.filtered += pole * (c.low - c.filtered);
        }
        if (++ticks < divisor) return;
        ticks = 0;
        for (auto& c : channels)
        {
            c.history[write] = c.filtered;
            c.power += .01f * (c.filtered * c.filtered - c.power);
        }
        write = (write + 1) & 511;
        if (++hop >= int(analysisRate * .006f))
        {
            hop = 0;
            trackPitch();
        }
    }

    float midi() const { return pitch; }
    uint32_t count() const { return events; }
    float flash() const { return unit(1.f - age * 12.f); }

    void gesture(float& x, float& y, float morph, float air, float& gate, float& friction) const
    {
        if (!events) return;
        float t = age * (.83f + .6f * morph) / duration;
        float start = 1.f - ease(t / .23f);
        float crest = ease(t / .31f) * (1.f - ease((t - .31f) / .66f));
        float tail = ease((age - .12f) / .52f);
        float direction = events % 2 ? -1.f : 1.f;
        float depth = .38f + .62f * morph;
        float target = x + depth * (.36f * bend + .21f * interval * crest
                       + direction * (.17f - .42f * crest - .31f * tail));
        x = unit(target + ((direction > 0.f ? 1.f : 0.f) - target) * start * depth);
        y = unit(y * (1.f - .86f * start * depth - .32f * tail * depth)
                 + .51f * crest * strength * depth);
        float release = ease((age - .005f) / .006f);
        float consonant = linked ? .12f : strength * (.18f + .82f * air);
        gate = 1.f - consonant * (1.f - release);
        friction = consonant * release * (1.f - ease((age - .012f) / .036f));
    }
};
