# Breakdown Builder (WOLLER): v1.2.0

Breakdown Builder learns your track (or lets you build an arrangement from scratch), finds the drops and the breakdowns, and writes the drums for them as MIDI you drag into Ableton: builds, rolls, fake drops, fills and a full percussion arrangement for the drops.

![Breakdown Builder](screenshot.png)

## Three ways to start

1. **Drop a file:** bounce your track (starting at bar 1) and drag the WAV onto the timeline, or use **DROP FILE...**. It's learned in a second or two.
2. **Learn while playing:** put Breakdown Builder on your **Main**, press **LEARN**, then play the track in Ableton from its first bar. Recording starts on the next bar line. Press LEARN again (or stop Ableton) when it has played through.
3. **Start from scratch:** pick a template (or Empty) and press **START FROM SCRATCH**. Drag parts from the palette onto the timeline, or click a part to add it after the selected box.

The tempo comes from the kicks when learning, and from Ableton when building from scratch.

## The timeline

- **Red boxes are drops** (kick sections). Brighter means more energy, and the white line shows the energy level.
- **Dark boxes are breakdowns.** A Full breakdown shows its plan in colour along the bottom: red for fake-drop kicks, pink for thin kicks, orange for rolls, yellow for fills and pickups, black for silent bars.
- The small red marks along the top are the kicks it heard, bar by bar.
- **Click** a box to edit it. **Drag an edge** to resize it bar by bar. In scratch mode, **drag a box** to reorder it.
- **Delete** (or Backspace) removes the selected box after you've clicked the timeline; right-click → Delete works too.
- **Right-click** a box to change its type, split it at a bar, merge it with the next box, duplicate it, delete it, or pin its type.
- On a learned track the song length is fixed. Shrinking a box leaves an **empty space (+)**: click it, or drop a part on it, to add a box there.

### How a track is read

| Box | What it is |
|---|---|
| **Intro Half** | No kick from the start. Only the last 4 bars (8 for long intros) are the build zone. |
| **Intro Full** | A DJ-friendly four-on-the-floor intro (scratch mode). |
| **Drop** | A kick section. Drops joined by small minis count as one drop for the energy and phrasing. |
| **Small Mini** | 1-3 bars without the kick |
| **Mini** | 4-6 bars |
| **Filler** | 7-12 bars |
| **Full Breakdown** | 13 bars or more (32 by default from scratch) |
| **Outro** | Ignored on a learned track; a DJ-friendly mix-out in scratch mode |
| **Mix Check** | 8 bars after the outro where every drop lane plays at once (see below) |

A kick that comes back inside a breakdown for **under 4 bars**, or **under 8 bars and lighter than the real drops**, is a **fake drop**: it stays part of the breakdown. The last bar of an 8-bar drop phrase stays with the drop as its small mini, so breakdowns start on the right bar. If a box is wrong, resize, split or merge it.

Breakdown types follow their length (stretch a Mini past 6 bars and it becomes a Filler). If you pick a type yourself, it stays fixed whatever the length.

## Breakdowns (each one separate)

Breakdown lanes: **Kick, Kick Thin, Snare, Clap, Toms, Closed Hat, Open Hat, Crash, Riser, Reverse Crash, Downlifter.**

- **Small Mini / Mini:** *DnB fill* (a broken groove, then a fill) or *Mini build* (a quick roll). Style (Two-step, Amen, Half-time, Rolling 16ths, Broken, Tom groove), fill length and shape, ghost notes, swing, humanise, crash at start, space before the drop, pickup, crash on the drop.
- **Filler:** impact, a pattern section, then a roll (length, lanes, speed, velocity ramp, pitch rise). **Pause** (default 0): turn it up for a pause before the drop, then stop-start cuts in the roll, then a half-bar pause before the final push. Pickup, and space before the drop.
- **Full Breakdown:** the **EXTREME** knob. At **0** it's a simple breakdown: impact, breathe, one build, gap. As it goes up it adds heartbeat thin kicks, fake drops, alternating full and thin kick bars, broken kick patterns, a long accelerating roll, silent bars, and broken pickups into the drop. **100** is like your Restricted breakdown.
  - **Fake Drops: Auto** follows your kicks when the learned track has its own kick returns inside the breakdown: it builds around them (crash on each return, rolls into them, the final build) and never writes kicks over them. With no kick returns, it writes fake drops itself. You can also choose *Write fake drops*, *Follow my kicks* or *Use shape*.
  - **LEARN SHAPE...:** choose a WAV of a breakdown you like. Its shape (fake drops, thin bars, rolls, fills, silent bars, pickups) is learned and stretched to fit this box.
  - **FX lanes:** a riser over the final build, a downlifter on the impact, and a reverse crash that **ends exactly on the drop**. If you load your own reverse crash sample, its length is used.
  - **Kick Thin:** for the thin bars, put a high-passed copy of your kick on that track.
- **Intro Half:** the build zone (auto, 4 or 8 bars), the build type (snare, clap, kick, hats or toms), what plays before it, plus pause, pickup and gap.

**DICE** gives a new pattern with the same settings. **<** and **>** step back and forward through earlier results, so you never lose one you liked. **L** on a lane locks it: the dice changes everything else. **M** mutes a lane in this box.

## Drops (the whole-song clips)

Drop lanes: **Kick Primary, Kick Secondary, Kick Third, Rolling Kicks, Hardcore Stabs, Bass, Mid Bass, Rumble**, Closed Hat, Open Hat, Ride, Clap, Snare, Ghost Snare, Rim, Shaker, Conga/Bongo, Cowbell, Tambourine, Metal Hit, Toms, Crash, Impact and Screech Stab. **LANES** opens the lane manager: switch lanes on or off, rename them, change their sound type and MIDI note, reorder them, and add more percussion lanes.

- **Kick (per drop box):** pick which kick plays in that section, on learned tracks and from scratch. **Primary** puts 4/4 on Kick Primary. **Secondary** puts 4/4 on Kick Secondary and silences Primary. **Rolling** puts 4/4 on Kick Third plus the rolling hits on Rolling Kicks, and silences Primary and Secondary. Every section starts on Primary. **Rolling Pattern:** 16ths (every 16th between the beats, the default), Classic (one hit before each beat), Gallop (two) or Off-beat. A breakdown's kick hits (fake drops, kick builds) go on the kick of the drop that comes next.
- **Song Key (top right):** Key and Scale (Minor, Major, Phrygian). Learning a track detects it from the low end of the drops (shown in the status line; change it if it's wrong). Lanes that follow the key play its root in their own octave: Bass G1, Mid Bass G2, Screech Stab G3 in G. Octaves and fifths in their patterns stay; other jumps move into the scale. Hardcore Stabs and the kicks keep their notes (tuned samples). The lane manager has a **Key** tick and octave for each lane.
- **Standard first:** drop lanes play their standard groove most of the time; **Variation** (default 25%) brings in changes, mostly at the phrase ends. At 0 it's the pure standard groove. The open hat's standard is every off-beat, an 8th long, velocity 100.
- **Off-beat:** wherever the open hat plays, the closed hat leaves out the "&" (16ths) or moves to the "e" and the "a" (off-beat 8ths), the ride goes on the beat and the rim moves off the "&".
- **Screech Riser** (after Screech Stab, follows the key, root in octave 4: F4 in F). Off until you tick IN. Modelled on Crowd Operator - Restricted, bars 24-40:
  - **In a breakdown** it builds the fake drop: Pump (the screech on every beat, a minor third up, softer hits on the "&"), Drop-out (each beat slides from a tone above down to the root, everything else drops out), Pump, Riser (the 16ths climb a semitone at a time to a semitone under the octave). 6 bars by default (Screech Riser Length 2/4/6/8), ending 2 bars before the drop - or lined up with the breakdown's own fake drop when it has one. Box switches (shown when it's IN): **Drop-out Mutes Others** (on), **Kicks In Fake Drop** (off - the rumble does the kick's job), **Sweeps Around It** (on: a sweep on the Riser lane in the 2 bars before and after).
  - **In a drop** it adds tension at the end: **Fall** (the 16ths step down) into a breakdown, **Climb** into another drop. **Screech Tension**: 1 or 2 bars.
  - Its climb stays chromatic (it isn't snapped to the scale), and Humanise leaves it alone.
- **Rumble** (after Mid Bass, follows the key, root in octave 1): a trigger on every beat in drops; in breakdowns it's IN automatically inside a Screech Riser window (not in the drop-out bar), or tick it. The pumping comes from your rumble chain: kick or sine in Simpler > reverb 100% wet > distortion > EQ (low-pass ~200 Hz) > Compressor sidechained from a muted ghost kick (the same MIDI works for the ghost kick).
- **Hardcore Stabs:** hardcore kicks used as stabs. In drops they work like Screech Stab (a hit on the 1 every 4 bars at low energy, more stab rhythms as energy rises; STD = the 1 every 2 bars plus the "&" of beat 3). They're IN by default in small minis and minis.
- **Bass and Mid Bass:** the standard off-beat bass (the "&" of every beat) in every bar a kick plays, whichever kick the section uses, on learned tracks too. They're there so the bass lines up with the kick from the start; change the notes later in Ableton. MIDI notes default to C1 (Bass) and C2 (Mid Bass).
- **IN (include):** tick it on a lane and that lane plays in this section from bar 1, whatever the energy or build-up. In an outro it stays to the last bar while the unticked lanes strip out (for example kick and ride at the end instead of kick and closed hat). M still mutes it. Click a lane's name for **Include (IN) in every drop** or **Back to auto in every drop**.
- **Dice Lanes (per drop box, off by default):** the dice also picks which optional lanes play, so each roll changes the line-up, not just the patterns. More lanes join at higher energy. The kick, bass, closed hat and clap always play, and IN, M and L lanes are left alone.
- **Lane panel (bottom left, drops and breakdowns):** click a lane's name to pick it (right-click the name for samples and the other options). The panel sets that lane on its own in the selected box:
  - **Energy** (drops): Box = follow the box, or the lane's own value; lower comes in later and plays sparser, 85% and up plays from bar 1.
  - **Variation:** Box, or the lane's own (where the box has a Variation setting).
  - **Density** 50-150%: fewer hits (the weaker ones go first) or extra ghost 16ths, same pattern style.
  - **Level** 50-150% velocity, **Pitch** -12 to +12 semitones (moves the MIDI note).
  - **Comes In At** (drops): Auto, or a bar of the box.
  - **Rate:** Standard (the lane's standard groove), 1/4, 8ths off-beat, 1/8, 1/16 or 1/32: how often the lane hits, in the bars it plays. The note length follows it; Density thins or fills the grid.
  - **< DICE >:** a new pattern for this lane only, with its own history. The box DICE still rolls it too.
  - **RESET** (follow the box again) and **ALL DROPS / ALL BREAKS** (copy the settings, not the dice, to every drop or every breakdown).
  - A lane with its own settings shows a dot after its name. STD greys out Variation, Density and the dice; L (lock) greys out the dice but Level and Pitch still apply.
- **Layers come in** every 4, 8 or 16 bars, counted across the whole drop (drops joined by small minis count as one).
- **Energy builds through the track:** moderate after the intro, rising to the **main drop** (the drop after the longest full breakdown) at 100%. Drops after it sit at 85%, and the outro is lighter. Set a box's energy yourself with Energy: Manual.
- **Style:** Hard Techno, Industrial, Hard Groove or Schranz. Plus variation (pattern B after a break, and changes every 8 bars), fills at phrase ends and before breaks (snare runs, tom runs, hat drop-outs), screech stabs, swing and humanise.
- **Per box:** mute lanes, lock lanes, and dice. Every change updates the whole-song clip.
- **STD (standard groove):** switch it on for a lane and that lane plays its basic groove in this box: clap on 2 and 4, kick four on the floor, closed hat 16ths (or off-beat 8ths: *Standard Closed Hat*), open hat on the off-beats, and so on. **The dice leaves STD lanes alone**, and fills don't touch them, but they still come in at their usual point in the build-up and follow the energy and mutes. Click a lane's name for **Standard in every drop** or **Back to generated in every drop**. Unlike L (lock), which freezes whatever pattern a lane has, STD always gives the clean standard pattern, even after you resize the box.

### Mix Check
An **8-bar MIX CHECK** box sits after the outro (on a learned track it's past the end of your track, so it takes nothing from the song). **Every drop lane plays at once** (the kicks take turns, 2 bars each: Primary, Secondary, then Third + Rolling, with the bass under all 8 bars), so you can balance all your sounds in one place. It's part of the whole-song clips, so the last 8 bars of every lane are your balancing section.
- **Variation 0** (the default): every lane plays its standard groove. Turn Variation up to hear your drops' real patterns instead.
- Style, the closed hat switch (16ths or off-beat 8ths), swing and humanise are on the box. Stretch it to change its length.
- Delete it like any box; right-click the timeline → **Add the 8-bar mix check at the end** to bring it back (or the MIX CHECK part in scratch mode).

## Learning the parts

When the plugin learns a track it sets every box up to match it - automatically; change anything and the box follows your change:

- **Clap / Snare:** muted in drops where the track has no clap on 2 and 4.
- **Open Hat:** IN on every off-beat where it rings on the "&"; out where it doesn't.
- **Closed Hat:** 16ths, off-beat 8ths or 1/8 to match the track.
- **Breakdowns replicate the track** (every breakdown-type box: intro, minis, filler, full; **Replicate Track** on the box, on by default):
  - **Kicks beat by beat:** full kicks where the track has them, Kick Thin on thin bars, nothing where its kick is silent (the plugin's own kick builds only where your track has them). Round trip on Restricted: the learned kicks played back match the track on 98.5% of beats (99.7% in the breakdowns).
  - **Snare rolls and builds:** the track's hits in dense bars (6+ hits); elsewhere the snare stays generated (scattered hits in a full mix aren't reliable yet).
  - **Hats and open hats** as heard, and the **pauses** (the drums rest where the track's drums rest).
  - **Claps** wherever the track has them (on every beat, on 2 and 4, fills), **toms** on the e, & and a, **thin kicks** in bars heard as "no kick" (quiet low kicks on every beat), **hardcore stabs** as stabs (not kicks), and the **riser** where the track's riser climbs (2+ bars).
  - **The screech riser's own notes** where the screech is known to play (a learned Screech Riser window, or where it takes over from the acid): exact pitches (a climbing screech runs through every semitone, so no key snapping), its rhythm, re-triggered where it pulses. Where it isn't heard clearly, the generated screech stays.
  - Tested hit by hit against the producer's own MIDI for Bounce Back (Tools/answers): bars 37-40 kick thin 12/14, toms 35/36, claps 13/15, snare 14/20, stabs 6/6; screech riser 153-160 95/103 16ths found, 76% at the right pitch.
  - Sweeps, crashes and screech hits outside those places stay generated for now.
- **Screech:** tension in the small minis where the track has a screech; the fake drop (Screech Riser) lined up with your kick returns inside the breakdown, keeping their kicks, with the drop-out where your kicks stop (or a drop-out bar heard in the audio when there are no kicks).
- **Acid:** the Acid lane IN where the acid plays (from the bar it starts to the bar it ends). The detector compares each bar with the track's own drops (filled 16ths, changing notes, a sawtooth harmonic ladder); because it loses the acid while it climbs out, an acid that ends near a breakdown carries 4 bars into it and hands over to screech stabs. Tested on Bounce Back (acid 89-152 found as 88-152) and Restricted (no acid, none found); check it on your tracks.
- **Outro:** its type (Low-cut fade, Strip-down, Kick out with hats riding, Hard stop), where the kick stops and where the low end fades. A fading tail of the last drop moves into the outro.

## Bass layers (Bass Full / Bass Wide / Bass Punchy)

A layered roller is three bass sounds on the same notes. **Bass Full** (was Bass) carries the bite and growl, **Bass Wide** (was Mid Bass) the body and width, **Bass Punchy** (new) the tight punch between the kicks. Older sets are renamed automatically.
- **Learned:** the bass rhythm bar by bar from the attacks in 100-300 Hz on the e, & and a (the beat is the kick's, and the sidechain ducks the bass there). A rolling bass (& and a heard): Full and Wide play every 16th (Wide's beat softer), Punchy the steps heard. An off-beat bass: all three on the &. Always on the track's key root.
- **Drops:** the learned rhythm replaces the generated bass where it was heard. **Breakdowns and intros:** the three layers are ticked IN where bass was heard.
- **Tested** against the producer's MIDI for The Age Of Love's intro and drop (bars 1-22): Full 336/352, Wide 336/352, Punchy 236/312 (its beat hits from bar 11 sit under the kick, where the mix can't show them).
- **Cards** carry each layer's chain (from the producer's own settings, in stock devices): the duck from the kick, the EQ moves that make each layer, Auto Filter, Utility Bass Mono on Full.

## Kick Top

The kick's click and body with no low end, on its own lane (right after Kick Thin, track 6 of 33).
- **Learned:** a hit on the beat with the drop kick's body (300 Hz-1 kHz) about as loud, but 20 dB+ less below 120 Hz, 3+ beats a bar over 2+ bars. Those beats play on Kick Top in breakdowns and intros, and they are never taken for pauses or claps.
- **Layered kicks:** when 8+ bars of top kicks match the drop kick's top, the drop kick is that top with a sub under it, so drops get **Kick Top: Layer** (Kick Top on every kick).
- **From scratch:** breakdowns have **Kick Top: Off / Every beat / Replaces kicks**; drops have **Kick Top: Off / Layer**.
- Tested on The Age Of Love (Charlotte de Witte & Enrico Sangiuliano remix): top kicks on 59 of 60 beats in bars 1-15, layered in the drop; none found in Restricted, Tunnel Vision or Crowd Operator.

## Lane cards

Click the **(i)** at the start of any lane for its card: what the lane is for, what sound to load, an **Ableton stock device chain with settings** (EQ Eight, Saturator, Roar, Glue Compressor, Auto Filter, Hybrid Reverb...), routing (group, sidechain from the kick, sends), and **what was learned from your track**: the key for pitched lanes, delay times at the tempo, the top kick's high-pass point, a low-passed stretch that opens up (Auto Filter automation with bar numbers). **COPY CARD** copies it.

## REPAIR

The **REPAIR** button (top right of the lane panel, on breakdowns and drops) makes each lane's groove solid when the copying missed something or the engine played a stray hit:
- **Fill Gaps** (click): the bars of each 8-bar phrase vote on every 32nd step. A step most of them play but one bar missed is **filled in** (its velocity following the lane's build); a lone hit no other bar plays is **taken out** (several odd hits together are a fill and stay). Phrase-end bars (every 4th bar, the last bar) keep their fills. Across lanes: no closed hat on the open hat's step, no kick on a hardcore stab.
- **Straighten** (right-click): every bar plays the phrase's main pattern (fills kept).
- **Highlighted:** filled-in hits are drawn **outlined**, taken-out hits show **faint** where they were.
- **UNDO REPAIR** (the button again, right-click → Undo, or Cmd+Z). Locked, muted and your-own-pattern lanes aren't touched. Saved with the set.
- On Bounce Back's breakdown REPAIR took the toms to 36/36 and the snare from 14 to 18 of 20 hits.

## GROOVE LOCK

**GROOVE LOCK** sits next to REPAIR and works on its own or together with it (each has its own undo). Each 8-bar section becomes **one groove every lane follows**: every lane plays the pattern most bars of the section agree on, hits off the 16th grid snap onto it, and the lanes lock together (no closed hat on the open hat's step, an open hat sitting on the kick moves to the off-beat, no kick under a hardcore stab). The groove can change from one section to the next; phrase-end bars keep their fills; a bar where a lane is silent stays silent (a drop-out isn't filled in). Added hits are outlined, removed ones faint. **UNDO LOCK** (the button again) takes it off. Saved with the set.

## Confident or nothing

Learning keeps things simple and groovy: a part is only copied when the detector is really sure of it (a clap or snare has to stand 8 dB over the bar, toms 7.5 dB, and come in runs of bars; a clap also has to ring, so a thin kick's click isn't a clap). A quiet hat that lands on the same step of every beat counts as sure, though: it's part of the groove. The open hat is found by its sound (more body, 3.5–8 kHz against 8–15 kHz), not only by how long it rings, because an open hat choked by the closed hat a 16th later can't ring (Time for Acid: open hat on the e, closed hats on the & and the a). An open hat can also be **stacked** on a closed hat's step (No Signal: closed hat on 1 and the &, open hat on the & too): that step's hat is louder and rings on 30–50 ms after the attack compared with the plain closed hat, so both play there and GROOVE LOCK keeps both. A choked open hat on its own step wins over stacking. The open hat's step is steadied over each 8-bar phrase. Anything heard but not sure is left out, and a **faint dot** next to the lane's name says so; tick **IN** to get that lane's standard groove there and shape it with the lane settings.

## Lead-in, tail and the Noise lane

- **Learned track:** the noise swell before the first downbeat goes on the **Noise** lane (always the bottom track), and the tail after the outro too. The status line says where bar 1 sits in the file. The MIDI is on the grid: warp the clip with 1.1.1 on bar 1's downbeat and drop the MIDI at the same bar. For a clip you use unwarped, right-click a drag button and turn on **Line up the MIDI with the audio file**. If the first sound isn't on a beat, it warns you: Ableton's auto-warp puts 1.1.1 on the first sound, so right-click the first kick in the clip and choose **Set 1.1.1 Here** (Time for Acid: the first sound is at 0.65 s, half a beat before the first kick at 0.86 s).
- **From scratch:** whole-song files get a ½-bar lead-in (the Noise swell) and a ½-bar tail; right-click a drag button for none / ½ bar / 1 bar. Drop the file that much before bar 1.
- Single-box clips never carry a lead-in.

## Velocity shapes

The **VEL** button in the lane panel (per lane, per box; **apply to all** copies it to every lane) picks how the hits' velocities move: **Humanised** (the default), **Flat**, **Wavy** (rate, depth, sine/triangle/saw/square, phase), **Ramp Up / Ramp Down** (over the box), **Accent Pattern** (16 or 32 steps you draw; built-in presets On-beat, Off-beat, Chiggity, 3 over 4, Build; your own saved in Music/WOLLER/Breakdown Builder/Accent Presets.txt) and **Alternate** (every hit the lane plays, loud/soft, every N, start soft or loud). Humanise goes on top. The shape follows the song position, so it carries across boxes. The button shows the shape's short name.

## Your own patterns

Have a groove you like better? Put your own pattern on a lane and the plugin plays it **wherever that lane plays**. The engine still decides *where* (energy, build-ups, strip-outs, Comes In At, learned bars); your pattern is *what* plays there.

- **Load:** drag a MIDI file onto a lane name (or a clip straight out of Ableton), or right-click the name → **Load pattern (MIDI file)...**. Then pick **This box / All drops / All breakdowns / Drops and breakdowns**.
- **Only where the lane plays:** in a 16-bar drop where the open hat plays 8 bars, your pattern plays on those 8 bars. A bar the lane comes into halfway, or leaves before its last beat, gets your pattern only for that part.
- **Fills stay:** the engine's phrase-end fills (snare runs, tom fills, drop-outs) are kept.
- **Length:** a 1-bar (4-beat) pattern repeats every bar; 2, 4 or 8 bars loop in step with the box. A clip dragged from later in a song starts at its first bar.
- **Pitch:** drum lanes play their own note. Key lanes (Bass, Mid Bass, Screech, Acid, Rumble) keep your intervals: write it in C and it plays in the song's key.
- **Humanise** (right-click the name): **Off** (exactly as written), **Velocity** (accents on the beat, softer off-beats and 16ths) or **Velocity + Timing** (tiny shifts too). The amount follows the box's Humanise knob. When you load a pattern: all notes at one velocity on the grid → Velocity; already varied → Off.
- **USR** on the lane shows where your pattern is active (it takes the place of STD). The dice and Variation leave it alone. Click **USR** to go back to generated in that box, or right-click → **Back to generated** for every drop or breakdown. M still mutes it and L still locks it.
- **Where:** every drop lane in drop boxes; in breakdowns the lanes you tick IN (Screech Stab, Ride, Shaker...). The breakdown engine's own lanes (Kick, Snare, Clap, Hats, Toms, Crash, Riser) stay as they are for now.
- **Library:** patterns are saved with the set, and a copy of each file goes into **Music / WOLLER / Breakdown Builder / Patterns**. Right-click a lane → **Pattern library** or **Patterns in this set** to use one again.

## Vocal lane

**Vocal Chop** sits right above Vocal: an empty lane for now (its own track in every file, ready for your chops; you can load your own pattern on it).

Last of the drop lanes (C3: your vocal plays at its own pitch). It marks where vocals and vocal shots go - often the "blank" spots in intros and breakdowns are vocals. **Vocal Style** (shown when it's IN): **Section** (a long note per vocal section, for a vocal loop or phrase), **Shots** (a shot on beats 1 and 3 of each vocal bar) or **Fill** (shots in the pauses and the space before the drop).

On learned tracks it's placed automatically where vocals are heard: a voice on its own (clearly pitched, the pitch moving, the spectrum changing syllable by syllable), the **gap rule** (the drums pause and something voice-like fills the space) and, in intros, the **bridge** (a vocal near both ends carries on under the kicks in between). Never where acid was found. Tested on Crowd Operator (intro, 32-33, 40-41), Tunnel Vision (the whole intro, vocals with the kick under them) and Bounce Back (its acid breakdown isn't taken for vocals). Untick it where it's wrong.

## Acid lane

After Screech Riser, follows the key (a Line plays around the root in octave 2). Off until you tick IN (or the learner does). Settings on the box when it's IN:

- **Acid Style:** **Loop** (one long C3 note over the section: put your acid loop in Simpler, it plays at its own pitch), **Phrase** (a C3 note every 4 bars, for one-shots) or **Line** (a 303-style line in 16ths, in key, with accents and slides).
- **Acid Climb:** the last 3 bars of an acid section step up (Loop/Phrase: +3, +7, +12 semitones; Line: the line moves up).
- **Acid Ends Into:** Nothing, or **Screech Stabs** - the Screech Stab lane scatters after the acid (sparse and high, denser and climbing, the last bar empty before the drop).
- **Call & Response:** Off / 4+4 / 8+4 / 8+8 - acid, a gap bar, then the screech answers on the Screech Stab lane (with the acid's own notes in Line style).
- **Screech Stab Style** (breakdowns, when Screech Stab is IN): Shape (follows the breakdown's accents) or **Scatter**.

## Every lane in breakdowns

A breakdown box lists every track, in the same order as the drops. The breakdown engine's own lanes (Kick, Kick Thin, Snare, Clap, Toms, Closed Hat, Open Hat, Crash, Riser, Reverse Crash, Downlifter) work as before. Every other lane (Hardcore Stabs, Screech Stab, Ride, Rim, Shaker, Conga, Cowbell, Bass...) has an **IN** box and stays empty unless it's ticked. A ticked lane follows the breakdown's shape: stabs land on the breakdown's accents (a few per bar, more where it's busier, always the last hit before the drop), grooves play where the breakdown plays and go quiet in its pauses, and Bass sits on the off-beat after each breakdown kick. Pick the lane for Comes In At, Density, Pitch, Level and its own dice. Right-click the name for **Include (IN) in every breakdown** / **Out of every breakdown**.

## Into Ableton

- **Drop boxes:** each lane's red arrow drags out **one clip for the whole song, drops only**, with gaps where the breakdowns are. **Drop it at the bar the plugin shows** (song bar 1; normally Ableton bar 1).
- **FULL SONG** (bottom row): everything in one file - intro, drops, breakdowns, outro and the mix check - every lane on its own track, from bar 1. **Drops drag: Full song** makes each lane's arrow drag that lane across everything.
- **Drops drag: This section** (bottom right): drop boxes drag just the selected box instead, as a clip covering only its bars, like a breakdown, with the same notes as that part of the whole-song clip. Drop it at the box's first bar (shown in the plugin). DRAG ALL LANES then gives all lanes of just that box, and it works on the mix check too. Handy for re-dicing one drop: drop the new section over the old one.
- **Breakdown boxes:** each lane drags out just that breakdown, as its own clip covering only the breakdown's bars. Drop it at the breakdown's first bar (shown in the plugin) **onto the same track as that sound's drop clip**: the drop clips leave a gap there, so it fills the gap and nothing is overwritten.
- **DRAG ALL LANES:** every lane in one multi-track MIDI file. It's the whole song (drops only, from bar 1) on a drop box, or this breakdown (at its bar) on a breakdown box.
- **Every multi-track file has the same tracks in the same order**, blank where a box has nothing: every enabled drop lane in the lane manager's order (the four kick lanes first, then Kick Thin, Hardcore Stabs, Bass, Mid Bass and Rumble), then the breakdown-only sounds (Riser, Reverse Crash, Downlifter): 35 tracks by default, Noise always at the bottom (Kick Top after Kick Thin; Bass Full, Bass Wide, Bass Punchy, then Rumble; Screech Riser, Acid, Vocal Chop and Vocal after Screech Stab). So the breakdown's kick lands on the kick track of the next drop, its snare on the Snare track, and so on. A breakdown note on a drop lane's track uses that lane's MIDI note. Ableton should give each lane its own track when you drop it; if your Live version doesn't, drag the lanes one by one.
- **Empty lanes (bottom right):** Ableton skips tracks with no notes when you drag in a multi-track file, which would shift every lane below. So every empty lane gets a keep-alive and arrives as its own clip:
  - **Silent message** (default): one controller message that does nothing (CC 20). Empty lanes arrive as empty clips, with no sound.
  - **Tiny note:** if lanes still shift with the silent message, choose this. Each empty lane gets one note on the lowest key (C-2) at velocity 1, one tick long.
  - The empty clips sit only in the breakdown's bars (the gap in the drop clips), so they don't remove anything. Keep them or delete them.
  - **Workflow:** drag the main (DRAG ALL LANES on any drop) in at bar 1: it creates every track. Then drag a breakdown's DRAG ALL LANES onto the **first of those tracks** at the breakdown's bar: every lane lands on its own track.
- **DRAG ALL BREAKS:** every breakdown in the song in one file, from bar 1, with the same track layout. It covers the whole song, so put it on its own set of tracks (or drag breakdowns one by one onto the drop tracks).
- **Song bar 1 = Ableton bar** (top right): if your track doesn't start at bar 1 in your arrangement, set it here. Learning live sets it for you.
- MIDI notes default to **C3 (60)**, which plays a Simpler at the sample's own pitch. Toms and rolls with *Roll Rise* move up and down from there. Change a drop lane's note in the lane manager.
- MIDI files are saved in `~/Music/WOLLER/Breakdown Builder/MIDI/<track>` and never overwrite each other.

## Preview

- Every lane plays a **built-in sound**, or **your sample**: drop a WAV on the lane's name, or click the name to load or clear one.
- **PREVIEW BOX** plays the selected box. **LOOP** repeats it, with changes swapping in as you make them. **S** solos a lane.
- **TRACK UNDER** plays your learned track underneath, at this box's place in the song.
- **PLAY WITH ABLETON:** when Ableton plays, the whole song's MIDI (drops and breakdowns) plays in time with your arrangement.

Your Ableton set remembers everything: the timeline, every box's settings and dice history, locks and mutes, lanes, shapes and samples (stored inside the set). The track audio for TRACK UNDER is reloaded from its file if it's still there.

## Get the Mac plugin (GitHub build)

1. Create a new **private** GitHub repository, for example `BreakdownBuilder`.
2. Click **uploading an existing file** and drag in everything *inside* this folder (`Source`, `Tools`, `CMakeLists.txt`, `README.md`, `screenshot.png`), not the folder itself. Commit.
3. The browser skips the hidden `.github` folder, so add the build script by hand: **Add file → Create new file**, named exactly `.github/workflows/build.yml`. Paste in the contents of the separate `build.yml` file and commit.
4. Open **Actions** and wait for the green check (about 10-15 minutes). The **Package** step should say `Architectures: x86_64 arm64` and `Universal build OK`. If the plugin isn't universal, the build stops there with a red cross.
5. Download **BreakdownBuilder-macOS**, unzip it, then double-click **BreakdownBuilder-VST3-mac.zip**. If the artifact download times out, the same zip is under **Code → Releases**.
6. If GitHub has no free Mac ("not acquired by runner" or "capacity"), click **Re-run failed jobs**. If it keeps failing, change `runs-on: macos-latest` to `runs-on: macos-15-intel`; the result is still universal.

## Install on your Mac

1. Move **Breakdown Builder.vst3** into `~/Library/Audio/Plug-Ins/VST3/`.
2. In Terminal, unblock it, then check that it's universal (this should print `x86_64 arm64`):
   ```
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Breakdown Builder.vst3"
   lipo -archs ~/Library/Audio/Plug-Ins/VST3/"Breakdown Builder.vst3/Contents/MacOS/Breakdown Builder"
   ```
3. Quit Ableton (Cmd+Q) and reopen it. In **Settings → Plug-Ins**, hold **Option** and click **Rescan**. It appears under **Plug-Ins → WOLLER → Breakdown Builder**, with **v1.2.0** in its top-left corner.

**If Ableton won't load it,** check Ableton's log before changing anything:
```
grep -i "breakdown builder" ~/Library/Preferences/Ableton/Live*/Log.txt | tail -30
```

## Build and test locally

You need CMake 3.22+ and a C++17 compiler (Xcode on a Mac). JUCE 8.0.4 downloads automatically.
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target BreakdownBuilder_VST3
```
Engine tests (detection, every generator and setting, editing, sounds, a render-and-learn-back round trip). The WAVs are optional:
```
g++ -O2 -std=c++17 -ISource -ITools Tools/EngineTest.cpp Source/Model.cpp Source/Analyzer.cpp Source/Generator.cpp Source/Synth.cpp Source/LaneCards.cpp -o EngineTest
./EngineTest [full_track.wav] [8bar_breakdown.wav] [40bar_breakdown.wav] [more tracks: see the top of Tools/EngineTest.cpp]
```
Plugin tests: add `-DBB_BUILD_TESTS=ON`, then run `BbTest out full_track.wav [8bar.wav 40bar.wav]`. It checks learning from a file and live, MIDI files, preview (box, track under, with Ableton), samples, shapes, dice, scratch mode, and saving and reopening the set, then saves screenshots.

## Versions

- **v1.11.2:** Stacked open hats: an open hat on the same step as a closed hat (same band, different hit) is found from its louder attack and longer ring, and both hats play; GROOVE LOCK keeps both. No Signal's answer key is in the tests.
- **v1.11.1:** Hats: quiet hats that play every beat are kept; the open hat is found by its sound, so a choked open hat on the e (Time for Acid) comes out right, with the closed hat on the & and the a; drops get the same ("Standard Closed Hat: The & and the a"). The MIDI is on the grid by default (lining up with the unwarped file is a right-click option). Time for Acid's bar-6 FIX files are in the tests.
- **v1.11.0:** GROOVE LOCK (one groove per 8-bar section, all lanes in sync; separate from REPAIR). Confident-or-nothing learning (unsure claps, snares and toms left out, shown by a faint dot). Lead-in and tail: the learned noise swell on a new Noise lane at the bottom, whole-song MIDI lined up with the audio file, the first-downbeat info and the auto-warp warning; from scratch a ½-bar lead-in and tail. Velocity shapes per lane (Humanised, Flat, Wavy, Ramps, Accent Pattern with presets, Alternate). 35 tracks.
- **v1.10.0:** Bass layers: Bass Full (was Bass), Bass Wide (was Mid Bass), new Bass Punchy; the bass rhythm learned bar by bar and written on the three layers in the track's key; cards from the producer's settings. 34 tracks.
- **v1.9.0:** Kick Top lane (learned top kicks, layered drops, breakdown options), 33 tracks. Lane cards with Ableton stock devices, settings, routing and what was learned. Claps need to be loud enough (a bass note's overtones aren't claps). Filter openings learned.
- **v1.8.0:** Breakdown copying hears more: claps anywhere, toms, thin kicks under "no kick" bars, hardcore stabs (no more fake kicks), the riser, and the screech riser's notes (exact pitches, rhythm). REPAIR button (Fill Gaps / Straighten, outlined and faint highlights, undo). Answer-key tests against the producer's MIDI.
- **v1.7.2:** New Vocal Chop lane above Vocal (empty for now). 32 tracks.
- **v1.7.1:** Your own patterns: drag a MIDI file onto a lane and it plays wherever that lane plays (fills kept, partly played bars respected), in this box, all drops, all breakdowns or both. Pattern Humanise (Off / Velocity / Velocity + Timing, smart default). USR marker, pattern library.
- **v1.7.0:** Learned breakdowns replicate the track: kicks beat by beat in every breakdown-type box (intros too), snare rolls and builds, hats, open hats and pauses (Replicate Track switch); round-trip check of the kicks. Vocal lane (Section / Shots / Fill), placed automatically on learned tracks. Box settings go to four columns when there are many. 31 tracks.
- **v1.6.1:** Learned breakdowns write your kick returns (full kicks on 4/4 bars, Kick Thin on thin bars, and single kicks on their own beats, like Bounce Back's downbeat every other bar) - before, follow mode left them out. The learned fake drop lines up with your kick returns, keeps their kicks and puts the drop-out where your kicks stop (or none).
- **v1.6.0:** Learning the parts (clap, hats, open hat, screech tension and fake drop, acid, outro type) sets every box up automatically. Acid lane (Loop / Phrase / Line, Climb, Ends Into screech stabs, Call & Response). Screech Stab Scatter. Outro styles, also on learned tracks (they're made now, not left empty). DRAG FULL SONG and Full song lane drags. 30 tracks.
- **v1.5.0:** Screech Riser lane (the Restricted fake drop in breakdowns, Fall/Climb tension at the end of drops) and Rumble lane. Fake-drop switches on breakdown boxes. 29 tracks.
- **v1.4.1:** Song Key with detection; Bass, Mid Bass and Screech Stab follow it. Rate in the lane panel. Grooves start from the standard (Variation 25% by default). Open hat on every off-beat; closed hat, ride and rim stay clear of it.
- **v1.4.0:** Hardcore Stabs lane. Breakdowns list every lane: the engine's own lanes work as before, every other lane has IN and follows the breakdown's shape (Hardcore Stabs IN by default in minis). Clean MIDI: no overlapping, duplicate or tiny notes on one pitch (they could make clips play wrong in Ableton). 27 tracks.
- **v1.3.2:** Lane panel: click a lane name to set its own Energy, Variation, Density, Level, Pitch, Comes In At and lane dice, per box, with ALL DROPS / ALL BREAKS. Box settings are now in three columns.
- **v1.3.1:** Bass and Mid Bass lanes (off-beat bass under the kick). IN tick per drop lane, and Include in every drop. Dice Lanes switch: the dice picks the line-up. Drops drag: Whole song / This section. Multi-track files now have 26 tracks.
- **v1.3.0:** Four kick lanes (Kick Primary, Kick Secondary, Kick Third, Rolling Kicks) with a Kick choice per drop box, on learned tracks too; a Rolling Pattern choice; breakdown kicks follow the next drop's kick; the mix check gives each kick 2 bars. Multi-track files now have 24 tracks with the kicks first. Sessions saved in older versions get the new lanes.
- **v1.2.0:** Empty lanes in multi-track files get a keep-alive (a silent controller message, or a tiny note), so Ableton can't skip them and every lane lands on its matching track.
- **v1.1.2:** Every multi-track file (whole-song drops, one breakdown, all breakdowns) has the same tracks in the same order, blank where a box has nothing, so kick matches kick and snare matches snare. Breakdown clips cover only the breakdown again, so they drop onto the same tracks as the drop clips without overwriting them (this replaces the v1.1.1 change).
- **v1.1.1:** Breakdown clips line up like the drop clips: they start at song bar 1 with the breakdown in its place, so every drag goes in at bar 1.
- **v1.1.0:** The 8-bar Mix Check after the outro (every drop lane at once, standard grooves at Variation 0). STD switch per drop lane, plus Standard / Generated in every drop. Standard closed hat switch (16ths or off-beat 8ths). The Delete key removes the selected box.
- **v1.0.0:** First release. Learning from a file or live, start from scratch with templates and a parts palette, timeline editing, every breakdown type with Extreme, follow-your-kicks and learned shapes, dice with history, lane lock and mute, the drop arrangement with energy building to the main drop, the lane manager, whole-song and per-breakdown MIDI drags, built-in sounds or your samples, and preview with your track underneath or in time with Ableton.

## Licence note

Built with JUCE (AGPLv3 or JUCE's commercial licences). It's fine for personal use; check JUCE's licence before selling it.
