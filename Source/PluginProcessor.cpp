// Breakdown Builder (WOLLER) - plugin processor.
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String safeName (juce::String s)
{
    s = s.replace ("#", "s");
    juce::String out;
    for (auto c : s)
        out << (juce::CharacterFunctions::isLetterOrDigit (c) || c == ' ' || c == '-' || c == '_' || c == '.' ? juce::String::charToString (c) : juce::String ("_"));
    return out.trim().substring (0, 60);
}

juce::File uniqueFile (const juce::File& dir, const juce::String& base, const juce::String& ext)
{
    auto f = dir.getChildFile (base + ext);
    for (int n = 2; f.exists(); ++n) f = dir.getChildFile (base + "_" + juce::String (n) + ext);
    return f;
}

bool readAudio (const juce::File& file, double maxSeconds, juce::AudioBuffer<float>& out, double& fileSr, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr) { error = "Can't read " + file.getFileName() + " (use WAV, AIFF, FLAC, MP3 or OGG)"; return false; }
    if (r->lengthInSamples < 16) { error = file.getFileName() + " is empty"; return false; }
    if (r->lengthInSamples > (juce::int64) (r->sampleRate * maxSeconds)) { error = file.getFileName() + " is too long"; return false; }
    fileSr = r->sampleRate;
    out.setSize ((int) juce::jmin (2u, r->numChannels), (int) r->lengthInSamples);
    r->read (&out, 0, (int) r->lengthInSamples, 0, true, out.getNumChannels() > 1);
    return true;
}

juce::String notesToString (const std::vector<bb::Note>& v)
{
    juce::String s;
    for (auto& n : v) s << juce::String (n.beat, 4) << ":" << juce::String (n.len, 4) << ":" << n.note << ":" << n.vel << ";";
    return s;
}

std::vector<bb::Note> notesFromString (const juce::String& s, int lane)
{
    std::vector<bb::Note> v;
    for (auto& tok : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto p = juce::StringArray::fromTokens (tok, ":", "");
        if (p.size() < 4) continue;
        bb::Note n;
        n.lane = lane;
        n.beat = p[0].getDoubleValue();
        n.len = p[1].getDoubleValue();
        n.note = p[2].getIntValue();
        n.vel = p[3].getIntValue();
        v.push_back (n);
    }
    return v;
}
} // namespace

BbProcessor::BbProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    builtIn.build (sr, 120.0, 4.0);
    rebuildEvents();
    startTimerHz (15);
}

BbProcessor::~BbProcessor()
{
    stopTimer();
    if (worker.joinable()) worker.join();
}

bool BbProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return l.getMainInputChannelSet() == out;
}

// ================================================================ song changes
bb::GenOptions BbProcessor::genOptions() const
{
    bb::GenOptions o;
    const juce::ScopedLock sl (sampleLock);
    auto it = laneSamples.find (breakKey (bb::BK_RevCrash));
    if (it != laneSamples.end() && it->second.smp != nullptr)
    {
        const double bpm = song.bpm > 0 ? song.bpm : hostBpm.load();
        const double beats = it->second.smp->size() / sr * bpm / 60.0;
        o.revCrashBeats = juce::jmax (0.25, std::round (beats * 4.0) / 4.0);
    }
    return o;
}

void BbProcessor::songChanged()
{
    rebuildEvents();
    sendChangeMessage();
}

void BbProcessor::rebuildSounds()
{
    const double bpm = song.bpm > 0 ? song.bpm : hostBpm.load();
    builtIn.build (sr, bpm, genOptions().revCrashBeats);
}

bb::SampleRef BbProcessor::soundFor (const juce::String& key, bb::Role role, double lenBeats) const
{
    {
        const juce::ScopedLock sl (sampleLock);
        auto it = laneSamples.find (key);
        if (it != laneSamples.end() && it->second.smp != nullptr) return it->second.smp;
    }
    if (role == bb::Role::Riser || role == bb::Role::Downlifter)
    {
        const double bpm = song.bpm > 0 ? song.bpm : hostBpm.load();
        return builtIn.sweep (role, (int) (lenBeats * 60.0 / bpm * sr));
    }
    return builtIn.get (role);
}

void BbProcessor::rebuildEvents()
{
    auto ev = std::make_shared<EventList>();
    ev->bpm = song.bpm > 0 ? song.bpm : hostBpm.load();
    ev->songStartBar = song.songStartBar;
    const auto opt = genOptions();
    auto makeEv = [&] (const bb::Note& n, bool dropLane) -> Ev
    {
        bb::Role role;
        int base = bb::kBaseNote, key;
        juce::String skey;
        bool keyed = false;
        if (dropLane && n.lane == bb::kDropKickThin)
        {
            role = bb::Role::KickThin;
            key = laneKeyBreak (bb::BK_KickThin);
            skey = breakKey (bb::BK_KickThin);
        }
        else if (dropLane)
        {
            const auto& l = song.dropLanes[(size_t) n.lane];
            role = l.role;
            base = l.note;
            key = laneKeyDrop (l.uid);
            skey = dropKey (l.uid);
            keyed = l.followsKey;
        }
        else if (n.lane >= bb::kNumBreakLanes)
        {
            // a drop lane ticked IN in a breakdown: its own sound and sample
            const auto& l = song.dropLanes[(size_t) (n.lane - bb::kNumBreakLanes)];
            role = l.role;
            key = laneKeyDrop (l.uid);
            skey = dropKey (l.uid);
            keyed = l.followsKey;
        }
        else
        {
            role = bb::breakLaneRole (n.lane);
            key = laneKeyBreak (n.lane);
            skey = breakKey (n.lane);
        }
        Ev e;
        e.beat = n.beat;
        e.key = key;
        e.smp = soundFor (skey, role, n.len);
        // the built-in bass and stab sounds sit on G: in the preview they move to the song key (your own samples play as they are)
        const int keyShift = keyed && laneSampleName (skey).isEmpty() ? ((song.key - 7 + 18) % 12) - 6 : 0;
        e.rate = std::pow (2.0, (n.note - base + keyShift) / 12.0);
        e.gain = (float) std::pow (n.vel / 127.0, 1.5) * (bb::isKickRole (role) ? 0.85f : 0.7f);
        e.group = (role == bb::Role::ClosedHat || role == bb::Role::OpenHat) ? 1 : 0;
        e.chokes = role == bb::Role::ClosedHat;
        return e;
    };
    for (auto& n : bb::wholeSongDrops (song, opt)) ev->song.push_back (makeEv (n, true));
    for (auto& n : bb::wholeSongBreaks (song, opt)) ev->song.push_back (makeEv (n, false));
    std::sort (ev->song.begin(), ev->song.end(), [] (const Ev& a, const Ev& b) { return a.beat < b.beat; });
    const int idx = selectedIndex();
    if (idx >= 0)
    {
        const auto& b = song.boxes[(size_t) idx];
        const bool drop = bb::isDropType (b.type);
        for (auto& n : bb::generateBox (song, idx, opt)) ev->box.push_back (makeEv (n, drop));
        std::sort (ev->box.begin(), ev->box.end(), [] (const Ev& a, const Ev& c) { return a.beat < c.beat; });
        ev->boxLenBeats = b.len * 4.0;
        ev->boxStartBar = b.start;
    }
    const juce::SpinLock::ScopedLockType sl (eventLock);
    events = ev;
}

// ================================================================ learning
void BbProcessor::startWorker (std::function<void()> job)
{
    if (worker.joinable()) worker.join();
    analysing = true;
    worker = std::thread ([this, job] { job(); analysisReady = true; });
}

bool BbProcessor::learnFromFile (const juce::File& file, juce::String& error)
{
    if (analysing.load()) { error = "Still learning the last track"; return false; }
    if (! file.existsAsFile()) { error = "File not found"; return false; }
    learning = false;
    status = "Learning " + file.getFileName() + "...";
    sendChangeMessage();
    startWorker ([this, file]
    {
        juce::AudioBuffer<float> buf;
        double fsr = 44100.0;
        juce::String err;
        pendingAnalysis = bb::Analysis();
        if (! readAudio (file, 20.0 * 60.0, buf, fsr, err)) { pendingAnalysis.error = err.toStdString(); return; }
        const int n = buf.getNumSamples();
        std::vector<float> mono ((size_t) n);
        auto L = std::make_shared<std::vector<int16_t>> ((size_t) n), R = std::make_shared<std::vector<int16_t>> ((size_t) n);
        const float* a = buf.getReadPointer (0);
        const float* b = buf.getReadPointer (juce::jmin (1, buf.getNumChannels() - 1));
        for (int i = 0; i < n; ++i)
        {
            mono[(size_t) i] = 0.5f * (a[i] + b[i]);
            (*L)[(size_t) i] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, a[i] * 32767.0f);
            (*R)[(size_t) i] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, b[i] * 32767.0f);
        }
        pendingAnalysis = bb::analyseTrack (mono, fsr, 0.0);
        pendingTrackL = L;
        pendingTrackR = R;
        pendingTrackSr = fsr;
        pendingName = file.getFileNameWithoutExtension();
        pendingPath = file.getFullPathName();
        pendingFromLive = false;
        pendingReloadOnly = false;
    });
    return true;
}

void BbProcessor::startLiveLearn()
{
    if (analysing.load()) return;
    capture.assign ((size_t) (sr * 60.0 * 12.0), 0);   // up to 12 minutes
    captureLen = 0;
    captureStopped = false;
    captureArmed = true;
    learning = true;
    status = "LEARNING: play your track in Ableton from its first bar. Press LEARN again (or stop Ableton) when it has played through.";
    sendChangeMessage();
}

double BbProcessor::learnedSeconds() const { return captureLen.load() / sr; }

void BbProcessor::stopLiveLearn()
{
    if (! learning.load()) return;
    learning = false;
    captureArmed = false;
    const int n = captureLen.load();
    const double bpm = captureBpm;
    if (n < (int) (sr * 60.0 / bpm * 4.0 * 8.0))
    {
        status = "Not enough audio heard - play at least 8 bars (the whole track is best), then press LEARN again";
        captureLen = 0;   // the buffer is kept: the audio thread may still be finishing a block
        sendChangeMessage();
        return;
    }
    status = "Learning what Ableton played...";
    sendChangeMessage();
    startWorker ([this, n, bpm]
    {
        std::vector<float> mono ((size_t) n);
        auto L = std::make_shared<std::vector<int16_t>> (capture.begin(), capture.begin() + n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = capture[(size_t) i] / 32767.0f;
        pendingAnalysis = bb::analyseTrack (mono, sr, bpm);
        pendingAnalysis.firstBeatSec = std::min (pendingAnalysis.firstBeatSec, 0.05);
        pendingTrackL = L;
        pendingTrackR = L;
        pendingTrackSr = sr;
        pendingName = "Learned from Ableton";
        pendingPath = {};
        pendingFromLive = true;
        pendingReloadOnly = false;
        capture.clear();
        capture.shrink_to_fit();
    });
}

void BbProcessor::finishAnalysis()
{
    if (worker.joinable()) worker.join();
    analysing = false;
    analysisReady = false;
    if (pendingReloadOnly)
    {
        if (pendingTrackL != nullptr)
        {
            auto t = std::make_shared<TrackAudio>();
            t->l = pendingTrackL; t->r = pendingTrackR; t->sr = pendingTrackSr; t->firstBeatSec = trackFirstBeatSec;
            const juce::SpinLock::ScopedLockType sl (eventLock);
            track = t;
        }
        pendingTrackL.reset(); pendingTrackR.reset();
        sendChangeMessage();
        return;
    }
    const auto& a = pendingAnalysis;
    if (! a.ok)
    {
        status = "Couldn't learn it: " + juce::String (a.error.empty() ? "unknown problem" : a.error);
        pendingTrackL.reset(); pendingTrackR.reset();
        sendChangeMessage();
        return;
    }
    bb::Song s;
    s.dropLanes = song.dropLanes;
    s.shapes = song.shapes;
    s.mode = pendingFromLive ? bb::Mode::Learn : bb::Mode::File;
    s.nextUid = song.nextUid;
    bb::songFromAnalysis (s, a);
    s.songStartBar = pendingFromLive ? captureStartBar + 1 : 1;
    song = s;
    trackName = pendingName;
    trackPath = pendingPath;
    trackFirstBeatSec = a.firstBeatSec;
    auto t = std::make_shared<TrackAudio>();
    t->l = pendingTrackL; t->r = pendingTrackR; t->sr = pendingTrackSr; t->firstBeatSec = a.firstBeatSec;
    {
        const juce::SpinLock::ScopedLockType sl (eventLock);
        track = t;
    }
    pendingTrackL.reset(); pendingTrackR.reset();
    int breaks = 0;
    selectedUid = song.boxes.empty() ? -1 : song.boxes.front().uid;
    for (auto& b : song.boxes) breaks += bb::isBreak (b.type);
    for (auto& b : song.boxes) if (b.type == bb::BoxType::Full) { selectedUid = b.uid; break; }
    status = "Learned " + trackName + ": " + juce::String (song.bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM, " + juce::String (a.bars)
             + " bars, " + juce::String ((int) song.boxes.size() - 1) + " boxes (" + juce::String (breaks) + " breakdowns) + an 8-bar mix check at the end. "
             + (song.keyDetected ? "Key: " + juce::String (bb::keyName (song.key, song.scale)) + " (detected - change it top right if it's wrong)" : juce::String ("Key not found - set it top right"));
    // where bar 1 sits in the file, and a warning when the first sound isn't on the beat (Ableton's auto-warp puts 1.1.1 on it)
    status << ". Bar 1 is " << juce::String (song.fileLeadSec, 2) << " s into the file, first kick at " << juce::String (song.firstKickSec, 2)
           << " s. The MIDI is on the grid: warp the clip with 1.1.1 on bar 1's downbeat (right-click a drag button to line it up with the unwarped file instead)";
    if (song.firstSoundSec >= 0 && song.firstKickSec >= 0 && song.bpm > 0)
    {
        const double beats = (song.firstSoundSec - song.fileLeadSec) * song.bpm / 60.0;
        const double off = std::abs (beats - std::round (beats));
        if (off > 0.15)
            status << ". Heads up: the first sound (" << juce::String (song.firstSoundSec, 2) << " s) is off the beat - if Ableton's auto-warp put 1.1.1 there, "
                   << "right-click the first kick (" << juce::String (song.firstKickSec, 2) << " s) in the clip and choose Set 1.1.1 Here";
    }
    rebuildSounds();
    songChanged();
}

bool BbProcessor::learnShapeFromFile (const juce::File& file, juce::String& error)
{
    juce::AudioBuffer<float> buf;
    double fsr = 44100.0;
    if (! readAudio (file, 300.0, buf, fsr, error)) return false;
    std::vector<float> mono ((size_t) buf.getNumSamples());
    for (int i = 0; i < buf.getNumSamples(); ++i) mono[(size_t) i] = 0.5f * (buf.getSample (0, i) + buf.getSample (juce::jmin (1, buf.getNumChannels() - 1), i));
    auto sh = bb::learnShape (mono, fsr, 0.0, file.getFileNameWithoutExtension().toStdString());
    if (sh.bars.size() < 4) { error = "Couldn't find enough bars in " + file.getFileName(); return false; }
    song.shapes.push_back (sh);
    const int idx = selectedIndex();
    if (idx >= 0 && song.boxes[(size_t) idx].type == bb::BoxType::Full)
    {
        song.boxes[(size_t) idx].set ("mode", 3);
        song.boxes[(size_t) idx].set ("shape", (double) song.shapes.size() - 1);
    }
    status = "Learned the shape of " + file.getFileName() + " (" + juce::String ((int) sh.bars.size()) + " bars): " + juce::String (sh.bars);
    songChanged();
    return true;
}

void BbProcessor::startScratch (const juce::String& templateName)
{
    learning = false;
    bb::Song s;
    s.dropLanes = song.dropLanes;
    s.shapes = song.shapes;
    s.nextUid = song.nextUid;
    s.mode = bb::Mode::Scratch;
    s.bpm = hostBpm.load();
    bb::applyTemplate (s, templateName.toStdString());
    song = s;
    trackName = {};
    trackPath = {};
    {
        const juce::SpinLock::ScopedLockType sl (eventLock);
        track.reset();
    }
    selectedUid = song.boxes.empty() ? -1 : song.boxes.front().uid;
    status = templateName == "Empty" ? "Start from scratch: drag parts from the palette onto the timeline"
                                     : "Started from the \"" + templateName + "\" template - drag edges to resize, drag boxes to reorder";
    rebuildSounds();
    songChanged();
}

bool BbProcessor::hasTrackAudio() const
{
    const juce::SpinLock::ScopedLockType sl (eventLock);
    return track != nullptr && track->l != nullptr;
}

juce::String BbProcessor::bpmSource() const
{
    switch (song.mode)
    {
        case bb::Mode::Learn:   return "learned from the kicks while Ableton played";
        case bb::Mode::File:    return "learned from the kicks";
        case bb::Mode::Scratch: return bpmFromHost.load() ? "from Ableton" : "no tempo from Ableton yet - press play once";
        case bb::Mode::None:    return bpmFromHost.load() ? "from Ableton" : "";
    }
    return {};
}

void BbProcessor::timerCallback()
{
    if (analysisReady.load()) finishAnalysis();
    if (learning.load() && captureStopped.load()) stopLiveLearn();
    if (song.scratch() && bpmFromHost.load() && std::abs (hostBpm.load() - song.bpm) > 0.005)
    {
        song.bpm = hostBpm.load();
        rebuildSounds();
        songChanged();
    }
}

// ================================================================ audio
void BbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    scratchBuf.setSize (2, juce::jmax (512, samplesPerBlock), false, false, true);
    if (sampleRate > 0 && std::abs (sampleRate - sr) > 0.5)
    {
        sr = sampleRate;
        player.allOff();
        // resample the lane samples for the new rate
        {
            const juce::ScopedLock sl (sampleLock);
            for (auto& kv : laneSamples)
            {
                auto& c = kv.second;
                auto smp = std::make_shared<bb::Sample>();
                const double ratio = c.origSr / sr;
                const int n = (int) std::floor (c.orig.getNumSamples() / ratio);
                smp->l.resize ((size_t) n); smp->r.resize ((size_t) n);
                for (int ch = 0; ch < 2; ++ch)
                {
                    std::vector<float> padded ((size_t) c.orig.getNumSamples() + 16, 0.0f);
                    const float* in = c.orig.getReadPointer (juce::jmin (ch, c.orig.getNumChannels() - 1));
                    std::copy (in, in + c.orig.getNumSamples(), padded.begin());
                    juce::LagrangeInterpolator li;
                    li.process (ratio, padded.data(), (ch == 0 ? smp->l : smp->r).data(), n);
                }
                c.smp = smp;
            }
        }
        rebuildSounds();
        rebuildEvents();
    }
}

void BbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    for (int c = getTotalNumInputChannels(); c < chans; ++c) buffer.clear (c, 0, n);
    bool playing = false;
    double ppq = 0.0, bpm = hostBpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b >= 40.0 && *b <= 300.0) { bpm = *b; hostBpm = *b; bpmFromHost = true; }
            playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) ppq = *p;
            else playing = false;
        }

    // ---- learning live: record the Main from the next bar line while Ableton plays
    if (learning.load())
    {
        int from = -1;
        if (captureArmed.load() && playing)
        {
            const double spbS = 60.0 / bpm * sr;
            const double nextBar = std::ceil (ppq / 4.0 - 1e-9) * 4.0;
            const int off = (int) std::lround ((nextBar - ppq) * spbS);
            if (off < n)
            {
                from = juce::jmax (0, off);
                captureStartBar = (int) std::lround (nextBar / 4.0);
                captureBpm = bpm;
                captureArmed = false;
            }
        }
        else if (! captureArmed.load() && playing) from = 0;
        if (! captureArmed.load() && ! playing && captureLen.load() > 0) captureStopped = true;
        if (from >= 0)
        {
            int len = captureLen.load();
            const float* l = buffer.getReadPointer (0);
            const float* r = buffer.getReadPointer (juce::jmin (1, chans - 1));
            for (int i = from; i < n && len < (int) capture.size(); ++i)
                capture[(size_t) len++] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, 0.5f * (l[i] + r[i]) * 32767.0f);
            captureLen = len;
            if (len >= (int) capture.size()) captureStopped = true;
        }
    }

    // ---- preview
    if (panic.exchange (false)) player.allOff();
    std::shared_ptr<const EventList> ev;
    std::shared_ptr<const TrackAudio> trk;
    {
        const juce::SpinLock::ScopedTryLockType sl (eventLock);
        if (sl.isLocked()) { ev = events; trk = track; }
    }
    if (ev == nullptr) return;
    if (scratchBuf.getNumSamples() < n) return;   // never allocate here
    scratchBuf.clear (0, n);
    float* L = scratchBuf.getWritePointer (0);
    float* R = scratchBuf.getWritePointer (1);
    const int solo = soloKey.load();
    auto fire = [&] (const std::vector<Ev>& list, double b0, double b1, double offsetBeats, double spbS)
    {
        auto it = std::lower_bound (list.begin(), list.end(), b0, [] (const Ev& e, double b) { return e.beat < b; });
        for (; it != list.end() && it->beat < b1; ++it)
        {
            if (solo >= 0 && it->key != solo) continue;
            const int off = (int) std::lround ((it->beat - b0 + offsetBeats) * spbS);
            player.trigger (it->smp, it->rate, it->gain, juce::jlimit (0, n - 1, off), it->group, it->chokes);
        }
    };
    bool any = false;
    if (sync.load() && playing)
    {
        // in context: the whole song's MIDI plays in time with Ableton
        const double spbS = 60.0 / bpm * sr;
        const double songBeat0 = ppq - (ev->songStartBar - 1) * 4.0, songBeat1 = songBeat0 + n / spbS;
        if (lastHostPpq >= 0 && (ppq < lastHostPpq - 0.01 || ppq > lastHostPpq + n / spbS * 4.0)) player.allOff();   // jumped
        fire (ev->song, songBeat0, songBeat1, 0.0, spbS);
        hostBeatPos = songBeat0;
        lastHostPpq = ppq;
        any = true;
    }
    else
    {
        hostBeatPos = -1.0;
        lastHostPpq = -1.0;
    }
    if (boxPreview.load() && ev->boxLenBeats > 0)
    {
        const double spbS = 60.0 / ev->bpm * sr;
        const double len = ev->boxLenBeats;
        double b0 = boxPos / spbS;
        if (b0 >= len) { if (looping.load()) { boxPos = 0; b0 = 0; } else { boxPreview = false; previewBeatPos = -1.0; } }
        if (boxPreview.load())
        {
            const double b1 = b0 + n / spbS;
            fire (ev->box, b0, std::min (b1, len), 0.0, spbS);
            if (b1 > len && looping.load()) fire (ev->box, 0.0, b1 - len, len - b0, spbS);
            // your track underneath, at this box's place in the song
            if (trackUnder.load() && trk != nullptr && trk->l != nullptr)
            {
                const auto& tl = *trk->l;
                const auto& tr = *trk->r;
                const double rate = trk->sr / sr;
                const double tSpb = 60.0 / ev->bpm * trk->sr;
                double tpos = trk->firstBeatSec * trk->sr + (ev->boxStartBar * 4.0 + b0) * tSpb;
                for (int i = 0; i < n; ++i, tpos += rate)
                {
                    double bp = b0 + i / spbS;
                    double tp = tpos;
                    if (bp >= len && looping.load()) tp -= len * tSpb;
                    const int k = (int) tp;
                    if (k < 0 || k + 1 >= (int) tl.size()) continue;
                    const float fr = (float) (tp - k);
                    L[i] += (tl[(size_t) k] + (tl[(size_t) k + 1] - tl[(size_t) k]) * fr) / 32767.0f * 0.8f;
                    R[i] += (tr[(size_t) k] + (tr[(size_t) k + 1] - tr[(size_t) k]) * fr) / 32767.0f * 0.8f;
                }
            }
            boxPos += n;
            if (boxPos / spbS >= len && looping.load()) boxPos -= len * spbS;
            previewBeatPos = boxPos / spbS;
            any = true;
        }
    }
    player.render (L, R, n);
    if (! any && player.activeVoices() == 0) return;
    for (int c = 0; c < chans; ++c)
    {
        const float* src = c == 0 ? L : R;
        float* dst = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i) dst[i] += std::tanh (src[i]);
    }
}

void BbProcessor::setBoxPreview (bool on)
{
    boxPos = 0.0;
    previewBeatPos = on ? 0.0 : -1.0;
    if (! on) panic = true;
    boxPreview = on;
    sendChangeMessage();
}

// ================================================================ MIDI files
juce::File BbProcessor::woller()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("WOLLER").getChildFile ("Breakdown Builder");
}

juce::File BbProcessor::midiDir() const
{
    return woller().getChildFile ("MIDI").getChildFile (safeName (trackName.isNotEmpty() ? trackName : juce::String ("Scratch")));
}

juce::String BbProcessor::leadText() const
{
    const double lead = midiLeadBeats (true);
    if (lead < 0.01) return {};
    if (song.scratch())
        return " (it starts with a " + juce::String (lead / 4.0, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "-bar lead-in, the Noise swell: drop it that much before bar "
               + juce::String (song.songStartBar) + " so the first downbeat lands on it)";
    return " (it starts where the audio file starts, " + juce::String (song.fileLeadSec, 2) + " s before bar 1: drop it at the same position as the audio clip)";
}

double BbProcessor::midiLeadBeats (bool wholeSong) const
{
    // learned: bar 1 sits a little into the file, so the MIDI carries that lead-in and lines up with the audio clip
    // dropped at the same position; from scratch: the whole song starts with its lead-in (the Noise swell)
    // (only the files that start at bar 1: a single box's clip starts at its own bar)
    if (! wholeSong) return 0.0;
    if (! song.scratch()) return song.alignToFile ? juce::jlimit (0.0, 8.0, song.leadInBeats) : 0.0;
    return juce::jlimit (0.0, 8.0, song.leadInBeats);
}

void BbProcessor::addLeadAndTail (std::vector<std::pair<juce::String, std::vector<bb::Note>>>& tracks) const
{
    // from scratch: the Noise lane swells in over the lead-in and fades out over the tail
    if (! song.scratch()) return;
    for (auto& dl : song.dropLanes)
    {
        if (dl.role != bb::Role::Noise || ! dl.enabled) continue;
        for (auto& t : tracks)
            if (t.first == juce::String (dl.name))
            {
                if (song.leadInBeats > 0.05) { bb::Note n; n.beat = -song.leadInBeats; n.len = song.leadInBeats - 0.02; n.vel = 100; n.note = dl.note; t.second.push_back (n); }
                if (song.tailBeats > 0.05) { bb::Note n; n.beat = song.bars * 4.0; n.len = song.tailBeats - 0.02; n.vel = 90; n.note = dl.note; t.second.push_back (n); }
            }
    }
}

juce::File BbProcessor::writeMidi (const juce::String& name, const std::vector<std::pair<juce::String, std::vector<bb::Note>>>& tracksIn, double lengthBeats, bool multi, bool wholeSong)
{
    const int tpq = 960;
    const double lead = midiLeadBeats (wholeSong);
    auto tracks = tracksIn;
    if (lead > 0)
        for (auto& t : tracks) for (auto& n : t.second) n.beat += lead;
    lengthBeats += lead + (wholeSong && song.scratch() ? song.tailBeats : 0.0);
    const double bpm = song.bpm > 0 ? song.bpm : hostBpm.load();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    const auto endTick = (double) std::lround (lengthBeats * tpq);
    auto header = [&] (juce::MidiMessageSequence& seq, const juce::String& seqName)
    {
        seq.addEvent (juce::MidiMessage::textMetaEvent (3, seqName), 0.0);
        seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / bpm)), 0.0);
        seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    };
    auto addNotes = [&] (juce::MidiMessageSequence& seq, const std::vector<bb::Note>& notes)
    {
        // in ticks, per pitch: one note per tick, and each note off before the next note on the same pitch starts
        struct T { double on, off; int note, vel; };
        std::vector<T> ts;
        for (auto& n : notes)
        {
            const double on = juce::jmax (0.0, std::round (n.beat * tpq));
            ts.push_back ({ on, on + juce::jmax (1.0, std::round (n.len * tpq) - 1.0), n.note, juce::jlimit (1, 127, n.vel) });
        }
        std::sort (ts.begin(), ts.end(), [] (const T& a, const T& b) { return a.note != b.note ? a.note < b.note : a.on < b.on; });
        std::vector<T> clean;
        for (auto& t : ts)
        {
            if (! clean.empty() && clean.back().note == t.note && std::abs (clean.back().on - t.on) < 0.5) { clean.back().vel = juce::jmax (clean.back().vel, t.vel); continue; }
            if (! clean.empty() && clean.back().note == t.note && clean.back().off >= t.on) clean.back().off = juce::jmax (clean.back().on + 1.0, t.on - 1.0);
            clean.push_back (t);
        }
        for (auto& t : clean)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, t.note, (juce::uint8) t.vel), t.on);
            seq.addEvent (juce::MidiMessage::noteOff (1, t.note), t.off);
        }
        seq.sort();
        seq.updateMatchedPairs();
    };
    if (multi)
    {
        juce::MidiMessageSequence t0;
        header (t0, name);
        t0.addEvent (juce::MidiMessage::endOfTrack(), endTick);
        mf.addTrack (t0);
        for (auto& tr : tracks)   // empty tracks are kept too, so every file has the same layout
        {
            juce::MidiMessageSequence seq;
            seq.addEvent (juce::MidiMessage::textMetaEvent (3, tr.first), 0.0);
            if (tr.second.empty())
            {
                // keep-alive: Live drops tracks without content, so give an empty lane something that makes no sound
                if (keepAliveMode == 1)
                {
                    seq.addEvent (juce::MidiMessage::noteOn (1, 0, (juce::uint8) 1), 0.0);
                    seq.addEvent (juce::MidiMessage::noteOff (1, 0), 1.0);
                    seq.updateMatchedPairs();
                }
                else seq.addEvent (juce::MidiMessage::controllerEvent (1, 20, 0), 0.0);
            }
            addNotes (seq, tr.second);
            seq.addEvent (juce::MidiMessage::endOfTrack(), juce::jmax (endTick, seq.getEndTime()));
            mf.addTrack (seq);
        }
    }
    else
    {
        juce::MidiMessageSequence seq;
        header (seq, tracks.empty() ? name : tracks.front().first);
        if (! tracks.empty()) addNotes (seq, tracks.front().second);
        seq.addEvent (juce::MidiMessage::endOfTrack(), juce::jmax (endTick, seq.getEndTime()));
        mf.addTrack (seq);
    }
    auto dir = midiDir();
    dir.createDirectory();
    auto f = uniqueFile (dir, safeName (name), ".mid");
    juce::FileOutputStream os (f);
    if (! os.openedOk() || ! mf.writeTo (os, multi ? 1 : 0)) return {};
    return f;
}

juce::File BbProcessor::laneMidiForDrag (int lane)
{
    const int idx = selectedIndex();
    if (idx < 0) return {};
    if (dragMode == 2) return fullSongLaneMidiForDrag (lane);
    const auto& b = song.boxes[(size_t) idx];
    const auto opt = genOptions();
    std::vector<bb::Note> notes;
    juce::String laneName, name;
    double length;
    if (bb::isDropType (b.type))
    {
        if (lane < 0 || lane >= (int) song.dropLanes.size()) return {};
        laneName = song.dropLanes[(size_t) lane].name;
        if (dragMode == 1)
        {
            // just this box, as a clip covering only its bars (like a breakdown)
            for (auto& n : bb::generateBox (song, idx, opt)) if (n.lane == lane) notes.push_back (n);
            name = juce::String (bb::typeName (b.type)) + " bar" + juce::String (b.start + 1) + " " + laneName;
            length = b.len * 4.0;
        }
        else
        {
            for (auto& n : bb::wholeSongDrops (song, opt)) if (n.lane == lane) notes.push_back (n);
            name = "WholeSong " + laneName;
            length = song.bars * 4.0;
        }
    }
    else if (bb::isBreak (b.type))
    {
        if (lane < 0 || lane >= bb::numBreakRows (song)) return {};
        // a breakdown clip covers only the breakdown, so it drops into the gap the drop clips leave, on the same tracks
        for (auto& n : bb::generateBox (song, idx, opt)) if (n.lane == lane) notes.push_back (n);
        laneName = juce::String (bb::breakRowName (song, lane));
        if (lane >= bb::kNumBreakLanes)
        {
            const auto& dl = song.dropLanes[(size_t) (lane - bb::kNumBreakLanes)];
            for (auto& n : notes) n.note = juce::jlimit (0, 127, dl.note + (n.note - bb::kBaseNote));
        }
        if (lane == bb::BK_Kick)
        {
            // breakdown kicks belong to the kick of the drop that comes next
            const auto kr = bb::breakKickRole (song, idx);
            for (auto& dl : song.dropLanes) if (dl.role == kr) { laneName = dl.name; for (auto& n : notes) n.note = dl.note + (n.note - bb::kBaseNote); break; }
        }
        name = juce::String (bb::typeName (b.type)) + " bar" + juce::String (b.start + 1) + " " + laneName;
        length = b.len * 4.0 + (b.geti ("crashDrop") == 1 ? 1.0 : 0.0);
    }
    else return {};
    if (notes.empty()) { status = laneName + " has no notes here"; sendChangeMessage(); return {}; }
    const bool whole = bb::isDropType (b.type) && dragMode != 1;
    std::vector<std::pair<juce::String, std::vector<bb::Note>>> one { { laneName, notes } };
    if (whole) addLeadAndTail (one);
    auto f = writeMidi (name, one, length, false, whole);
    if (f.existsAsFile())
        status = whole ? "Drop " + laneName + " at bar " + juce::String (song.songStartBar) + " - it covers the whole song" + leadText()
                                         : "Drop " + laneName + " at bar " + juce::String (song.songStartBar + b.start) + ", on your " + laneName + " track";
    sendChangeMessage();
    return f;
}

juce::File BbProcessor::allLanesMidiForDrag()
{
    const int idx = selectedIndex();
    if (idx < 0) return {};
    const auto& b = song.boxes[(size_t) idx];
    const auto opt = genOptions();
    std::vector<std::pair<juce::String, std::vector<bb::Note>>> tracks;
    if (bb::isDropType (b.type) && dragMode == 1)
    {
        tracks = unifiedTracks (bb::generateBox (song, idx, opt), {});
        auto f = writeMidi (juce::String (bb::typeName (b.type)) + " bar" + juce::String (b.start + 1) + " AllLanes", tracks, b.len * 4.0, true);
        status = "All lanes of this section (" + juce::String ((int) tracks.size()) + " tracks, same order as everything else): drop at bar "
                 + juce::String (song.songStartBar + b.start) + " onto the first of your tracks";
        sendChangeMessage();
        return f;
    }
    if (bb::isDropType (b.type))
    {
        tracks = unifiedTracks (bb::wholeSongDrops (song, opt), {});
        addLeadAndTail (tracks);
        auto f = writeMidi ("WholeSong AllLanes", tracks, song.bars * 4.0, true, true);
        status = "All lanes, whole song (" + juce::String ((int) tracks.size()) + " tracks, same order as every breakdown): drop at bar " + juce::String (song.songStartBar) + leadText();
        sendChangeMessage();
        return f;
    }
    tracks = unifiedTracks ({}, bb::generateBox (song, idx, opt), idx);
    auto f = writeMidi (juce::String (bb::typeName (b.type)) + " bar" + juce::String (b.start + 1) + " AllLanes", tracks,
                        b.len * 4.0 + (b.geti ("crashDrop") == 1 ? 1.0 : 0.0), true);
    status = "All lanes of this breakdown (" + juce::String ((int) tracks.size()) + " tracks, same order as the drops): drop at bar " + juce::String (song.songStartBar + b.start)
             + " onto the same tracks";
    sendChangeMessage();
    return f;
}

juce::File BbProcessor::fullSongMidiForDrag()
{
    const auto opt = genOptions();
    auto tracks = unifiedTracks (bb::wholeSongDrops (song, opt), bb::wholeSongBreaks (song, opt));
    addLeadAndTail (tracks);
    auto f = writeMidi ("FullSong AllLanes", tracks, song.bars * 4.0, true, true);
    status = "The full song: every box on " + juce::String ((int) tracks.size()) + " tracks (same order as everything else) - drop at bar "
             + juce::String (song.songStartBar) + " onto the first of your tracks" + leadText();
    sendChangeMessage();
    return f;
}

juce::File BbProcessor::fullSongLaneMidiForDrag (int lane)
{
    // the row's track: a drop lane's own track, or the track a breakdown lane lands on
    const int idx = selectedIndex();
    if (idx < 0) return {};
    const auto& b = song.boxes[(size_t) idx];
    juce::String want;
    if (bb::isDropType (b.type)) { if (lane >= 0 && lane < (int) song.dropLanes.size()) want = song.dropLanes[(size_t) lane].name; }
    else if (lane >= bb::kNumBreakLanes) { const int d = lane - bb::kNumBreakLanes; if (d < (int) song.dropLanes.size()) want = song.dropLanes[(size_t) d].name; }
    else
    {
        const auto role = bb::breakLaneRole (lane);
        want = bb::breakLaneName (lane);
        for (auto& dl : song.dropLanes) if (dl.enabled && dl.role == (lane == bb::BK_Kick ? bb::Role::Kick : role)) { want = dl.name; break; }
    }
    const auto opt = genOptions();
    auto tracks = unifiedTracks (bb::wholeSongDrops (song, opt), bb::wholeSongBreaks (song, opt));
    addLeadAndTail (tracks);
    for (auto& t : tracks)
        if (t.first == want)
        {
            auto f = writeMidi ("FullSong " + want, { t }, song.bars * 4.0, false, true);
            status = "Drop " + want + " at bar " + juce::String (song.songStartBar) + " - it covers the full song (drops and breakdowns)" + leadText();
            sendChangeMessage();
            return f;
        }
    return {};
}

juce::File BbProcessor::allBreaksMidiForDrag()
{
    const auto all = bb::wholeSongBreaks (song, genOptions());
    if (all.empty()) return {};
    const auto tracks = unifiedTracks ({}, all);
    auto f = writeMidi ("AllBreakdowns", tracks, song.bars * 4.0 + 1.0, true, true);
    status = "Every breakdown (" + juce::String ((int) tracks.size()) + " tracks, same order as the drops): drop at bar " + juce::String (song.songStartBar)
             + " on a separate set of tracks (it covers the whole song)" + leadText();
    sendChangeMessage();
    return f;
}

bb::Role BbProcessor::kickRoleForBreakNote (int breakBox, double beat) const
{
    if (breakBox >= 0) return bb::breakKickRole (song, breakBox);
    // whole-song breakdown notes: find the breakdown this beat sits in
    for (int i = 0; i < (int) song.boxes.size(); ++i)
    {
        const auto& b = song.boxes[(size_t) i];
        if (beat >= b.start * 4.0 - 0.01 && beat < (b.start + b.len) * 4.0 + 1.0 && ! bb::isDropType (b.type)) return bb::breakKickRole (song, i);
    }
    return bb::Role::Kick;
}

std::vector<std::pair<juce::String, std::vector<bb::Note>>> BbProcessor::unifiedTracks (const std::vector<bb::Note>& dropNotes, const std::vector<bb::Note>& breakNotes, int breakBox) const
{
    // one track per enabled drop lane (the kick always), in the lane manager's order; Kick Thin right after the kick;
    // then breakdown sounds with no drop lane (risers and so on). Kick matches kick, snare matches snare.
    std::vector<std::pair<juce::String, std::vector<bb::Note>>> tracks;
    std::map<int, int> breakToTrack;   // breakdown lane -> track
    std::map<int, int> dropToTrack;    // drop lane index -> track
    std::map<int, int> kickRoleTrack;  // kick role -> track (breakdown kicks follow the next drop's kick)
    std::vector<int> enabledIdx;
    for (int i = 0; i < (int) song.dropLanes.size(); ++i) if (song.dropLanes[(size_t) i].enabled) enabledIdx.push_back (i);
    auto breakLaneForRole = [] (bb::Role r)
    {
        for (int l = 0; l < bb::kNumBreakLanes; ++l) if (bb::breakLaneRole (l) == r) return l;
        return -1;
    };
    for (int i = 0; i < (int) song.dropLanes.size(); ++i)
    {
        const auto& dl = song.dropLanes[(size_t) i];
        if (! dl.enabled) continue;
        dropToTrack[i] = (int) tracks.size();
        const int bl = breakLaneForRole (dl.role);
        if (bl >= 0 && ! breakToTrack.count (bl)) breakToTrack[bl] = (int) tracks.size();
        if (bb::isKickRole (dl.role)) kickRoleTrack[(int) dl.role] = (int) tracks.size();
        tracks.push_back ({ juce::String (dl.name), {} });
        // Kick Thin goes right after the block of kick lanes
        const auto pos = std::find (enabledIdx.begin(), enabledIdx.end(), i);
        const bool lastKick = pos + 1 == enabledIdx.end() || ! bb::isKickRole (song.dropLanes[(size_t) *(pos + 1)].role);
        if (bb::isKickRole (dl.role) && lastKick && ! breakToTrack.count (bb::BK_KickThin))
        {
            breakToTrack[bb::BK_KickThin] = (int) tracks.size();
            tracks.push_back ({ juce::String (bb::breakLaneName (bb::BK_KickThin)), {} });
        }
    }
    for (int l = 0; l < bb::kNumBreakLanes; ++l)
        if (! breakToTrack.count (l))
        {
            breakToTrack[l] = (int) tracks.size();
            tracks.push_back ({ juce::String (bb::breakLaneName (l)), {} });
        }
    for (auto n : dropNotes)
    {
        if (n.lane == bb::kDropKickThin)
        {
            // an outro's kick with the low end gone: the Kick Thin track
            if (breakToTrack.count (bb::BK_KickThin)) tracks[(size_t) breakToTrack[bb::BK_KickThin]].second.push_back (n);
            continue;
        }
        if (dropToTrack.count (n.lane)) tracks[(size_t) dropToTrack[n.lane]].second.push_back (n);
    }
    for (auto n : breakNotes)
    {
        if (n.lane >= bb::kNumBreakLanes)
        {
            // a drop lane ticked IN in a breakdown goes on that lane's own track
            const int d = n.lane - bb::kNumBreakLanes;
            if (! dropToTrack.count (d)) continue;
            n.note = juce::jlimit (0, 127, song.dropLanes[(size_t) d].note + (n.note - bb::kBaseNote));
            tracks[(size_t) dropToTrack[d]].second.push_back (n);
            continue;
        }
        int t = breakToTrack[n.lane];
        if (n.lane == bb::BK_Kick)
        {
            const auto kr = kickRoleForBreakNote (breakBox, n.beat);
            if (kickRoleTrack.count ((int) kr)) t = kickRoleTrack[(int) kr];
        }
        // a breakdown note on a drop lane's track uses that lane's MIDI note (keeping tom and roll pitch moves)
        for (auto& kv : dropToTrack)
            if (kv.second == t) { n.note = juce::jlimit (0, 127, song.dropLanes[(size_t) kv.first].note + (n.note - bb::kBaseNote)); break; }
        tracks[(size_t) t].second.push_back (n);
    }
    // the Noise lane is always the bottom track (below the breakdown-only risers too)
    for (auto& kv : dropToTrack)
        if (song.dropLanes[(size_t) kv.first].role == bb::Role::Noise)
        {
            auto nt = tracks[(size_t) kv.second];
            tracks.erase (tracks.begin() + kv.second);
            tracks.push_back (nt);
            break;
        }
    return tracks;
}

// ================================================================ lane samples
bool BbProcessor::loadLaneSample (const juce::String& key, const juce::File& file, juce::String& error)
{
    Clip c;
    if (! readAudio (file, 30.0, c.orig, c.origSr, error)) return false;
    c.name = file.getFileNameWithoutExtension();
    c.path = file.getFullPathName();
    auto smp = std::make_shared<bb::Sample>();
    const double ratio = c.origSr / sr;
    const int n = (int) std::floor (c.orig.getNumSamples() / ratio);
    smp->l.resize ((size_t) n); smp->r.resize ((size_t) n);
    for (int ch = 0; ch < 2; ++ch)
    {
        std::vector<float> padded ((size_t) c.orig.getNumSamples() + 16, 0.0f);
        const float* in = c.orig.getReadPointer (juce::jmin (ch, c.orig.getNumChannels() - 1));
        std::copy (in, in + c.orig.getNumSamples(), padded.begin());
        juce::LagrangeInterpolator li;
        li.process (ratio, padded.data(), (ch == 0 ? smp->l : smp->r).data(), n);
    }
    c.smp = smp;
    {
        const juce::ScopedLock sl (sampleLock);
        laneSamples[key] = std::move (c);
    }
    if (key == breakKey (bb::BK_RevCrash)) rebuildSounds();
    status = "Loaded " + file.getFileName();
    songChanged();
    return true;
}

void BbProcessor::clearLaneSample (const juce::String& key)
{
    {
        const juce::ScopedLock sl (sampleLock);
        laneSamples.erase (key);
    }
    if (key == breakKey (bb::BK_RevCrash)) rebuildSounds();
    songChanged();
}

juce::String BbProcessor::laneSampleName (const juce::String& key) const
{
    const juce::ScopedLock sl (sampleLock);
    auto it = laneSamples.find (key);
    return it != laneSamples.end() ? it->second.name : juce::String();
}

// ================================================================ state (saved with your Ableton set)
void BbProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree st ("BreakdownBuilder");
    st.setProperty ("version", version(), nullptr);
    st.setProperty ("mode", (int) song.mode, nullptr);
    st.setProperty ("bpm", song.bpm, nullptr);
    st.setProperty ("key", song.key, nullptr);
    st.setProperty ("scale", song.scale, nullptr);
    st.setProperty ("keyDetected", song.keyDetected, nullptr);
    st.setProperty ("bars", song.bars, nullptr);
    st.setProperty ("songStartBar", song.songStartBar, nullptr);
    st.setProperty ("kickMap", juce::String (song.kickMap), nullptr);
    st.setProperty ("kickBeats", juce::String (song.kickBeats), nullptr);
    st.setProperty ("topBeats", juce::String (song.topBeats), nullptr);
    st.setProperty ("bassBars", juce::String (song.bassBars), nullptr);
    st.setProperty ("unsureBars", juce::String (song.unsureBars), nullptr);
    st.setProperty ("leadIn", song.leadInBeats, nullptr);
    st.setProperty ("tail", song.tailBeats, nullptr);
    st.setProperty ("fileLead", song.fileLeadSec, nullptr);
    st.setProperty ("firstSound", song.firstSoundSec, nullptr);
    st.setProperty ("firstKick", song.firstKickSec, nullptr);
    st.setProperty ("noiseFrom", song.noiseFromBeat, nullptr);
    st.setProperty ("noiseTo", song.noiseToBeat, nullptr);
    st.setProperty ("alignToFile2", song.alignToFile, nullptr);   // v1.11.1: off by default (v1.11.0 sets had it on)
    st.setProperty ("kickTopLayer", song.kickTopLayer, nullptr);
    {
        juce::String fo;
        for (auto& f : song.filterOpens) fo << f.first << "-" << f.second << ";";
        st.setProperty ("filterOpens", fo, nullptr);
    }
    st.setProperty ("breakLanes", bb::kNumBreakLanes, nullptr);
    {
        // what each learned bar plays: snare and hat steps (hex) and the flags
        juce::String lb;
        for (auto& L : song.learned)
            lb << juce::String::toHexString ((int) L.snare).paddedLeft ('0', 4) << juce::String::toHexString ((int) L.hat).paddedLeft ('0', 4)
               << juce::String::toHexString ((L.open ? 1 : 0) | (L.riser ? 2 : 0) | (L.gap ? 4 : 0) | (L.vocal ? 8 : 0))
               << juce::String::toHexString (L.thin ? 1 : 0) << juce::String ((int) L.openStep + (L.stacked ? 4 : 0));
        st.setProperty ("learnedBars", lb, nullptr);
        st.setProperty ("learnedBarsW", 11, nullptr);
        // the hits transcribed from the track: part, beat, velocity, length, note
        juce::String lh;
        for (auto& h : song.learnedHits)
            lh << (int) h.part << ',' << juce::String (h.beat, 4) << ',' << (int) h.vel << ',' << juce::String (h.len, 3) << ',' << (int) h.note << ';';
        st.setProperty ("learnedHits", lh, nullptr);
    }
    st.setProperty ("nextUid", song.nextUid, nullptr);
    st.setProperty ("selected", selectedUid, nullptr);
    st.setProperty ("trackName", trackName, nullptr);
    st.setProperty ("trackPath", trackPath, nullptr);
    st.setProperty ("firstBeat", trackFirstBeatSec, nullptr);
    st.setProperty ("loop", looping.load(), nullptr);
    st.setProperty ("trackUnder", trackUnder.load(), nullptr);
    st.setProperty ("keepAlive", keepAliveMode, nullptr);
    st.setProperty ("dragMode", dragMode, nullptr);
    juce::ValueTree boxes ("Boxes");
    for (auto& b : song.boxes)
    {
        juce::ValueTree x ("Box");
        x.setProperty ("uid", b.uid, nullptr);
        x.setProperty ("type", juce::String (bb::typeId (b.type)), nullptr);
        x.setProperty ("start", b.start, nullptr);
        x.setProperty ("len", b.len, nullptr);
        x.setProperty ("pinned", b.pinned, nullptr);
        x.setProperty ("seed", (juce::int64) b.seed, nullptr);
        juce::StringArray h;
        for (auto v : b.hist) h.add (juce::String ((juce::int64) v));
        x.setProperty ("hist", h.joinIntoString (","), nullptr);
        x.setProperty ("histPos", b.histPos, nullptr);
        juce::StringArray m;
        for (auto v : b.muted) m.add (juce::String (v));
        x.setProperty ("muted", m.joinIntoString (","), nullptr);
        juce::StringArray sd;
        for (auto v : b.standard) sd.add (juce::String (v));
        x.setProperty ("std", sd.joinIntoString (","), nullptr);
        juce::StringArray inc, ninc;
        for (auto v : b.include) inc.add (juce::String (v));
        for (auto v : b.notIncluded) ninc.add (juce::String (v));
        x.setProperty ("inc", inc.joinIntoString (","), nullptr);
        x.setProperty ("ninc", ninc.joinIntoString (","), nullptr);
        for (auto& kv : b.s) x.setProperty ("s_" + juce::String (kv.first), kv.second, nullptr);
        for (auto& kv : b.locked)
        {
            juce::ValueTree lk ("Locked");
            lk.setProperty ("key", kv.first, nullptr);
            lk.setProperty ("notes", notesToString (kv.second), nullptr);
            x.appendChild (lk, nullptr);
        }
        if (b.repMode != 0)
        {
            // REPAIR: the hits added and taken out (lane:beat:len:note:vel)
            auto enc = [] (const std::vector<bb::Note>& v) { juce::String s; for (auto& n : v) s << n.lane << ":" << juce::String (n.beat, 4) << ":" << juce::String (n.len, 4) << ":" << n.note << ":" << n.vel << ";"; return s; };
            juce::ValueTree rp ("Repair");
            rp.setProperty ("mode", b.repMode, nullptr);
            rp.setProperty ("add", enc (b.repAdd), nullptr);
            rp.setProperty ("del", enc (b.repDel), nullptr);
            x.appendChild (rp, nullptr);
        }
        if (b.lockOn)
        {
            auto enc = [] (const std::vector<bb::Note>& v) { juce::String s; for (auto& n : v) s << n.lane << ":" << juce::String (n.beat, 4) << ":" << juce::String (n.len, 4) << ":" << n.note << ":" << n.vel << ";"; return s; };
            juce::ValueTree gl ("GrooveLock");
            gl.setProperty ("add", enc (b.lockAdd), nullptr);
            gl.setProperty ("del", enc (b.lockDel), nullptr);
            x.appendChild (gl, nullptr);
        }
        for (auto& kv : b.userPat)
        {
            juce::ValueTree up ("UserPat");
            up.setProperty ("key", kv.first, nullptr);
            up.setProperty ("pat", kv.second, nullptr);
            x.appendChild (up, nullptr);
        }
        for (auto& kv : b.laneSets)
        {
            const auto& l = kv.second;
            juce::ValueTree ls ("LaneSet");
            ls.setProperty ("key", kv.first, nullptr);
            ls.setProperty ("e", l.energy, nullptr);
            ls.setProperty ("v", l.variation, nullptr);
            ls.setProperty ("d", l.density, nullptr);
            ls.setProperty ("l", l.level, nullptr);
            ls.setProperty ("p", l.pitch, nullptr);
            ls.setProperty ("in", l.entry, nullptr);
            ls.setProperty ("rate", l.rate, nullptr);
            if (! l.velDefault())
            {
                ls.setProperty ("vs", l.velShape, nullptr);
                ls.setProperty ("vr", l.velRate, nullptr);
                ls.setProperty ("vd", l.velDepth, nullptr);
                ls.setProperty ("vw", l.velWave, nullptr);
                ls.setProperty ("vp", l.velPhase, nullptr);
                ls.setProperty ("vh", l.velHum, nullptr);
                juce::StringArray ac;
                for (int a : l.accent) ac.add (juce::String (a));
                ls.setProperty ("va", ac.joinIntoString (","), nullptr);
                ls.setProperty ("as", l.altSoft, nullptr);
                ls.setProperty ("ae", l.altEvery, nullptr);
                ls.setProperty ("af", l.altSoftFirst, nullptr);
            }
            ls.setProperty ("seed", juce::String ((juce::int64) l.seed), nullptr);
            juce::StringArray histTxt;
            for (auto hv : l.hist) histTxt.add (juce::String ((juce::int64) hv));
            ls.setProperty ("hist", histTxt.joinIntoString (","), nullptr);
            ls.setProperty ("hp", l.histPos, nullptr);
            x.appendChild (ls, nullptr);
        }
        boxes.appendChild (x, nullptr);
    }
    st.appendChild (boxes, nullptr);
    juce::ValueTree pats ("Patterns");
    for (auto& p : song.patterns)
    {
        juce::ValueTree x ("Pattern");
        x.setProperty ("name", juce::String (p.name), nullptr);
        x.setProperty ("bars", p.bars, nullptr);
        x.setProperty ("base", p.baseNote, nullptr);
        x.setProperty ("hum", p.humanise, nullptr);
        x.setProperty ("notes", notesToString (p.notes), nullptr);
        pats.appendChild (x, nullptr);
    }
    st.appendChild (pats, nullptr);
    juce::ValueTree lanes ("Lanes");
    lanes.setProperty ("kickLanes", 3, nullptr);   // v1.4.0: kick, Hardcore Stabs and bass lanes are in this list
    for (auto& l : song.dropLanes)
    {
        juce::ValueTree x ("Lane");
        x.setProperty ("uid", l.uid, nullptr);
        x.setProperty ("name", juce::String (l.name), nullptr);
        x.setProperty ("role", juce::String (bb::roleId (l.role)), nullptr);
        x.setProperty ("note", l.note, nullptr);
        x.setProperty ("enabled", l.enabled, nullptr);
        x.setProperty ("followsKey", l.followsKey, nullptr);
        x.setProperty ("keyOct", l.keyOctave, nullptr);
        lanes.appendChild (x, nullptr);
    }
    st.appendChild (lanes, nullptr);
    juce::ValueTree shapes ("Shapes");
    for (auto& s : song.shapes)
    {
        juce::ValueTree x ("Shape");
        x.setProperty ("name", juce::String (s.name), nullptr);
        x.setProperty ("bars", juce::String (s.bars), nullptr);
        shapes.appendChild (x, nullptr);
    }
    st.appendChild (shapes, nullptr);
    juce::ValueTree samples ("Samples");
    {
        const juce::ScopedLock sl (sampleLock);
        for (auto& kv : laneSamples)
        {
            juce::MemoryBlock mb;
            {
                juce::FlacAudioFormat flac;
                auto* os = new juce::MemoryOutputStream (mb, false);
                std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os, kv.second.origSr, (unsigned int) kv.second.orig.getNumChannels(), 24, {}, 0));
                if (w == nullptr) { delete os; continue; }
                w->writeFromAudioSampleBuffer (kv.second.orig, 0, kv.second.orig.getNumSamples());
            }
            juce::ValueTree x ("Sample");
            x.setProperty ("key", kv.first, nullptr);
            x.setProperty ("name", kv.second.name, nullptr);
            x.setProperty ("path", kv.second.path, nullptr);
            x.setProperty ("flac", mb, nullptr);
            samples.appendChild (x, nullptr);
        }
    }
    st.appendChild (samples, nullptr);
    juce::MemoryOutputStream mos (dest, false);
    st.writeToStream (mos);
}

void BbProcessor::setStateInformation (const void* data, int size)
{
    auto st = juce::ValueTree::readFromData (data, (size_t) size);
    if (! st.hasType ("BreakdownBuilder")) return;
    bb::Song s;
    s.mode = (bb::Mode) (int) st.getProperty ("mode", 0);
    s.bpm = st.getProperty ("bpm", 150.0);
    s.key = juce::jlimit (0, 11, (int) st.getProperty ("key", 0));
    s.scale = juce::jlimit (0, 2, (int) st.getProperty ("scale", 0));
    s.keyDetected = st.getProperty ("keyDetected", false);
    s.bars = st.getProperty ("bars", 0);
    s.songStartBar = st.getProperty ("songStartBar", 1);
    s.kickMap = st.getProperty ("kickMap").toString().toStdString();
    s.kickBeats = st.getProperty ("kickBeats").toString().toStdString();
    s.topBeats = st.getProperty ("topBeats").toString().toStdString();
    s.bassBars = st.getProperty ("bassBars").toString().toStdString();
    s.unsureBars = st.getProperty ("unsureBars").toString().toStdString();
    s.leadInBeats = st.getProperty ("leadIn", s.mode == bb::Mode::Scratch ? 2.0 : 0.0);
    s.tailBeats = st.getProperty ("tail", s.mode == bb::Mode::Scratch ? 2.0 : 0.0);
    s.fileLeadSec = st.getProperty ("fileLead", 0.0);
    s.firstSoundSec = st.getProperty ("firstSound", -1.0);
    s.firstKickSec = st.getProperty ("firstKick", -1.0);
    s.noiseFromBeat = st.getProperty ("noiseFrom", -1.0);
    s.noiseToBeat = st.getProperty ("noiseTo", -1.0);
    s.alignToFile = (bool) st.getProperty ("alignToFile2", false);
    s.kickTopLayer = (bool) st.getProperty ("kickTopLayer", false);
    for (auto& tok : juce::StringArray::fromTokens (st.getProperty ("filterOpens").toString(), ";", ""))
        if (tok.contains ("-")) s.filterOpens.push_back ({ tok.upToFirstOccurrenceOf ("-", false, false).getIntValue(), tok.fromFirstOccurrenceOf ("-", false, false).getIntValue() });
    {
        const auto lb = st.getProperty ("learnedBars").toString();
        const int wp = (int) st.getProperty ("learnedBarsW", 9);
        const int w = wp == 11 ? 11 : wp == 10 ? 10 : 9;   // before v1.8 no Kick Thin flag; before v1.11.1 no open hat step
        for (int i = 0; i + w <= lb.length(); i += w)
        {
            bb::Song::LearnedBar L;
            L.snare = (uint16_t) lb.substring (i, i + 4).getHexValue32();
            L.hat = (uint16_t) lb.substring (i + 4, i + 8).getHexValue32();
            const int f = lb.substring (i + 8, i + 9).getHexValue32();
            L.open = f & 1; L.riser = f & 2; L.gap = f & 4; L.vocal = f & 8;
            if (w >= 10) L.thin = lb.substring (i + 9, i + 10).getHexValue32() & 1;
            if (w == 11)
            {
                const int d = lb.substring (i + 10, i + 11).getIntValue();
                L.stacked = d >= 4;
                L.openStep = (uint8_t) juce::jlimit (1, 3, d % 4);
            }
            s.learned.push_back (L);
        }
        for (auto& tok : juce::StringArray::fromTokens (st.getProperty ("learnedHits").toString(), ";", ""))
        {
            const auto f = juce::StringArray::fromTokens (tok, ",", "");
            if (f.size() < 5) continue;
            bb::Song::LearnedHit h;
            h.part = (uint8_t) juce::jlimit (0, (int) bb::Song::HitParts - 1, f[0].getIntValue());
            h.beat = f[1].getFloatValue(); h.vel = (uint8_t) juce::jlimit (1, 127, f[2].getIntValue());
            h.len = f[3].getFloatValue(); h.note = (uint8_t) juce::jlimit (0, 127, f[4].getIntValue());
            s.learnedHits.push_back (h);
        }
    }
    s.nextUid = st.getProperty ("nextUid", 1);
    for (auto x : st.getChildWithName ("Boxes"))
    {
        bb::Box b;
        b.uid = x.getProperty ("uid");
        b.type = bb::typeFromId (x.getProperty ("type").toString().toStdString());
        b.start = x.getProperty ("start");
        b.len = x.getProperty ("len");
        b.pinned = x.getProperty ("pinned");
        b.seed = (uint32_t) (juce::int64) x.getProperty ("seed", 1);
        for (auto& t : juce::StringArray::fromTokens (x.getProperty ("hist").toString(), ",", "")) if (t.isNotEmpty()) b.hist.push_back ((uint32_t) t.getLargeIntValue());
        if (b.hist.empty()) b.hist = { b.seed };
        b.histPos = juce::jlimit (0, (int) b.hist.size() - 1, (int) x.getProperty ("histPos", 0));
        for (auto& t : juce::StringArray::fromTokens (x.getProperty ("muted").toString(), ",", "")) if (t.isNotEmpty()) b.muted.insert (t.getIntValue());
        for (auto& t : juce::StringArray::fromTokens (x.getProperty ("std").toString(), ",", "")) if (t.isNotEmpty()) b.standard.insert (t.getIntValue());
        for (auto& t : juce::StringArray::fromTokens (x.getProperty ("inc").toString(), ",", "")) if (t.isNotEmpty()) b.include.insert (t.getIntValue());
        for (auto& t : juce::StringArray::fromTokens (x.getProperty ("ninc").toString(), ",", "")) if (t.isNotEmpty()) b.notIncluded.insert (t.getIntValue());
        for (int i = 0; i < x.getNumProperties(); ++i)
        {
            const auto name = x.getPropertyName (i).toString();
            if (name.startsWith ("s_")) b.s[name.substring (2).toStdString()] = (double) x.getProperty (x.getPropertyName (i));
        }
        for (auto lk : x)
            if (lk.hasType ("Locked"))
            {
                const int key = lk.getProperty ("key");
                b.locked[key] = notesFromString (lk.getProperty ("notes").toString(), key);
            }
            else if (lk.hasType ("Repair"))
            {
                auto dec = [] (const juce::String& str)
                {
                    std::vector<bb::Note> v;
                    for (auto& tok : juce::StringArray::fromTokens (str, ";", ""))
                    {
                        auto p = juce::StringArray::fromTokens (tok, ":", "");
                        if (p.size() < 5) continue;
                        bb::Note n;
                        n.lane = p[0].getIntValue(); n.beat = p[1].getDoubleValue(); n.len = p[2].getDoubleValue(); n.note = p[3].getIntValue(); n.vel = p[4].getIntValue();
                        v.push_back (n);
                    }
                    return v;
                };
                b.repMode = juce::jlimit (0, 2, (int) lk.getProperty ("mode", 0));
                b.repAdd = dec (lk.getProperty ("add").toString());
                b.repDel = dec (lk.getProperty ("del").toString());
            }
            else if (lk.hasType ("GrooveLock"))
            {
                auto dec = [] (const juce::String& str)
                {
                    std::vector<bb::Note> v;
                    for (auto& tok : juce::StringArray::fromTokens (str, ";", ""))
                    {
                        auto p = juce::StringArray::fromTokens (tok, ":", "");
                        if (p.size() < 5) continue;
                        bb::Note n;
                        n.lane = p[0].getIntValue(); n.beat = p[1].getDoubleValue(); n.len = p[2].getDoubleValue(); n.note = p[3].getIntValue(); n.vel = p[4].getIntValue();
                        v.push_back (n);
                    }
                    return v;
                };
                b.lockOn = true;
                b.lockAdd = dec (lk.getProperty ("add").toString());
                b.lockDel = dec (lk.getProperty ("del").toString());
            }
            else if (lk.hasType ("UserPat"))
                b.userPat[(int) lk.getProperty ("key")] = (int) lk.getProperty ("pat");
            else if (lk.hasType ("LaneSet"))
            {
                bb::LaneSet l;
                l.energy = lk.getProperty ("e", -1);
                l.variation = lk.getProperty ("v", -1);
                l.density = lk.getProperty ("d", 100);
                l.level = lk.getProperty ("l", 100);
                l.pitch = lk.getProperty ("p", 0);
                l.entry = lk.getProperty ("in", 0);
                l.rate = juce::jlimit (0, 5, (int) lk.getProperty ("rate", 0));
                l.velShape = juce::jlimit (0, 6, (int) lk.getProperty ("vs", 0));
                l.velRate = juce::jlimit (0, 5, (int) lk.getProperty ("vr", 2));
                l.velDepth = juce::jlimit (0, 100, (int) lk.getProperty ("vd", 30));
                l.velWave = juce::jlimit (0, 3, (int) lk.getProperty ("vw", 0));
                l.velPhase = juce::jlimit (0, 100, (int) lk.getProperty ("vp", 0));
                l.velHum = juce::jlimit (0, 100, (int) lk.getProperty ("vh", 10));
                for (auto& t : juce::StringArray::fromTokens (lk.getProperty ("va").toString(), ",", "")) if (t.isNotEmpty()) l.accent.push_back (juce::jlimit (0, 100, t.getIntValue()));
                l.altSoft = juce::jlimit (0, 100, (int) lk.getProperty ("as", 75));
                l.altEvery = juce::jlimit (0, 4, (int) lk.getProperty ("ae", 0));
                l.altSoftFirst = (bool) lk.getProperty ("af", false);
                l.seed = (uint32_t) lk.getProperty ("seed").toString().getLargeIntValue();
                for (auto& t : juce::StringArray::fromTokens (lk.getProperty ("hist").toString(), ",", "")) if (t.isNotEmpty()) l.hist.push_back ((uint32_t) t.getLargeIntValue());
                l.histPos = juce::jlimit (0, juce::jmax (0, (int) l.hist.size() - 1), (int) lk.getProperty ("hp", 0));
                b.laneSets[(int) lk.getProperty ("key")] = l;
            }
        s.boxes.push_back (b);
    }
    auto lanes = st.getChildWithName ("Lanes");
    if (lanes.getNumChildren() > 0)
    {
        s.dropLanes.clear();
        for (auto x : lanes)
        {
            bb::DropLane l;
            l.uid = x.getProperty ("uid");
            l.name = x.getProperty ("name").toString().toStdString();
            if (l.name == "Bass") l.name = "Bass Full";        // v1.10: the bass layers
            if (l.name == "Mid Bass") l.name = "Bass Wide";
            l.role = bb::roleFromId (x.getProperty ("role").toString().toStdString());
            l.note = x.getProperty ("note", 60);
            l.enabled = x.getProperty ("enabled", true);
            if (x.hasProperty ("followsKey")) { l.followsKey = x.getProperty ("followsKey"); l.keyOctave = juce::jlimit (-2, 8, (int) x.getProperty ("keyOct", 3)); }
            else if (l.role == bb::Role::Bass || l.role == bb::Role::MidBass || l.role == bb::Role::Stab)
            {
                // saved before v1.4.1: these follow the key now
                l.followsKey = true;
                l.keyOctave = l.role == bb::Role::Bass ? 1 : l.role == bb::Role::MidBass ? 2 : 3;
            }
            s.dropLanes.push_back (l);
        }
        if ((int) lanes.getProperty ("kickLanes", 0) < 3) bb::ensureKickLanes (s.dropLanes);   // saved before v1.4.0
    }
    {
        // sets from before Kick Top (11 breakdown lanes): a breakdown's IN-lane rows move up one
        const int oldLanes = (int) st.getProperty ("breakLanes", 11);
        if (oldLanes < bb::kNumBreakLanes)
            for (auto& b : s.boxes)
                if (bb::isBreak (b.type))
                    for (auto* v : { &b.repAdd, &b.repDel })
                        for (auto& n : *v) if (n.lane >= oldLanes) n.lane += bb::kNumBreakLanes - oldLanes;
    }
    for (auto x : st.getChildWithName ("Patterns"))
    {
        bb::Song::UserPattern p;
        p.name = x.getProperty ("name").toString().toStdString();
        p.bars = juce::jlimit (1, 8, (int) x.getProperty ("bars", 1));
        p.baseNote = x.getProperty ("base", 60);
        p.humanise = juce::jlimit (0, 2, (int) x.getProperty ("hum", 0));
        p.notes = notesFromString (x.getProperty ("notes").toString(), 0);
        s.patterns.push_back (p);
    }
    for (auto& b : s.boxes)
        for (auto it = b.userPat.begin(); it != b.userPat.end();) it = it->second < 0 || it->second >= (int) s.patterns.size() ? b.userPat.erase (it) : std::next (it);
    for (auto x : st.getChildWithName ("Shapes")) s.shapes.push_back ({ x.getProperty ("name").toString().toStdString(), x.getProperty ("bars").toString().toStdString() });
    bb::normalise (s);
    bb::applyKey (s);
    song = s;
    selectedUid = st.getProperty ("selected", -1);
    trackName = st.getProperty ("trackName").toString();
    trackPath = st.getProperty ("trackPath").toString();
    trackFirstBeatSec = st.getProperty ("firstBeat", 0.0);
    looping = (bool) st.getProperty ("loop", true);
    trackUnder = (bool) st.getProperty ("trackUnder", false);
    keepAliveMode = juce::jlimit (0, 1, (int) st.getProperty ("keepAlive", 0));
    dragMode = st.hasProperty ("dragMode") ? juce::jlimit (0, 2, (int) st.getProperty ("dragMode")) : ((bool) st.getProperty ("dragSection", false) ? 1 : 0);
    {
        const juce::ScopedLock sl (sampleLock);
        laneSamples.clear();
    }
    for (auto x : st.getChildWithName ("Samples"))
    {
        auto* mbv = x.getProperty ("flac").getBinaryData();
        if (mbv == nullptr || mbv->getSize() == 0) continue;
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> rd (flac.createReaderFor (new juce::MemoryInputStream (*mbv, false), true));
        if (rd == nullptr) continue;
        Clip c;
        c.origSr = rd->sampleRate;
        c.orig.setSize ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&c.orig, 0, (int) rd->lengthInSamples, 0, true, true);
        c.name = x.getProperty ("name").toString();
        c.path = x.getProperty ("path").toString();
        auto smp = std::make_shared<bb::Sample>();
        const double ratio = c.origSr / sr;
        const int n = (int) std::floor (c.orig.getNumSamples() / ratio);
        smp->l.resize ((size_t) n); smp->r.resize ((size_t) n);
        for (int ch = 0; ch < 2; ++ch)
        {
            std::vector<float> padded ((size_t) c.orig.getNumSamples() + 16, 0.0f);
            const float* in = c.orig.getReadPointer (juce::jmin (ch, c.orig.getNumChannels() - 1));
            std::copy (in, in + c.orig.getNumSamples(), padded.begin());
            juce::LagrangeInterpolator li;
            li.process (ratio, padded.data(), (ch == 0 ? smp->l : smp->r).data(), n);
        }
        c.smp = smp;
        const juce::ScopedLock sl (sampleLock);
        laneSamples[x.getProperty ("key").toString()] = std::move (c);
    }
    // your track audio (only used to preview over it) is reloaded from its file if it's still there
    {
        const juce::SpinLock::ScopedLockType sl (eventLock);
        track.reset();
    }
    juce::File tf (trackPath);
    if (tf.existsAsFile() && ! analysing.load())
    {
        startWorker ([this, tf]
        {
            juce::AudioBuffer<float> buf;
            double fsr = 44100.0;
            juce::String err;
            pendingReloadOnly = true;
            pendingTrackL.reset();
            if (! readAudio (tf, 20.0 * 60.0, buf, fsr, err)) return;
            const int n = buf.getNumSamples();
            auto L = std::make_shared<std::vector<int16_t>> ((size_t) n), R = std::make_shared<std::vector<int16_t>> ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                (*L)[(size_t) i] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, buf.getSample (0, i) * 32767.0f);
                (*R)[(size_t) i] = (int16_t) juce::jlimit (-32767.0f, 32767.0f, buf.getSample (juce::jmin (1, buf.getNumChannels() - 1), i) * 32767.0f);
            }
            pendingTrackL = L;
            pendingTrackR = R;
            pendingTrackSr = fsr;
        });
    }
    if (song.mode != bb::Mode::None)
        status = song.scratch() ? juce::String ("Scratch arrangement restored") : "Restored " + trackName;
    rebuildSounds();
    songChanged();
}

juce::AudioProcessorEditor* BbProcessor::createEditor() { return new BbEditor (*this); }

// ---------------------------------------------------------------- your own patterns
juce::File BbProcessor::patternFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("WOLLER").getChildFile ("Breakdown Builder").getChildFile ("Patterns");
}

bool BbProcessor::readPatternFile (const juce::File& file, bb::Song::UserPattern& out, juce::String& error)
{
    juce::FileInputStream in (file);
    juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in)) { error = file.getFileName() + " isn't a MIDI file I can read"; return false; }
    const int tpq = mf.getTimeFormat();
    if (tpq <= 0) { error = file.getFileName() + " uses SMPTE time, not beats"; return false; }
    std::vector<bb::Note> notes;
    double eot = 0;
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*mf.getTrack (t));
        seq.updateMatchedPairs();
        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            const auto* ev = seq.getEventPointer (i);
            const auto& m = ev->message;
            if (m.isEndOfTrackMetaEvent()) eot = juce::jmax (eot, m.getTimeStamp() / tpq);
            if (! m.isNoteOn()) continue;
            bb::Note n;
            n.beat = m.getTimeStamp() / tpq;
            n.len = ev->noteOffObject != nullptr ? juce::jmax (1.0 / 64.0, (ev->noteOffObject->message.getTimeStamp() - m.getTimeStamp()) / tpq) : 0.25;
            n.note = m.getNoteNumber();
            n.vel = juce::jlimit (1, 127, (int) m.getVelocity());
            notes.push_back (n);
        }
    }
    if (notes.empty()) { error = file.getFileName() + " has no notes"; return false; }
    // the clip's length: the end of the track if it lands on a bar line (Ableton writes the clip's loop end there)
    const double clip = eot > 0 && std::abs (eot / 4.0 - std::round (eot / 4.0)) < 0.01 ? eot : 0.0;
    out = bb::makeUserPattern (file.getFileNameWithoutExtension().toStdString(), notes, clip);
    if (out.notes.empty()) { error = file.getFileName() + " has no notes in its first 8 bars"; return false; }
    return true;
}

int BbProcessor::loadPattern (const juce::File& file, juce::String& error)
{
    bb::Song::UserPattern p;
    if (! readPatternFile (file, p, error)) return -1;
    // a copy goes into the library (Music / WOLLER / Breakdown Builder / Patterns) unless it's already there
    auto dir = patternFolder();
    if (! file.isAChildOf (dir) && dir.createDirectory())
    {
        auto dest = dir.getChildFile (file.getFileName());
        if (! dest.existsAsFile()) file.copyFileTo (dest);
    }
    return bb::addUserPattern (song, p);
}

#if ! BB_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BbProcessor(); }
#endif
