#include <juce_audio_utils/juce_audio_utils.h>
#include "../fx/mouth.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace
{
constexpr int kNumSteps = 16;
constexpr int kNumRows = 8;
constexpr int kNumSourceModes = 5;
constexpr int kScopeSize = 2048;
constexpr int kScopeMask = kScopeSize - 1;
constexpr double kExportSampleRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// Doit rester identique a l'ordre des boutons de source.
enum SourceMode { modeStab = 0, modeFm, modeAcid, modeSouffle, modeWav };

constexpr int kScaleOffsets[kNumRows] = { 0, 2, 3, 5, 7, 8, 10, 12 };
constexpr int kKeyboardOffsets[16] = { 0, 2, 3, 5, 7, 8, 10, 12, 14, 15, 17, 19, 20, 22, 24, 26 };
const char* const kKeyLetters = "QZSEDFTGYHUJKOLP";
const char* const kRowNames[kNumRows] = { "C2", "D2", "Eb2", "F2", "G2", "Ab2", "Bb2", "C3" };
const char* const kSourceNames[kNumSourceModes] = { "STAB", "FM", "ACID", "SOUFFLE", "WAV" };

struct ImportedAudio
{
    juce::AudioBuffer<float> buffer;
    double sourceRate = 48000.0;
    double seconds = 0.0;
    juce::String name;
    std::vector<float> peaks; // 256 maxima pour la vignette
};

struct StepPattern
{
    uint16_t gates = 0;
    std::array<uint8_t, kNumSteps> note{};
    std::array<uint8_t, kNumSteps> accent{};
};

inline uint64_t packPatternNotes (const StepPattern& p)
{
    uint64_t bits = 0;
    for (int i = 0; i < kNumSteps; ++i)
        bits |= uint64_t ((p.note[i] & 7u) | (p.accent[i] ? 8u : 0u)) << (i * 4);
    return bits;
}

inline float midiToHz (float midi)
{
    return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
}

inline float softClip (float x)
{
    return juce::jlimit (-1.0f, 1.0f, x);
}

//==============================================================================
struct SVF
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    void process (float x, float g, float k, float& lp, float& bp, float& hp) noexcept
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }
};

//==============================================================================
// Source interne, generee note par note. Aucun echantillon, aucune sequence preecrite.
class SourceEngine
{
public:
    void prepare (double newRate)
    {
        sr = newRate > 0.0 ? newRate : 48000.0;
        amp = 0.0f;
        gate = false;
        live = false;
        gateSamplesLeft = 0;
        velocity = 1.0f;
        pluck = 0.0f;
        phaseL = phaseR = 0.0;
        modL = modR = 0.25;
        subPhase = 0.0;
        pitchHz = targetHz = 65.406f;
        svfL.reset();
        svfR.reset();
        rng = 0x9e3779b9u;
        attackCoef = 1.0f - std::exp (-1.0f / (0.0018f * float (sr)));
        releaseCoef = 1.0f - std::exp (-1.0f / (0.06f * float (sr)));
        pitchCoef = 1.0f - std::exp (-1.0f / (0.004f * float (sr)));
        for (int m = 0; m < 4; ++m)
        {
            static constexpr float decaySeconds[4] = { 0.24f, 0.18f, 0.14f, 0.30f };
            pluckDecay[m] = float (std::exp (-1.0 / (decaySeconds[m] * sr)));
        }
    }

    void setMode (int newMode) noexcept { mode = newMode; }

    void noteOn (float midi, float vel, bool isLive, int gateSamples)
    {
        targetHz = pitchHz = juce::jlimit (25.0f, 6000.0f, midiToHz (midi));
        velocity = juce::jlimit (0.0f, 1.0f, vel);
        live = isLive;
        gate = true;
        gateSamplesLeft = isLive ? -1 : std::max (1, gateSamples);
        pluck = 1.0f;
        phaseL = phaseR = 0.0;
        modL = modR = 0.25;
        subPhase = 0.0;
        svfL.reset();
        svfR.reset();
    }

    void setPitch (float midi) noexcept
    {
        targetHz = juce::jlimit (25.0f, 6000.0f, midiToHz (midi));
    }

    void noteOffLive() noexcept
    {
        if (live)
        {
            live = false;
            gate = false;
        }
    }

    bool isLive() const noexcept { return live; }

    void process (float& outL, float& outR)
    {
        outL = 0.0f;
        outR = 0.0f;

        pitchHz += (targetHz - pitchHz) * pitchCoef;
        const float f = juce::jlimit (20.0f, 6000.0f, pitchHz);

        if (gateSamplesLeft > 0 && --gateSamplesLeft == 0)
            gate = false;

        if (gate)
            amp += (1.0f - amp) * attackCoef;
        else
            amp += (0.0f - amp) * releaseCoef;

        if (! gate && amp < 1.0e-5f)
        {
            amp = 0.0f;
            outL = outR = 0.0f;
            return;
        }

        const int m = juce::jlimit (0, 3, mode);
        pluck *= pluckDecay[m];
        const double dtL = double (f) / sr;
        const double dtR = dtL * 1.0045;

        if (m == modeStab)
        {
            const float sawL = saw (phaseL, dtL);
            const float sawR = saw (phaseR, dtR);
            subPhase += dtL * 0.5;
            if (subPhase >= 1.0)
                subPhase -= 1.0;
            const float sub = std::sin (float (2.0 * kPi * subPhase));
            const float body = 0.45f + 0.55f * pluck;
            const float g = 0.52f * body * amp * velocity;
            outL = (0.62f * sawL + 0.38f * sub) * g;
            outR = (0.62f * sawR + 0.38f * sub) * g;
        }
        else if (m == modeFm)
        {
            const float index = (0.75f + 2.85f * pluck) * (0.55f + 0.45f * velocity);
            const float cL = fmSample (phaseL, modL, dtL, index, 2.0);
            const float cR = fmSample (phaseR, modR, dtR, index * 0.94f, 2.0);
            const float g = 0.58f * amp * velocity * (0.55f + 0.45f * pluck);
            outL = cL * g;
            outR = cR * g;
        }
        else if (m == modeAcid)
        {
            const float sawL = saw (phaseL, dtL);
            const float sawR = saw (phaseR, dtR);
            float fc = 130.0f + f * (2.0f + 9.0f * pluck) + 450.0f * pluck;
            fc = juce::jlimit (70.0f, float (sr * 0.42), fc);
            const float gCoef = std::tan (float (kPi) * fc / float (sr));
            float lpL, bpL, hpL, lpR, bpR, hpR;
            svfL.process (sawL, gCoef, 0.34f, lpL, bpL, hpL);
            svfR.process (sawR, gCoef, 0.34f, lpR, bpR, hpR);
            const float rawL = std::tanh ((lpL + 0.24f * bpL) * 1.55f);
            const float rawR = std::tanh ((lpR + 0.24f * bpR) * 1.55f);
            const float g = 0.54f * amp * velocity;
            outL = rawL * g;
            outR = rawR * g;
        }
        else // modeSouffle
        {
            const float nL = nextNoise();
            const float nR = nextNoise();
            float fc = 260.0f + f * (3.0f + 5.0f * pluck) + 500.0f * pluck;
            fc = juce::jlimit (90.0f, float (sr * 0.42), fc);
            const float gCoef = std::tan (float (kPi) * fc / float (sr));
            float lpL, bpL, hpL, lpR, bpR, hpR;
            svfL.process (nL, gCoef, 0.55f, lpL, bpL, hpL);
            svfR.process (nR, gCoef, 0.55f, lpR, bpR, hpR);
            subPhase += dtL;
            if (subPhase >= 1.0)
                subPhase -= 1.0;
            const float tone = std::sin (float (2.0 * kPi * subPhase));
            const float g = 0.58f * amp * velocity;
            outL = (bpL + 0.12f * tone) * g;
            outR = (bpR + 0.12f * tone) * g;
        }

        if (! std::isfinite (outL)) outL = 0.0f;
        if (! std::isfinite (outR)) outR = 0.0f;
        outL = juce::jlimit (-1.2f, 1.2f, outL);
        outR = juce::jlimit (-1.2f, 1.2f, outR);
    }

private:
    static float polyBlep (double t, double dt) noexcept
    {
        if (dt <= 0.0)
            return 0.0f;
        if (t < dt)
        {
            t /= dt;
            return float (t + t - t * t - 1.0);
        }
        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return float (t * t + t + t + 1.0);
        }
        return 0.0f;
    }

    static float saw (double& phase, double dt) noexcept
    {
        const float v = float (2.0 * phase - 1.0) - polyBlep (phase, dt);
        phase += dt;
        if (phase >= 1.0)
            phase -= 1.0;
        return v;
    }

    static float fmSample (double& car, double& mod, double dt, float index, double ratio) noexcept
    {
        const float m = std::sin (float (2.0 * kPi * mod));
        const float c = std::sin (float (2.0 * kPi * car) + index * m);
        car += dt;
        if (car >= 1.0) car -= 1.0;
        mod += dt * ratio;
        if (mod >= 1.0) mod -= 1.0;
        return c;
    }

    float nextNoise() noexcept
    {
        uint32_t x = rng;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rng = x;
        return float (std::int32_t (x)) * (1.0f / 2147483648.0f);
    }

    double sr = 48000.0;
    int mode = 0;
    bool gate = false, live = false;
    int gateSamplesLeft = 0;
    float amp = 0.0f, velocity = 1.0f, pluck = 0.0f;
    float attackCoef = 0.01f, releaseCoef = 0.001f, pitchCoef = 0.005f;
    float pluckDecay[4] { 0.9999f, 0.9999f, 0.9999f, 0.9999f };
    float pitchHz = 65.406f, targetHz = 65.406f;
    double phaseL = 0.0, phaseR = 0.0, modL = 0.25, modR = 0.25, subPhase = 0.0;
    SVF svfL, svfR;
    uint32_t rng = 0x9e3779b9u;
};

//==============================================================================
struct EngineControls
{
    float morph = 0.48f;
    float breath = 0.12f;
    float drift = 0.35f;
    double bpm = 140.0;
    float master = 0.82f;
    bool playing = false;
    bool loop = true;
    int sourceMode = modeStab;
    uint16_t gates = 0;
    uint64_t notes = 0;
    bool liveGate = false;
    float liveMidi = 36.0f;
    uint32_t previewCounter = 0;
    int previewMidi = 43;
    std::array<uint32_t, 4> gestureCounter { { 0, 0, 0, 0 } };
};

class LabEngine
{
public:
    std::atomic<int> stepAtomic { -1 };
    std::atomic<float> activityAtomic { 0.0f };

    void prepare (double newRate)
    {
        sr = newRate > 0.0 ? newRate : 48000.0;
        mouth.prepare (sr);
        source.prepare (sr);
        beat = 0.0;
        playing = false;
        seqBeat = 0.0;
        nextStepBeat = 0.0;
        stepIndex = 0;
        liveActive = false;
        currentLiveMidi = 36.0f;
        lastMode = modeStab;
        keyPulse = 0.0f;
        samplePos = 0.0;
        samplePlaying = false;
        sampleFade = 0.0f;
        stutterGateState = 1.0f;
        masterSmooth = 0.82f;
        for (int g = 0; g < 4; ++g)
        {
            gestureActive[g] = false;
            gestureProgress[g] = 0.0;
            seenGestures[g] = 0;
        }
        lastStutterPulse = -1;
        seenPreview = 0;
        needsPrime = true;
        stepAtomic.store (-1);
        activityAtomic.store (0.0f);
    }

    void primeSeen (const EngineControls& c) noexcept
    {
        seenPreview = c.previewCounter;
        seenGestures = c.gestureCounter;
        needsPrime = false;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples,
                       const EngineControls& controls, const ImportedAudio* imported,
                       std::atomic<bool>* transportFlag)
    {
        if (numSamples <= 0)
            return;

        if (needsPrime)
            primeSeen (controls);

        EngineControls c = controls;
        c.bpm = juce::jlimit (50.0, 210.0, c.bpm);
        c.morph = juce::jlimit (0.0f, 1.0f, c.morph);
        c.breath = juce::jlimit (0.0f, 1.0f, c.breath);
        c.drift = juce::jlimit (0.0f, 1.0f, c.drift);
        c.master = juce::jlimit (0.0f, 1.0f, c.master);
        c.sourceMode = juce::jlimit (0, kNumSourceModes - 1, c.sourceMode);

        const double beatStep = c.bpm / (60.0 * sr);

        // Transitions de transport.
        if (c.playing && ! playing)
        {
            playing = true;
            beat = 0.0;
            seqBeat = 0.0;
            nextStepBeat = 0.0;
            stepIndex = 0;
            stutterGateState = 1.0f;
            if (c.sourceMode == modeWav)
            {
                samplePos = 0.0;
                samplePlaying = true;
                sampleFade = 0.0f;
            }
        }
        else if (! c.playing && playing)
        {
            playing = false;
            stepAtomic.store (-1, std::memory_order_relaxed);
            if (! liveActive)
                samplePlaying = false;
        }

        // Changement de source.
        if (c.sourceMode != lastMode)
        {
            lastMode = c.sourceMode;
            if (c.sourceMode == modeWav)
            {
                samplePos = 0.0;
                samplePlaying = playing || liveActive;
                sampleFade = 0.0f;
            }
            else
            {
                samplePlaying = false;
                if (liveActive)
                {
                    source.setMode (c.sourceMode);
                    source.noteOn (currentLiveMidi, 0.95f, true, -1);
                }
            }
        }

        // Clavier live.
        if (c.liveGate)
        {
            if (! liveActive)
            {
                liveActive = true;
                currentLiveMidi = c.liveMidi;
                keyPulse = 1.0f;
                if (c.sourceMode == modeWav)
                {
                    samplePos = 0.0;
                    samplePlaying = true;
                    sampleFade = 0.0f;
                }
                else
                {
                    source.setMode (c.sourceMode);
                    source.noteOn (currentLiveMidi, 0.95f, true, -1);
                }
            }
            else if (std::abs (c.liveMidi - currentLiveMidi) > 0.01f)
            {
                currentLiveMidi = c.liveMidi;
                if (c.sourceMode != modeWav)
                    source.setPitch (currentLiveMidi);
            }
        }
        else if (liveActive)
        {
            liveActive = false;
            source.noteOffLive();
            if (c.sourceMode == modeWav && ! playing)
                samplePlaying = false;
        }

        // Preview demande par l'interface (changement de source, variante, geste).
        if (c.previewCounter != seenPreview)
        {
            seenPreview = c.previewCounter;
            if (! liveActive)
            {
                if (c.sourceMode == modeWav)
                {
                    if (playing)
                    {
                        samplePos = 0.0;
                        samplePlaying = true;
                        sampleFade = 0.0f;
                    }
                }
                else
                {
                    source.setMode (c.sourceMode);
                    source.noteOn (float (c.previewMidi), 0.95f, false, int (0.30 * sr));
                    keyPulse = 1.0f;
                }
            }
        }

        // Declenchements de gestes.
        for (int g = 0; g < 4; ++g)
        {
            if (c.gestureCounter[g] != seenGestures[g])
            {
                seenGestures[g] = c.gestureCounter[g];
                gestureActive[g] = true;
                gestureProgress[g] = 0.0;
                if (g == 2)
                    lastStutterPulse = -1;
            }
        }

        source.setMode (c.sourceMode);

        auto* out0 = buffer.getNumChannels() > 0 ? buffer.getWritePointer (0, startSample) : nullptr;
        auto* out1 = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, startSample) : nullptr;
        const int extraChannels = buffer.getNumChannels();

        static constexpr double gestureBeats[4] = { 2.0, 1.0, 2.0, 4.0 };
        const float keyDecay = float (std::exp (-1.0 / (0.085 * sr)));
        const int stepGateSamples = std::max (32, int (0.25 * (60.0 / c.bpm) * 0.60 * sr));
        const float morphBase = c.morph;
        const float breathBase = c.breath;
        const float drift = c.drift;

        for (int i = 0; i < numSamples; ++i)
        {
            // Horloge de boucle : 16 pas de 1/16, soit 4 temps.
            if (playing)
            {
                if (! c.loop && seqBeat >= 4.0 - 1.0e-9)
                {
                    playing = false;
                    stepAtomic.store (-1, std::memory_order_relaxed);
                    if (transportFlag != nullptr)
                        transportFlag->store (false, std::memory_order_relaxed);
                }
                else
                {
                    int guard = 0;
                    while (seqBeat >= nextStepBeat - 1.0e-12 && guard++ < 4)
                    {
                        const int s = stepIndex & 15;
                        if ((c.gates & (uint16_t (1u) << s)) != 0)
                        {
                            keyPulse = 1.0f;
                            if (! liveActive && c.sourceMode != modeWav)
                            {
                                const uint64_t nibble = (c.notes >> (s * 4)) & 15ull;
                                const int row = int (nibble & 7ull);
                                const bool accent = (nibble & 8ull) != 0;
                                const float midi = 36.0f + float (kScaleOffsets[row]);
                                source.setMode (c.sourceMode);
                                source.noteOn (midi, accent ? 1.0f : 0.72f, false, stepGateSamples);
                            }
                        }
                        stepAtomic.store (s, std::memory_order_relaxed);
                        nextStepBeat += 0.25;
                        stepIndex = (stepIndex + 1) & 15;
                    }
                    seqBeat += beatStep;
                }
            }

            keyPulse *= keyDecay;

            // Gestes : enveloppes propres, superposees au mouvement des yeux.
            float morphMod = 0.0f, breathMod = 0.0f, keyBoost = 0.0f;
            float stutterTarget = 1.0f;

            if (drift > 0.0001f)
            {
                morphMod += drift * 0.42f * std::sin (float (2.0 * kPi * beat / 8.0 + 0.55));
                breathMod += drift * 0.30f * std::sin (float (2.0 * kPi * beat / 24.0 + 1.30));
            }

            for (int g = 0; g < 4; ++g)
            {
                if (! gestureActive[g])
                    continue;

                gestureProgress[g] += beatStep / gestureBeats[g];
                if (gestureProgress[g] >= 1.0)
                {
                    gestureProgress[g] = 1.0;
                    gestureActive[g] = false;
                    if (g == 2)
                        lastStutterPulse = -1;
                }
                const float p = float (juce::jlimit (0.0, 1.0, gestureProgress[g]));

                if (g == 0) // GASP : montee de souffle puis retombee
                {
                    const float rise = juce::jmin (1.0f, p / 0.10f);
                    const float fall = std::pow (juce::jmax (0.0f, 1.0f - p), 1.35f);
                    const float e = juce::jmin (rise, fall);
                    breathMod += 0.85f * e;
                    morphMod += 0.12f * e;
                }
                else if (g == 1) // GULP : la voyelle avale puis remonte
                {
                    const float s = std::sin (float (kPi) * p);
                    morphMod -= 0.58f * s;
                    breathMod += 0.18f * s;
                    keyBoost += 0.30f * s;
                }
                else if (g == 2) // STUTTER : huit hachures, voyelles alternees
                {
                    const int pulse = juce::jlimit (0, 7, int (p * 8.0f));
                    const float within = p * 8.0f - float (pulse);
                    const float fade = juce::jmin (1.0f, juce::jmin (p / 0.06f, (1.0f - p) / 0.06f));
                    const float gateTarget = within < 0.55f ? 1.0f : 0.12f;
                    stutterTarget = 1.0f - fade * (1.0f - gateTarget);
                    if (pulse != lastStutterPulse)
                    {
                        lastStutterPulse = pulse;
                        keyPulse = 1.0f;
                    }
                    morphMod += ((pulse & 1) != 0 ? 0.20f : -0.14f) * fade;
                }
                else if (g == 3) // MELT : lent balancement de morphologie
                {
                    const float env = std::sin (float (kPi) * p);
                    morphMod += 0.42f * env * std::sin (float (2.0 * kPi) * p);
                    breathMod += 0.28f * env;
                }
            }

            if (gestureActive[2] || stutterGateState != 1.0f)
                stutterGateState += (stutterTarget - stutterGateState) * (stutterTarget > stutterGateState ? 0.010f : 0.0045f);

            const float morphNow = juce::jlimit (0.0f, 1.0f, morphBase + morphMod);
            const float breathNow = juce::jlimit (0.0f, 1.0f, breathBase + breathMod);
            const float keyInput = juce::jlimit (0.0f, 1.0f, liveActive ? 1.0f : juce::jmax (keyPulse, keyBoost));

            float srcL = 0.0f, srcR = 0.0f;
            if (c.sourceMode == modeWav)
            {
                if (samplePlaying && imported != nullptr && imported->buffer.getNumSamples() > 0)
                {
                    const int len = imported->buffer.getNumSamples();
                    const int i0 = int (samplePos);
                    if (i0 >= 0 && i0 < len)
                    {
                        const int i1 = juce::jmin (len - 1, i0 + 1);
                        const float frac = float (samplePos - double (i0));
                        const float* l = imported->buffer.getReadPointer (0);
                        const float* r = imported->buffer.getReadPointer (1);
                        const float rawL = l[i0] + (l[i1] - l[i0]) * frac;
                        const float rawR = r[i0] + (r[i1] - r[i0]) * frac;
                        sampleFade += (1.0f - sampleFade) * 0.0025f;
                        srcL = rawL * sampleFade * stutterGateState;
                        srcR = rawR * sampleFade * stutterGateState;
                    }

                    samplePos += imported->sourceRate / sr;
                    if (samplePos >= double (len))
                    {
                        if (c.loop && (playing || liveActive))
                            samplePos = std::fmod (samplePos, double (len));
                        else
                        {
                            samplePos = 0.0;
                            samplePlaying = false;
                        }
                    }
                }
            }
            else
            {
                source.process (srcL, srcR);
                srcL *= stutterGateState;
                srcR *= stutterGateState;
            }

            masterSmooth += (c.master - masterSmooth) * 0.0012f;
            const float level = juce::jmin (1.0f, juce::jmax (std::abs (srcL), std::abs (srcR)));
            mouth.advance (beat, morphNow, breathNow, keyInput, level);
            const float yL = softClip (mouth.process (0, srcL) * masterSmooth);
            const float yR = softClip (mouth.process (1, srcR) * masterSmooth);

            if (out0 != nullptr) out0[i] = yL;
            if (out1 != nullptr) out1[i] = yR;
            for (int ch = 2; ch < extraChannels; ++ch)
                buffer.getWritePointer (ch, startSample)[i] = 0.0f;

            beat += beatStep;
        }

        activityAtomic.store (mouth.accent(), std::memory_order_relaxed);
        if (playing == false && c.loop == false)
            stepAtomic.store (-1, std::memory_order_relaxed);
    }

private:
    Mouth mouth;
    SourceEngine source;
    double sr = 48000.0;
    double beat = 0.0;
    bool playing = false;
    double seqBeat = 0.0, nextStepBeat = 0.0;
    int stepIndex = 0;
    bool liveActive = false;
    float currentLiveMidi = 36.0f;
    int lastMode = modeStab;
    float keyPulse = 0.0f;
    double samplePos = 0.0;
    bool samplePlaying = false;
    float sampleFade = 0.0f;
    float stutterGateState = 1.0f;
    float masterSmooth = 0.82f;
    bool gestureActive[4] {};
    double gestureProgress[4] {};
    int lastStutterPulse = -1;
    uint32_t seenPreview = 0;
    std::array<uint32_t, 4> seenGestures { { 0, 0, 0, 0 } };
    bool needsPrime = true;
};
} // namespace

namespace
{
inline juce::Font serifFont (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions ("Georgia", size, bold ? juce::Font::bold : juce::Font::plain)
                           .withKerningFactor (0.04f));
}

inline juce::Font uiFont (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions ("Segoe UI", size, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Font monoFont (float size, bool bold = true, float kerning = 0.12f)
{
    return juce::Font (juce::FontOptions ("Consolas", size, bold ? juce::Font::bold : juce::Font::plain)
                           .withKerningFactor (kerning));
}

const juce::Colour ink        { 0xff1c1725 };
const juce::Colour inkDeep    { 0xff110e17 };
const juce::Colour paper      { 0xfff4e9d8 };
const juce::Colour morphTint  { 0xff8fd2cf };
const juce::Colour breathTint { 0xfff0a0a2 };
const juce::Colour goldTint   { 0xfff0c987 };
const juce::Colour violetTint { 0xffb9a2ef };

//==============================================================================
class LabLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, const juce::Slider::SliderStyle style,
                           juce::Slider& slider) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos,
                                                    minSliderPos, maxSliderPos, style, slider);
            return;
        }

        juce::ignoreUnused (minSliderPos, maxSliderPos);
        const float cy = float (y) + float (height) * 0.5f;
        const float x0 = float (x) + 7.0f;
        const float x1 = float (x + width) - 7.0f;
        const float pos = juce::jlimit (x0, x1, sliderPos);
        const auto accent = slider.findColour (juce::Slider::thumbColourId);
        const float trackH = 4.0f;

        g.setColour (paper.withAlpha (0.12f));
        g.fillRoundedRectangle (x0, cy - trackH * 0.5f, x1 - x0, trackH, trackH * 0.5f);

        if (pos > x0 + 0.5f)
        {
            g.setColour (accent.withAlpha (0.78f));
            g.fillRoundedRectangle (x0, cy - trackH * 0.5f, pos - x0, trackH, trackH * 0.5f);
        }

        const bool hot = slider.isMouseOverOrDragging();
        g.setColour (inkDeep.withAlpha (0.45f));
        g.fillEllipse (pos - 6.5f, cy - 6.5f, 13.0f, 13.0f);
        g.setColour (hot ? accent.brighter (0.18f) : accent);
        g.fillEllipse (pos - 5.0f, cy - 5.0f, 10.0f, 10.0f);
        g.setColour (paper.withAlpha (0.55f));
        g.fillEllipse (pos - 2.3f, cy - 2.7f, 2.4f, 2.4f);
    }
};

//==============================================================================
class LabButton final : public juce::Button
{
public:
    enum Style { chip = 0, primary, small };

    LabButton (const juce::String& text, juce::Colour accentColour, Style buttonStyle = chip)
        : juce::Button (text), accent (accentColour), style (buttonStyle)
    {
        setButtonText (text);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setToggleable (false);
    }

    void paintButton (juce::Graphics& g, bool hover, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool on = getToggleState();
        const bool filled = (style == primary) || on;
        const float corner = 9.0f;

        juce::Colour fill = on ? accent : juce::Colour (0xff241d32);
        if (style == primary)
            fill = down ? accent.darker (0.12f) : (hover ? accent.brighter (0.10f) : accent);
        else if (! on && hover)
            fill = juce::Colour (0xff30273f);
        else if (down)
            fill = fill.brighter (0.12f);

        if (style == primary || on)
        {
            g.setColour (accent.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (2.5f), corner + 2.5f);
        }

        g.setColour (fill);
        g.fillRoundedRectangle (r, corner);

        g.setColour (filled ? accent.brighter (0.28f).withAlpha (0.60f)
                            : paper.withAlpha (hover ? 0.36f : 0.17f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);

        const auto fontHeight = style == primary ? 12.5f : (style == small ? 10.0f : 10.5f);
        g.setFont (monoFont (fontHeight, true, 0.14f));
        g.setColour (filled ? inkDeep : paper.withAlpha (hover ? 0.95f : 0.82f));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
    Style style;
};

//==============================================================================
class ParamSlider final : public juce::Component
{
public:
    ParamSlider (const juce::String& titleText, double minValue, double maxValue, double step,
                 double initialValue, juce::Colour accentColour,
                 std::function<juce::String (double)> formatter,
                 std::function<void (float)> changeHandler)
        : title (titleText), accent (accentColour), format (std::move (formatter)),
          onChange (std::move (changeHandler))
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange (minValue, maxValue, step);
        slider.setValue (initialValue, juce::dontSendNotification);
        slider.setWantsKeyboardFocus (false);
        slider.setMouseClickGrabsKeyboardFocus (false);
        slider.setColour (juce::Slider::thumbColourId, accent);
        slider.onValueChange = [this]
        {
            repaint();
            if (onChange != nullptr)
                onChange (float (slider.getValue()));
        };
        addAndMakeVisible (slider);
        setInterceptsMouseClicks (false, true);
    }

    void setValue (float value)
    {
        slider.setValue (double (value), juce::dontSendNotification);
        repaint();
    }

    float getValue() const { return float (slider.getValue()); }

    void paint (juce::Graphics& g) override
    {
        auto top = getLocalBounds().removeFromTop (18);
        g.setFont (monoFont (9.5f, true, 0.16f));
        g.setColour (paper.withAlpha (0.55f));
        g.drawText (title, top.removeFromLeft (top.getWidth() - 92), juce::Justification::centredLeft, false);
        g.setColour (accent);
        g.setFont (monoFont (10.5f, true, 0.06f));
        g.drawText (format != nullptr ? format (slider.getValue()) : juce::String (slider.getValue(), 2),
                    top, juce::Justification::centredRight, false);
    }

    void resized() override
    {
        slider.setBounds (0, 16, getWidth(), juce::jmax (16, getHeight() - 16));
    }

private:
    juce::Slider slider;
    juce::String title;
    juce::Colour accent;
    std::function<juce::String (double)> format;
    std::function<void (float)> onChange;
};

//==============================================================================
class EyeDial final : public juce::Slider
{
public:
    EyeDial (const juce::String& name, juce::Colour accentColour, juce::Colour irisBrightColour,
             juce::Colour irisMidColour, juce::Colour irisDarkColour, float socketTilt,
             double initialValue)
        : juce::Slider (name), accent (accentColour), irisBright (irisBrightColour),
          irisMid (irisMidColour), irisDark (irisDarkColour), tilt (socketTilt)
    {
        setTitle (name);
        setRange (0.0, 1.0, 0.001);
        setSliderStyle (juce::Slider::Rotary);
        setRotaryParameters (arcStart, arcStart + arcSweep, true);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setDoubleClickReturnValue (true, initialValue);
        setValue (initialValue, juce::dontSendNotification);
        setPopupDisplayEnabled (false, false, nullptr);
        setScrollWheelEnabled (false);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setActivity (float next)
    {
        next = std::isfinite (next) ? juce::jlimit (0.0f, 1.0f, next) : 0.0f;
        if (next != activity && (std::abs (next - activity) >= 0.005f || next == 0.0f))
        {
            activity = next;
            repaint();
        }
    }

    void valueChanged() override { repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto centre = bounds.getCentre();
        const float half = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 4.0f;
        const float ring = half - 4.0f;
        const float value = juce::jlimit (0.0f, 1.0f, float (getValue()));
        const float angle = arcStart + arcSweep * value;
        const juce::Point<float> gaze (std::sin (angle), -std::cos (angle));
        const bool hot = isMouseOverOrDragging() || isMouseButtonDown();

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
            juce::ColourGradient halo (accent.withAlpha (0.12f), centre.x, centre.y,
                                       accent.withAlpha (0.0f), centre.x + half, centre.y, true);
            g.setGradientFill (halo);
            g.fillEllipse (bounds);
        }

        g.setColour (inkDeep.withAlpha (0.34f));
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
                g.setColour (accent.withAlpha (0.16f));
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
        for (int i = 0; i < 28; ++i)
        {
            const float wobble = std::sin (float (i) * 2.37f);
            const float fibreAngle = juce::MathConstants<float>::twoPi * float (i) / 28.0f + wobble * 0.04f;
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
    float tilt = 0.0f;
    float activity = 0.0f;
};

//==============================================================================
class ScopeView final : public juce::Component
{
public:
    void setSource (const std::array<std::atomic<float>, kScopeSize>* sampleBuffer,
                    const std::atomic<int>* writePosition)
    {
        samples = sampleBuffer;
        writePos = writePosition;
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0d0a14));
        g.fillRoundedRectangle (r, 12.0f);

        const float cy = r.getCentreY();
        g.setColour (paper.withAlpha (0.07f));
        g.drawHorizontalLine (int (cy), r.getX() + 8.0f, r.getRight() - 8.0f);
        for (int i = 1; i < 4; ++i)
        {
            const float gx = r.getX() + r.getWidth() * float (i) / 4.0f;
            g.drawVerticalLine (int (gx), r.getY() + 6.0f, r.getBottom() - 6.0f);
        }

        g.setColour (paper.withAlpha (0.10f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

        if (samples == nullptr || writePos == nullptr)
            return;

        const int n = 512;
        const int wp = writePos->load (std::memory_order_acquire);
        const float gain = (r.getHeight() * 0.5f - 8.0f) * 0.92f;
        juce::Path path;
        bool started = false;
        for (int i = 0; i < n; ++i)
        {
            const int idx = (wp - n + i) & kScopeMask;
            const float s = juce::jlimit (-1.0f, 1.0f, samples->operator[] (idx).load (std::memory_order_relaxed));
            const float x = r.getX() + 8.0f + (r.getWidth() - 16.0f) * float (i) / float (n - 1);
            const float y = cy - s * gain;
            if (! started)
            {
                path.startNewSubPath (x, y);
                started = true;
            }
            else
            {
                path.lineTo (x, y);
            }
        }

        g.setColour (morphTint.withAlpha (0.14f));
        g.strokePath (path, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (morphTint.withAlpha (0.90f));
        g.strokePath (path, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    const std::array<std::atomic<float>, kScopeSize>* samples = nullptr;
    const std::atomic<int>* writePos = nullptr;
};

//==============================================================================
class SampleDropView final : public juce::Component
{
public:
    std::function<void()> onClick;

    SampleDropView()
    {
        setWantsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setSample (const juce::String& sampleName, double seconds, const std::vector<float>& waveformPeaks)
    {
        loaded = true;
        name = sampleName;
        duration = seconds;
        peaks = waveformPeaks;
        repaint();
    }

    void setHighlight (bool shouldHighlight)
    {
        if (highlight != shouldHighlight)
        {
            highlight = shouldHighlight;
            repaint();
        }
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isLeftButtonDown() && onClick != nullptr)
            onClick();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto border = highlight ? morphTint : (hover ? morphTint.withAlpha (0.55f) : paper.withAlpha (0.15f));
        g.setColour (juce::Colour (0xff120e1c));
        g.fillRoundedRectangle (r, 12.0f);

        if (highlight)
        {
            g.setColour (morphTint.withAlpha (0.10f));
            g.fillRoundedRectangle (r, 12.0f);
        }

        g.setColour (border);
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, highlight ? 1.6f : 1.0f);

        if (! loaded)
        {
            const float cx = r.getCentreX();
            const float top = r.getCentreY() - 32.0f;
            juce::Path arrow;
            arrow.startNewSubPath (cx, top);
            arrow.lineTo (cx, top + 16.0f);
            arrow.startNewSubPath (cx - 6.0f, top + 10.0f);
            arrow.lineTo (cx, top + 16.0f);
            arrow.lineTo (cx + 6.0f, top + 10.0f);
            arrow.startNewSubPath (cx - 12.0f, top + 23.0f);
            arrow.lineTo (cx - 12.0f, top + 29.0f);
            arrow.lineTo (cx + 12.0f, top + 29.0f);
            arrow.lineTo (cx + 12.0f, top + 23.0f);
            g.setColour (morphTint.withAlpha (0.72f));
            g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setFont (monoFont (9.5f, true, 0.16f));
            g.setColour (paper.withAlpha (0.68f));
            g.drawText ("DEPOSEZ UN WAV ICI", juce::Rectangle<float> (r.getX(), top + 36.0f, r.getWidth(), 14.0f),
                        juce::Justification::centred, false);
            g.setFont (uiFont (9.5f));
            g.setColour (paper.withAlpha (0.38f));
            g.drawText ("ou clic pour choisir un fichier", juce::Rectangle<float> (r.getX(), top + 50.0f, r.getWidth(), 14.0f),
                        juce::Justification::centred, false);
        }
        else
        {
            auto top = r.reduced (10.0f, 7.0f).removeFromTop (18.0f);
            g.setFont (monoFont (9.5f, true, 0.06f));
            g.setColour (morphTint);
            g.drawFittedText (name, top.withTrimmedRight (64.0f).toNearestInt(), juce::Justification::centredLeft, 1);
            g.setColour (paper.withAlpha (0.45f));
            g.setFont (monoFont (9.0f, true, 0.04f));
            g.drawText (juce::String (duration, 2) + " s", top, juce::Justification::centredRight, false);

            auto wave = r.reduced (10.0f, 9.0f).withTrimmedTop (24.0f).withTrimmedBottom (14.0f);
            const float cy = wave.getCentreY();
            const float maxH = wave.getHeight() * 0.5f;
            g.setColour (paper.withAlpha (0.08f));
            g.drawHorizontalLine (int (cy), wave.getX(), wave.getRight());
            const int count = int (wave.getWidth());
            if (count > 0 && ! peaks.empty())
            {
                g.setColour (breathTint.withAlpha (0.72f));
                for (int px = 0; px < count; ++px)
                {
                    const size_t pi = (size_t (px) * peaks.size()) / size_t (count);
                    const float h = juce::jmax (0.8f, juce::jlimit (0.0f, 1.0f, peaks[pi]) * maxH);
                    g.drawVerticalLine (int (wave.getX()) + px, cy - h, cy + h);
                }
            }
            g.setFont (uiFont (9.0f));
            g.setColour (paper.withAlpha (0.38f));
            g.drawText ("Source WAV - la boucle et le clavier la rejouent", r.removeFromBottom (17.0f),
                        juce::Justification::centred, false);
        }
    }

private:
    bool loaded = false, hover = false, highlight = false;
    juce::String name;
    double duration = 0.0;
    std::vector<float> peaks;
};

//==============================================================================
class StepGrid final : public juce::Component
{
public:
    std::function<void (int, int)> onEdit;
    std::function<void (int)> onAccent;

    StepGrid()
    {
        setWantsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setPattern (const StepPattern& newPattern)
    {
        pattern = newPattern;
        repaint();
    }

    void setPlayhead (int step)
    {
        if (step != playhead)
        {
            playhead = step;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0d0a14));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (paper.withAlpha (0.10f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

        auto inner = r.reduced (8.0f, 6.0f);
        auto topRow = inner.removeFromTop (14.0f);
        auto nameCol = inner.removeFromLeft (26.0f);
        auto grid = inner;
        const float cw = grid.getWidth() / float (kNumSteps);
        const float rh = grid.getHeight() / float (kNumRows);

        g.setFont (monoFont (8.0f, true, 0.04f));
        for (int s = 0; s < kNumSteps; ++s)
        {
            const float x = grid.getX() + float (s) * cw;
            g.setColour ((s % 4 == 0 ? paper.withAlpha (0.55f) : paper.withAlpha (0.25f)));
            g.drawText (juce::String (s + 1), juce::Rectangle<float> (x, topRow.getY(), cw, topRow.getHeight()),
                        juce::Justification::centred, false);
        }

        g.setFont (monoFont (8.5f, true, 0.02f));
        for (int displayRow = 0; displayRow < kNumRows; ++displayRow)
        {
            const int row = kNumRows - 1 - displayRow;
            const float y = grid.getY() + float (displayRow) * rh;
            g.setColour (paper.withAlpha (row == 0 || row == 7 ? 0.42f : 0.28f));
            g.drawText (kRowNames[row], juce::Rectangle<float> (nameCol.getX(), y, nameCol.getWidth() - 5.0f, rh),
                        juce::Justification::centredRight, false);
        }

        if (playhead >= 0 && playhead < kNumSteps)
        {
            const float px = grid.getX() + float (playhead) * cw;
            g.setColour (morphTint.withAlpha (0.08f));
            g.fillRoundedRectangle (px + 1.0f, grid.getY(), cw - 2.0f, grid.getHeight(), 5.0f);
            g.setColour (morphTint);
            g.fillRoundedRectangle (px + 4.0f, topRow.getY() + 1.0f, cw - 8.0f, 2.5f, 1.25f);
        }

        for (int s = 0; s <= kNumSteps; s += 4)
        {
            const float x = grid.getX() + float (s) * cw;
            g.setColour (paper.withAlpha (s == 0 || s == kNumSteps ? 0.14f : 0.12f));
            g.drawVerticalLine (int (x), grid.getY(), grid.getBottom());
        }

        for (int displayRow = 0; displayRow < kNumRows; ++displayRow)
        {
            const int row = kNumRows - 1 - displayRow;
            const float y = grid.getY() + float (displayRow) * rh;
            for (int s = 0; s < kNumSteps; ++s)
            {
                const float x = grid.getX() + float (s) * cw;
                const juce::Rectangle<float> cell (x + 1.5f, y + 1.5f, cw - 3.0f, rh - 3.0f);
                const bool active = ((pattern.gates >> s) & 1u) != 0 && pattern.note[s] == uint8_t (row);
                const bool hovered = hoverStep == s && hoverRow == row;

                if (active)
                {
                    const juce::Colour tint = pattern.accent[s] != 0 ? goldTint : morphTint;
                    g.setColour (tint.withAlpha (0.20f));
                    g.fillRoundedRectangle (cell.expanded (1.5f), 5.5f);
                    g.setColour (tint);
                    g.fillRoundedRectangle (cell, 4.5f);
                    g.setColour (inkDeep.withAlpha (pattern.accent[s] != 0 ? 0.72f : 0.38f));
                    if (pattern.accent[s] != 0)
                    {
                        const auto c = cell.getCentre();
                        g.fillEllipse (c.x - 2.0f, c.y - 2.0f, 4.0f, 4.0f);
                    }
                    else
                    {
                        g.fillRoundedRectangle (cell.withSizeKeepingCentre (cell.getWidth() * 0.42f, 2.0f), 1.0f);
                    }
                }
                else
                {
                    g.setColour (paper.withAlpha (hovered ? 0.10f : (displayRow % 2 == 0 ? 0.035f : 0.05f)));
                    g.fillRoundedRectangle (cell, 4.5f);
                    if (hovered)
                    {
                        g.setColour (morphTint.withAlpha (0.55f));
                        g.drawRoundedRectangle (cell.reduced (0.5f), 4.5f, 1.0f);
                    }
                }
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { updateHover (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1, -1); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto cell = cellAt (e.getPosition());
        if (cell.first < 0)
            return;
        if (e.mods.isRightButtonDown() || e.mods.isAltDown())
        {
            if (onAccent != nullptr)
                onAccent (cell.first);
        }
        else if (onEdit != nullptr)
        {
            onEdit (cell.first, cell.second);
        }
    }

private:
    std::pair<int, int> cellAt (juce::Point<int> pos) const
    {
        auto inner = getLocalBounds().toFloat().reduced (8.0f, 6.0f);
        inner.removeFromTop (14.0f);
        inner.removeFromLeft (26.0f);
        if (! inner.contains (pos.toFloat()))
            return { -1, -1 };
        const int s = juce::jlimit (0, kNumSteps - 1, int ((float (pos.x) - inner.getX()) / (inner.getWidth() / float (kNumSteps))));
        const int displayRow = juce::jlimit (0, kNumRows - 1, int ((float (pos.y) - inner.getY()) / (inner.getHeight() / float (kNumRows))));
        return { s, kNumRows - 1 - displayRow };
    }

    void updateHover (juce::Point<int> pos)
    {
        const auto cell = cellAt (pos);
        setHover (cell.first, cell.second);
    }

    void setHover (int s, int row)
    {
        if (s != hoverStep || row != hoverRow)
        {
            hoverStep = s;
            hoverRow = row;
            repaint();
        }
    }

    StepPattern pattern;
    int playhead = -1;
    int hoverStep = -1, hoverRow = -1;
};

//==============================================================================
class KeyboardPad final : public juce::Component
{
public:
    std::function<void (int)> onNoteDown;
    std::function<void (int)> onNoteUp;

    KeyboardPad()
    {
        setWantsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setHeld (const std::bitset<16>& newHeld)
    {
        if (newHeld != held)
        {
            held = newHeld;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < 16; ++i)
            paintKey (g, i, keyBounds (i));
    }

    void mouseMove (const juce::MouseEvent& e) override { updateHover (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { updateHover ({ -1, -1 }); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int k = keyAt (e.getPosition());
        if (k >= 0 && e.mods.isLeftButtonDown())
        {
            mouseKey = k;
            hoverKey = k;
            if (onNoteDown != nullptr)
                onNoteDown (k);
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (mouseKey < 0)
            return;
        const int k = keyAt (e.getPosition());
        if (k != mouseKey)
        {
            if (onNoteUp != nullptr)
                onNoteUp (mouseKey);
            mouseKey = k;
            if (k >= 0 && onNoteDown != nullptr)
                onNoteDown (k);
            repaint();
        }
        hoverKey = k;
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (mouseKey >= 0)
        {
            const int k = mouseKey;
            mouseKey = -1;
            if (onNoteUp != nullptr)
                onNoteUp (k);
            repaint();
        }
    }

private:
    static constexpr float gap = 6.0f;

    juce::Rectangle<float> keyBounds (int i) const
    {
        const auto r = getLocalBounds().toFloat();
        const float kw = (r.getWidth() - gap * 7.0f) / 8.0f;
        const float kh = (r.getHeight() - gap) * 0.5f;
        const int row = i < 8 ? 0 : 1;
        const int col = i % 8;
        return { r.getX() + float (col) * (kw + gap), r.getY() + float (row) * (kh + gap), kw, kh };
    }

    int keyAt (juce::Point<int> pos) const
    {
        const auto p = pos.toFloat();
        for (int i = 0; i < 16; ++i)
            if (keyBounds (i).contains (p))
                return i;
        return -1;
    }

    void updateHover (juce::Point<int> pos)
    {
        const int k = keyAt (pos);
        if (k != hoverKey)
        {
            hoverKey = k;
            repaint();
        }
    }

    void paintKey (juce::Graphics& g, int i, juce::Rectangle<float> r)
    {
        const bool active = held[i];
        const bool hot = (hoverKey == i) || (mouseKey == i);
        const float radius = 9.0f;

        g.setColour (inkDeep.withAlpha (0.40f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), radius);

        juce::Colour topColour = juce::Colour (0xff2c2439);
        juce::Colour bottomColour = juce::Colour (0xff211a2d);
        if (active)
        {
            topColour = morphTint.brighter (0.06f);
            bottomColour = juce::Colour (0xff5fb2b0);
        }
        else if (hot)
        {
            topColour = juce::Colour (0xff382e49);
            bottomColour = juce::Colour (0xff2a2138);
        }

        if (hot && ! active)
        {
            g.setColour (morphTint.withAlpha (0.22f));
            g.fillRoundedRectangle (r.expanded (2.0f), radius + 2.0f);
        }

        juce::ColourGradient grad (topColour, r.getX(), r.getY(), bottomColour, r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);

        if (active)
        {
            g.setColour (morphTint.withAlpha (0.22f));
            g.fillRoundedRectangle (r.expanded (2.0f), radius + 2.0f);
            g.setColour (topColour);
            g.fillRoundedRectangle (r, radius);
        }

        g.setColour (active ? inkDeep.withAlpha (0.55f) : (hot ? morphTint.withAlpha (0.65f) : paper.withAlpha (0.14f)));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);

        g.setColour (paper.withAlpha (active ? 0.30f : 0.07f));
        g.drawHorizontalLine (int (r.getY() + 3.0f), r.getX() + 8.0f, r.getRight() - 8.0f);

        const auto letter = juce::String::charToString (juce::juce_wchar (kKeyLetters[i]));
        const int midi = 36 + kKeyboardOffsets[i];
        static const char* const names[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        const int octave = (midi / 12) - 1;
        const juce::String noteName = juce::String (names[midi % 12]) + juce::String (octave);

        g.setColour (active ? inkDeep : paper.withAlpha (hot ? 0.95f : 0.86f));
        g.setFont (monoFont (15.0f, true, 0.04f));
        g.drawText (letter, r.reduced (11.0f, 5.0f), juce::Justification::centredLeft, false);

        g.setColour (active ? inkDeep.withAlpha (0.68f) : paper.withAlpha (0.38f));
        g.setFont (monoFont (8.0f, true, 0.08f));
        g.drawText (noteName, r.reduced (9.0f, 6.0f), juce::Justification::centredRight, false);
    }

    std::bitset<16> held;
    int hoverKey = -1;
    int mouseKey = -1;
};

//==============================================================================
static void drawPanel (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour tint)
{
    const auto r = area.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.24f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 18.0f);

    juce::ColourGradient grad (juce::Colour (0xff211a2d), r.getX(), r.getY(),
                               juce::Colour (0xff161220), r.getX(), r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, 18.0f);

    juce::ColourGradient sheen (tint.withAlpha (0.075f), r.getX(), r.getY(),
                                tint.withAlpha (0.0f), r.getX(), r.getY() + 92.0f, false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (r, 18.0f);

    g.setColour (paper.withAlpha (0.10f));
    g.drawRoundedRectangle (r.reduced (0.5f), 18.0f, 1.0f);
}

static void drawSection (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title,
                         const juce::String& detail, juce::Colour accent)
{
    g.setColour (accent);
    g.fillEllipse (float (r.getX()), float (r.getCentreY()) - 2.5f, 5.0f, 5.0f);
    g.setColour (paper.withAlpha (0.88f));
    g.setFont (monoFont (11.0f, true, 0.18f));
    g.drawText (title, r.withTrimmedLeft (12), juce::Justification::centredLeft, false);
    if (detail.isNotEmpty())
    {
        g.setColour (paper.withAlpha (0.38f));
        g.setFont (monoFont (8.5f, true, 0.10f));
        g.drawText (detail, r, juce::Justification::centredRight, false);
    }
}

static bool isSupportedAudioFile (const juce::File& file)
{
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
}

//==============================================================================
class MainComponent final : public juce::AudioAppComponent,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer
{
public:
    explicit MainComponent (bool offline = false);
    int selfTest();
    ~MainComponent() override;

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    // Ordre important : le look-and-feel doit survivre aux composants.
    LabLookAndFeel laf;

    LabEngine engine;
    std::atomic<float> morphParam { 0.48f };
    std::atomic<float> breathParam { 0.12f };
    std::atomic<float> driftParam { 0.35f };
    std::atomic<float> hazardParam { 0.45f };
    std::atomic<float> masterParam { 0.82f };
    std::atomic<double> bpmParam { 140.0 };
    std::atomic<bool> loopParam { true };
    std::atomic<int> sourceModeParam { modeStab };
    std::atomic<uint32_t> gatesParam { 0 };
    std::atomic<uint64_t> notesParam { 0 };
    std::atomic<bool> liveGateParam { false };
    std::atomic<float> liveMidiParam { 36.0f };
    std::atomic<uint32_t> previewCounterParam { 0 };
    std::atomic<int> previewMidiParam { 43 };
    std::array<std::atomic<uint32_t>, 4> gestureCounters;
    std::atomic<bool> playRequested { false };
    std::array<std::atomic<float>, kScopeSize> scopeSamples;
    std::atomic<int> scopeWritePosition { 0 };

    juce::AudioFormatManager formatManager;
    std::shared_ptr<const ImportedAudio> importedAudio;

    StepPattern pattern;
    uint32_t patternSeed = 0x5eed1234u;
    bool hasSample = false;
    juce::String sampleName;
    double sampleSeconds = 0.0;
    juce::String statusText;

    bool dialogOpen = false;
    bool dragActive = false;
    bool shownPlaying = false;
    float activityShown = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser;

    std::bitset<16> uiHeld;
    std::vector<int> heldOrder;
    std::array<bool, 16> prevPhysical {};
    bool prevSpace = false;
    std::array<bool, 4> prevGesture { { false, false, false, false } };
    bool prevMutate = false;

    EyeDial morphDial, breathDial;
    ParamSlider volumeSlider, driftSlider, hazardSlider, bpmSlider;
    ScopeView scopeView;
    SampleDropView dropView;
    StepGrid stepGrid;
    KeyboardPad keyboard;
    LabButton playButton, exportButton, loopButton, mutateButton;
    std::array<std::unique_ptr<LabButton>, kNumSourceModes> sourceButtons;
    std::array<std::unique_ptr<LabButton>, 4> variantButtons;
    std::array<std::unique_ptr<LabButton>, 4> gestureButtons;

    juce::Rectangle<int> headerArea, footerArea;
    juce::Rectangle<int> leftPanelRect, centerPanelRect, rightPanelRect, keyboardPanelRect;
    juce::Rectangle<int> sourceTitleRect, scopeLabelRect, variantsLabelRect;
    juce::Rectangle<int> centerTitleRect, gesturesTitleRect, gestureHintRect;
    juce::Rectangle<int> morphLabelRect, breathLabelRect;
    juce::Rectangle<int> rightTitleRect, seedRect, tipsRect, keyboardTitleRect;

    EngineControls snapshotControls() const
    {
        EngineControls c;
        c.morph = morphParam.load (std::memory_order_relaxed);
        c.breath = breathParam.load (std::memory_order_relaxed);
        c.drift = driftParam.load (std::memory_order_relaxed);
        c.bpm = bpmParam.load (std::memory_order_relaxed);
        c.master = masterParam.load (std::memory_order_relaxed);
        c.playing = playRequested.load (std::memory_order_relaxed);
        c.loop = loopParam.load (std::memory_order_relaxed);
        c.sourceMode = sourceModeParam.load (std::memory_order_relaxed);
        c.gates = uint16_t (gatesParam.load (std::memory_order_relaxed) & 0xffffu);
        c.notes = notesParam.load (std::memory_order_relaxed);
        c.liveGate = liveGateParam.load (std::memory_order_relaxed);
        c.liveMidi = liveMidiParam.load (std::memory_order_relaxed);
        c.previewCounter = previewCounterParam.load (std::memory_order_relaxed);
        c.previewMidi = previewMidiParam.load (std::memory_order_relaxed);
        for (int g = 0; g < 4; ++g)
            c.gestureCounter[g] = gestureCounters[g].load (std::memory_order_relaxed);
        return c;
    }


    static juce::String seedString (uint32_t seed)
    {
        auto s = juce::String::toHexString (int (seed & 0xffffu)).toUpperCase();
        while (s.length() < 4)
            s = "0" + s;
        return "#" + s;
    }

    void setStatus (const juce::String& text)
    {
        statusText = text;
        if (! headerArea.isEmpty())
            repaint (headerArea.getX(), headerArea.getY(), juce::jmin (620, headerArea.getWidth()), headerArea.getHeight());
    }

    void publishPattern()
    {
        gatesParam.store (uint32_t (pattern.gates), std::memory_order_release);
        notesParam.store (packPatternNotes (pattern), std::memory_order_release);
        stepGrid.setPattern (pattern);
        if (! seedRect.isEmpty())
            repaint (seedRect);
    }

    static StepPattern makePattern (uint32_t seed, float hazard)
    {
        StepPattern p;
        uint32_t state = seed * 2654435761u + 0x9e3779b9u;
        if (state == 0)
            state = 1u;
        auto rnd = [&state]() mutable -> uint32_t
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        };
        auto unit = [&rnd]() mutable -> float
        {
            return float (rnd() >> 8) * (1.0f / 16777216.0f);
        };

        const float h = juce::jlimit (0.0f, 1.0f, hazard);
        int row = 0;
        bool prevOn = false;

        for (int i = 0; i < kNumSteps; ++i)
        {
            const bool beat = (i % 4 == 0);
            float prob = beat ? 0.95f
                              : (i % 2 == 0 ? (0.20f + 0.52f * h) : (0.06f + 0.42f * h));
            if (i == 0)
                prob = 1.0f;
            const bool on = unit() < prob;
            if (on)
            {
                if (beat)
                {
                    static constexpr int anchors[6] = { 0, 0, 0, 2, 3, 4 };
                    row = anchors[rnd() % 6];
                    if (h > 0.55f && unit() < 0.22f)
                        row = 5 + int (rnd() % 3);
                }
                else if (prevOn)
                {
                    const int move = int (rnd() % 5) - 2;
                    row = juce::jlimit (0, 7, row + (unit() < 0.35f ? 0 : move));
                }
                else
                {
                    static constexpr int anchors[8] = { 0, 0, 2, 3, 4, 5, 6, 7 };
                    row = anchors[rnd() % 8];
                }

                p.gates |= uint16_t (1u << i);
                p.note[i] = uint8_t (row);
                p.accent[i] = (beat || (i % 2 == 0 && unit() < 0.14f + 0.20f * h)) ? 1 : 0;
            }
            prevOn = on;
        }

        // Le premier pas est toujours la pour une reponse immediate.
        p.gates |= uint16_t (1u);
        p.note[0] = 0;
        p.accent[0] = 1;
        return p;
    }

    void syncSourceButtons()
    {
        const int mode = sourceModeParam.load (std::memory_order_relaxed);
        for (int i = 0; i < kNumSourceModes; ++i)
            if (sourceButtons[i] != nullptr)
                sourceButtons[i]->setToggleState (i == mode, juce::dontSendNotification);
    }

    void syncTransportUi()
    {
        const bool p = playRequested.load (std::memory_order_relaxed);
        if (p != shownPlaying)
        {
            shownPlaying = p;
            playButton.setButtonText (p ? "STOP" : "JOUER");
            playButton.repaint();
        }
    }

    void triggerPreview()
    {
        previewMidiParam.store (43, std::memory_order_relaxed);
        previewCounterParam.fetch_add (1, std::memory_order_release);
    }

    void togglePlay()
    {
        const bool next = ! playRequested.load (std::memory_order_relaxed);
        if (next && sourceModeParam.load (std::memory_order_relaxed) == modeWav && ! hasSample)
        {
            setStatus ("Deposez un WAV ou choisissez une source interne");
            return;
        }
        playRequested.store (next, std::memory_order_release);
        setStatus (next ? "Lecture - boucle 16 pas, C mineur" : "Arret - le clavier reste libre");
        syncTransportUi();
    }

    void selectSourceMode (int mode, bool preview)
    {
        if (mode < 0 || mode >= kNumSourceModes)
            return;
        if (mode == modeWav && ! hasSample)
        {
            chooseWavFile();
            return;
        }

        sourceModeParam.store (mode, std::memory_order_release);
        syncSourceButtons();

        if (mode == modeWav)
        {
            playRequested.store (true, std::memory_order_release);
            syncTransportUi();
            triggerPreview();
            setStatus ("Source WAV : " + sampleName);
        }
        else
        {
            if (preview)
                triggerPreview();
            setStatus (juce::String ("Source interne : ") + kSourceNames[mode] + " - generee en direct");
        }
        repaint();
    }

    void mutatePattern()
    {
        patternSeed = patternSeed * 747796405u + 2891336453u;
        if (patternSeed == 0)
            patternSeed = 1u;
        pattern = makePattern (patternSeed, hazardParam.load (std::memory_order_relaxed));
        publishPattern();
        setStatus ("Nouveau tirage " + seedString (patternSeed) + " - hasard controle");
    }

    void applyVariant (int index)
    {
        float m = 0.48f, b = 0.12f, d = 0.35f, h = 0.45f;
        int src = modeStab;
        juce::String name;
        switch (index)
        {
            case 0: m = 0.28f; b = 0.58f; d = 0.58f; h = 0.35f; src = modeStab;   name = "VOILE";   break;
            case 1: m = 0.78f; b = 0.08f; d = 0.18f; h = 0.66f; src = modeAcid;   name = "MORSURE"; break;
            case 2: m = 0.16f; b = 0.30f; d = 0.76f; h = 0.24f; src = modeFm;     name = "PRIERE";  break;
            default: m = 0.55f; b = 0.80f; d = 0.42f; h = 0.82f; src = modeSouffle; name = "BOUE";  break;
        }

        morphParam.store (m, std::memory_order_relaxed);
        breathParam.store (b, std::memory_order_relaxed);
        driftParam.store (d, std::memory_order_relaxed);
        hazardParam.store (h, std::memory_order_relaxed);
        morphDial.setValue (double (m), juce::dontSendNotification);
        breathDial.setValue (double (b), juce::dontSendNotification);
        driftSlider.setValue (d);
        hazardSlider.setValue (h);
        morphDial.repaint();
        breathDial.repaint();

        sourceModeParam.store (src, std::memory_order_relaxed);
        syncSourceButtons();

        patternSeed = patternSeed * 1664525u + 1013904223u + uint32_t (index + 1) * 2654435761u;
        if (patternSeed == 0)
            patternSeed = 1u;
        pattern = makePattern (patternSeed, h);
        publishPattern();

        triggerPreview();
        setStatus ("Variante " + name + " - source " + kSourceNames[src]);
        repaint();
    }

    void triggerGesture (int g)
    {
        if (g < 0 || g >= 4)
            return;
        static const char* const names[4] = { "GASP", "GULP", "STUTTER", "MELT" };
        gestureCounters[g].fetch_add (1, std::memory_order_release);
        setStatus (juce::String ("Geste : ") + names[g]);

        if (! playRequested.load (std::memory_order_relaxed) && heldOrder.empty()
            && sourceModeParam.load (std::memory_order_relaxed) != modeWav)
            triggerPreview();
    }

    void chooseWavFile()
    {
        if (dialogOpen)
            return;
        releaseAllKeys();
        dialogOpen = true;
        auto initial = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        if (! initial.isDirectory())
            initial = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        chooser = std::make_unique<juce::FileChooser> ("Charger un WAV dans la bouche", initial,
                                                        "*.wav;*.aif;*.aiff;*.flac", true);
        auto safe = juce::Component::SafePointer<MainComponent> (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;
                                  safe->dialogOpen = false;
                                  const auto file = fc.getResult();
                                  if (file.existsAsFile())
                                      safe->loadWavFile (file);
                              });
    }

    bool loadWavFile (const juce::File& file)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
        if (reader == nullptr || reader->numChannels == 0 || reader->lengthInSamples <= 0
            || ! std::isfinite (reader->sampleRate) || reader->sampleRate <= 0.0 || reader->sampleRate > 768000.0)
        {
            setStatus ("Fichier audio illisible : " + file.getFileName());
            return false;
        }

        const double sourceRate = reader->sampleRate;
        const std::int64_t maxSamples = std::int64_t (sourceRate * 60.0);
        const int len = int (std::min<std::int64_t> (reader->lengthInSamples, maxSamples));
        if (len <= 0)
        {
            setStatus ("Fichier vide : " + file.getFileName());
            return false;
        }

        auto data = std::make_shared<ImportedAudio>();
        data->sourceRate = sourceRate;
        data->seconds = double (len) / sourceRate;
        data->name = file.getFileName();
        data->buffer.setSize (2, len);
        data->buffer.clear();

        float* dest[2] = { data->buffer.getWritePointer (0), data->buffer.getWritePointer (1) };
        if (! reader->read (dest, reader->numChannels == 1 ? 1 : 2, 0, len))
        {
            setStatus ("Lecture WAV impossible");
            return false;
        }
        if (reader->numChannels == 1)
            data->buffer.copyFrom (1, 0, data->buffer, 0, 0, len);

        float peak = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            float* ptr = data->buffer.getWritePointer (c);
            for (int i = 0; i < len; ++i)
            {
                float v = ptr[i];
                if (! std::isfinite (v))
                    v = 0.0f;
                ptr[i] = v;
                peak = juce::jmax (peak, std::abs (v));
            }
        }
        if (peak > 1.0e-5f)
        {
            const float gain = 0.9f / peak;
            for (int c = 0; c < 2; ++c)
            {
                float* ptr = data->buffer.getWritePointer (c);
                for (int i = 0; i < len; ++i)
                    ptr[i] *= gain;
            }
        }

        constexpr int bins = 256;
        data->peaks.assign (size_t (bins), 0.0f);
        const float* l = data->buffer.getReadPointer (0);
        const float* r = data->buffer.getReadPointer (1);
        for (int i = 0; i < len; ++i)
        {
            const int b = juce::jlimit (0, bins - 1, int (std::int64_t (i) * std::int64_t (bins) / std::int64_t (len)));
            data->peaks[size_t (b)] = juce::jmax (data->peaks[size_t (b)], juce::jmax (std::abs (l[i]), std::abs (r[i])));
        }

        std::shared_ptr<const ImportedAudio> replacement = data;
        {
            const juce::ScopedLock lock (deviceManager.getAudioCallbackLock());
            importedAudio.swap (replacement);
        }

        hasSample = true;
        sampleName = data->name;
        sampleSeconds = data->seconds;
        dropView.setSample (data->name, data->seconds, data->peaks);

        sourceModeParam.store (modeWav, std::memory_order_release);
        syncSourceButtons();
        triggerPreview();
        playRequested.store (true, std::memory_order_release);
        syncTransportUi();
        setStatus ("WAV charge : " + data->name + " (" + juce::String (data->seconds, 2)
                   + " s) - lecture dans la boucle");
        return true;
    }

    void exportWav()
    {
        if (dialogOpen)
            return;
        releaseAllKeys();
        dialogOpen = true;
        auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        if (! dir.isDirectory())
            dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        auto suggested = dir.getChildFile ("ceramic_lab_" + seedString (patternSeed).substring (1).toLowerCase() + ".wav");
        chooser = std::make_unique<juce::FileChooser> ("Exporter la boucle (4 mesures) en WAV", suggested, "*.wav", true);
        auto safe = juce::Component::SafePointer<MainComponent> (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;
                                  safe->dialogOpen = false;
                                  const auto file = fc.getResult();
                                  if (file.getFullPathName().isEmpty())
                                      return;
                                  auto target = file.hasFileExtension ("wav") ? file : file.withFileExtension ("wav");
                                  safe->renderAndWriteWav (target != file ? target.getNonexistentSibling() : target);
                              });
    }

    void renderAndWriteWav (const juce::File& target)
    {
        EngineControls c = snapshotControls();
        auto imp = importedAudio;
        if (c.sourceMode == modeWav && imp == nullptr)
        {
            setStatus ("Aucune source WAV a exporter");
            return;
        }

        const double bpm = juce::jlimit (50.0, 210.0, c.bpm);
        const std::int64_t mainSamples = std::int64_t (std::ceil (16.0 * 60.0 / bpm * kExportSampleRate));
        const int tailSamples = int (0.85 * kExportSampleRate);
        if (mainSamples <= 0 || mainSamples > std::int64_t (kExportSampleRate * 120.0))
        {
            setStatus ("Duree d'export invalide");
            return;
        }

        juce::AudioBuffer<float> out (2, int (mainSamples) + tailSamples);
        out.clear();

        LabEngine offline;
        offline.prepare (kExportSampleRate);
        offline.primeSeen (c);

        EngineControls playControls = c;
        playControls.playing = true;
        playControls.loop = true;
        playControls.liveGate = false;
        EngineControls tailControls = playControls;
        tailControls.playing = false;

        std::atomic<bool> localPlay { true };
        constexpr int blockSize = 512;
        for (int pos = 0; pos < int (mainSamples); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, int (mainSamples) - pos);
            offline.processBlock (out, pos, n, playControls, imp.get(), &localPlay);
        }
        for (int pos = int (mainSamples); pos < out.getNumSamples(); pos += blockSize)
        {
            const int n = juce::jmin (blockSize, out.getNumSamples() - pos);
            offline.processBlock (out, pos, n, tailControls, imp.get(), &localPlay);
        }

        const int fadeIn = int (0.003 * kExportSampleRate);
        const int fadeOut = int (0.025 * kExportSampleRate);
        for (int ch = 0; ch < 2; ++ch)
        {
            float* ptr = out.getWritePointer (ch);
            for (int i = 0; i < fadeIn && i < out.getNumSamples(); ++i)
                ptr[i] *= float (i) / float (fadeIn);
            for (int i = 0; i < fadeOut && i < out.getNumSamples(); ++i)
                ptr[out.getNumSamples() - 1 - i] *= float (i) / float (fadeOut);
        }

        juce::TemporaryFile pending (target);
        auto fileStream = std::make_unique<juce::FileOutputStream> (pending.getFile());
        if (! fileStream->openedOk())
        {
            setStatus ("Impossible d'ecrire : " + target.getFileName());
            return;
        }
        std::unique_ptr<juce::OutputStream> stream = std::move (fileStream);
        juce::WavAudioFormat wavFormat;
        auto writer = wavFormat.createWriterFor (stream,
                                                 juce::AudioFormatWriterOptions {}
                                                     .withSampleRate (kExportSampleRate)
                                                     .withNumChannels (2)
                                                     .withBitsPerSample (24));
        if (writer == nullptr)
        {
            setStatus ("Format WAV indisponible");
            return;
        }
        const bool ok = writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples()) && writer->flush();
        writer.reset();

        if (ok && pending.overwriteTargetFileWithTemporary())
            setStatus ("Exporte : " + target.getFileName() + " (4 mesures, 24 bits)");
        else
            setStatus ("Echec de l'export WAV");
    }

    void pressKey (int idx)
    {
        if (idx < 0 || idx >= 16 || uiHeld.test (idx))
            return;
        uiHeld.set (idx);
        heldOrder.push_back (idx);
        liveMidiParam.store (float (36 + kKeyboardOffsets[idx]), std::memory_order_release);
        liveGateParam.store (true, std::memory_order_release);
        keyboard.setHeld (uiHeld);
    }

    void releaseKey (int idx)
    {
        if (idx < 0 || idx >= 16 || ! uiHeld.test (idx))
            return;
        uiHeld.reset (idx);
        heldOrder.erase (std::remove (heldOrder.begin(), heldOrder.end(), idx), heldOrder.end());
        if (heldOrder.empty())
            liveGateParam.store (false, std::memory_order_release);
        else
            liveMidiParam.store (float (36 + kKeyboardOffsets[heldOrder.back()]), std::memory_order_release);
        keyboard.setHeld (uiHeld);
    }

    void releaseAllKeys()
    {
        uiHeld.reset();
        heldOrder.clear();
        liveGateParam.store (false, std::memory_order_release);
        prevPhysical.fill (false);
        keyboard.setHeld (uiHeld);
    }

    static bool keyCharDown (juce::juce_wchar ch)
    {
        const int lower = int (ch);
        const int upper = int (juce::CharacterFunctions::toUpperCase (ch));
        return juce::KeyPress::isKeyCurrentlyDown (lower)
               || (upper != lower && juce::KeyPress::isKeyCurrentlyDown (upper));
    }

    void pollKeyboard()
    {
        const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();
        const bool allow = juce::Process::isForegroundProcess() && ! dialogOpen
                           && ! mods.isCtrlDown() && ! mods.isAltDown() && ! mods.isCommandDown();
        if (! allow)
        {
            if (uiHeld.any() || liveGateParam.load (std::memory_order_relaxed))
                releaseAllKeys();
            prevPhysical.fill (false);
            prevSpace = false;
            prevGesture.fill (false);
            prevMutate = false;
            return;
        }

        for (int i = 0; i < 16; ++i)
        {
            const bool down = keyCharDown (juce::juce_wchar (kKeyLetters[i]));
            if (down != prevPhysical[size_t (i)])
            {
                prevPhysical[size_t (i)] = down;
                if (down)
                    pressKey (i);
                else
                    releaseKey (i);
            }
        }

        auto shortcut = [&allow] (bool down, bool& prev, const std::function<void()>& action)
        {
            if (down && ! prev && allow)
                action();
            prev = down;
        };

        shortcut (keyCharDown (' '), prevSpace, [this] { togglePlay(); });
        for (int g = 0; g < 4; ++g)
            shortcut (keyCharDown (juce::juce_wchar ('1' + g)), prevGesture[size_t (g)],
                      [this, g] { triggerGesture (g); });
        shortcut (keyCharDown ('r'), prevMutate, [this] { mutatePattern(); });
    }

    void timerCallback() override
    {
        pollKeyboard();
        syncTransportUi();

        const bool active = playRequested.load (std::memory_order_relaxed)
                            || liveGateParam.load (std::memory_order_relaxed) || uiHeld.any();
        const int step = active ? engine.stepAtomic.load (std::memory_order_relaxed) : -1;
        stepGrid.setPlayhead (step);

        const float target = juce::jlimit (0.0f, 1.0f, engine.activityAtomic.load (std::memory_order_relaxed));
        activityShown += (target - activityShown) * (target > activityShown ? 0.55f : 0.16f);
        if (std::abs (target - activityShown) < 0.002f)
            activityShown = target;
        morphDial.setActivity (activityShown);
        breathDial.setActivity (activityShown);
        scopeView.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.fillAll (ink);
        juce::ColourGradient glaze (juce::Colour (0xff231b31), bounds.getCentreX(), bounds.getY(),
                                    inkDeep, bounds.getCentreX(), bounds.getBottom(), false);
        glaze.addColour (0.58, juce::Colour (0xff171321));
        g.setGradientFill (glaze);
        g.fillRect (bounds);

        auto radial = [&g] (juce::Colour colour, float cx, float cy, float radius, float alpha)
        {
            juce::ColourGradient glow (colour.withAlpha (alpha), cx, cy,
                                       colour.withAlpha (0.0f), cx + radius, cy, true);
            g.setGradientFill (glow);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
        };
        radial (juce::Colour (0xff37616d), 160.0f, 130.0f, 350.0f, 0.18f);
        radial (juce::Colour (0xff6a3344), bounds.getWidth() * 0.76f, 260.0f, 360.0f, 0.18f);
        radial (juce::Colour (0xff6b5a2c), bounds.getWidth() * 0.5f, bounds.getBottom(), 420.0f, 0.09f);

        for (int i = 0; i < 34; ++i)
        {
            const float x = 22.0f + std::fmod (float (i * 197 + 31), juce::jmax (100.0f, bounds.getWidth() - 44.0f));
            const float y = 12.0f + std::fmod (float (i * 89 + 47), juce::jmax (100.0f, bounds.getHeight() - 24.0f));
            const float r = 0.55f + 0.85f * (0.5f + 0.5f * std::sin (float (i) * 1.7f));
            g.setColour (paper.withAlpha (0.014f + 0.022f * (0.5f + 0.5f * std::sin (float (i) * 2.3f))));
            g.fillEllipse (x - r, y - r, r * 2.0f, r * 2.0f);
        }

        // En-tete.
        g.setColour (morphTint);
        g.fillEllipse (float (headerArea.getX()) + 1.5f, float (headerArea.getY()) + 9.5f, 7.0f, 7.0f);
        g.setColour (inkDeep.withAlpha (0.55f));
        g.fillEllipse (float (headerArea.getX()) + 3.6f, float (headerArea.getY()) + 11.4f, 2.4f, 2.4f);

        g.setColour (paper);
        g.setFont (serifFont (24.0f, true));
        g.drawText ("CERAMIC LAB", headerArea.getX() + 20, headerArea.getY(), 262, 32,
                    juce::Justification::centredLeft, false);
        g.setFont (monoFont (8.5f, true, 0.16f));
        g.setColour (paper.withAlpha (0.36f));
        g.drawText ("EXPERIMENTAL / 01", headerArea.getX() + 212, headerArea.getY() + 11, 190, 14,
                    juce::Justification::centredLeft, false);

        g.setFont (uiFont (10.3f, false));
        g.setColour (paper.withAlpha (0.62f));
        const int statusWidth = juce::jmax (140, juce::jmin (590, headerArea.getWidth() - 586));
        g.drawText (statusText, headerArea.getX() + 1, headerArea.getY() + 32,
                    statusWidth, 18, juce::Justification::centredLeft, true);

        // Panneaux.
        drawPanel (g, leftPanelRect, morphTint);
        drawPanel (g, centerPanelRect, breathTint);
        drawPanel (g, rightPanelRect, goldTint);
        drawPanel (g, keyboardPanelRect, morphTint);

        drawSection (g, sourceTitleRect, "SOURCE", "matiere premiere", morphTint);
        drawSection (g, scopeLabelRect, "SORTIE", "temps reel", morphTint);
        drawSection (g, variantsLabelRect, "VARIANTES", "saveurs pretes", goldTint);
        drawSection (g, centerTitleRect, "VISAGE", "deux yeux, tout le geste", breathTint);
        drawSection (g, gesturesTitleRect, "GESTES", "clavier 1-4", goldTint);
        drawSection (g, rightTitleRect, "BOUCLE", "16 pas / C mineur", goldTint);
        drawSection (g, keyboardTitleRect, "CLAVIER", "touches libres / C mineur", goldTint);

        // Legendes des yeux.
        auto eyeLegend = [&g] (juce::Rectangle<int> rect, const juce::String& name, double value,
                               juce::Colour accent, const juce::String& description)
        {
            if (rect.isEmpty())
                return;
            g.setColour (paper.withAlpha (0.11f));
            g.fillRect (float (rect.getX() + 2), float (rect.getY()), float (rect.getWidth() - 4), 1.0f);
            auto top = rect.withHeight (18).translated (0, 4);
            g.setFont (monoFont (10.5f, true, 0.18f));
            g.setColour (paper.withAlpha (0.80f));
            g.drawText (name, top, juce::Justification::centredLeft, false);
            g.setColour (accent);
            g.setFont (monoFont (12.0f, true, 0.04f));
            g.drawText (juce::String (value, 2), top, juce::Justification::centredRight, false);
            g.setFont (uiFont (8.6f));
            g.setColour (paper.withAlpha (0.36f));
            g.drawText (description, rect.withTrimmedTop (23), juce::Justification::centredLeft, false);
        };
        eyeLegend (morphLabelRect, "MORPH", morphDial.getValue(), morphTint, "trajectoire des voyelles");
        eyeLegend (breathLabelRect, "SOUFFLE", breathDial.getValue(), breathTint, "air, grain, respiration");

        // Aide sous les gestes.
        if (! gestureHintRect.isEmpty())
        {
            g.setFont (uiFont (8.8f));
            g.setColour (paper.withAlpha (0.36f));
            g.drawText ("Touches 1-4  /  double-clic sur un oeil : valeur d'origine",
                        gestureHintRect, juce::Justification::centred, false);
        }

        // Bloc de conseils dans la boucle.
        if (! tipsRect.isEmpty())
        {
            const auto r = tipsRect.toFloat();
            g.setColour (juce::Colour (0xff0f0c18).withAlpha (0.68f));
            g.fillRoundedRectangle (r, 12.0f);
            g.setColour (paper.withAlpha (0.08f));
            g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

            static const char* const tips[5] = {
                "MORPH deforme le parcours vocal",
                "SOUFFLE ajoute l'air et le grain",
                "Clavier : jouez sur la boucle",
                "Clic droit sur le motif : accent",
                "Glissez un WAV pour le faire parler"
            };
            const juce::Colour dots[5] = { morphTint, breathTint, goldTint, goldTint, violetTint };
            float y = r.getY() + 11.0f;
            for (int i = 0; i < 5; ++i)
            {
                g.setColour (dots[i]);
                g.fillEllipse (r.getX() + 12.0f, y + 4.5f, 4.2f, 4.2f);
                g.setColour (paper.withAlpha (0.62f));
                g.setFont (uiFont (9.2f));
                g.drawText (tips[i], juce::Rectangle<float> (r.getX() + 23.0f, y, r.getWidth() - 32.0f, 16.0f),
                            juce::Justification::centredLeft, true);
                y += 18.0f;
            }
        }

        // Numero de tirage a cote des boutons de boucle.
        if (! seedRect.isEmpty())
        {
            g.setFont (monoFont (9.0f, true, 0.10f));
            g.setColour (paper.withAlpha (0.48f));
            g.drawText ("MOTIF " + seedString (patternSeed), seedRect, juce::Justification::centredRight, false);
        }

        // Pied de page.
        g.setFont (uiFont (9.0f));
        g.setColour (paper.withAlpha (0.36f));
        g.drawText ("ESPACE jouer / stop   |   1-4 gestes   |   R muter   |   lettres du clavier   |   glisser-deposer un WAV",
                    footerArea, juce::Justification::centredLeft, false);

        if (dragActive)
        {
            g.setColour (morphTint.withAlpha (0.85f));
            g.drawRoundedRectangle (bounds.reduced (5.0f), 16.0f, 2.0f);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (20, 16);
        headerArea = area.removeFromTop (54);
        area.removeFromTop (10);
        footerArea = area.removeFromBottom (20);
        area.removeFromBottom (8);
        keyboardPanelRect = area.removeFromBottom (126);
        area.removeFromBottom (12);

        const int gap = 14;
        const int leftW = int (float (area.getWidth()) * 0.27f);
        const int rightW = int (float (area.getWidth()) * 0.35f);
        leftPanelRect = area.removeFromLeft (leftW);
        area.removeFromLeft (gap);
        rightPanelRect = area.removeFromRight (rightW);
        area.removeFromRight (gap);
        centerPanelRect = area;

        // En-tete.
        int hx = headerArea.getRight();
        const int hy = headerArea.getY();
        exportButton.setBounds (hx - 120, hy + 7, 120, 40);
        hx -= 120 + 10;
        playButton.setBounds (hx - 106, hy + 5, 106, 44);
        hx -= 106 + 14;
        volumeSlider.setBounds (hx - 156, hy + 6, 156, 42);
        hx -= 156 + 10;
        bpmSlider.setBounds (hx - 156, hy + 6, 156, 42);

        auto layoutRow = [] (juce::Rectangle<int> row, int count,
                             std::array<std::unique_ptr<LabButton>, 5>& buttons, int first)
        {
            const int g = 6;
            const int bw = (row.getWidth() - g * (count - 1)) / count;
            for (int i = 0; i < count; ++i)
            {
                buttons[size_t (first + i)]->setBounds (row.removeFromLeft (bw));
                if (i < count - 1)
                    row.removeFromLeft (g);
            }
        };
        auto layoutQuad = [] (juce::Rectangle<int> row, int count, int first,
                              std::array<std::unique_ptr<LabButton>, 4>& buttons)
        {
            const int g = 8;
            const int bw = (row.getWidth() - g * (count - 1)) / count;
            for (int i = 0; i < count; ++i)
            {
                buttons[size_t (first + i)]->setBounds (row.removeFromLeft (bw));
                if (i < count - 1)
                    row.removeFromLeft (g);
            }
        };

        // Colonne source.
        {
            auto c = leftPanelRect.reduced (16, 14);
            sourceTitleRect = c.removeFromTop (24);
            auto row1 = c.removeFromTop (36);
            c.removeFromTop (8);
            auto row2 = c.removeFromTop (36);
            layoutRow (row1, 3, sourceButtons, 0);
            layoutRow (row2, 2, sourceButtons, 3);
            c.removeFromTop (12);
            scopeLabelRect = c.removeFromTop (18);
            scopeView.setBounds (c.removeFromTop (106));
            c.removeFromTop (12);
            variantsLabelRect = c.removeFromTop (18);
            auto vrow1 = c.removeFromTop (36);
            c.removeFromTop (8);
            auto vrow2 = c.removeFromTop (36);
            layoutQuad (vrow1, 2, 0, variantButtons);
            layoutQuad (vrow2, 2, 2, variantButtons);
            c.removeFromTop (12);
            dropView.setBounds (c);
        }

        // Colonne visage.
        {
            auto c = centerPanelRect.reduced (16, 14);
            centerTitleRect = c.removeFromTop (24);
            c.removeFromTop (8);
            const int eyeByWidth = (c.getWidth() - 16) / 2;
            const int eyeByHeight = c.getHeight() - 268;
            const int eyeSize = juce::jmax (96, juce::jmin (198, eyeByWidth, eyeByHeight));
            const int eyeRowX = c.getX() + (c.getWidth() - (eyeSize * 2 + 16)) / 2;
            const int eyeY = c.getY();
            morphDial.setBounds (eyeRowX, eyeY, eyeSize, eyeSize);
            breathDial.setBounds (eyeRowX + eyeSize + 16, eyeY, eyeSize, eyeSize);
            c.removeFromTop (eyeSize + 2);
            morphLabelRect = juce::Rectangle<int> (eyeRowX, c.getY(), eyeSize, 40);
            breathLabelRect = juce::Rectangle<int> (eyeRowX + eyeSize + 16, c.getY(), eyeSize, 40);
            c.removeFromTop (44);
            gesturesTitleRect = c.removeFromTop (20);
            c.removeFromTop (2);
            auto grow1 = c.removeFromTop (38);
            c.removeFromTop (8);
            auto grow2 = c.removeFromTop (38);
            layoutQuad (grow1, 2, 0, gestureButtons);
            layoutQuad (grow2, 2, 2, gestureButtons);
            c.removeFromTop (10);
            driftSlider.setBounds (c.removeFromTop (42));
            c.removeFromTop (4);
            gestureHintRect = c.removeFromTop (20);
        }

        // Colonne boucle.
        {
            auto c = rightPanelRect.reduced (16, 14);
            rightTitleRect = c.removeFromTop (24);
            c.removeFromTop (6);
            const int reservedBelowGrid = 12 + 38 + 8 + 42 + 8 + 104;
            const int gridHeight = juce::jlimit (160, 284, c.getHeight() - reservedBelowGrid);
            stepGrid.setBounds (c.removeFromTop (gridHeight));
            c.removeFromTop (12);
            auto controls = c.removeFromTop (38);
            loopButton.setBounds (controls.removeFromLeft (104));
            controls.removeFromLeft (8);
            mutateButton.setBounds (controls.removeFromLeft (110));
            controls.removeFromLeft (8);
            seedRect = controls;
            c.removeFromTop (8);
            hazardSlider.setBounds (c.removeFromTop (42));
            c.removeFromTop (8);
            tipsRect = c;
        }

        // Clavier.
        {
            auto c = keyboardPanelRect.reduced (14, 10);
            keyboardTitleRect = c.removeFromTop (16);
            c.removeFromTop (4);
            keyboard.setBounds (c);
        }
    }
};

//==============================================================================
MainComponent::MainComponent (bool offline)
    : morphDial ("Morph", morphTint, juce::Colour (0xff7fc4c1), juce::Colour (0xff3d8d97),
                 juce::Colour (0xff1c4a5b), -0.13f, 0.48),
      breathDial ("Breath", breathTint, juce::Colour (0xff85bdcc), juce::Colour (0xff347b95),
                  juce::Colour (0xff173a55), 0.085f, 0.12),
      volumeSlider ("VOLUME", 0.0, 1.0, 0.01, 0.82, goldTint,
                    [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; },
                    [this] (float v) { masterParam.store (v, std::memory_order_relaxed); }),
      driftSlider ("DERIVE", 0.0, 1.0, 0.01, 0.35, morphTint,
                   [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; },
                   [this] (float v) { driftParam.store (v, std::memory_order_relaxed); }),
      hazardSlider ("HASARD", 0.0, 1.0, 0.01, 0.45, breathTint,
                    [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; },
                    [this] (float v) { hazardParam.store (v, std::memory_order_relaxed); }),
      bpmSlider ("TEMPO", 80.0, 190.0, 1.0, 140.0, morphTint,
                 [] (double v) { return juce::String (juce::roundToInt (v)) + " BPM"; },
                 [this] (float v) { bpmParam.store (double (v), std::memory_order_relaxed); }),
      playButton ("JOUER", goldTint, LabButton::primary),
      exportButton ("EXPORT WAV", paper, LabButton::chip),
      loopButton ("BOUCLE", morphTint, LabButton::chip),
      mutateButton ("MUTER", breathTint, LabButton::chip)
{
    setLookAndFeel (&laf);
    setOpaque (true);
    setWantsKeyboardFocus (false);

    for (auto& a : gestureCounters)
        a.store (0, std::memory_order_relaxed);
    for (auto& s : scopeSamples)
        s.store (0.0f, std::memory_order_relaxed);

    formatManager.registerBasicFormats();

    // Graines et premier motif.
    patternSeed = 0x5eed1234u;
    pattern = makePattern (patternSeed, hazardParam.load (std::memory_order_relaxed));

    // Yeux.
    addAndMakeVisible (morphDial);
    addAndMakeVisible (breathDial);
    morphDial.onValueChange = [this]
    {
        morphParam.store (float (morphDial.getValue()), std::memory_order_relaxed);
        repaint (morphLabelRect);
    };
    breathDial.onValueChange = [this]
    {
        breathParam.store (float (breathDial.getValue()), std::memory_order_relaxed);
        repaint (breathLabelRect);
    };

    // Reglages.
    addAndMakeVisible (volumeSlider);
    addAndMakeVisible (driftSlider);
    addAndMakeVisible (hazardSlider);
    addAndMakeVisible (bpmSlider);

    // Source.
    static const juce::Colour sourceAccents[kNumSourceModes] = { morphTint, violetTint, goldTint, breathTint, paper };
    for (int i = 0; i < kNumSourceModes; ++i)
    {
        sourceButtons[size_t (i)] = std::make_unique<LabButton> (kSourceNames[i], sourceAccents[i], LabButton::small);
        addAndMakeVisible (*sourceButtons[size_t (i)]);
        sourceButtons[size_t (i)]->onClick = [this, i] { selectSourceMode (i, true); };
    }

    // Variantes.
    static const char* const variantNames[4] = { "VOILE", "MORSURE", "PRIERE", "BOUE" };
    static const juce::Colour variantAccents[4] = { morphTint, goldTint, violetTint, breathTint };
    for (int i = 0; i < 4; ++i)
    {
        variantButtons[size_t (i)] = std::make_unique<LabButton> (variantNames[i], variantAccents[i], LabButton::chip);
        addAndMakeVisible (*variantButtons[size_t (i)]);
        variantButtons[size_t (i)]->onClick = [this, i] { applyVariant (i); };
    }

    // Gestes.
    static const char* const gestureLabels[4] = { "1  GASP", "2  GULP", "3  STUTTER", "4  MELT" };
    static const juce::Colour gestureAccents[4] = { breathTint, morphTint, goldTint, violetTint };
    for (int i = 0; i < 4; ++i)
    {
        gestureButtons[size_t (i)] = std::make_unique<LabButton> (gestureLabels[i], gestureAccents[i], LabButton::chip);
        addAndMakeVisible (*gestureButtons[size_t (i)]);
        gestureButtons[size_t (i)]->onClick = [this, i] { triggerGesture (i); };
    }

    // Sortie, motif, clavier, WAV.
    addAndMakeVisible (scopeView);
    addAndMakeVisible (dropView);
    addAndMakeVisible (stepGrid);
    addAndMakeVisible (keyboard);
    addAndMakeVisible (playButton);
    addAndMakeVisible (exportButton);
    addAndMakeVisible (loopButton);
    addAndMakeVisible (mutateButton);

    scopeView.setSource (&scopeSamples, &scopeWritePosition);
    stepGrid.setPattern (pattern);
    stepGrid.onEdit = [this] (int step, int row)
    {
        if (step < 0 || step >= kNumSteps)
            return;
        if (((pattern.gates >> step) & 1u) != 0 && pattern.note[size_t (step)] == uint8_t (row))
        {
            pattern.gates &= uint16_t (~(1u << step));
        }
        else
        {
            pattern.gates |= uint16_t (1u << step);
            pattern.note[size_t (step)] = uint8_t (row);
        }
        publishPattern();
    };
    stepGrid.onAccent = [this] (int step)
    {
        if (step < 0 || step >= kNumSteps)
            return;
        if (((pattern.gates >> step) & 1u) != 0)
        {
            pattern.accent[size_t (step)] ^= 1;
            publishPattern();
        }
    };
    dropView.onClick = [this] { chooseWavFile(); };
    keyboard.onNoteDown = [this] (int idx) { pressKey (idx); };
    keyboard.onNoteUp = [this] (int idx) { releaseKey (idx); };

    playButton.onClick = [this] { togglePlay(); };
    exportButton.onClick = [this] { exportWav(); };
    loopButton.setClickingTogglesState (true);
    loopButton.setToggleState (true, juce::dontSendNotification);
    loopButton.onClick = [this] { loopParam.store (loopButton.getToggleState(), std::memory_order_relaxed); };
    mutateButton.onClick = [this] { mutatePattern(); };

    // Les sliders du look-and-feel doivent le connaitre avant le premier rendu.
    morphDial.setColour (juce::Slider::thumbColourId, morphTint);
    breathDial.setColour (juce::Slider::thumbColourId, breathTint);

    syncSourceButtons();
    publishPattern();
    statusText = "Source interne generee en direct - ESPACE pour jouer, ou glissez un WAV";

    setSize (1240, 860);
    if (offline) return;
    setAudioChannels (0, 2);
    if (deviceManager.getCurrentAudioDevice() == nullptr)
        statusText = "Aucune sortie audio detectee - verifiez vos peripheriques";

    startTimerHz (60);
}

MainComponent::~MainComponent()
{
    stopTimer();
    shutdownAudio();
    setLookAndFeel (nullptr);
}

void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    juce::ignoreUnused (samplesPerBlockExpected);
    engine.prepare (sampleRate > 0.0 ? sampleRate : 48000.0);
}

void MainComponent::releaseResources()
{
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill)
{
    if (bufferToFill.buffer == nullptr || bufferToFill.numSamples <= 0)
        return;

    const EngineControls c = snapshotControls();
    engine.processBlock (*bufferToFill.buffer, bufferToFill.startSample, bufferToFill.numSamples,
                         c, importedAudio.get(), &playRequested);

    // Oscilloscope : une seule source d'ecriture (thread audio).
    int pos = scopeWritePosition.load (std::memory_order_relaxed);
    const int nCh = bufferToFill.buffer->getNumChannels();
    const float* l = nCh > 0 ? bufferToFill.buffer->getReadPointer (0, bufferToFill.startSample) : nullptr;
    const float* r = nCh > 1 ? bufferToFill.buffer->getReadPointer (1, bufferToFill.startSample) : l;
    for (int i = 0; i < bufferToFill.numSamples; ++i)
    {
        const float s = l != nullptr ? (r != nullptr ? 0.5f * (l[i] + r[i]) : l[i]) : 0.0f;
        scopeSamples[size_t ((pos + i) & kScopeMask)].store (juce::jlimit (-1.0f, 1.0f, s),
                                                             std::memory_order_relaxed);
    }
    scopeWritePosition.store ((pos + bufferToFill.numSamples) & kScopeMask, std::memory_order_release);
}

bool MainComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isSupportedAudioFile (juce::File (f)))
            return true;
    return false;
}

void MainComponent::fileDragEnter (const juce::StringArray& files, int, int)
{
    if (isInterestedInFileDrag (files))
    {
        dragActive = true;
        dropView.setHighlight (true);
        repaint();
    }
}

void MainComponent::fileDragExit (const juce::StringArray&)
{
    dragActive = false;
    dropView.setHighlight (false);
    repaint();
}

void MainComponent::filesDropped (const juce::StringArray& files, int, int)
{
    dragActive = false;
    dropView.setHighlight (false);
    repaint();
    for (const auto& f : files)
    {
        const juce::File file (f);
        if (isSupportedAudioFile (file))
        {
            loadWavFile (file);
            break;
        }
    }
}

int MainComponent::selfTest()
{
    for (int mode = modeStab; mode <= modeWav; ++mode)
    {
        sourceModeParam.store (mode);
        juce::TemporaryFile output (".wav");
        renderAndWriteWav (output.getFile());
        std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (output.getFile()));
        if (! reader || reader->sampleRate != 48000 || reader->bitsPerSample != 24
            || reader->numChannels != 2 || reader->lengthInSamples < 320000)
            return 10 + mode;
        juce::AudioBuffer<float> data (2, int (reader->lengthInSamples));
        if (! reader->read (&data, 0, data.getNumSamples(), 0, true, true)
            || ! (data.getRMSLevel (0, 0, data.getNumSamples()) > .0001f))
            return 20 + mode;
        if (mode == modeStab && ! loadWavFile (output.getFile()))
            return 30;
    }
    return 0;
}

} // namespace

//==============================================================================
class LabApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Ceramic Lab"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String& args) override
    {
        if (args.trim() == "--self-test")
        {
            MainComponent lab (true);
            setApplicationReturnValue (lab.selfTest());
            quit();
            return;
        }
        mainWindow = std::make_unique<MainWindow> ("Ceramic Lab - experimental");
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : juce::DocumentWindow (name, juce::Colour (0xff110e17), juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, false);
            setResizeLimits (1040, 780, 1700, 1200);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (auto* app = juce::JUCEApplication::getInstance())
                app->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (LabApplication)
