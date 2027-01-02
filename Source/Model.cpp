// Breakdown Builder (WOLLER) - song model and editing.
#include "Model.h"

namespace bb
{
// ================================================================ names
const char* typeName (BoxType t)
{
    switch (t)
    {
        case BoxType::IntroHalf: return "Intro Half";
        case BoxType::IntroFull: return "Intro Full";
        case BoxType::Drop:      return "Drop";
        case BoxType::SmallMini: return "Small Mini";
        case BoxType::Mini:      return "Mini";
        case BoxType::Filler:    return "Filler";
        case BoxType::Full:      return "Full Breakdown";
        case BoxType::Outro:     return "Outro";
        case BoxType::Empty:     return "Empty";
        case BoxType::MixCheck:  return "Mix Check";
    }
    return "?";
}

const char* typeId (BoxType t)
{
    switch (t)
    {
        case BoxType::IntroHalf: return "introhalf";
        case BoxType::IntroFull: return "introfull";
        case BoxType::Drop:      return "drop";
        case BoxType::SmallMini: return "smallmini";
        case BoxType::Mini:      return "mini";
        case BoxType::Filler:    return "filler";
        case BoxType::Full:      return "full";
        case BoxType::Outro:     return "outro";
        case BoxType::Empty:     return "empty";
        case BoxType::MixCheck:  return "mixcheck";
    }
    return "empty";
}

BoxType typeFromId (const std::string& s)
{
    for (auto t : { BoxType::IntroHalf, BoxType::IntroFull, BoxType::Drop, BoxType::SmallMini, BoxType::Mini, BoxType::Filler, BoxType::Full, BoxType::Outro, BoxType::MixCheck })
        if (s == typeId (t)) return t;
    return BoxType::Empty;
}

BoxType breakTypeForLength (int bars)
{
    if (bars <= 3) return BoxType::SmallMini;
    if (bars <= 6) return BoxType::Mini;
    if (bars <= 12) return BoxType::Filler;
    return BoxType::Full;
}

static const char* kRoleNames[(int) Role::Count] = { "Kick", "Kick Thin", "Snare", "Clap", "Toms", "Closed Hat", "Open Hat", "Ride", "Ghost Snare", "Rim",
                                                     "Shaker", "Conga/Bongo", "Cowbell", "Tambourine", "Metal Hit", "Crash", "Impact", "Screech Stab",
                                                     "Riser", "Reverse Crash", "Downlifter", "Kick Secondary", "Kick Third", "Rolling Kicks", "Bass Full", "Bass Wide", "Hardcore Stabs", "Screech Riser", "Rumble", "Acid", "Vocal", "Vocal Chop", "Kick Top", "Bass Punchy", "Noise" };
static const char* kRoleIds[(int) Role::Count] = { "kick", "kickthin", "snare", "clap", "toms", "chat", "ohat", "ride", "ghost", "rim", "shaker", "conga",
                                                   "cowbell", "tamb", "metal", "crash", "impact", "stab", "riser", "revcrash", "down", "kick2", "kick3", "kickroll", "bass", "midbass", "hcstab", "scrriser", "rumble", "acid", "vocal", "vocalchop", "kicktop", "basspunchy", "noise" };
const char* roleName (Role r) { return kRoleNames[std::clamp ((int) r, 0, (int) Role::Count - 1)]; }
const char* roleId (Role r) { return kRoleIds[std::clamp ((int) r, 0, (int) Role::Count - 1)]; }
Role roleFromId (const std::string& s)
{
    for (int i = 0; i < (int) Role::Count; ++i)
        if (s == kRoleIds[i]) return (Role) i;
    return Role::ClosedHat;
}

Role breakLaneRole (int lane)
{
    static const Role r[kNumBreakLanes] = { Role::Kick, Role::KickThin, Role::Snare, Role::Clap, Role::Toms, Role::ClosedHat, Role::OpenHat,
                                           Role::Crash, Role::Riser, Role::RevCrash, Role::Downlifter, Role::KickTop };
    return r[std::clamp (lane, 0, kNumBreakLanes - 1)];
}
const char* breakLaneName (int lane) { return roleName (breakLaneRole (lane)); }

std::vector<DropLane> defaultDropLanes()
{
    std::vector<DropLane> v;
    int uid = 1;
    for (Role r : { Role::Kick, Role::ClosedHat, Role::OpenHat, Role::Ride, Role::Clap, Role::Snare, Role::GhostSnare, Role::Rim, Role::Shaker,
                    Role::Conga, Role::Cowbell, Role::Tambourine, Role::MetalHit, Role::Toms, Role::Crash, Role::Impact, Role::Stab })
    {
        DropLane l;
        l.uid = uid++;
        l.name = r == Role::Kick ? "Kick Primary" : roleName (r);
        l.role = r;
        if (r == Role::Stab) { l.followsKey = true; l.keyOctave = 3; }   // Screech Stab: the root in octave 3 (G3 in G)
        v.push_back (l);
    }
    ensureKickLanes (v);
    return v;
}

const std::vector<int>& scaleSteps (int scale)
{
    static const std::vector<int> minor { 0, 2, 3, 5, 7, 8, 10 }, major { 0, 2, 4, 5, 7, 9, 11 }, phrygian { 0, 1, 3, 5, 7, 8, 10 };
    return scale == 1 ? major : scale == 2 ? phrygian : minor;
}

int keyNote (int key, int octave) { return std::clamp (12 * (octave + 2) + ((key % 12) + 12) % 12, 0, 127); }

int snapToScale (int semis, int scale)
{
    const int oct = (int) std::floor (semis / 12.0);
    const int pc = semis - oct * 12;
    int best = 0, bestD = 99;
    for (int st : scaleSteps (scale))
        for (int cand : { st, st + 12 })
        {
            const int d = std::abs (cand - pc);
            if (d < bestD || (d == bestD && cand < best)) { bestD = d; best = cand; }
        }
    return oct * 12 + best;
}

std::string keyName (int key, int scale)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* s[3] = { "minor", "major", "phrygian" };
    return std::string (n[((key % 12) + 12) % 12]) + " " + s[std::clamp (scale, 0, 2)];
}

void applyKey (Song& song)
{
    for (auto& l : song.dropLanes) if (l.followsKey) l.note = keyNote (song.key, l.keyOctave);
}

void ensureKickLanes (std::vector<DropLane>& v)
{
    // Kick Primary, Kick Secondary, Kick Third, Rolling Kicks sit together at the top
    int maxUid = 0, kickAt = -1;
    for (size_t i = 0; i < v.size(); ++i)
    {
        maxUid = std::max (maxUid, v[i].uid);
        if (v[i].role == Role::Kick && kickAt < 0) kickAt = (int) i;
        if (v[i].role == Role::Kick && v[i].name == "Kick") v[i].name = "Kick Primary";
    }
    if (kickAt < 0)
    {
        DropLane k;
        k.uid = ++maxUid; k.name = "Kick Primary"; k.role = Role::Kick;
        v.insert (v.begin(), k);
        kickAt = 0;
    }
    // each missing lane goes right after the last lane that comes before it in this order
    static const Role order[] = { Role::Kick, Role::KickSecondary, Role::KickThird, Role::KickRolling, Role::KickTop, Role::HardcoreStab, Role::Bass, Role::MidBass, Role::BassPunchy, Role::Rumble };   // Kick Top: the kick's top layer, right after the kicks
    for (int k = 1; k < (int) (sizeof (order) / sizeof (order[0])); ++k)
    {
        const Role r = order[k];
        bool has = false;
        for (auto& l : v) has = has || l.role == r;
        if (has) continue;
        int at = kickAt + 1;
        for (int i = 0; i < (int) v.size(); ++i)
            for (int j = 0; j < k; ++j) if (v[(size_t) i].role == order[j]) at = std::max (at, i + 1);
        DropLane l;
        l.uid = ++maxUid; l.name = roleName (r); l.role = r;
        if (r == Role::Bass) { l.note = 36; l.followsKey = true; l.keyOctave = 1; }      // the key's root in octave 1 (G1 in G)
        if (r == Role::MidBass) { l.note = 48; l.followsKey = true; l.keyOctave = 2; }   // octave 2
        if (r == Role::BassPunchy) { l.note = 36; l.followsKey = true; l.keyOctave = 1; }   // with Bass Full
        if (r == Role::Rumble) { l.note = 36; l.followsKey = true; l.keyOctave = 1; }    // rumble triggers on the root, octave 1
        v.insert (v.begin() + std::min (at, (int) v.size()), l);
    }
    bool hasRiser = false;
    int stabAt = -1;
    for (int i = 0; i < (int) v.size(); ++i) { hasRiser = hasRiser || v[(size_t) i].role == Role::ScreechRiser; if (v[(size_t) i].role == Role::Stab) stabAt = i; }
    if (! hasRiser)
    {
        DropLane l;
        for (auto& x : v) maxUid = std::max (maxUid, x.uid);
        l.uid = ++maxUid; l.name = roleName (Role::ScreechRiser); l.role = Role::ScreechRiser;
        l.followsKey = true; l.keyOctave = 4;   // the root in octave 4 (F4 in F, where Restricted's screech sits)
        v.insert (stabAt >= 0 ? v.begin() + stabAt + 1 : v.end(), l);
    }
    bool hasVocal = false;
    for (auto& x : v) hasVocal = hasVocal || x.role == Role::Vocal;
    if (! hasVocal)
    {
        // the Vocal lane goes last: it marks where your vocals and vocal shots go (C3: they play at their own pitch)
        DropLane l;
        for (auto& x : v) maxUid = std::max (maxUid, x.uid);
        l.uid = ++maxUid; l.name = roleName (Role::Vocal); l.role = Role::Vocal;
        v.push_back (l);
    }
    // Noise: the very last lane (the lead-in swell and the tail)
    {
        bool hasNoise = false;
        for (auto& x : v) hasNoise = hasNoise || x.role == Role::Noise;
        if (! hasNoise)
        {
            DropLane l;
            for (auto& x : v) maxUid = std::max (maxUid, x.uid);
            l.uid = ++maxUid; l.name = roleName (Role::Noise); l.role = Role::Noise;
            v.push_back (l);
        }
    }
    bool hasChop = false;
    int vocalAt = -1;
    for (int i = 0; i < (int) v.size(); ++i) { hasChop = hasChop || v[(size_t) i].role == Role::VocalChop; if (v[(size_t) i].role == Role::Vocal) vocalAt = i; }
    if (! hasChop)
    {
        // Vocal Chop sits right above Vocal: an empty lane for now (C3)
        DropLane l;
        for (auto& x : v) maxUid = std::max (maxUid, x.uid);
        l.uid = ++maxUid; l.name = roleName (Role::VocalChop); l.role = Role::VocalChop;
        v.insert (vocalAt >= 0 ? v.begin() + vocalAt : v.end(), l);
    }
    bool hasAcid = false;
    int riserAt = -1;
    for (int i = 0; i < (int) v.size(); ++i) { hasAcid = hasAcid || v[(size_t) i].role == Role::Acid; if (v[(size_t) i].role == Role::ScreechRiser) riserAt = i; }
    if (! hasAcid)
    {
        DropLane l;
        for (auto& x : v) maxUid = std::max (maxUid, x.uid);
        l.uid = ++maxUid; l.name = roleName (Role::Acid); l.role = Role::Acid;
        l.followsKey = true; l.keyOctave = 2;   // a Line plays around the root in octave 2; Loop and Phrase play your loop at its own pitch (C3)
        v.insert (riserAt >= 0 ? v.begin() + riserAt + 1 : v.end(), l);
    }
    // the Noise lane stays the very last
    std::stable_partition (v.begin(), v.end(), [] (const DropLane& x) { return x.role != Role::Noise; });
}

// ================================================================ settings
static ParamDef choice (std::string k, std::string l, std::vector<std::string> c, int def)
{
    return { std::move (k), std::move (l), ParamType::Choice, 0.0, (double) std::max<size_t> (1, c.size()) - 1, (double) def, std::move (c), {} };
}
static ParamDef knob (std::string k, std::string l, double lo, double hi, double def, std::string suffix)
{
    return { std::move (k), std::move (l), ParamType::Knob, lo, hi, def, {}, std::move (suffix) };
}
static const std::vector<std::string> kGap { "Off", "1/16", "1/8", "1 beat", "2 beats" };
static const std::vector<std::string> kOnOff { "Off", "On" };
static const std::vector<std::string> kPickup { "Off", "Kick on 4&", "Two 16ths" };
static const std::vector<std::string> kRollLanes { "Snare", "Clap", "Snare + clap", "Snare + kick", "Everything" };
static const std::vector<std::string> kCurve { "Standard", "Fast", "Slow" };
static const std::vector<std::string> kHatStd { "16ths", "Off-beat 8ths", "The & and the a" };

const std::vector<ParamDef>& paramsFor (BoxType t)
{
    static const std::vector<ParamDef> mini {
        choice ("mode", "Mode", { "DnB fill", "Mini build" }, 0),
        choice ("style", "Style", { "Two-step", "Amen", "Half-time", "Rolling 16ths", "Broken", "Tom groove" }, 0),
        choice ("fillLen", "Fill Length", { "Last 2 beats", "Last bar", "Last 2 bars" }, 1),
        choice ("fillShape", "Fill Shape", { "Snare run", "Snare + kick", "Flams", "Toms" }, 0),
        knob ("ghosts", "Ghost Notes", 0, 100, 40, " %"),
        knob ("swing", "Swing", 0, 60, 0, " %"),
        knob ("humanize", "Humanise", 0, 100, 20, " %"),
        choice ("crashStart", "Crash At Start", kOnOff, 1),
        choice ("gap", "Space Before Drop", kGap, 1),
        choice ("pickup", "Pickup", kPickup, 0),
        choice ("crashDrop", "Crash On Drop", kOnOff, 0),
    };
    static const std::vector<ParamDef> small = []
    {
        auto v = mini;
        for (auto& p : v) if (p.key == "crashStart") p.def = 0;
        return v;
    }();
    static const std::vector<ParamDef> filler {
        choice ("pattern", "Pattern Section", { "Nothing", "Hats", "Clap 2 & 4", "Hats + clap" }, 3),
        choice ("rollLen", "Roll Length", { "2 bars", "4 bars", "6 bars" }, 1),
        choice ("rollLanes", "Roll Lanes", kRollLanes, 2),
        choice ("rollCurve", "Roll Speed", kCurve, 0),
        knob ("velRamp", "Velocity Ramp", 0, 100, 70, " %"),
        knob ("rise", "Roll Rise", 0, 12, 0, " st"),
        knob ("pause", "Pause", 0, 100, 0, " %"),
        choice ("crashStart", "Crash At Start", kOnOff, 1),
        choice ("gap", "Space Before Drop", kGap, 1),
        choice ("pickup", "Pickup", kPickup, 2),
        choice ("crashDrop", "Crash On Drop", kOnOff, 0),
        knob ("swing", "Swing", 0, 60, 0, " %"),
        knob ("humanize", "Humanise", 0, 100, 15, " %"),
    };
    static const std::vector<ParamDef> full {
        knob ("extreme", "EXTREME", 0, 100, 50, " %"),
        choice ("mode", "Fake Drops", { "Auto", "Write fake drops", "Follow my kicks", "Use shape" }, 0),
        choice ("shape", "Shape", {}, 0),
        choice ("rollLen", "Roll Length", { "Auto", "2 bars", "4 bars", "6 bars", "8 bars" }, 0),
        choice ("rollLanes", "Roll Lanes", kRollLanes, 3),
        choice ("hats", "Strip-down Hats", kOnOff, 1),
        choice ("fx", "FX Lanes", kOnOff, 1),
        knob ("velRamp", "Velocity Ramp", 0, 100, 70, " %"),
        knob ("rise", "Roll Rise", 0, 12, 0, " st"),
        knob ("pause", "Pause", 0, 100, 0, " %"),
        choice ("crashStart", "Crash At Start", kOnOff, 1),
        choice ("gap", "Space Before Drop", kGap, 1),
        choice ("pickup", "Pickup", kPickup, 2),
        choice ("crashDrop", "Crash On Drop", kOnOff, 0),
        knob ("humanize", "Humanise", 0, 100, 15, " %"),
    };
    static const std::vector<ParamDef> introHalf {
        choice ("buildZone", "Build Zone", { "Auto", "4 bars", "8 bars" }, 0),
        choice ("buildType", "Build", { "Snare roll", "Clap roll", "Kick build", "Hats build", "Toms build" }, 0),
        choice ("before", "Before The Build", { "Empty", "Hats", "Hats + clap" }, 0),
        choice ("crashZone", "Crash At Build", kOnOff, 1),
        choice ("rollCurve", "Roll Speed", kCurve, 0),
        knob ("velRamp", "Velocity Ramp", 0, 100, 70, " %"),
        knob ("rise", "Roll Rise", 0, 12, 0, " st"),
        knob ("pause", "Pause", 0, 100, 0, " %"),
        choice ("gap", "Space Before Drop", kGap, 1),
        choice ("pickup", "Pickup", kPickup, 2),
        choice ("crashDrop", "Crash On Drop", kOnOff, 0),
        knob ("humanize", "Humanise", 0, 100, 15, " %"),
    };
    static const std::vector<ParamDef> drop {
        choice ("kick", "Kick", { "Primary", "Secondary", "Rolling" }, 0),
        choice ("rollPattern", "Rolling Pattern", { "16ths", "Classic", "Gallop", "Off-beat" }, 0),
        choice ("diceLanes", "Dice Lanes", { "Off", "On" }, 0),
        choice ("style", "Style", { "Hard Techno", "Industrial", "Hard Groove", "Schranz" }, 0),
        choice ("energyAuto", "Energy", { "Auto", "Manual" }, 0),
        knob ("energy", "Energy Level", 0, 100, 70, " %"),
        choice ("buildRate", "Layers Come In", { "Every 4 bars", "Every 8 bars", "Every 16 bars" }, 0),
        knob ("variation", "Variation", 0, 100, 25, " %"),
        knob ("fills", "Fills", 0, 100, 60, " %"),
        knob ("stabs", "Stabs", 0, 100, 40, " %"),
        knob ("swing", "Swing", 0, 60, 0, " %"),
        knob ("humanize", "Humanise", 0, 100, 20, " %"),
        choice ("hatStd", "Standard Closed Hat", kHatStd, 0),
        choice ("kickTop", "Kick Top", { "Off", "Layer" }, 0),   // the kick's top layer on its own track, on every kick
    };
    static const std::vector<ParamDef> mixCheck {
        choice ("style", "Style", { "Hard Techno", "Industrial", "Hard Groove", "Schranz" }, 0),
        choice ("rollPattern", "Rolling Pattern", { "16ths", "Classic", "Gallop", "Off-beat" }, 0),
        knob ("variation", "Variation", 0, 100, 0, " %"),
        choice ("hatStd", "Standard Closed Hat", kHatStd, 0),
        knob ("swing", "Swing", 0, 60, 0, " %"),
        knob ("humanize", "Humanise", 0, 100, 0, " %"),
    };
    static const std::vector<ParamDef> introFull = []
    {
        auto v = drop;
        for (auto& p : v)
        {
            if (p.key == "buildRate") p.def = 1;
            if (p.key == "stabs") p.def = 0;
        }
        return v;
    }();
    static const std::vector<ParamDef> none;
    // Screech Riser settings (shown when the Screech Riser lane is IN in the box)
    // Acid settings (shown when the Acid lane is IN in the box)
    auto withAcid = [] (std::vector<ParamDef> v)
    {
        v.push_back (choice ("acidStyle", "Acid Style", { "Loop", "Phrase", "Line" }, 0));
        v.push_back (choice ("acidClimb", "Acid Climb", kOnOff, 1));
        v.push_back (choice ("acidEnds", "Acid Ends Into", { "Nothing", "Screech Stabs" }, 0));
        v.push_back (choice ("acidCR", "Call & Response", { "Off", "4 + 4", "8 + 4", "8 + 8" }, 0));
        return v;
    };
    auto withVocal = [] (std::vector<ParamDef> v)
    {
        v.push_back (choice ("vocalStyle", "Vocal Style", { "Section", "Shots", "Fill" }, 0));
        return v;
    };
    auto withSr = [&withAcid, &withVocal] (std::vector<ParamDef> v)
    {
        v = withVocal (withAcid (v));
        v.push_back (choice ("replicate", "Replicate Track", kOnOff, 1));
        v.push_back (choice ("kickTop", "Kick Top", { "Off", "Every beat", "Replaces kicks" }, 0));
        v.push_back (choice ("stabStyle", "Screech Stab Style", { "Shape", "Scatter" }, 0));
        v.push_back (choice ("srLen", "Screech Riser Length", { "2 bars", "4 bars", "6 bars", "8 bars" }, 2));
        v.push_back (choice ("srMute", "Drop-out Mutes Others", kOnOff, 1));
        v.push_back (choice ("srKicks", "Kicks In Fake Drop", kOnOff, 0));
        v.push_back (choice ("srSweeps", "Sweeps Around It", kOnOff, 1));
        return v;
    };
    static const std::vector<ParamDef> smallSr = withSr (small), miniSr = withSr (mini), fillerSr = withSr (filler), fullSr = withSr (full), introHalfSr = withSr (introHalf);
    static const std::vector<ParamDef> dropSr = [&withAcid, &withVocal] { auto v = withVocal (withAcid (drop)); v.push_back (choice ("srTension", "Screech Tension", { "1 bar", "2 bars" }, 0)); return v; }();
    static const std::vector<ParamDef> outroP = [] { auto v = drop; v.push_back (choice ("outroStyle", "Outro Style", { "Auto", "Low-cut fade", "Strip-down", "Kick out, hats ride", "Hard stop" }, 0)); return v; }();
    switch (t)
    {
        case BoxType::SmallMini: return smallSr;
        case BoxType::Mini:      return miniSr;
        case BoxType::Filler:    return fillerSr;
        case BoxType::Full:      return fullSr;
        case BoxType::IntroHalf: return introHalfSr;
        case BoxType::Drop:      return dropSr;
        case BoxType::Outro:     return outroP;
        case BoxType::IntroFull: return introFull;
        case BoxType::MixCheck:  return mixCheck;
        case BoxType::Empty:     return none;
    }
    return none;
}

const ParamDef* findParam (BoxType t, const std::string& key)
{
    for (auto& p : paramsFor (t))
        if (p.key == key) return &p;
    return nullptr;
}

double Box::get (const std::string& key) const
{
    auto it = s.find (key);
    if (it != s.end()) return it->second;
    auto* p = findParam (type, key);
    return p != nullptr ? p->def : 0.0;
}

void Box::set (const std::string& key, double v)
{
    if (auto* p = findParam (type, key))
        if (! (p->type == ParamType::Choice && p->choices.empty())) v = std::clamp (v, p->minV, p->maxV);
    s[key] = v;
}

std::string Box::choiceName (const std::string& key) const
{
    auto* p = findParam (type, key);
    if (p == nullptr || p->choices.empty()) return {};
    return p->choices[(size_t) std::clamp (geti (key), 0, (int) p->choices.size() - 1)];
}

int Song::indexOfUid (int uid) const
{
    for (size_t i = 0; i < boxes.size(); ++i)
        if (boxes[i].uid == uid) return (int) i;
    return -1;
}

int Song::boxAtBar (int bar) const
{
    for (size_t i = 0; i < boxes.size(); ++i)
        if (bar >= boxes[i].start && bar < boxes[i].end()) return (int) i;
    return -1;
}

// ================================================================ dice
void initSeed (Box& b, uint32_t seed)
{
    b.seed = seed == 0 ? 1u : seed;
    b.hist = { b.seed };
    b.histPos = 0;
}

bool hasParam (BoxType t, const std::string& key)
{
    for (auto& p : paramsFor (t)) if (p.key == key) return true;
    return false;
}

void laneDiceNew (LaneSet& l, uint32_t salt)
{
    if (l.hist.empty()) l.hist = { l.seed };
    l.hist.resize ((size_t) l.histPos + 1);
    uint32_t n = mix32 (l.hist.back() + 0x9e37u, (uint32_t) l.hist.size() * 2654435761u + salt);
    if (n == 0) n = 7;
    l.hist.push_back (n);
    l.histPos = (int) l.hist.size() - 1;
    l.seed = n;
}

bool laneDiceBack (LaneSet& l)
{
    if (l.histPos <= 0 || l.hist.empty()) return false;
    l.seed = l.hist[(size_t) --l.histPos];
    return true;
}

bool laneDiceForward (LaneSet& l)
{
    if (l.histPos + 1 >= (int) l.hist.size()) return false;
    l.seed = l.hist[(size_t) ++l.histPos];
    return true;
}

void diceNew (Box& b)
{
    if (b.hist.empty()) b.hist = { b.seed };
    b.hist.resize ((size_t) b.histPos + 1);
    uint32_t n = mix32 (b.hist.back(), (uint32_t) b.hist.size() * 2654435761u + (uint32_t) b.uid);
    if (n == 0) n = 7;
    b.hist.push_back (n);
    b.histPos = (int) b.hist.size() - 1;
    b.seed = n;
}

bool diceBack (Box& b)
{
    if (b.histPos <= 0) return false;
    b.seed = b.hist[(size_t) --b.histPos];
    return true;
}

bool diceForward (Box& b)
{
    if (b.histPos + 1 >= (int) b.hist.size()) return false;
    b.seed = b.hist[(size_t) ++b.histPos];
    return true;
}

// ================================================================ editing
void autoType (Box& b)
{
    if (isBreak (b.type) && b.type != BoxType::IntroHalf && ! b.pinned) b.type = breakTypeForLength (b.len);
}

static Box makeBox (Song& song, BoxType t, int len)
{
    Box b;
    b.uid = song.nextUid++;
    b.type = t;
    b.len = std::max (1, len);
    initSeed (b, mix32 ((uint32_t) b.uid * 7919u, 12345u));
    return b;
}

void normalise (Song& song)
{
    auto& v = song.boxes;
    v.erase (std::remove_if (v.begin(), v.end(), [] (const Box& b) { return b.len <= 0; }), v.end());
    for (size_t i = 1; i < v.size();)
    {
        if (v[i].type == BoxType::Empty && v[i - 1].type == BoxType::Empty) { v[i - 1].len += v[i].len; v.erase (v.begin() + (long) i); }
        else ++i;
    }
    int pos = 0;
    for (auto& b : v)
    {
        b.start = pos;
        pos += b.len;
        autoType (b);
        for (auto& kv : b.locked)   // locked notes never run past the box
            kv.second.erase (std::remove_if (kv.second.begin(), kv.second.end(), [&] (const Note& n) { return n.beat >= b.len * 4.0 + 1.0; }), kv.second.end());
    }
    if (song.scratch() || song.bars == 0) song.bars = pos;
}

int addBox (Song& song, BoxType t, int len, int atIndex)
{
    Box b = makeBox (song, t, len);
    if (atIndex < 0 || atIndex > (int) song.boxes.size()) atIndex = (int) song.boxes.size();
    if (t != BoxType::MixCheck && ! song.boxes.empty() && song.boxes.back().type == BoxType::MixCheck)
        atIndex = std::min (atIndex, (int) song.boxes.size() - 1);   // new parts go before the mix check
    song.boxes.insert (song.boxes.begin() + atIndex, b);
    if (! song.scratch()) song.bars += b.len;
    normalise (song);
    return atIndex;
}

bool fillEmpty (Song& song, int index, BoxType t)
{
    if (index < 0 || index >= (int) song.boxes.size() || song.boxes[(size_t) index].type != BoxType::Empty || t == BoxType::Empty) return false;
    Box b = makeBox (song, t, song.boxes[(size_t) index].len);
    song.boxes[(size_t) index] = b;
    normalise (song);
    return true;
}

void resizeBox (Song& song, int index, int newStart, int newEnd)
{
    auto& v = song.boxes;
    if (index < 0 || index >= (int) v.size()) return;
    if (song.scratch())
    {
        // scratch: the right edge sets the length, everything after moves along
        v[(size_t) index].len = std::max (1, newEnd - v[(size_t) index].start);
        normalise (song);
        return;
    }
    // the mix check is always the last box: its length simply changes the song length
    if (v[(size_t) index].type == BoxType::MixCheck && index == (int) v.size() - 1)
    {
        const int nl = std::max (1, newEnd - v[(size_t) index].start);
        song.bars += nl - v[(size_t) index].len;
        v[(size_t) index].len = nl;
        normalise (song);
        return;
    }
    // learned track: the song length is fixed. Shrinking leaves an empty gap; growing takes bars from the neighbour.
    Box& b = v[(size_t) index];
    newStart = std::clamp (newStart, 0, b.end() - 1);
    newEnd = std::clamp (newEnd, b.start + 1, song.bars);
    if (newStart != b.start) newEnd = b.end();
    if (newEnd < b.end())
    {
        Box gap;
        gap.uid = song.nextUid++;
        gap.type = BoxType::Empty;
        gap.len = b.end() - newEnd;
        b.len = newEnd - b.start;
        v.insert (v.begin() + index + 1, gap);
    }
    else if (newEnd > b.end())
    {
        int need = newEnd - b.end();
        b.len += need;
        size_t j = (size_t) index + 1;
        while (need > 0 && j < v.size())
        {
            const int take = std::min (need, v[j].len);
            v[j].len -= take;
            need -= take;
            if (v[j].len <= 0) v.erase (v.begin() + (long) j);
            else ++j;
        }
        v[(size_t) index].len -= need;   // ran out of song
    }
    else if (newStart > b.start)
    {
        Box gap;
        gap.uid = song.nextUid++;
        gap.type = BoxType::Empty;
        gap.len = newStart - b.start;
        b.len -= gap.len;
        v.insert (v.begin() + index, gap);
    }
    else if (newStart < b.start)
    {
        int need = b.start - newStart;
        int j = index - 1;
        int got = 0;
        while (need > 0 && j >= 0)
        {
            const int take = std::min (need, v[(size_t) j].len);
            v[(size_t) j].len -= take;
            need -= take;
            got += take;
            if (v[(size_t) j].len <= 0) { v.erase (v.begin() + j); --index; }
            --j;
        }
        v[(size_t) index].len += got;
    }
    normalise (song);
}

void removeBox (Song& song, int index)
{
    if (index < 0 || index >= (int) song.boxes.size()) return;
    if (song.scratch()) song.boxes.erase (song.boxes.begin() + index);
    else if (song.boxes[(size_t) index].type == BoxType::MixCheck)
    {
        song.bars -= song.boxes[(size_t) index].len;
        song.boxes.erase (song.boxes.begin() + index);
    }
    else
    {
        auto& b = song.boxes[(size_t) index];
        b.type = BoxType::Empty;
        b.s.clear();
        b.muted.clear();
        b.locked.clear();
        b.pinned = false;
    }
    normalise (song);
}

void moveBox (Song& song, int from, int to)
{
    auto& v = song.boxes;
    if (! song.scratch() || from < 0 || from >= (int) v.size()) return;
    to = std::clamp (to, 0, (int) v.size() - 1);
    if (v[(size_t) from].type == BoxType::MixCheck) return;                       // the mix check stays at the end
    if (! v.empty() && v.back().type == BoxType::MixCheck) to = std::min (to, (int) v.size() - 2);
    if (from == to) return;
    Box b = v[(size_t) from];
    v.erase (v.begin() + from);
    v.insert (v.begin() + to, b);
    normalise (song);
}

int duplicateBox (Song& song, int index)
{
    if (! song.scratch() || index < 0 || index >= (int) song.boxes.size() || song.boxes[(size_t) index].type == BoxType::MixCheck) return -1;
    Box b = song.boxes[(size_t) index];
    b.uid = song.nextUid++;
    song.boxes.insert (song.boxes.begin() + index + 1, b);
    normalise (song);
    return index + 1;
}

bool splitBox (Song& song, int index, int atBar)
{
    if (index < 0 || index >= (int) song.boxes.size()) return false;
    Box& b = song.boxes[(size_t) index];
    if (b.type == BoxType::MixCheck || atBar <= b.start || atBar >= b.end()) return false;
    Box second = b;
    second.uid = song.nextUid++;
    second.len = b.end() - atBar;
    second.locked.clear();
    initSeed (second, mix32 (b.seed, (uint32_t) second.uid));
    b.len = atBar - b.start;
    second.pinned = false;
    b.pinned = b.type == BoxType::IntroHalf;
    song.boxes.insert (song.boxes.begin() + index + 1, second);
    normalise (song);
    return true;
}

bool mergeWithNext (Song& song, int index)
{
    auto& v = song.boxes;
    if (index < 0 || index + 1 >= (int) v.size()) return false;
    if (v[(size_t) index].type == BoxType::MixCheck || v[(size_t) index + 1].type == BoxType::MixCheck) return false;
    Box& a = v[(size_t) index];
    const Box& n = v[(size_t) index + 1];
    if (a.type == BoxType::Empty) { Box keep = n; keep.len += a.len; v[(size_t) index] = keep; }
    else if (n.type != BoxType::Empty)
    {
        if (isBreak (a.type) || isBreak (n.type))
        {
            const bool intro = a.type == BoxType::IntroHalf;
            if (! isBreak (a.type)) { a.s.clear(); }
            a.type = intro ? BoxType::IntroHalf : BoxType::Full;   // autoType fixes the length class
            a.pinned = intro;
            a.locked.clear();
        }
        a.len += n.len;
    }
    else a.len += n.len;
    v.erase (v.begin() + index + 1);
    normalise (song);
    return true;
}

void setType (Song& song, int index, BoxType t)
{
    if (index < 0 || index >= (int) song.boxes.size()) return;
    Box& b = song.boxes[(size_t) index];
    if (b.type == BoxType::MixCheck || t == BoxType::MixCheck) return;
    if (b.type == BoxType::Empty) { fillEmpty (song, index, t); return; }
    if (b.type != t) { b.s.clear(); b.locked.clear(); b.muted.clear(); }
    b.type = t;
    b.pinned = isBreak (t);
    normalise (song);
}

const std::vector<std::string>& templateNames()
{
    static const std::vector<std::string> n { "Hard techno track", "Short tool", "Extended DJ", "Empty" };
    return n;
}

void applyTemplate (Song& song, const std::string& name)
{
    song.boxes.clear();
    song.bars = 0;
    std::vector<std::pair<BoxType, int>> parts;
    if (name == "Hard techno track")
        parts = { { BoxType::IntroFull, 16 }, { BoxType::Drop, 15 }, { BoxType::SmallMini, 1 }, { BoxType::Drop, 16 }, { BoxType::Mini, 4 },
                  { BoxType::Drop, 16 }, { BoxType::Full, 32 }, { BoxType::Drop, 15 }, { BoxType::SmallMini, 1 }, { BoxType::Drop, 16 }, { BoxType::Outro, 16 } };
    else if (name == "Short tool")
        parts = { { BoxType::IntroFull, 8 }, { BoxType::Drop, 32 }, { BoxType::Filler, 8 }, { BoxType::Drop, 32 }, { BoxType::Outro, 8 } };
    else if (name == "Extended DJ")
        parts = { { BoxType::IntroFull, 32 }, { BoxType::Drop, 32 }, { BoxType::Full, 16 }, { BoxType::Drop, 32 }, { BoxType::Full, 32 },
                  { BoxType::Drop, 32 }, { BoxType::Outro, 32 } };
    for (auto& p : parts)
    {
        Box b = makeBox (song, p.first, p.second);
        song.boxes.push_back (b);
    }
    normalise (song);
    if (! parts.empty()) addMixCheck (song);
}

int mixCheckIndex (const Song& song)
{
    for (size_t i = 0; i < song.boxes.size(); ++i)
        if (song.boxes[i].type == BoxType::MixCheck) return (int) i;
    return -1;
}

int addMixCheck (Song& song, int len)
{
    const int existing = mixCheckIndex (song);
    if (existing >= 0) return existing;
    Box b = makeBox (song, BoxType::MixCheck, len);
    song.boxes.push_back (b);
    if (! song.scratch()) song.bars += b.len;
    normalise (song);
    return (int) song.boxes.size() - 1;
}
} // namespace bb
