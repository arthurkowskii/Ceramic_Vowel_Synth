#pragma once

namespace Eye
{
    enum Mode { Breath, FM, Model, Snap, Glide, Focus, Bite, Throat, Mirror, BreathII, Count };
    inline constexpr const char* ids[] = {
        "breath", "depth", "model", "snap", "glide", "focus", "bite", "throat", "mirror", "breath2"
    };
    inline constexpr const char* names[] = {
        "Breath", "FM", "Model", "Snap", "Glide", "Focus", "Bite", "Throat", "Mirror", "Breath II"
    };
    inline constexpr const char* hints[] = {
        "Air and friction in the voice",
        "Oscillator depth",
        "Man   >   Woman   >   Child   >   Alien",
        "Continuous motion to six distinct vowels",
        "Slower transitions between vowels",
        "Narrower, more resonant formants",
        "Drive and upper harmonics",
        "Close the jaw and darken the voice",
        "Reverse front and back vowels",
        "Voiced tone to a pulsing whisper"
    };
}
