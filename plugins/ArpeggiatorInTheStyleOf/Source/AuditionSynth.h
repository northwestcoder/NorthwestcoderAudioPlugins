#pragma once

#include <array>
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace arpstyle
{

// Lightweight warm electric-piano / felt-piano audition voice bank.
// Only used when the host provides an audio output bus (i.e., Standalone app).
// In Logic Pro's AU MIDI FX slot (0 audio channels), this uses zero CPU.
class AuditionSynth
{
public:
    static constexpr int kMaxVoices = 16;

    void prepare (double newSampleRate) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        for (auto& v : voices)
            v.reset();
    }

    void allNotesOff() noexcept
    {
        for (auto& v : voices)
            if (v.active)
                v.releasing = true;
    }

    void noteOn (int midiNote, int velocity) noexcept
    {
        Voice* chosen = nullptr;
        float lowestEnv = 999.0f;

        for (auto& v : voices)
        {
            if (! v.active)
            {
                chosen = &v;
                break;
            }
            if (v.midiNote == midiNote)
            {
                chosen = &v;
                break;
            }
            if (v.env < lowestEnv)
            {
                lowestEnv = v.env;
                chosen = &v;
            }
        }

        if (chosen == nullptr)
            return;

        const double freq = 440.0 * std::pow (2.0, (static_cast<double> (midiNote) - 69.0) / 12.0);
        chosen->active = true;
        chosen->releasing = false;
        chosen->midiNote = midiNote;
        chosen->velGain = juce::jlimit (0.05f, 1.0f, static_cast<float> (velocity) / 127.0f);
        chosen->phaseInc = freq / sampleRate;
        chosen->phase = 0.0;
        chosen->env = 0.001f;
        chosen->tineEnv = 1.0f;
    }

    void noteOff (int midiNote) noexcept
    {
        for (auto& v : voices)
            if (v.active && v.midiNote == midiNote)
                v.releasing = true;
    }

    void renderSample (float& outSample) noexcept
    {
        float sum = 0.0f;
        const float releaseRate = static_cast<float> (std::exp (-1.0 / (0.14 * sampleRate)));
        const float decayRate   = static_cast<float> (std::exp (-1.0 / (0.95 * sampleRate)));
        const float tineDecay   = static_cast<float> (std::exp (-1.0 / (0.045 * sampleRate)));

        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            if (v.releasing)
            {
                v.env *= releaseRate;
                if (v.env < 0.0005f)
                {
                    v.active = false;
                    v.env = 0.0f;
                    continue;
                }
            }
            else
            {
                // Fast warm attack + natural Rhodes decay
                v.env += (1.0f - v.env) * 0.04f;
                v.velGain *= decayRate;
            }

            v.tineEnv *= tineDecay;

            const double twoPi = 6.283185307179586;
            const double p = v.phase * twoPi;
            const float fundamental = std::sin (static_cast<float> (p));
            const float secondHarm  = 0.24f * std::sin (static_cast<float> (p * 2.0));
            const float tineBell    = 0.16f * v.tineEnv * std::sin (static_cast<float> (p * 5.0));

            sum += (fundamental + secondHarm + tineBell) * v.env * v.velGain;

            v.phase += v.phaseInc;
            if (v.phase >= 1.0)
                v.phase -= 1.0;
        }

        // Gentle soft limiter
        outSample = std::tanh (sum * 0.24f);
    }

private:
    struct Voice
    {
        bool active = false;
        bool releasing = false;
        int midiNote = 60;
        double phase = 0.0;
        double phaseInc = 0.0;
        float env = 0.0f;
        float tineEnv = 0.0f;
        float velGain = 0.0f;

        void reset() noexcept
        {
            active = false;
            releasing = false;
            env = 0.0f;
            tineEnv = 0.0f;
            velGain = 0.0f;
            phase = 0.0;
        }
    };

    double sampleRate = 44100.0;
    std::array<Voice, kMaxVoices> voices {};
};

} // namespace arpstyle
