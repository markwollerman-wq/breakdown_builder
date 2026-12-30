#pragma once
#include "Model.h"
#include <string>

namespace bb
{
// a lane's card: what it's for, what sound to load, an Ableton stock device chain with settings, routing, and
// what was learned from your track (key, tempo-synced times, top-kick high-pass, a filter opening). Plain text.
std::string laneCard (const Song&, int boxIndex, int lane);
}
