#include "LaneCards.h"
#include "Generator.h"
#include <cmath>
#include <cstdio>

namespace bb
{
namespace
{
struct Card { const char* what; const char* sound; const char* chain; const char* routing; bool pitched; };

// Ableton Live 12 stock devices only, with starting settings for hard techno (150-160 BPM)
Card cardFor (Role r)
{
    switch (r)
    {
        case Role::Kick: case Role::KickSecondary: case Role::KickThird:
            return { "The main kick: the backbone of every drop.",
                     "A punchy hard techno kick with a long sub tail (a one-shot in Simpler, Classic mode, Snap off).",
                     "1. EQ Eight: high-pass 12 dB/oct at 30 Hz; cut 2-3 dB around 300 Hz (Q 1.5) to keep the body tight.\n"
                     "2. Saturator: Analog Clip, Drive 6 dB, Output -4 dB, Soft Clip on.\n"
                     "3. Roar (or Overdrive): for a hard kick, Drive 30-40 %, Dry/Wet 25 %.\n"
                     "4. Glue Compressor: Ratio 4:1, Attack 0.3 ms, Release Auto, 2-3 dB of reduction.\n"
                     "5. Limiter: Ceiling -0.3 dB, Lookahead 1.5 ms (only if it's peaking).",
                     "Group: Kicks (with Kick Thin and Kick Top). It feeds the sidechain of Bass, Mid Bass, Rumble, Acid and pads. No sends.", false };
        case Role::KickRolling:
            return { "Rolling kicks: the 16th-note kick pattern (rumble-style drive).",
                     "The same kick as Kick Primary, or a shorter one (decay under 200 ms).",
                     "1. EQ Eight: high-pass 12 dB/oct at 35 Hz.\n"
                     "2. Simpler: Fade Out 30-60 ms so the hits don't smear.\n"
                     "3. Saturator: Analog Clip, Drive 4 dB.\n"
                     "4. Utility: Gain -3 dB (the rolls sit under the main kick).",
                     "Group: Kicks. Feeds the sidechain like the main kick.", false };
        case Role::KickThin:
            return { "Kick Thin: a quieter kick that keeps some low end. For breakdowns and outros where the full kick is too much.",
                     "The main kick, lighter (or a softer kick).",
                     "1. EQ Eight: low shelf -6 dB at 80 Hz; high-pass 12 dB/oct at 40 Hz.\n"
                     "2. Utility: Gain -6 dB.\n"
                     "3. Saturator: Analog Clip, Drive 3 dB.",
                     "Group: Kicks. No sends.", false };
        case Role::KickTop:
            return { "Kick Top: the kick's click and body with no low end. Intros and breakdowns run it on its own; in a drop it layers over the main kick (Kick Top: Layer).",
                     "The main kick (or a punchy top/click sample), high-passed.",
                     "1. EQ Eight: high-pass 48 dB/oct at 130 Hz; bell +2 dB at 2.5 kHz (Q 1) for the click.\n"
                     "2. Saturator: Analog Clip, Drive 4 dB, Soft Clip on.\n"
                     "3. Glue Compressor: Ratio 4:1, Attack 1 ms, Release Auto, about 2 dB.\n"
                     "4. Utility: Width 0 % (mono).",
                     "Group: Kicks. Layered with the main kick in the drops; no sidechain needed (it has no low end).", false };
        case Role::Snare: case Role::GhostSnare:
            return { r == Role::Snare ? "Snare: builds, rolls and backbeats." : "Ghost snare: soft in-between snare hits for groove.",
                     "A tight snare (short tail).",
                     "1. EQ Eight: high-pass 12 dB/oct at 150 Hz; bell +2 dB at 200 Hz (body), +2 dB at 5 kHz (snap).\n"
                     "2. Drum Buss: Drive 15 %, Crunch 20 %, Transients +20 %.\n"
                     "3. Compressor: Ratio 4:1, Attack 3 ms, Release 60 ms, 3 dB of reduction.",
                     "Group: Drums. Send A (reverb) 10-15 %; more on the last bar of a roll.", false };
        case Role::Clap:
            return { "Clap: on 2 and 4 in drops, every beat or fills in breakdowns.",
                     "A layered clap (2-3 bursts).",
                     "1. EQ Eight: high-pass 12 dB/oct at 200 Hz; bell +2 dB at 1.2 kHz.\n"
                     "2. Saturator: Medium Curve, Drive 3 dB.\n"
                     "3. Compressor: Ratio 3:1, Attack 5 ms, Release 80 ms.",
                     "Group: Drums. Send A (reverb) 15-20 % (a short room or plate).", false };
        case Role::Toms:
            return { "Toms: fills and the e-&-a patterns in breakdowns.",
                     "A tuned tom (or a pitched kick body), decay about 200 ms.",
                     "1. EQ Eight: high-pass 12 dB/oct at 70 Hz; bell +2 dB at the tom's note.\n"
                     "2. Drum Buss: Boom 15 % tuned to the tom, Drive 10 %.\n"
                     "3. Compressor: Ratio 3:1, Attack 5 ms, Release 100 ms.",
                     "Group: Drums. Send A (reverb) 10 %.", false };
        case Role::ClosedHat:
            return { "Closed hat: the 8th/16th drive. Leave its spot free where the open hat plays (the chiggity).",
                     "A short, bright, slightly distorted closed hat.",
                     "1. EQ Eight: high-pass 24 dB/oct at 400 Hz.\n"
                     "2. Saturator: Sinoid Fold, Drive 2 dB, Dry/Wet 40 %.\n"
                     "3. Drum Rack: put Closed and Open Hat in the same Choke group (1).",
                     "Group: Drums. Light sidechain from the kick (Compressor, Ratio 2:1, Release 50 ms) if it masks the click.", false };
        case Role::OpenHat:
            return { "Open hat: on the off-beats (the '&'); the next closed hat cuts it off.",
                     "An open hat with a quick 'tss' and not too much tail.",
                     "1. EQ Eight: high-pass 24 dB/oct at 500 Hz.\n"
                     "2. Simpler: Fade Out to about a 16th (or choke it with the closed hat).\n"
                     "3. Saturator: Analog Clip, Drive 2 dB.\n"
                     "4. Drum Rack: same Choke group as Closed Hat.",
                     "Group: Drums. Send B (delay) 5 % for air.", false };
        case Role::Ride: case Role::Shaker: case Role::Tambourine: case Role::Cowbell: case Role::MetalHit: case Role::Rim: case Role::Conga:
            return { "Percussion: extra groove on top of the hats.",
                     "A short percussion one-shot.",
                     "1. EQ Eight: high-pass 24 dB/oct at 300 Hz.\n"
                     "2. Auto Pan: Amount 30 %, Rate 1/2 (synced).\n"
                     "3. Compressor: Ratio 2:1, Attack 5 ms, Release 60 ms.",
                     "Group: Drums. Send A (reverb) 10 %, Send B (delay) 5 %.", false };
        case Role::Crash: case Role::Impact:
            return { r == Role::Crash ? "Crash: marks the start of a section." : "Impact: the hit on a drop or a big change.",
                     r == Role::Crash ? "A long crash cymbal." : "An impact / boom one-shot.",
                     "1. EQ Eight: high-pass 24 dB/oct at 250 Hz (crash) or 30 Hz (impact).\n"
                     "2. Utility: Width 120 %.\n"
                     "3. Compressor: Ratio 2:1, Attack 10 ms.",
                     "Group: FX. Send A (reverb) 20-30 %.", false };
        case Role::Riser: case Role::RevCrash: case Role::Downlifter:
            return { r == Role::Riser ? "Riser: tension into a drop." : r == Role::RevCrash ? "Reverse crash: sucks into the drop." : "Downlifter: the drop-off at the start of a breakdown.",
                     "A noise sweep / FX sample (or Operator noise with a filter sweep).",
                     "1. EQ Eight: high-pass 24 dB/oct at 200 Hz.\n"
                     "2. Auto Filter: Low-pass 24 dB, Frequency automated 500 Hz -> 15 kHz (riser) or down (downlifter).\n"
                     "3. Utility: Width 130 %.",
                     "Group: FX. Send A (reverb) 30 %, Send B (delay) 10 %. Sidechain from the kick (Ratio 3:1) once the kick is in.", false };
        case Role::Stab:
            return { "Screech Stab: short screech hits (shape, scatter, call and response).",
                     "Wavetable or Operator: bright saw / FM screech, short amp decay (150-250 ms).",
                     "1. Wavetable: Osc 1 saw, Unison 4 voices, Amount 25 %; Amp decay 200 ms.\n"
                     "2. Roar: Drive 50 %, Shaper Curve, Dry/Wet 70 %.\n"
                     "3. Multiband Dynamics: OTT preset, Amount 50 %.\n"
                     "4. EQ Eight: high-pass 24 dB/oct at 200 Hz; cut 3 dB at 3 kHz if harsh.",
                     "Group: Screech/FX. Sidechain from the kick (Compressor, Ratio 4:1, Release 60 ms). Send A (reverb) 10 %, Send B (delay) 15 %.", true };
        case Role::ScreechRiser:
            return { "Screech Riser: the climbing screech (pumping, drop-out, riser, fall) - or the track's own screech notes.",
                     "Wavetable: saw screech with pitch movement (glide on).",
                     "1. Wavetable: Osc 1 saw, Unison 6, Amount 30 %; Glide 30 ms.\n"
                     "2. Roar: Drive 60 %, Dry/Wet 80 %.\n"
                     "3. Auto Filter: Low-pass 24 dB, Frequency rising with the riser (automate 1 kHz -> 12 kHz).\n"
                     "4. Multiband Dynamics: OTT, Amount 40 %.",
                     "Group: Screech/FX. Sidechain from the kick (Ratio 4:1, Release 80 ms). Send B (delay) 1/8 dotted, 20 %.", true };
        case Role::HardcoreStab:
            return { "Hardcore stabs: big pitched low hits (often in breakdowns, or answering the kick).",
                     "Operator or Wavetable: detuned saw stack with a quick pitch drop, or a sampled stab.",
                     "1. Wavetable: Osc 1 + 2 saw, detune 15 cents; Amp decay 400 ms.\n"
                     "2. Roar: Drive 40 %.\n"
                     "3. EQ Eight: high-pass 12 dB/oct at 40 Hz; bell +2 dB at 150 Hz.\n"
                     "4. Glue Compressor: Ratio 4:1, Attack 3 ms.",
                     "Group: Bass. Sidechain from the kick where they play together (Ratio 6:1). Send A (reverb) 10 %.", true };
        case Role::Bass:
            return { "Bass: the low groove between the kicks (off-beat or rolling).",
                     "Operator: sine/triangle sub with a short decay, or a sampled bass note.",
                     "1. Operator: Osc A sine, Amp decay 120 ms, Sustain 0.\n"
                     "2. Saturator: Warm Tube, Drive 4 dB.\n"
                     "3. EQ Eight: high-pass 12 dB/oct at 30 Hz; low-pass at 2 kHz.\n"
                     "4. Utility: Width 0 % (mono), Bass Mono on.",
                     "Group: Bass. Sidechain from the kick: Compressor, Ratio 6:1, Attack 0.5 ms, Release 80 ms, 6-10 dB of reduction.", true };
        case Role::MidBass:
            return { "Mid bass: the growl an octave above the bass.",
                     "Wavetable: saw / square with a filter envelope.",
                     "1. Wavetable: Osc 1 saw; Filter low-pass 24 dB at 800 Hz, Env amount 30 %.\n"
                     "2. Roar: Drive 35 %.\n"
                     "3. EQ Eight: high-pass 24 dB/oct at 120 Hz.",
                     "Group: Bass. Sidechain from the kick (Ratio 4:1, Release 80 ms).", true };
        case Role::Rumble:
            return { "Rumble: the reverb-drenched low end that follows the kick.",
                     "The kick sent into a long reverb (or a rumble sample).",
                     "1. Hybrid Reverb: Decay 4 s, Size 100 %, Dry/Wet 100 %.\n"
                     "2. Roar: Drive 40 %.\n"
                     "3. EQ Eight: low-pass 24 dB/oct at 250 Hz; high-pass at 35 Hz.\n"
                     "4. Utility: Width 0 %, Bass Mono on.",
                     "Group: Bass. Heavy sidechain from the kick: Compressor, Ratio 10:1, Attack 0.1 ms, Release 120 ms (the pump is the sound).", true };
        case Role::Acid:
            return { "Acid: the 303-style line or loop.",
                     "An acid loop, or Operator / Wavetable with a resonant low-pass and accent.",
                     "1. Wavetable: Osc 1 saw; Filter low-pass 24 dB, Res 70 %, Env amount 50 %, Decay 200 ms.\n"
                     "2. Roar: Drive 45 %.\n"
                     "3. Auto Filter: automate the cutoff 300 Hz -> 3 kHz for the climb.\n"
                     "4. Echo: 1/8 dotted, Feedback 30 %, Dry/Wet 15 %.",
                     "Group: Synths. Sidechain from the kick (Ratio 4:1, Release 60 ms).", true };
        case Role::Vocal: case Role::VocalChop:
            return { r == Role::Vocal ? "Vocal: the phrases and shots that fill the space." : "Vocal Chop: chopped vocal hits.",
                     "Your vocal sample in Simpler (Classic for phrases, Slice for chops).",
                     "1. EQ Eight: high-pass 24 dB/oct at 150 Hz; cut 2 dB at 300 Hz.\n"
                     "2. Compressor: Ratio 4:1, Attack 5 ms, Release 80 ms.\n"
                     "3. Echo: 1/4 synced, Feedback 25 %, Dry/Wet 15 %.\n"
                     "4. Hybrid Reverb: Plate, Decay 1.8 s, Dry/Wet 15 %.",
                     "Group: Vocals. Light sidechain from the kick (Ratio 2:1). Send A (reverb) 15 %, Send B (delay) 15 %.", false };
        case Role::Count: break;
    }
    return { "", "", "", "", false };
}
}

std::string laneCard (const Song& song, int boxIndex, int lane)
{
    if (boxIndex < 0 || boxIndex >= (int) song.boxes.size()) return {};
    const Box& b = song.boxes[(size_t) boxIndex];
    const bool drop = isDropType (b.type);
    Role r;
    std::string name;
    if (drop)
    {
        if (lane < 0 || lane >= (int) song.dropLanes.size()) return {};
        r = song.dropLanes[(size_t) lane].role;
        name = song.dropLanes[(size_t) lane].name;
    }
    else
    {
        r = breakRowRole (song, lane);
        name = breakRowName (song, lane);
    }
    const Card c = cardFor (r);
    std::string s = name + "\n\n" + c.what + "\n\nSOUND\n" + c.sound + "\n\nDEVICES (Ableton stock)\n" + c.chain + "\n\nROUTING\n" + c.routing;
    // what was learned from the track
    std::string learned;
    char buf[256];
    const double q = 60000.0 / std::max (60.0, song.bpm);
    if (c.pitched) learned += "- Key: " + keyName (song.key, song.scale) + " (the lane follows it).\n";
    if (r == Role::OpenHat || r == Role::Stab || r == Role::ScreechRiser || r == Role::Acid || r == Role::Vocal || r == Role::VocalChop || r == Role::Riser || isMarkerRole (r))
    {
        std::snprintf (buf, sizeof (buf), "- Delay times at %.0f BPM: 1/4 = %.0f ms, 1/8 = %.0f ms, 1/8 dotted = %.0f ms, 1/16 = %.0f ms.\n", song.bpm, q, q / 2, q * 0.75, q / 4);
        learned += buf;
    }
    if (r == Role::KickTop && ! song.topBeats.empty())
    {
        int n = 0;
        for (char ch : song.topBeats) n += ch == '1';
        if (n > 0)
        {
            std::snprintf (buf, sizeof (buf), "- Your track's top kick has nothing below about 120 Hz (%d beats found): high-pass at 130 Hz.\n", n);
            learned += buf;
        }
        if (song.kickTopLayer) learned += "- Its drop kick is this top with a sub under it: Kick Top is layered on the drops' kicks.\n";
    }
    if (isKickRole (r) && song.kickTopLayer) learned += "- Your track layers the kick: this lane is the sub layer, Kick Top the top. EQ Eight: low-pass this one at 150 Hz.\n";
    if (! song.filterOpens.empty())
    {
        const auto& f = song.filterOpens.front();
        const int a = song.songStartBar + f.first, o = song.songStartBar + f.second;
        std::snprintf (buf, sizeof (buf), "- Bars %d-%d are low-passed and open up at bar %d: Auto Filter, Low-pass 24 dB, Frequency 300 Hz until bar %d, rising to 20 kHz by bar %d (on the Drums group or the master).\n",
                       a, o - 1, o, o, o + 1);
        learned += buf;
    }
    if (! learned.empty()) s += "\n\nLEARNED FROM YOUR TRACK\n" + learned;
    return s;
}
}
