#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace proto {

constexpr float pi = 3.14159265358979323846f;
constexpr int rate = 48000;
constexpr int steps = 16;
constexpr int consCount = 16;

inline float clamp(float x, float a, float b) { return std::clamp(x, a, b); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }

struct SVF {
    float ic1 = 0, ic2 = 0;
    float band(float x, float hz, float q) {
        float g = std::tan(pi * clamp(hz, 30.f, 18000.f) / rate);
        float k = 1.f / q;
        float a1 = 1.f / (1.f + g * (g + k));
        float a2 = g * a1;
        float a3 = g * a2;
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return v1;
    }
    float low(float x, float hz, float q) {
        float g = std::tan(pi * clamp(hz, 30.f, 18000.f) / rate);
        float k = 1.f / q;
        float a1 = 1.f / (1.f + g * (g + k));
        float a2 = g * a1;
        float a3 = g * a2;
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return v2;
    }
};

// Five IPA-ish vowel anchors, U -> O -> A -> E -> I (F1, F2, F3 in Hz)
constexpr float vowels[5][3] = {
    { 310.f,  870.f, 2240.f },
    { 460.f,  900.f, 2400.f },
    { 730.f, 1090.f, 2440.f },
    { 530.f, 1840.f, 2480.f },
    { 270.f, 2290.f, 3010.f }
};
const wchar_t* const vowelNames[5] = { L"U", L"O", L"A", L"E", L"I" };
const wchar_t* const consNames[consCount] = {
    L"-", L"P", L"T", L"K", L"B", L"D", L"G", L"M",
    L"N", L"S", L"F", L"H", L"L", L"R", L"W", L"Y"
};

struct Syllable { int cons = 0, vowel = 2; };

struct Foley {
    std::array<std::vector<std::vector<float>>, 4> bank;
    struct Player { const std::vector<float>* clip = nullptr; size_t pos = 0; float gain = 0; };
    std::array<Player, 8> players;
    int index[4]{};
    int clips = 0;
    void play(int group, float gain) {
        auto& b = bank[group];
        if (b.empty()) return;
        const auto& clip = b[index[group]++ % b.size()];
        for (auto& p : players) if (!p.clip) { p = { &clip, 0, gain }; return; }
    }
    float run() {
        float s = 0.f;
        for (auto& p : players) if (p.clip) {
            if (p.pos < p.clip->size()) s += (*p.clip)[p.pos++] * p.gain;
            else p.clip = nullptr;
        }
        return s;
    }
    void reset() { for (auto& p : players) p = {}; }
};

struct Engine {
    // clock
    float bpm = 128.f;
    bool extClock = false;
    int ticks = 0;
    double stepPos = 0;
    double clockAge = 0;
    int step = 0;

    // eyes / tongue (0..1)
    float eye[2] = { 0.5f, 0.5f };
    float eyePrev[2] = { 0.5f, 0.5f };
    float eyeVel[2] = { 0.f, 0.f };
    float live[2] = { 0.f, 0.f };
    float tongue = 0.f;

    // 16-step gesture loop written by eye movement
    float gate[steps];
    float vowel[steps];
    float accent[steps];
    int mode = 0;               // 0 GATE+VOWEL, 1 ALTERNATE, 2 SWAP
    bool autoDrone = true;
    bool phraseOn = true;

    // phrase / notes
    std::array<Syllable, steps> phrase{{
        {7,2},{3,1},{1,4},{2,2},{4,0},{8,2},{3,4},{13,2},
        {9,1},{12,0},{1,2},{2,4},{7,0},{3,3},{12,2},{11,1}
    }};
    int phrasePos = 0;
    int notes[16]{};
    int velocities[16]{};
    int noteCount = 0;
    float bend = 0;

    // control-rate targets
    float hz = 110.f, env = 0.f, mouth = 0.7f, acc = 0.f;
    float f[3] = { 500.f, 1200.f, 2500.f };
    float phase = 0.f, dtPhase = 110.f / rate;
    uint32_t seed = 71891;
    float dc = 0;

    // consonant / syllable attack
    float consTimer = 0, consDur = 0, consAmp = 0, consHz = 1000.f, consQ = 1.f;
    int consKind = 0;
    float glideTimer = 0, glideFrom = 0.5f, vowelBase = 0.5f;

    SVF formant[3], body, noiseFilt;
    Foley foley;

    Engine() { for (int i = 0; i < steps; i++) { gate[i] = 0.72f; vowel[i] = 0.5f; accent[i] = 0.f; } }

    float rand() {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (seed >> 8) * (1.f / 8388608.f) - 1.f;
    }

    void midiClock(int status) {
        if (status == 0xF8) { ticks = (ticks + 1) % (steps * 6); extClock = true; clockAge = 0; }
        else if (status == 0xFA) { ticks = 0; extClock = true; clockAge = 0; }
        else if (status == 0xFC) { extClock = false; }
    }

    void note(int n, int v) {
        if (v > 0) {
            int at = -1;
            for (int i = 0; i < noteCount; i++) if (notes[i] == n) at = i;
            if (at >= 0) {
                for (int i = at; i + 1 < noteCount; i++) { notes[i] = notes[i+1]; velocities[i] = velocities[i+1]; }
                --noteCount;
            }
            if (noteCount < 16) { notes[noteCount] = n; velocities[noteCount] = v; ++noteCount; }
            if (phraseOn) {
                auto s = phrase[phrasePos % steps];
                ++phrasePos;
                glideFrom = vowelBase;
                vowelBase = s.vowel / 4.f;
                glideTimer = 0.045f;
                startConsonant(s.cons, v / 127.f);
            }
        } else {
            for (int i = 0; i < noteCount; i++) if (notes[i] == n) {
                for (int j = i; j + 1 < noteCount; j++) { notes[j] = notes[j+1]; velocities[j] = velocities[j+1]; }
                --noteCount;
                break;
            }
            if (!noteCount && foley.bank[3].size()) foley.play(3, 0.35f);
        }
    }

    void startConsonant(int c, float vel) {
        float amp = 0.22f + 0.32f * vel;
        if (foley.bank[0].size() && c <= 8) foley.play(0, amp * 0.7f);
        if (vel > .72f && foley.bank[1].size()) foley.play(1, amp * 0.8f);
        if (vel <= .72f && foley.bank[2].size()) foley.play(2, amp * 0.5f);
        consKind = c;
        consAmp = amp;
        switch (c) {
            case 0: consTimer = 0; return;
            case 1: case 4: consHz = 900;  consQ = 1.2f; break;
            case 2: case 5: consHz = 3600; consQ = 1.4f; break;
            case 3: case 6: consHz = 1900; consQ = 1.6f; break;
            case 7: case 8: consHz = 320;  consQ = 1.0f; break;
            case 9: consHz = 6500; consQ = 2.5f; break;
            case 10: consHz = 2600; consQ = 1.6f; break;
            case 11: consHz = 1400; consQ = 0.8f; break;
            case 12: case 13: case 14: case 15:
                glideFrom = c == 14 ? 0.08f : c == 15 ? 0.95f : 0.35f;
                glideTimer = 0.055f;
                consTimer = 0;
                return;
            default: consTimer = 0; return;
        }
        consDur = (c >= 9 && c <= 11) ? 0.075f : (c == 7 || c == 8) ? 0.055f : 0.022f;
        consTimer = consDur;
    }

    void control(float dt) {
        clockAge += dt;
        if (extClock && clockAge > 0.6f) extClock = false;
        if (extClock) stepPos = (ticks % (steps * 6)) / 6.0;
        else {
            stepPos += dt * bpm / 60.f * 4.f;
            if (stepPos >= steps) stepPos -= steps;
        }
        step = int(stepPos) & (steps - 1);

        for (int i = 0; i < 2; i++) {
            float delta = (eye[i] - eyePrev[i]) / std::max(dt, 0.002f);
            eyeVel[i] = mix(eyeVel[i], std::abs(delta), 0.45f);
            eyePrev[i] = eye[i];
            live[i] = mix(live[i], clamp(eyeVel[i] * 0.12f, 0.f, 1.f), 0.22f);
        }
        int left = mode == 2 ? 1 : 0;
        int right = mode == 2 ? 0 : 1;
        int current = step & 1;
        int writer = mode == 1 ? current : (current == 0 ? left : right);
        if (live[writer] > 0.01f) {
            float v = eye[writer];
            if (mode == 1) {
                gate[step] = v;
                vowel[step] = clamp(vowelBase + (eye[1 - current] - 0.5f) * 0.8f, 0.f, 1.f);
            } else if (writer == left) gate[step] = v;
            else vowel[step] = v;
            accent[step] = mix(accent[step], clamp(eyeVel[writer] * 0.08f, 0.f, 1.f), 0.5f);
            if (eyeVel[writer] > 2.2f && accent[step] > 0.45f) {
                int g = eyeVel[writer] > 3.6f ? 1 : 0;
                if (foley.bank[g].size()) foley.play(g, 0.22f * accent[step]);
            }
        }

        hz = noteCount ? 440.f * std::exp2((notes[noteCount - 1] - 69 + bend) / 12.f) : 110.f;
        dtPhase = hz / rate;
        float vel = noteCount ? velocities[noteCount - 1] / 127.f : 0.6f;
        float targetEnv = noteCount ? (0.55f + 0.45f * vel) : (autoDrone ? 0.38f : 0.f);
        env += (targetEnv - env) * (targetEnv > env ? 0.012f : 0.0018f);

        float g, v;
        if (mode == 1) {
            g = mix(gate[step], eye[step & 1], live[step & 1]);
            v = clamp(vowelBase + (eye[1 - (step & 1)] - 0.5f) * 0.8f, 0.f, 1.f);
        } else {
            g = mix(gate[step], eye[left], live[left]);
            v = mix(vowel[step], eye[right], live[right]);
            v = clamp(v + (vowelBase - 0.5f) * 0.75f, 0.f, 1.f);
        }
        acc = accent[step];
        mouth = (0.06f + 0.94f * clamp(g, 0.f, 1.f)) * (1.f + 0.3f * acc);

        if (glideTimer > 0) glideTimer = std::max(0.f, glideTimer - dt);
        float glide = clamp(glideTimer / 0.045f, 0.f, 1.f);
        v = mix(glideFrom, v, 1.f - glide * glide);

        float pos = clamp(v, 0.f, 1.f) * 4.f;
        int a = std::min(3, int(pos));
        float t = pos - a;
        float shift = std::exp2((tongue - 0.5f) * 1.0f);
        for (int j = 0; j < 3; j++)
            f[j] = std::exp(mix(std::log(vowels[a][j]), std::log(vowels[a + 1][j]), t)) * shift;
        f[0] *= 0.85f + 0.45f * clamp(g, 0.f, 1.f);
        f[1] *= 1.08f - 0.12f * clamp(g, 0.f, 1.f);
    }

    float sample() {
        phase += dtPhase;
        if (phase >= 1.f) phase -= 1.f;
        float saw = 2.f * phase - 1.f;
        if (phase < dtPhase) {
            float x = phase / dtPhase;
            saw -= (x + x - x * x - 1.f);
        } else if (phase > 1.f - dtPhase) {
            float x = (phase - 1.f) / dtPhase;
            saw -= (x * x + x + x + 1.f);
        }
        float src = 0.55f * saw + 0.12f * rand();
        src = std::tanh(src * (1.f + 0.7f * acc));

        float out = 0.f;
        float gains[3] = { 0.95f, 0.70f, 0.32f };
        float qs[3] = { 6.5f, 8.5f, 10.f };
        for (int j = 0; j < 3; j++) out += gains[j] * formant[j].band(src, f[j], qs[j]);
        out += 0.16f * body.low(src, 220.f, 0.8f);
        out *= mouth * env * 0.55f;

        float consonant = foley.run();
        if (consTimer > 0) {
            consTimer -= 1.f / rate;
            float p = clamp(consTimer / std::max(consDur, 0.001f), 0.f, 1.f);
            float burst = consKind >= 9 ? (p * p) : (p > 0.68f ? 1.f : 0.f);
            float n = noiseFilt.band(rand(), consHz, consQ);
            consonant += n * burst * consAmp * (0.6f + 0.4f * tongue);
            if (consKind <= 6) out *= 0.22f + 0.78f * (1.f - burst);
            else if (consKind == 7 || consKind == 8) out *= 0.4f + 0.6f * (1.f - p);
        }
        out += consonant;
        dc = mix(dc, out, 0.0004f);
        return std::tanh((out - dc) * 1.15f) * 0.85f;
    }
};

} // namespace proto
