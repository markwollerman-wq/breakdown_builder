// Breakdown Builder (WOLLER) - learns a track: tempo from the kicks, kicks per beat, and the timeline boxes.
#pragma once
#include "Model.h"
#include <string>
#include <vector>

namespace bb
{
struct BoxGuess { BoxType type; int start, len; };

struct Analysis
{
    bool ok = false;
    std::string error;
    double bpm = 0.0;
    double firstBeatSec = 0.0;      // where bar 1 starts in the audio
    int bars = 0;
    std::string kickMap;            // per bar: K full kick, k thin kick, . no kick, s silent
    std::vector<int> beatCodes;     // per beat: 2 full kick, 1 thin, 0 none
    std::vector<float> barLowDb;    // low end per bar, relative to the loudest kicks
    std::vector<int> hits16;        // click hits on the 16th grid per bar (rolls, fills)
    std::vector<BoxGuess> boxes;    // the timeline
    // per-bar measures of the other parts (learn the parts)
    struct BarParts
    {
        float clap = 0;        // beats 2 & 4 louder than 1 & 3, 25-110 ms after the beat (dB)
        float hatRing = 0;     // the open-hat ring on the "&" vs the other 16ths (dB)
        int hatMask = 0;       // 16 bits: steps with a hat attack
        int openStep = -1;     // where in the beat the open hat sits (1 = e, 2 = &, 3 = a), -1 = none heard
        int stackStep = -1;    // an open hat stacked on a closed hat's step (No Signal: both on the &), -1 = none
        float sub = -120;      // 30-90 Hz level (dB)
        float subOn = -120, subAnd = -120, subEA = -120;   // on the beat / on the "&" / on the e and a
        float click = -120;    // kick click level at the beats
        float hat = -120;      // 8-15 kHz level
        float total = -120;    // whole bar level
        float tonePeak = -120; // the loudest pitched peak 400 Hz - 5 kHz (dB)
        float tone = 0;        // how pitched it is (peak / median)
        float gate16 = 1;      // how much 400-2500 Hz switches on and off between the 16ths (acid fills the gaps)
        float centroid = 0;    // 200 Hz - 3 kHz centre
        int noteChanges = 0;   // bass-register note changes between the kicks
        float ladder = 0;      // sawtooth harmonic ladder strength
        int snareMask = 0;     // 16 bits: steps with a snare / clap hit (a noisy burst at 1.5-8 kHz)
        float riseTrend = 0;   // how far the pitched peak climbs over the bar (semitones): sweeps and risers
        float vocLevel = -120; // 300-3400 Hz level (dB)
        float f0conf = 0;      // how clearly pitched the 300-3400 Hz band is (a voice: 0.45+)
        float f0move = 0;      // how much that pitch moves between frames (semitones)
        float vocFlux = 0;     // how much its spectrum changes (syllables)
    };
    std::vector<BarParts> parts;
    std::vector<std::pair<int, int>> acid;   // detected acid sections (bars, 0-based, inclusive)
    std::vector<bool> vocalBar;              // per bar: a vocal (filled in by applyLearnedParts, which knows the boxes)
    // hits transcribed from the full mix (for replicating breakdowns): beats from the start of bar 1
    struct Hit { int part; double beat; int vel; double len; int note; };   // part: HitPart
    std::vector<Hit> hits;
    std::vector<std::pair<int, int>> risers;  // bars (0-based, inclusive) where a riser climbs
    double hitOffset = 0;                     // where the hits' attacks sit against the beat grid (beats)
    std::vector<bool> topKick;                // per beat: a top kick (the drop kick's click and body, no low end)
    bool kickTopLayer = false;                // the drop kick is the top kick with a sub layered under it
    double firstSoundSec = -1, firstKickSec = -1;   // the first sound after any noise lead-in; the first kick
    double noiseFromSec = -1;                 // a noise swell before the first kick (from here), -1 = none
    double tailSec = 0;                       // audio after the last bar (reverb, noise)
    std::vector<int> unsure;
    std::vector<bool> snareSure;              // per bar: the snare roll read from parts stands out (else it isn't copied)                  // per bar: parts heard but not confidently (clap 1, snare 2, toms 4)
    std::vector<int> bassBar;                 // per bar: which of the e (1), & (2), a (4) the bass plays; 7 = rolling 16ths, 0 = none heard
    // the screech band every 16th: its pitch (MIDI, -1 none), how clearly pitched, level (dB), a new attack
    std::vector<int> scrPitch;
    std::vector<float> scrProm, scrLvl;
    std::vector<bool> scrAttack;
    int key = -1;                   // detected from the low end of the drops: 0 = C .. 11 = B, -1 = not found
    int scale = 0;                  // 0 minor, 1 major
};

// the key from the low end (bass root) and the thirds above it; frames only from the given time ranges (seconds)
void detectKey (const std::vector<float>& mono, double sr, const std::vector<std::pair<double, double>>& ranges, int& key, int& scale);
// the other parts, bar by bar (fills A.parts and A.acid)
void analyseParts (const std::vector<float>& mono, double sr, Analysis& A);

// mono audio. knownBpm > 0 skips the tempo search (learning live from Ableton).
Analysis analyseTrack (const std::vector<float>& mono, double sr, double knownBpm = 0.0);

// one character per bar (see Shape in Model.h), from a reference breakdown clip
Shape learnShape (const std::vector<float>& mono, double sr, double knownBpm, const std::string& name);

// turns an analysis into a song (boxes, kick map, tempo)
void songFromAnalysis (Song&, const Analysis&);
void applyLearnedParts (Song&, const Analysis&);   // sets each box up from what was heard (called by songFromAnalysis)
} // namespace bb
