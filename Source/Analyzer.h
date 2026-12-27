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
    int key = -1;                   // detected from the low end of the drops: 0 = C .. 11 = B, -1 = not found
    int scale = 0;                  // 0 minor, 1 major
};

// the key from the low end (bass root) and the thirds above it; frames only from the given time ranges (seconds)
void detectKey (const std::vector<float>& mono, double sr, const std::vector<std::pair<double, double>>& ranges, int& key, int& scale);

// mono audio. knownBpm > 0 skips the tempo search (learning live from Ableton).
Analysis analyseTrack (const std::vector<float>& mono, double sr, double knownBpm = 0.0);

// one character per bar (see Shape in Model.h), from a reference breakdown clip
Shape learnShape (const std::vector<float>& mono, double sr, double knownBpm, const std::string& name);

// turns an analysis into a song (boxes, kick map, tempo)
void songFromAnalysis (Song&, const Analysis&);
} // namespace bb
