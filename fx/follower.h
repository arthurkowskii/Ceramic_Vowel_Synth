#pragma once
#include <algorithm>
#include <cmath>

class Follower
{
    float low[2]{}, energy{}, high{}, fast{}, slow{}, peak{};
    float crossover{}, average{}, rise{}, fall{}, adapt{}, decay{};
    float opening{}, brightness{};
    int counter{};

public:
    void prepare(double rate)
    {
        *this = {};
        auto coefficient = [rate](double seconds) { return float(-std::expm1(-1. / (rate * seconds))); };
        crossover = coefficient(1. / (1500. * 6.283185307));
        average = coefficient(.018);
        rise = coefficient(.002);
        fall = coefficient(.035);
        adapt = coefficient(.090);
        decay = coefficient(.65);
    }

    void push(float left, float right)
    {
        low[0] += crossover * (left - low[0]);
        low[1] += crossover * (right - low[1]);
        float hl = left - low[0], hr = right - low[1];
        energy += average * (.5f * (left * left + right * right) - energy);
        high += average * (.5f * (hl * hl + hr * hr) - high);
        float level = std::max(std::abs(left), std::abs(right));
        fast += (level > fast ? rise : fall) * (level - fast);
        slow += adapt * (fast - slow);
        peak += (fast > peak ? rise : decay) * (fast - peak);
        if (++counter < 8) return;
        counter = 0;
        float relative = fast / (.012f + peak);
        float attack = std::max(0.f, (fast - slow) / (.012f + peak));
        opening = std::clamp(.34f * relative + .31f * fast / (.16f + fast) + .92f * attack, 0.f, 1.f);
        brightness = std::clamp(1.9f * std::sqrt(high / (energy + 1.e-7f)) - .08f, 0.f, 1.f);
    }

    float jaw() const { return opening; }
    float front() const { return brightness; }
};
