// Breakdown Builder (WOLLER) - the song model: boxes, their settings, lanes and editing. Plain C++ (no JUCE).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace bb
{
// ---------------------------------------------------------------- random numbers (deterministic per seed)
struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) { next(); next(); }
    uint64_t next()
    {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double uni() { return (double) (next() >> 11) / 9007199254740992.0; }
    int range (int lo, int hi) { return lo + (int) (uni() * (hi - lo + 1)); }   // inclusive
    bool chance (double p) { return uni() < p; }
    template <typename T> const T& pick (const std::vector<T>& v) { return v[(size_t) range (0, (int) v.size() - 1)]; }
};
inline uint32_t mix32 (uint32_t a, uint32_t b) { uint64_t z = ((uint64_t) a << 32) ^ b; Rng r (z); return (uint32_t) r.next(); }

// ---------------------------------------------------------------- box types
enum class BoxType { IntroHalf, IntroFull, Drop, SmallMini, Mini, Filler, Full, Outro, Empty, MixCheck };
inline bool isBreak (BoxType t) { return t == BoxType::IntroHalf || t == BoxType::SmallMini || t == BoxType::Mini || t == BoxType::Filler || t == BoxType::Full; }
inline bool isDropType (BoxType t) { return t == BoxType::IntroFull || t == BoxType::Drop || t == BoxType::Outro || t == BoxType::MixCheck; }
const char* typeName (BoxType);
const char* typeId (BoxType);
BoxType typeFromId (const std::string&);
BoxType breakTypeForLength (int bars);   // 1-3 Small mini, 4-6 Mini, 7-12 Filler, 13+ Full

// ---------------------------------------------------------------- sound roles and lanes
enum class Role { Kick, KickThin, Snare, Clap, Toms, ClosedHat, OpenHat, Ride, GhostSnare, Rim, Shaker, Conga, Cowbell,
                  Tambourine, MetalHit, Crash, Impact, Stab, Riser, RevCrash, Downlifter,
                  KickSecondary, KickThird, KickRolling, Bass, MidBass, HardcoreStab, ScreechRiser, Rumble, Acid, Vocal, VocalChop, KickTop, BassPunchy, Noise, Count };   // Bass = Bass Full, MidBass = Bass Wide
inline bool isKickRole (Role r) { return r == Role::Kick || r == Role::KickSecondary || r == Role::KickThird || r == Role::KickRolling; }
inline bool isBassRole (Role r) { return r == Role::Bass || r == Role::MidBass || r == Role::BassPunchy; }
inline bool isMarkerRole (Role r) { return r == Role::Crash || r == Role::Impact || r == Role::Toms || r == Role::Riser || r == Role::RevCrash || r == Role::Downlifter; }
// lanes the Dice lanes switch can bring in or leave out (not the backbone: kicks, bass, closed hat, clap; not the markers)
inline bool isDiceOptional (Role r) { return ! isKickRole (r) && ! isBassRole (r) && ! isMarkerRole (r) && r != Role::ClosedHat && r != Role::Clap && r != Role::KickThin && r != Role::ScreechRiser && r != Role::Rumble && r != Role::Acid && r != Role::Vocal && r != Role::VocalChop && r != Role::KickTop && r != Role::Noise; }
const char* roleName (Role);
const char* roleId (Role);
Role roleFromId (const std::string&);

// breakdown lanes are fixed
enum BreakLane { BK_Kick = 0, BK_KickThin, BK_Snare, BK_Clap, BK_Toms, BK_CHat, BK_OHat, BK_Crash, BK_Riser, BK_RevCrash, BK_Down, BK_KickTop, kNumBreakLanes };   // BK_KickTop last: older sets keep their lane numbers
Role breakLaneRole (int lane);
const char* breakLaneName (int lane);

// drop lanes are editable in the lane manager
struct DropLane
{
    int uid = 0;
    std::string name;
    Role role = Role::ClosedHat;
    int note = 60;          // C3: plays a Simpler at the sample's own pitch
    bool enabled = true;
    bool followsKey = false;   // the note is the song key's root in keyOctave (Bass G1, Mid Bass G2, Screech G3 in G)
    int keyOctave = 3;
};
// song key: 0 = C .. 11 = B; scales: 0 minor, 1 major, 2 phrygian
const std::vector<int>& scaleSteps (int scale);
int keyNote (int key, int octave);              // Ableton naming: C3 = 60
int snapToScale (int semis, int scale);         // an interval from the root, moved to the nearest note of the scale (octaves and fifths stay)
std::string keyName (int key, int scale);
std::vector<DropLane> defaultDropLanes();
void ensureKickLanes (std::vector<DropLane>&);   // adds Kick Secondary / Third / Rolling to lanes saved before v1.3
constexpr int kBaseNote = 60;

struct Note
{
    int lane = 0;           // breakdown: BreakLane; drop: index into Song::dropLanes
    double beat = 0.0;      // from the start of the box (or the song, for whole-song exports)
    double len = 0.25;
    int note = kBaseNote;
    int vel = 100;
};

// ---------------------------------------------------------------- settings per box type
enum class ParamType { Knob, Choice };
struct ParamDef
{
    std::string key, label;
    ParamType type;
    double minV, maxV, def;
    std::vector<std::string> choices;
    std::string suffix;
};
const std::vector<ParamDef>& paramsFor (BoxType);
bool hasParam (BoxType, const std::string& key);
const ParamDef* findParam (BoxType, const std::string& key);

// ---------------------------------------------------------------- a box on the timeline
// one lane's own settings inside a box (the lane panel); missing or default = follow the box
struct LaneSet
{
    int energy = -1;       // drops: own energy 0..100, -1 = follow the box
    int variation = -1;    // own variation 0..100, -1 = follow the box
    int density = 100;     // 50..150: thin out the weaker hits / add ghost 16ths
    int level = 100;       // 50..150 velocity scale
    int pitch = 0;         // -12..+12 semitones
    int entry = 0;         // drops: 0 = auto, n = comes in at bar n of the box
    int rate = 0;          // 0 standard, 1 = 1/4, 2 = 8ths off-beat, 3 = 1/8, 4 = 1/16, 5 = 1/32
    uint32_t seed = 0;     // lane dice (0 = the box's own pattern)
    std::vector<uint32_t> hist;
    int histPos = 0;
    // velocity shape: 0 Humanised (as generated), 1 Flat, 2 Wavy, 3 Ramp Up, 4 Ramp Down, 5 Accent Pattern, 6 Alternate
    int velShape = 0;
    int velRate = 2;       // Wavy: 0 = 1 beat, 1 = 1/2 bar, 2 = 1 bar, 3 = 2 bars, 4 = 4 bars, 5 = 8 bars
    int velDepth = 30;     // Wavy / Ramp: how far it dips (%)
    int velWave = 0;       // Wavy: 0 sine, 1 triangle, 2 saw, 3 random smooth
    int velPhase = 0;      // Wavy: where it starts (0-100 % of a cycle)
    int velHum = 10;       // a little random on top (%), not on Flat
    std::vector<int> accent;   // Accent Pattern: 16 or 32 steps (16ths), 0-100 %
    int altSoft = 75;      // Alternate: the soft level (%)
    int altEvery = 0;      // Alternate: 0 every hit, 1 16th, 2 8th, 3 beat, 4 bar
    bool altSoftFirst = false;
    bool velDefault() const { return velShape == 0; }
    bool isDefault() const { return energy < 0 && variation < 0 && density == 100 && level == 100 && pitch == 0 && entry == 0 && seed == 0 && rate == 0 && velDefault(); }
};
void laneDiceNew (LaneSet&, uint32_t salt);
bool laneDiceBack (LaneSet&);
bool laneDiceForward (LaneSet&);

struct Box
{
    int uid = 0;
    BoxType type = BoxType::Drop;
    int start = 0;          // bar index (0 = bar 1)
    int len = 8;            // bars
    bool pinned = false;    // type chosen by hand: it no longer follows the length
    std::map<std::string, double> s;   // settings (missing = default)
    uint32_t seed = 1;
    std::vector<uint32_t> hist;        // dice history
    int histPos = 0;
    std::set<int> muted;               // lanes muted in this box
    std::set<int> include;             // lanes ticked IN (drops: by uid; breakdowns: 1000 + uid): they play in this box whatever the energy or tier
    std::set<int> notIncluded;         // breakdowns: lanes that are IN by default here (Hardcore Stabs in minis) but were unticked
    std::set<int> standard;            // drop lanes (by uid) playing their standard groove: the dice leaves them alone
    std::map<int, std::vector<Note>> locked;   // lanes locked: their notes are kept as they are
    std::map<int, LaneSet> laneSets;   // lane panel settings (drop lanes by uid, breakdown lanes by index)
    std::map<int, int> userPat;        // your own pattern on a lane (key as laneSets) -> index in Song::patterns
    // REPAIR: hits added and taken out (lane = the row in this box), on top of what the box plays; empty = not repaired
    std::vector<Note> repAdd, repDel;
    int repMode = 0;                   // 0 not repaired, 1 fill gaps, 2 straighten
    // GROOVE LOCK: on top of REPAIR (its own undo)
    std::vector<Note> lockAdd, lockDel;
    bool lockOn = false;

    double get (const std::string& key) const;
    int geti (const std::string& key) const { return (int) std::lround (get (key)); }
    void set (const std::string& key, double v);
    std::string choiceName (const std::string& key) const;
    int end() const { return start + len; }
};

// a breakdown shape learned from a reference clip: one character per bar
//   K full kick   k thin kick   . breathe   s silent   R roll   F fill   P pickups
struct Shape
{
    std::string name;
    std::string bars;
};

enum class Mode { None, Learn, File, Scratch };

struct Song
{
    Mode mode = Mode::None;
    double bpm = 150.0;
    int bars = 0;                      // total length
    int songStartBar = 1;              // the Ableton bar where song bar 1 sits
    std::vector<Box> boxes;            // in order, back to back
    std::vector<DropLane> dropLanes = defaultDropLanes();
    std::string kickMap;               // learned: one char per bar (K full, k thin, . none, s silent)
    std::string kickBeats;             // learned: one char per beat ('2' full kick, '1' thin, '0' none)
    // learned: what the track plays in each bar (transcribed from the audio), for replicating breakdowns
    struct LearnedBar
    {
        uint16_t snare = 0;   // 16ths with a snare / clap hit
        uint16_t hat = 0;     // 16ths with a closed-hat hit
        bool open = false;    // an open hat (on openStep of every beat)
        uint8_t openStep = 2; // 1 = e, 2 = &, 3 = a
        bool stacked = false; // the open hat is stacked on a closed hat (both play that step)
        bool riser = false;   // a sweep / riser
        bool gap = false;     // the drums pause
        bool vocal = false;   // a vocal
        bool thin = false;    // quiet low kicks on every beat (a bar heard as no kick)
    };
    std::vector<LearnedBar> learned;
    // learned: single hits transcribed from the track (claps, snares, toms, hardcore stabs, the screech riser's notes)
    enum HitPart : uint8_t { HitClap = 0, HitSnare, HitTom, HitStab, HitScreech, HitParts };
    struct LearnedHit { uint8_t part = 0; float beat = 0; uint8_t vel = 100; float len = 0.25f; uint8_t note = 60; };   // beat: from the start of the song
    std::vector<LearnedHit> learnedHits;
    std::string topBeats;              // learned: per beat '1' = a top kick (the kick's click and body, no low end)
    bool kickTopLayer = false;         // learned: the drop kick is that top kick with a sub under it (layer Kick Top in the drops)
    std::vector<std::pair<int, int>> filterOpens;
    std::string bassBars;
    std::string unsureBars;            // learned: per bar '0' + parts heard but not confidently (clap 1, snare 2, toms 4)
    // lead-in and tail: from scratch 1/2 bar each (the Noise lane swells in and fades out); learned from the file
    double leadInBeats = 2.0, tailBeats = 2.0;
    double fileLeadSec = 0;            // learned: where bar 1 sits in the file (the MIDI lines up with the file)
    double firstSoundSec = -1, firstKickSec = -1;   // learned: the first sound after the noise, the first kick
    double noiseFromBeat = -1, noiseToBeat = -1;    // learned: the noise swell into the first kick (song beats), -1 = none
    bool alignToFile = false;          // learned tracks: the dragged MIDI includes the file's lead-in (off: on the grid, for a clip warped with 1.1.1 on the first downbeat)              // learned: per bar '0' + which of the e (1), & (2), a (4) the bass plays ('7' rolling 16ths, '0' none heard)   // learned: bars (0-based) where a dark, low-passed stretch opens up (from, to)
    // your own patterns, loaded from MIDI files (kept with the set)
    struct UserPattern
    {
        std::string name;
        int bars = 1;               // 1, 2, 4 or 8 bars: loops in step with the phrases
        int baseNote = 60;          // the lowest note: on key lanes it stands for the key's root
        int humanise = 0;           // 0 off (as written), 1 velocity, 2 velocity + timing
        std::vector<Note> notes;    // beats within the pattern
    };
    std::vector<UserPattern> patterns;
    std::vector<Shape> shapes;
    int nextUid = 1;
    int key = 0;                       // 0 = C .. 11 = B
    int scale = 0;                     // 0 minor, 1 major, 2 phrygian
    bool keyDetected = false;

    bool scratch() const { return mode == Mode::Scratch; }
    int indexOfUid (int uid) const;
    int boxAtBar (int bar) const;
};
void applyKey (Song&);   // sets the note of every key-following lane from the song key

// ---------------------------------------------------------------- editing (keeps boxes back to back)
void normalise (Song&);                                 // fixes starts, merges empty gaps, auto types, song length
void autoType (Box&);                                   // break types follow length unless pinned
int addBox (Song&, BoxType, int len, int atIndex = -1); // returns index
bool fillEmpty (Song&, int index, BoxType);             // turn an empty gap into a box
void resizeBox (Song&, int index, int newStart, int newEnd);
void removeBox (Song&, int index);
void moveBox (Song&, int from, int to);                 // scratch only: reorder
int duplicateBox (Song&, int index);
bool splitBox (Song&, int index, int atBar);
bool mergeWithNext (Song&, int index);
void setType (Song&, int index, BoxType);
void applyTemplate (Song&, const std::string& name);
int mixCheckIndex (const Song&);                        // -1 if there is none
int addMixCheck (Song&, int len = 8);                   // after the outro (past the end of a learned track)
const std::vector<std::string>& templateNames();

// dice
void diceNew (Box&);
bool diceBack (Box&);
bool diceForward (Box&);
void initSeed (Box&, uint32_t seed);
} // namespace bb
