// Breakdown Builder (WOLLER) - plugin processor: the song, learning, MIDI export, preview and samples.
#pragma once
#include <JuceHeader.h>
#include "Analyzer.h"
#include "Generator.h"
#include "Synth.h"

class BbProcessor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer
{
public:
    BbProcessor();
    ~BbProcessor() override;

    // ---- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Breakdown Builder"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::String version() { return JucePlugin_VersionString; }

    // ---- the song (message thread)
    bb::Song song;
    int selectedUid = -1;
    int selectedIndex() const { return song.indexOfUid (selectedUid); }
    void songChanged();                                   // call after any edit: rebuilds preview events, notifies the UI
    bb::GenOptions genOptions() const;
    std::vector<bb::Note> boxNotes (int index) const { return bb::generateBox (song, index, genOptions()); }

    // ---- learning
    bool learnFromFile (const juce::File&, juce::String& error);   // analyses in the background
    void startLiveLearn();
    void stopLiveLearn();
    bool isLiveLearning() const { return learning.load(); }
    bool isAnalysing() const { return analysing.load(); }
    double learnedSeconds() const;
    void startScratch (const juce::String& templateName);
    juce::String getStatus() const { return status; }
    juce::String getTrackName() const { return trackName; }
    bool hasTrackAudio() const;
    bool learnShapeFromFile (const juce::File&, juce::String& error);   // adds a shape and uses it on the selected Full box

    // ---- tempo
    double getHostBpm() const { return hostBpm.load(); }
    bool isBpmFromHost() const { return bpmFromHost.load(); }
    juce::String bpmSource() const;

    // ---- MIDI files for dragging into Ableton
    juce::File laneMidiForDrag (int lane);                // breakdown box: that lane of the box; drop box: that lane for the whole song
    juce::File allLanesMidiForDrag();                     // every lane in one multi-track file (box, or whole song for drops)
    juce::File allBreaksMidiForDrag();                    // every breakdown in the song, one track per lane
    juce::File fullSongMidiForDrag();                     // every box (drops, breakdowns, outro, mix check), one track per lane
    juce::File fullSongLaneMidiForDrag (int lane);        // one lane's track across everything
    static juce::File woller();
    // Live skips MIDI tracks with no notes, which shifts every lane below. Empty lanes get a keep-alive so they always arrive:
    // 0 = a silent controller message (CC 20, does nothing), 1 = one tiny note (lowest key, velocity 1, 1 tick)
    int keepAliveMode = 0;
    int dragMode = 0;   // lane arrows on drop boxes: 0 = whole song (drops only), 1 = just the selected box, 2 = full song (everything)

    // ---- lane samples (key "brk:<lane>" or "drp:<uid>")
    bool loadLaneSample (const juce::String& key, const juce::File&, juce::String& error);
    // your own patterns: reads a MIDI file (a copy goes into the pattern library); returns the pattern's index, -1 on error
    int loadPattern (const juce::File&, juce::String& error);
    static bool readPatternFile (const juce::File&, bb::Song::UserPattern&, juce::String& error);
    static juce::File patternFolder();
    void clearLaneSample (const juce::String& key);
    juce::String laneSampleName (const juce::String& key) const;
    static juce::String breakKey (int lane) { return "brk:" + juce::String (lane); }
    static juce::String dropKey (int uid) { return "drp:" + juce::String (uid); }

    // ---- preview
    void setBoxPreview (bool on);
    bool isBoxPreviewing() const { return boxPreview.load(); }
    void setLooping (bool on) { looping = on; sendChangeMessage(); }
    bool isLooping() const { return looping.load(); }
    void setTrackUnder (bool on) { trackUnder = on; sendChangeMessage(); }
    bool isTrackUnder() const { return trackUnder.load(); }
    void setSync (bool on) { sync = on; if (! on) panic = true; sendChangeMessage(); }
    bool isSync() const { return sync.load(); }
    void setSoloKey (int key) { soloKey = (soloKey.load() == key ? -1 : key); }
    int getSoloKey() const { return soloKey.load(); }
    double previewBeat() const { return previewBeatPos.load(); }   // beats from the box start, -1 when stopped
    double hostSongBeat() const { return hostBeatPos.load(); }     // song beat under Ableton's playhead, -1 when stopped
    static int laneKeyBreak (int lane) { return lane; }
    static int laneKeyDrop (int uid) { return 1000 + uid; }

    double midiLeadBeats (bool wholeSong) const;   // the lead-in the dragged MIDI carries (lines up with the file / the scratch lead-in)
    juce::String leadText() const;                 // how to place a whole-song file that carries a lead-in
private:
    void timerCallback() override;
    void rebuildEvents();
    void rebuildSounds();
    void finishAnalysis();
    bb::SampleRef soundFor (const juce::String& key, bb::Role role, double lenBeats) const;
    juce::File writeMidi (const juce::String& name, const std::vector<std::pair<juce::String, std::vector<bb::Note>>>& tracks, double lengthBeats, bool multi, bool wholeSong = false);
    void addLeadAndTail (std::vector<std::pair<juce::String, std::vector<bb::Note>>>& tracks) const;
    // the same tracks in the same order for every multi-track file: drop lanes first, then the breakdown-only lanes
    std::vector<std::pair<juce::String, std::vector<bb::Note>>> unifiedTracks (const std::vector<bb::Note>& dropNotes, const std::vector<bb::Note>& breakNotes, int breakBox = -1) const;
    bb::Role kickRoleForBreakNote (int breakBox, double beat) const;
    juce::File midiDir() const;

    struct Ev { double beat; int key; float gain; double rate; int group; bool chokes; bb::SampleRef smp; };
    struct EventList { std::vector<Ev> song, box; double boxLenBeats = 0.0; int boxStartBar = 0; double bpm = 120.0; int songStartBar = 1; };
    std::shared_ptr<const EventList> events;
    juce::SpinLock eventLock;

    // learning
    std::atomic<bool> learning { false }, analysing { false }, analysisReady { false }, captureArmed { false };
    std::vector<int16_t> capture;
    std::atomic<bool> captureStopped { false };
    std::atomic<int> captureLen { 0 };
    int captureStartBar = 0;
    double captureBpm = 120.0;
    std::thread worker;
    bb::Analysis pendingAnalysis;
    std::shared_ptr<std::vector<int16_t>> pendingTrackL, pendingTrackR;
    bool pendingReloadOnly = false;
    double pendingTrackSr = 0.0;
    juce::String pendingName, pendingPath;
    bool pendingFromLive = false;
    juce::String status { "Drop your bounce on the timeline, press LEARN and play your track, or START FROM SCRATCH" };
    juce::String trackName, trackPath;

    // the learned track, for previewing your breakdowns over it
    struct TrackAudio { std::shared_ptr<std::vector<int16_t>> l, r; double sr = 44100.0; double firstBeatSec = 0.0; };
    double trackFirstBeatSec = 0.0;
    void startWorker (std::function<void()>);
    std::shared_ptr<const TrackAudio> track;

    // sounds
    bb::Sounds builtIn;
    struct Clip { juce::AudioBuffer<float> orig; double origSr = 0.0; juce::String name, path; bb::SampleRef smp; };
    std::map<juce::String, Clip> laneSamples;
    mutable juce::CriticalSection sampleLock;

    double sr = 48000.0;
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> bpmFromHost { false };

    // preview (audio thread)
    bb::Player player;
    std::atomic<bool> boxPreview { false }, looping { true }, trackUnder { false }, sync { false }, panic { false };
    std::atomic<int> soloKey { -1 };
    std::atomic<double> previewBeatPos { -1.0 }, hostBeatPos { -1.0 };
    double boxPos = 0.0;            // samples from the box start
    double lastHostPpq = -1.0;
    juce::AudioBuffer<float> scratchBuf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BbProcessor)
};
