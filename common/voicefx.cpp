// Iron Signal: what happens to a clean recording of a voice before it is played.
#include "voicefx.h"
#include <algorithm>
#include <math.h>

namespace
{
    const float PI = 3.14159265f;

    // Filter of second order, see the "Audio EQ Cookbook" by Robert Bristow-Johnson.
    struct Filter
    {
        float B0, B1, B2, A1, A2;
        float X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;

        Filter(bool high_pass, float frequency, int rate)
        {
            const float w = 2 * PI * std::min(frequency, rate * 0.45f) / rate;
            const float alpha = sinf(w) / (2 * 0.7071f);
            const float c = cosf(w);
            const float a0 = 1 + alpha;
            B0 = B2 = (high_pass ? 1 + c : 1 - c) / 2 / a0;
            B1 = (high_pass ? -(1 + c) : 1 - c) / a0;
            A1 = -2 * c / a0;
            A2 = (1 - alpha) / a0;
        }

        float operator()(float x)
        {
            const float y = B0 * x + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2;
            X2 = X1;
            X1 = x;
            Y2 = Y1;
            Y1 = y;
            return y;
        }
    };

    struct Character
    {
        float Low, High; // Limits of the channel in Hz; 0 means the full range.
        float Dirt;      // Overdrive of a small amplifier.
        float Hiss;
        float Cavity;    // Resonance of a mask.
        bool Clicks;     // Key of the radio.
    };

    const Character CHARACTERS[] = {
        {90, 0, 0, 0, 0, false},                   // VOICE_CLEAN
        {130, 0, 0, 0, 0, false},                  // VOICE_DESK
        {240, 4500, 1.6f, 0.005f, 0, true},        // VOICE_FIELD
        {190, 3600, 2.2f, 0.007f, 0.38f, true},    // VOICE_MASK
        {280, 4000, 1.7f, 0.006f, 0, true},        // VOICE_RADIO
    };

    struct Noise
    {
        uint32_t State = 22222;
        float operator()()
        {
            State = State * 1664525u + 1013904223u;
            return float(int32_t(State)) / 2147483648.0f;
        }
    };

    void Band(std::vector<float>& a, float low, float high, int rate, int passes)
    {
        for (int pass = 0; pass < passes; ++pass) {
            Filter cut(true, low, rate);
            for (float& x : a) {
                x = cut(x);
            }
            if (high > 0) {
                Filter damp(false, high, rate);
                for (float& x : a) {
                    x = damp(x);
                }
            }
        }
    }

    // Mean level of the busy parts, without the low end that small speakers swallow anyway.
    float Loudness(std::vector<float> a, int rate)
    {
        Band(a, 120, 0, rate, 1);
        const size_t size = std::max(1, rate / 5);
        std::vector<float> blocks;
        for (size_t start = 0; start < a.size(); start += size) {
            const size_t end = std::min(a.size(), start + size);
            float sum = 0;
            for (size_t i = start; i < end; ++i) {
                sum += a[i] * a[i];
            }
            blocks.push_back(sum / size);
        }
        const float top = blocks.empty() ? 0 : *std::max_element(blocks.begin(), blocks.end());
        float sum = 0;
        int busy = 0;
        for (float block : blocks) {
            if (block > top * 0.01f) {
                sum += block;
                ++busy;
            }
        }
        return busy ? sqrtf(sum / busy) : 0;
    }
} // namespace

std::vector<short> Treat_Voice(const float* samples, int count, int rate, VoiceKind kind)
{
    const size_t index = size_t(kind) < sizeof(CHARACTERS) / sizeof(CHARACTERS[0]) ? kind : VOICE_CLEAN;
    const Character& character = CHARACTERS[index];
    std::vector<float> a(samples, samples + std::max(count, 0));
    float peak = 1e-6f;
    for (float x : a) {
        peak = std::max(peak, fabsf(x));
    }
    for (float& x : a) {
        x /= peak;
    }

    if (character.High > 0) {
        // Compressor, so that quiet syllables stay audible in battle.
        const float follow = 1 - expf(-2 * PI * 14 / rate);
        float power = 0;
        for (float& x : a) {
            power += (x * x - power) * follow;
            x *= powf(std::max(sqrtf(power), 0.02f) / 0.2f, -0.5f);
        }
        Band(a, character.Low, character.High, rate, 2);
        if (character.Cavity > 0) {
            const size_t delay = rate / 310;
            for (size_t i = delay; i < a.size(); ++i) {
                a[i] += a[i - delay] * character.Cavity;
            }
        }
        for (float& x : a) {
            x = tanhf(x * character.Dirt);
        }
        Noise noise;
        std::vector<float> hiss(a.size());
        for (float& x : hiss) {
            x = noise() * character.Hiss * 4;
        }
        Band(hiss, 500, 3500, rate, 1);
        for (size_t i = 0; i < a.size(); ++i) {
            a[i] += hiss[i];
        }
        if (character.Clicks) {
            for (int side = 0; side < 2; ++side) {
                std::vector<float> click(rate * (side ? 7 : 5) / 100);
                for (size_t i = 0; i < click.size(); ++i) {
                    click[i] = noise() * 0.28f * (1 - 0.8f * i / click.size());
                }
                Band(click, 900, 4200, rate, 1);
                a.insert(side ? a.end() : a.begin(), click.begin(), click.end());
            }
        }
    } else {
        Band(a, character.Low, 0, rate, 1);
    }

    const float gain = 0.178f / std::max(Loudness(a, rate), 1e-4f); // -15 dB
    std::vector<short> out(a.size());
    const size_t ramp = rate / 500; // No clicks from cut ends.
    for (size_t i = 0; i < a.size(); ++i) {
        float x = a[i] * gain;
        // Peaks above 0.6 are rounded off and never go beyond 0.92.
        const float size = fabsf(x);
        if (size > 0.6f) {
            x = copysignf(0.6f + 0.32f * tanhf((size - 0.6f) / 0.32f), x);
        }
        const size_t edge = std::min(i, a.size() - 1 - i);
        if (edge < ramp) {
            x *= float(edge) / ramp;
        }
        out[i] = short(x * 32767);
    }
    return out;
}
