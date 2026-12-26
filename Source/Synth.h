// Breakdown Builder (WOLLER) - built-in drum sounds and the preview player. Plain C++ (no JUCE).
#pragma once
#include "Model.h"
#include <array>
#include <memory>
#include <vector>

namespace bb
{
struct Sample
{
    std::vector<float> l, r;
    int size() const { return (int) l.size(); }
};
using SampleRef = std::shared_ptr<const Sample>;

// synthesises one built-in sound per role at the given sample rate
class Sounds
{
public:
    void build (double sr, double bpm, double revCrashBeats);
    SampleRef get (Role) const;
    SampleRef sweep (Role, int lengthSamples) const;   // risers and downlifters fit the note length
    double sampleRate() const { return sr; }
private:
    double sr = 48000.0;
    std::array<SampleRef, (size_t) Role::Count> s {};
};

// a small polyphonic sample player with closed/open hat choke
class Player
{
public:
    struct Voice
    {
        SampleRef smp;
        double pos = 0.0, rate = 1.0;
        float gain = 0.0f, fade = 1.0f;
        int delay = 0, group = 0;
        bool active = false, choking = false;
    };
    void trigger (SampleRef, double rate, float gain, int delaySamples, int chokeGroup, bool chokesGroup);
    void render (float* l, float* r, int n);   // adds into l and r
    void allOff();
    int activeVoices() const;
private:
    std::array<Voice, 96> v {};
};
} // namespace bb
