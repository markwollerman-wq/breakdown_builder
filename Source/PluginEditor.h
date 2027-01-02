// Breakdown Builder (WOLLER) - editor: timeline, parts palette, box settings, lanes, lane manager.
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "WollerLook.h"

class BbEditor;

// a red button you drag into Ableton
class DragOut : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragOut (juce::String label, std::function<juce::File()> provider) : text (std::move (label)), make (std::move (provider))
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onRightClick) onRightClick(); }
    juce::String text;
    bool active = true;
    std::function<void()> onRightClick;
private:
    std::function<juce::File()> make;
    bool dragging = false;
};

class TimelineView : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget
{
public:
    TimelineView (BbEditor& e, BbProcessor& p) : ed (e), proc (p) { setWantsKeyboardFocus (true); }
    bool keyPressed (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    void itemDragMove (const SourceDetails& d) override { dropX = d.localPosition.x; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropX = -1; repaint(); }
private:
    juce::Rectangle<float> laneArea() const;
    float barToX (double bar) const;
    double xToBar (float x) const;
    int boxAt (float x) const;
    void showMenu (int index, int bar);
    BbEditor& ed;
    BbProcessor& proc;
    enum class Drag { None, Left, Right, Move } drag = Drag::None;
    int dragIndex = -1, moveTarget = -1;
    bb::Song before;
    int dropX = -1;
    bool fileOver = false;
};

class PartButton : public juce::TextButton
{
public:
    PartButton (bb::BoxType t, int len) : type (t), defLen (len) {}
    void mouseDrag (const juce::MouseEvent&) override;
    bb::BoxType type;
    int defLen;
};

// a button with a right-click menu
class MenuButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<void()> onRightClick;
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick) { onRightClick(); return; }
        juce::TextButton::mouseDown (e);
    }
};

class LaneGrid : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    LaneGrid (BbEditor& e, BbProcessor& p);
    void repair (int mode);  // 1 fill gaps, 2 straighten, 0 undo
    void grooveLock (bool on);
    void rebuild();          // lanes or box changed
    void refreshNotes();     // notes changed
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int, int y) override { hoverRow = rowAt (y); repaint(); }
    void fileDragExit (const juce::StringArray&) override { hoverRow = -1; repaint(); }
private:
    struct Row
    {
        int lane;            // breakdown lane, or drop lane index
        juce::String name, key;
        int soloKey;
        std::unique_ptr<juce::TextButton> mute, lock, solo, stdBtn, inBtn, usrBtn;
        std::unique_ptr<DragOut> drag;
    };
    int rowAt (int y) const;
    juce::Rectangle<int> rowBounds (int i) const;
    void laneMenu (int i);
    void usePattern (int lane, const juce::String& name, int pat);   // asks where it applies
    void loadPatternFile (int lane, const juce::String& name, const juce::File&);
    BbEditor& ed;
    BbProcessor& proc;
    std::vector<Row> rows;
    std::vector<bb::Note> notes;
    int boxIndex = -1;
    bool dropBox = false;
    int hoverRow = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    MenuButton repairBtn { "REPAIR" }, lockBtn { "GROOVE LOCK" };
    static constexpr int nameW = 300, headerH = 20;
};

// the lane panel: one lane's own settings in the selected box
class LanePanel : public juce::Component
{
public:
    LanePanel (BbEditor& e, BbProcessor& p);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    enum K { kEnergy, kVariation, kDensity, kLevel, kPitch, kNum };
    void changed (int k, double v);
    BbEditor& ed;
    BbProcessor& proc;
    juce::Label title;
    juce::TextButton back { "<" }, dice { "DICE" }, fwd { ">" }, reset { "RESET" }, apply { "ALL DROPS" }, vel { "VEL" };
    juce::Label diceLbl;
    std::array<juce::Slider, kNum> knobs;
    std::array<juce::Label, kNum> labels;
    juce::Label entryLbl, rateLbl;
    juce::ComboBox entry, rate;
    bool updating = false;
    bool active = false;
};

class LaneManager : public juce::Component
{
public:
    LaneManager (BbEditor& e, BbProcessor& p);
    void rebuild();
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Row
    {
        std::unique_ptr<juce::ToggleButton> on;
        std::unique_ptr<juce::TextEditor> name;
        std::unique_ptr<juce::ComboBox> role;
        std::unique_ptr<juce::Slider> note;
        std::unique_ptr<juce::ToggleButton> keyTgl;
        std::unique_ptr<juce::ComboBox> keyOct;
        std::unique_ptr<juce::TextButton> up, down, del;
    };
    BbEditor& ed;
    BbProcessor& proc;
    juce::Viewport view;
    juce::Component content;
    std::vector<Row> rows;
    juce::TextButton addBtn { "ADD LANE" }, resetBtn { "RESET LANES" }, doneBtn { "DONE" };
};

class BbEditor : public juce::AudioProcessorEditor,
                 public juce::DragAndDropContainer,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit BbEditor (BbProcessor&);
    ~BbEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void select (int uid);
    void edited (bool rebuildPanel = false);      // after any change to the song
    void setStatus (const juce::String&, bool error = false);
    void showLaneManager (bool show);
    void deleteSelected();
    bool keyPressed (const juce::KeyPress&) override;
    // the lane picked for the lane panel (a drop lane index or a breakdown lane), -1 = none
    int selLane = -1;
    bool selLaneDrop = false;
    void selectLane (int lane, bool drop);
    woller::Look look;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void buildPanel();
    void refreshPanelValues();
    void refreshButtons();
    void layoutPanel();

    BbProcessor& proc;
    juce::TooltipWindow tips { this, 600 };

    // header / modes
    juce::TextButton learnBtn { "LEARN" }, fileBtn { "DROP FILE..." }, scratchBtn { "START FROM SCRATCH" };
    juce::ComboBox templateBox;
    juce::Label startBarLbl;
    juce::Slider startBar { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
    std::unique_ptr<juce::FileChooser> chooser;
    double scratchConfirmUntil = 0.0;

    TimelineView timeline;
    std::vector<std::unique_ptr<PartButton>> parts;

    // box settings
    juce::Label title, info;
    juce::ComboBox typeBox;
    juce::TextButton diceBack { "<" }, diceBtn { "DICE" }, diceFwd { ">" }, resetBoxBtn { "RESET BOX" }, shapeBtn { "LEARN SHAPE..." };
    juce::Label diceLbl;
    struct Ctl { std::string key; std::unique_ptr<juce::Label> label; std::unique_ptr<juce::ComboBox> box; std::unique_ptr<juce::Slider> knob; bool big = false; };
    std::vector<Ctl> ctls;
    int builtFor = -2;   // -2: nothing built yet (-1 means no box selected)
    bb::BoxType builtType = bb::BoxType::Empty;
    bool builtSr = false;   // the Screech Riser settings were shown
    int builtShown = 0;     // which lane-dependent settings were shown (Screech Riser, Acid, Screech Stab)
    std::vector<std::unique_ptr<juce::TextButton>> emptyBtns;

    LaneGrid lanes;
    LanePanel lanePanel;
    LaneManager laneMgr;

    // bottom
    juce::TextButton previewBtn { "PREVIEW BOX" }, loopBtn { "LOOP" }, underBtn { "TRACK UNDER" }, syncBtn { "PLAY WITH ABLETON" }, lanesBtn { "LANES" };
    DragOut dragAll, dragBreaks, dragFull;
    juce::Label keepLbl;
    juce::ComboBox keepBox;
    juce::Label dragLbl;
    juce::ComboBox dragBox;
    juce::Label keyLbl;
    juce::ComboBox keyBox, scaleBox;
    juce::Label status;
    bool updating = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BbEditor)
};
