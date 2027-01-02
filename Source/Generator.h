// Breakdown Builder (WOLLER) - turns boxes into MIDI notes. Plain C++ (no JUCE).
#pragma once
#include "Model.h"

namespace bb
{
struct GenOptions
{
    double revCrashBeats = 4.0;   // length of the reverse crash sample, so it ends exactly on the drop
    bool noRepair = false;        // the box as generated, without its REPAIR
    bool noLock = false;          // ... without its GROOVE LOCK
};

// notes for one box, from its start (locks and mutes applied). Breakdowns use BreakLane lanes,
// drop-type boxes use indexes into song.dropLanes.
std::vector<Note> generateBox (const Song&, int index, const GenOptions& = {});

// energy 0..1 of a drop-type box (auto: builds to the main drop, outro lighter)
double boxEnergy (const Song&, int index);
int mainDropStart (const Song&);   // bar where the main drop starts, -1 if none

// what a Full breakdown will do: "write", "follow" or "shape"
std::string fullMode (const Song&, int index);
std::string fullLayout (const Song&, int index, const GenOptions& = {});   // per-bar plan (for the UI)

// whole song: drops only (Intro Full, drops, outro in scratch mode), from bar 1
std::vector<Note> wholeSongDrops (const Song&, const GenOptions& = {});
// every breakdown (and Intro Half) at its place in the song
std::vector<Note> wholeSongBreaks (const Song&, const GenOptions& = {});

// lane locking: keep a lane's current notes in a box
void lockLane (Song&, int boxIndex, int lane, const GenOptions& = {});
void unlockLane (Song&, int boxIndex, int lane);
bool isLaneLocked (const Song&, int boxIndex, int lane);
bool isLaneMuted (const Song&, int boxIndex, int lane);
void setLaneMuted (Song&, int boxIndex, int lane, bool muted);
// standard grooves for drop lanes (clap on 2 and 4 and so on): the dice leaves them alone
bool isLaneStandard (const Song&, int boxIndex, int lane);
bool isLaneIncluded (const Song&, int boxIndex, int lane);
// a drop box's notes on this lane go on the Kick Thin track (an outro's kick with the low end gone)
constexpr int kDropKickThin = 999;
// breakdowns list every lane: 0..kNumBreakLanes-1 are the breakdown engine's own lanes, kNumBreakLanes + i is drop lane i
// (only the drop lanes the engine doesn't cover: not the kicks, snare, clap, toms, hats, crash)
int numBreakRows (const Song&);
bool isExtraBreakLane (const Song&, int lane);
Role breakRowRole (const Song&, int lane);
std::string breakRowName (const Song&, int lane);
std::vector<int> breakRowOrder (const Song&);            // the order shown, matching the tracks in Ableton
bool defaultBreakIn (Role, BoxType);                      // IN by default (Hardcore Stabs in minis)
void setBreakLaneIncludedEverywhere (Song&, int lane, bool on);
// the lane panel: one lane's own settings in a box
const LaneSet* laneSetFor (const Song&, int boxIndex, int lane);   // nullptr = follows the box
LaneSet& editLaneSet (Song&, int boxIndex, int lane);
void resetLaneSet (Song&, int boxIndex, int lane);
int applyLaneSetEverywhere (Song&, int boxIndex, int lane);   // copies the settings (not the dice) to every drop, or every breakdown; returns boxes changed
void tidyLaneSets (Box&);                                      // drops entries back at default
void setLaneIncluded (Song&, int boxIndex, int lane, bool on);
void setLaneIncludedEverywhere (Song&, int lane, bool on);   // every drop box (not the mix check: it plays everything)
// which optional lanes play in a drop box (the Dice lanes switch); empty set = the switch is off
std::set<int> diceLaneChoice (const Song&, const Box&, double energy);   // drop lane indexes
// which kick a breakdown's kicks belong to: the kick of the drop that comes next (Kick, KickSecondary or KickThird)
Role breakKickRole (const Song&, int boxIndex);
// the rolling hits between the beats, in 16ths: 0 all 16ths between, 1 classic, 2 gallop, 3 off-beat
std::vector<std::pair<int, int>> rollingSteps (int pattern);   // (16th step, velocity)
void setLaneStandard (Song&, int boxIndex, int lane, bool on);
void setLaneStandardEverywhere (Song&, int lane, bool on);   // every drop-type box
// your own patterns: the engine decides where the lane plays, your pattern is what it plays there (fills stay)
Song::UserPattern makeUserPattern (const std::string& name, std::vector<Note> notes, double clipBeats);   // notes in beats; clipBeats = the clip's length (0 = unknown)
int patternHumaniseDefault (const std::vector<Note>&);       // 1 velocity (all notes alike, on the grid), 0 off (already humanised)
int addUserPattern (Song&, const Song::UserPattern&);       // returns its index (the same pattern loaded again is reused)
// scope: 0 this box, 1 all drops, 2 all breakdowns, 3 drops and breakdowns; patIndex -1 = back to generated. Returns boxes changed
int setUserPattern (Song&, int boxIndex, int lane, int patIndex, int scope);
int userPatternFor (const Song&, int boxIndex, int lane);   // -1 = generated
std::vector<Note> applyUserPatternTo (std::vector<Note>, const Song&, int boxIndex, int lane, int pat);   // for tests: one lane's notes swapped for a pattern (no fills)
bool userPatternAllowed (const Song&, int boxIndex, int lane);
// REPAIR: fills in hits a lane's pattern says are missing and takes out hits that don't fit (phrase-end fills stay),
// or with straighten every bar plays the main pattern. Stored on the box (repAdd / repDel). Returns the changes
int repairBox (Song&, int index, bool straighten = false);
void undoRepair (Song&, int index);
// GROOVE LOCK: every 8-bar section one groove all lanes follow (on top of REPAIR, its own undo). Returns the changes
int grooveLockBox (Song&, int index);
void undoGrooveLock (Song&, int index);
bool laneHeardUnsure (const Song&, int index, int lane);   // heard in this learned breakdown, but not confidently
double waveValue (int shape, double phase, uint32_t seed);  // velocity Wavy: 0..1
const std::vector<std::pair<std::string, std::vector<int>>>& accentPresets();   // drop lanes in drop boxes; IN lanes in breakdowns (not the engine's own)
} // namespace bb
