// Breakdown Builder (WOLLER) - editor.
#include "PluginEditor.h"
#include "LaneCards.h"

using namespace woller;

namespace
{
constexpr int W = 1220, H = 860;
const juce::Rectangle<int> kTimeline (14, 98, W - 28, 150);
const juce::Rectangle<int> kPalette (14, 254, W - 28, 30);
const juce::Rectangle<int> kLeft (14, 290, 444, 472);
const juce::Rectangle<int> kLanes (466, 290, W - 480, 472);
const juce::StringArray kAudioExt { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" };

bool isAudioFile (const juce::String& f)
{
    for (auto& e : kAudioExt) if (f.endsWithIgnoreCase (e)) return true;
    return false;
}

const char* shortName (bb::BoxType t)
{
    switch (t)
    {
        case bb::BoxType::IntroHalf: return "INTRO HALF";
        case bb::BoxType::IntroFull: return "INTRO";
        case bb::BoxType::Drop:      return "DROP";
        case bb::BoxType::SmallMini: return "SM";
        case bb::BoxType::Mini:      return "MINI";
        case bb::BoxType::Filler:    return "FILLER";
        case bb::BoxType::Full:      return "FULL";
        case bb::BoxType::Outro:     return "OUTRO";
        case bb::BoxType::Empty:     return "+";
        case bb::BoxType::MixCheck:  return "MIX CHECK";
    }
    return "";
}

juce::Colour layoutColour (char c)
{
    switch (c)
    {
        case 'K': return red;
        case 'k': return juce::Colour (0xffff7b8e);
        case 'b': return juce::Colour (0xffff5a2a);
        case 's': return juce::Colours::black;
        case 'R': return juce::Colour (0xffff9a1f);
        case 'F': case 'P': return juce::Colour (0xffffd23f);
        case 'I': return juce::Colours::white;
        default:  return juce::Colours::transparentBlack;
    }
}

juce::String noteName (int n)
{
    static const char* nm[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (nm[n % 12]) + juce::String (n / 12 - 2);
}

const std::vector<std::pair<bb::BoxType, int>>& partList()
{
    static const std::vector<std::pair<bb::BoxType, int>> p { { bb::BoxType::IntroHalf, 8 }, { bb::BoxType::IntroFull, 16 }, { bb::BoxType::Drop, 16 }, { bb::BoxType::SmallMini, 1 },
                                                             { bb::BoxType::Mini, 4 }, { bb::BoxType::Filler, 8 }, { bb::BoxType::Full, 32 }, { bb::BoxType::Outro, 16 },
                                                             { bb::BoxType::MixCheck, 8 } };
    return p;
}
} // namespace

// ================================================================ drag out
void DragOut::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    juce::ColourGradient gr (active ? red.brighter (0.1f) : panel2, r.getX(), r.getY(), active ? redDim : panel, r.getX(), r.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (active ? red : line);
    g.drawRoundedRectangle (r, 5.0f, 1.2f);
    juce::Path a;
    const float h = juce::jmin (r.getHeight() * 0.5f, 12.0f);
    const float ax = text.isEmpty() ? r.getCentreX() - h * 0.4f : r.getX() + 10.0f, cy = r.getCentreY();
    a.addRectangle (ax, cy - h * 0.16f, h * 0.9f, h * 0.32f);
    a.addTriangle (ax + h * 0.8f, cy - h * 0.55f, ax + h * 1.6f, cy, ax + h * 0.8f, cy + h * 0.55f);
    g.setColour (active ? juce::Colours::white : grey.withAlpha (0.5f));
    g.fillPath (a);
    if (text.isNotEmpty())
    {
        g.setFont (wfont (12.0f, true));
        g.drawFittedText (text, getLocalBounds().withTrimmedLeft ((int) (h * 1.6f) + 14).reduced (2, 0), juce::Justification::centredLeft, 1);
    }
}

void DragOut::mouseDrag (const juce::MouseEvent& e)
{
    if (! active || dragging || e.getDistanceFromDragStart() < 4) return;
    auto f = make();
    if (! f.existsAsFile()) return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
}

// ================================================================ timeline
juce::Rectangle<float> TimelineView::laneArea() const { return getLocalBounds().toFloat().reduced (10.0f, 0.0f).withTrimmedTop (20.0f).withTrimmedBottom (22.0f); }

float TimelineView::barToX (double bar) const
{
    const auto a = laneArea();
    const int bars = juce::jmax (16, proc.song.bars);
    return a.getX() + (float) (bar / bars) * a.getWidth();
}

double TimelineView::xToBar (float x) const
{
    const auto a = laneArea();
    const int bars = juce::jmax (16, proc.song.bars);
    return (x - a.getX()) / a.getWidth() * (double) bars;
}

int TimelineView::boxAt (float x) const
{
    const int bar = (int) std::floor (xToBar (x));
    return proc.song.boxAtBar (bar);
}

void TimelineView::paint (juce::Graphics& g)
{
    shinyPanel (g, getLocalBounds().toFloat(), 6.0f);
    const auto a = laneArea();
    auto& song = proc.song;
    if (song.boxes.empty())
    {
        g.setColour (fileOver ? red : redDim);
        const float dash[2] = { 6.0f, 5.0f };
        juce::Path p, d;
        p.addRoundedRectangle (a.reduced (2.0f), 6.0f);
        juce::PathStrokeType (1.4f).createDashedStroke (d, p, dash, 2);
        g.fillPath (d);
        g.setColour (fileOver ? text : grey);
        g.setFont (wfont (15.0f, true));
        g.drawText (song.scratch() ? "Drag parts from the palette below onto the timeline" : "DROP YOUR TRACK HERE (a bounce from bar 1)", a.toNearestInt(), juce::Justification::centred);
        g.setFont (wfont (12.0f));
        if (! song.scratch())
            g.drawText ("or press LEARN and play your track in Ableton - or START FROM SCRATCH", a.toNearestInt().translated (0, 24), juce::Justification::centred);
        return;
    }
    const int sel = proc.selectedIndex();
    // learned kicks, bar by bar, along the top
    if (! song.kickMap.empty())
        for (int i = 0; i < (int) song.kickMap.size() && i < song.bars; ++i)
        {
            const char c = song.kickMap[(size_t) i];
            if (c != 'K' && c != 'k') continue;
            g.setColour (c == 'K' ? red.withAlpha (0.8f) : red.withAlpha (0.4f));
            g.fillRect (juce::Rectangle<float> (barToX (i) + 0.5f, 6.0f, juce::jmax (1.0f, barToX (i + 1) - barToX (i) - 1.0f), 6.0f));
        }
    g.setColour (grey);
    g.setFont (wfont (10.0f));
    if (! song.kickMap.empty()) g.drawText ("kicks", juce::Rectangle<int> ((int) a.getRight() - 40, 2, 38, 12), juce::Justification::centredRight);
    for (int i = 0; i < (int) song.boxes.size(); ++i)
    {
        const auto& b = song.boxes[(size_t) i];
        auto r = juce::Rectangle<float> (barToX (b.start), a.getY(), barToX (b.end()) - barToX (b.start), a.getHeight()).reduced (0.5f, 0.0f);
        if (b.type == bb::BoxType::Empty)
        {
            g.setColour (grey.withAlpha (0.6f));
            const float dash[2] = { 4.0f, 4.0f };
            juce::Path p, d;
            p.addRoundedRectangle (r.reduced (1.0f), 3.0f);
            juce::PathStrokeType (1.0f).createDashedStroke (d, p, dash, 2);
            g.fillPath (d);
            g.setFont (wfont (16.0f, true));
            g.drawText ("+", r.toNearestInt(), juce::Justification::centred);
            continue;
        }
        const bool drop = bb::isDropType (b.type);
        if (b.type == bb::BoxType::MixCheck)
        {
            g.setColour (redDim.withAlpha (0.55f));
            g.fillRoundedRectangle (r, 3.0f);
            g.saveState();
            g.reduceClipRegion (r.toNearestInt());
            g.setColour (red.withAlpha (0.35f));
            for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 10.0f)
                g.drawLine (x, r.getBottom(), x + r.getHeight(), r.getY(), 3.0f);
            g.restoreState();
            g.setColour (red);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.2f);
        }
        else if (drop)
        {
            const double e = bb::boxEnergy (song, i);
            const bool ignored = b.type == bb::BoxType::Outro && ! song.scratch();
            juce::ColourGradient gr (red.withAlpha (ignored ? 0.15f : (float) (0.35 + 0.55 * e)), r.getX(), r.getY(), redDim.withAlpha (ignored ? 0.15f : 0.9f), r.getX(), r.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (r, 3.0f);
            // energy line
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            const float ey = r.getBottom() - 4.0f - (float) e * (r.getHeight() * 0.35f);
            if (! ignored) g.drawHorizontalLine ((int) ey, r.getX() + 2.0f, r.getRight() - 2.0f);
        }
        else
        {
            g.setColour (b.type == bb::BoxType::IntroHalf ? panel2.brighter (0.06f) : bg.brighter (0.05f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (redDim.brighter (0.2f));
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            if (b.type == bb::BoxType::Full)
            {
                const std::string lay = bb::fullLayout (song, i, proc.genOptions());
                for (int k = 0; k < (int) lay.size(); ++k)
                {
                    const auto c = layoutColour (lay[(size_t) k]);
                    if (c.isTransparent()) continue;
                    g.setColour (c);
                    g.fillRect (juce::Rectangle<float> (barToX (b.start + k) + 0.5f, r.getBottom() - 12.0f, juce::jmax (1.0f, barToX (b.start + k + 1) - barToX (b.start + k) - 1.0f), 9.0f));
                }
            }
        }
        if (i == sel)
        {
            g.setColour (juce::Colours::white.withAlpha (0.18f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
        }
        if (r.getWidth() > 18.0f)
        {
            g.setColour (text);
            g.setFont (wfont (r.getWidth() > 60 ? 12.0f : 10.0f, true));
            juce::String lbl = shortName (b.type);
            if (r.getWidth() > 44) lbl << " " << b.len;
            if (b.pinned && r.getWidth() > 70) lbl << " *";
            g.drawFittedText (lbl, r.reduced (3.0f, 4.0f).toNearestInt().withHeight (16), juce::Justification::centredLeft, 1);
        }
    }
    // ruler
    g.setFont (wfont (10.0f));
    const int bars = juce::jmax (16, song.bars);
    const int step = bars <= 64 ? 4 : bars <= 160 ? 8 : 16;
    for (int b = 0; b <= bars; b += step)
    {
        const float x = barToX (b);
        g.setColour (line.brighter (0.3f));
        g.drawVerticalLine ((int) x, a.getBottom(), a.getBottom() + 4.0f);
        g.setColour (grey);
        g.drawText (juce::String (b + song.songStartBar), juce::Rectangle<int> ((int) x + 2, (int) a.getBottom() + 3, 40, 14), juce::Justification::centredLeft);
    }
    // playheads
    double ph = -1.0;
    if (proc.isSync() && proc.hostSongBeat() >= 0) ph = proc.hostSongBeat() / 4.0;
    else if (proc.isBoxPreviewing() && sel >= 0 && proc.previewBeat() >= 0) ph = song.boxes[(size_t) sel].start + proc.previewBeat() / 4.0;
    if (ph >= 0)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (juce::Rectangle<float> (barToX (ph) - 1.0f, a.getY() - 4.0f, 2.0f, a.getHeight() + 8.0f));
    }
    if (drag == Drag::Move && moveTarget >= 0 && moveTarget < (int) song.boxes.size())
    {
        g.setColour (juce::Colours::white);
        const float x = barToX (song.boxes[(size_t) moveTarget].start);
        g.fillRect (juce::Rectangle<float> (x - 2.0f, a.getY() - 6.0f, 4.0f, a.getHeight() + 12.0f));
    }
    if (dropX >= 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> ((float) dropX - 1.5f, a.getY() - 6.0f, 3.0f, a.getHeight() + 12.0f));
    }
    if (fileOver)
    {
        g.setColour (red.withAlpha (0.2f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    }
}

void TimelineView::mouseMove (const juce::MouseEvent& e)
{
    const int i = boxAt ((float) e.x);
    auto cur = juce::MouseCursor::NormalCursor;
    if (i >= 0 && proc.song.boxes[(size_t) i].type != bb::BoxType::Empty)
    {
        const auto& b = proc.song.boxes[(size_t) i];
        const float ex = (float) e.x;
        if (std::abs (ex - barToX (b.end())) < 5.0f || (! proc.song.scratch() && std::abs (ex - barToX (b.start)) < 5.0f)) cur = juce::MouseCursor::LeftRightResizeCursor;
    }
    setMouseCursor (cur);
}

bool TimelineView::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { ed.deleteSelected(); return true; }
    return false;
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    drag = Drag::None;
    const int i = boxAt ((float) e.x);
    if (i < 0) return;
    const auto& b = proc.song.boxes[(size_t) i];
    if (e.mods.isPopupMenu()) { ed.select (b.uid); showMenu (i, (int) std::floor (xToBar ((float) e.x))); return; }
    ed.select (b.uid);
    if (b.type == bb::BoxType::Empty) return;
    before = proc.song;
    dragIndex = i;
    const float ex = (float) e.x;
    if (std::abs (ex - barToX (b.end())) < 5.0f) drag = Drag::Right;
    else if (! proc.song.scratch() && std::abs (ex - barToX (b.start)) < 5.0f) drag = Drag::Left;
    else if (proc.song.scratch()) drag = Drag::Move;
}

void TimelineView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::None || dragIndex < 0) return;
    if (drag == Drag::Move)
    {
        moveTarget = juce::jlimit (0, (int) proc.song.boxes.size() - 1, boxAt ((float) e.x) < 0 ? (int) proc.song.boxes.size() - 1 : boxAt ((float) e.x));
        repaint();
        return;
    }
    // resize from the state when the drag started, so the gaps don't pile up
    proc.song = before;
    const auto& b = proc.song.boxes[(size_t) dragIndex];
    const int bar = (int) std::lround (xToBar ((float) e.x));
    if (drag == Drag::Right) bb::resizeBox (proc.song, dragIndex, b.start, juce::jmax (b.start + 1, bar));
    else bb::resizeBox (proc.song, dragIndex, juce::jmin (b.end() - 1, bar), b.end());
    ed.edited();
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::Move && moveTarget >= 0 && moveTarget != dragIndex)
    {
        bb::moveBox (proc.song, dragIndex, moveTarget);
        ed.edited();
    }
    else if (drag == Drag::Left || drag == Drag::Right)
        ed.setStatus ("Resized - the MIDI has been rebuilt");
    drag = Drag::None;
    moveTarget = -1;
    repaint();
}

void TimelineView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = boxAt ((float) e.x);
    if (i >= 0 && proc.song.boxes[(size_t) i].type == bb::BoxType::Empty) showMenu (i, (int) std::floor (xToBar ((float) e.x)));
}

void TimelineView::showMenu (int index, int bar)
{
    auto& song = proc.song;
    const auto b = song.boxes[(size_t) index];
    juce::PopupMenu m, types;
    int id = 100;
    for (auto t : { bb::BoxType::IntroHalf, bb::BoxType::IntroFull, bb::BoxType::Drop, bb::BoxType::SmallMini, bb::BoxType::Mini, bb::BoxType::Filler, bb::BoxType::Full, bb::BoxType::Outro })
        types.addItem (id + (int) t, bb::typeName (t), b.type != bb::BoxType::MixCheck, b.type == t);
    m.addSectionHeader (b.type == bb::BoxType::Empty ? juce::String ("Empty space, bars ") + juce::String (b.start + 1) + "-" + juce::String (b.end())
                                                     : juce::String (bb::typeName (b.type)) + ", bars " + juce::String (b.start + 1) + "-" + juce::String (b.end()));
    m.addSubMenu (b.type == bb::BoxType::Empty ? "Add a box here" : "Change type", types);
    if (b.type != bb::BoxType::Empty)
    {
        m.addItem (1, "Split at bar " + juce::String (bar + 1), bar > b.start && bar < b.end());
        m.addItem (2, "Merge with the next box", index + 1 < (int) song.boxes.size());
        if (song.scratch()) m.addItem (3, "Duplicate");
        m.addItem (4, song.scratch() ? "Delete" : "Delete (leaves an empty space)");
        if (bb::isBreak (b.type) && b.type != bb::BoxType::IntroHalf) m.addItem (5, b.pinned ? "Let the type follow the length" : "Keep this type whatever the length", true, b.pinned);
    }
    if (bb::mixCheckIndex (song) < 0) m.addItem (6, "Add the 8-bar mix check at the end");
    juce::Component::SafePointer<TimelineView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, index, bar] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        auto& s = p.song;
        if (index >= (int) s.boxes.size()) return;
        if (r >= 100)
        {
            const auto t = (bb::BoxType) (r - 100);
            if (s.boxes[(size_t) index].type == bb::BoxType::Empty) bb::fillEmpty (s, index, t);
            else bb::setType (s, index, t);
        }
        else if (r == 1) bb::splitBox (s, index, bar);
        else if (r == 2) bb::mergeWithNext (s, index);
        else if (r == 3) bb::duplicateBox (s, index);
        else if (r == 4) bb::removeBox (s, index);
        else if (r == 5) { auto& bx = s.boxes[(size_t) index]; bx.pinned = ! bx.pinned; bb::normalise (s); }
        else if (r == 6) { const int mi = bb::addMixCheck (s); p.selectedUid = s.boxes[(size_t) mi].uid; safe->ed.edited (true); return; }
        if (index < (int) s.boxes.size()) p.selectedUid = s.boxes[(size_t) juce::jmin (index, (int) s.boxes.size() - 1)].uid;
        safe->ed.edited (true);
    });
}

bool TimelineView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (isAudioFile (f)) { fileOver = true; repaint(); return true; }
    return false;
}

void TimelineView::filesDropped (const juce::StringArray& files, int, int)
{
    fileOver = false;
    repaint();
    for (auto& f : files)
        if (isAudioFile (f))
        {
            juce::String err;
            if (! proc.learnFromFile (juce::File (f), err)) ed.setStatus (err, true);
            return;
        }
}

bool TimelineView::isInterestedInDragSource (const SourceDetails& d) { return d.description.toString().startsWith ("part:"); }

void TimelineView::itemDropped (const SourceDetails& d)
{
    dropX = -1;
    auto& s = proc.song;
    const auto parts = juce::StringArray::fromTokens (d.description.toString(), ":", "");
    const auto t = bb::typeFromId (parts[1].toStdString());
    const int len = parts[2].getIntValue();
    const int bar = (int) std::lround (xToBar ((float) d.localPosition.x));
    if (s.scratch() || s.mode == bb::Mode::None)
    {
        if (s.mode == bb::Mode::None) { s.mode = bb::Mode::Scratch; s.bpm = proc.getHostBpm(); }
        // insert before the box under the drop point (or at the end)
        int at = (int) s.boxes.size();
        for (int i = 0; i < (int) s.boxes.size(); ++i)
            if (bar <= s.boxes[(size_t) i].start + s.boxes[(size_t) i].len / 2) { at = i; break; }
        const int idx = t == bb::BoxType::MixCheck ? bb::addMixCheck (s, len) : bb::addBox (s, t, len, at);
        proc.selectedUid = s.boxes[(size_t) idx].uid;
        ed.edited (true);
        return;
    }
    if (t == bb::BoxType::MixCheck)
    {
        const int mi = bb::addMixCheck (s, len);
        proc.selectedUid = s.boxes[(size_t) mi].uid;
        ed.edited (true);
        return;
    }
    const int i = s.boxAtBar (bar);
    if (i >= 0 && s.boxes[(size_t) i].type == bb::BoxType::Empty)
    {
        bb::fillEmpty (s, i, t);
        proc.selectedUid = s.boxes[(size_t) i].uid;
        ed.edited (true);
    }
    else ed.setStatus ("On a learned track, drop parts into an empty space (shrink a box first)", true);
}

void PartButton::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6) return;
    if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
        if (! c->isDragAndDropActive())
            c->startDragging (juce::String ("part:") + bb::typeId (type) + ":" + juce::String (defLen), this);
}

// ================================================================ lanes
void LaneGrid::rebuild()
{
    for (auto& r : rows)
    {
        removeChildComponent (r.mute.get()); removeChildComponent (r.lock.get()); removeChildComponent (r.solo.get()); removeChildComponent (r.drag.get());
        if (r.stdBtn) removeChildComponent (r.stdBtn.get());
        if (r.inBtn) removeChildComponent (r.inBtn.get());
    }
    rows.clear();
    boxIndex = proc.selectedIndex();
    dropBox = false;
    if (boxIndex >= 0)
    {
        const auto& b = proc.song.boxes[(size_t) boxIndex];
        dropBox = bb::isDropType (b.type);
        if (b.type != bb::BoxType::Empty)
        {
            if (dropBox)
            {
                for (int i = 0; i < (int) proc.song.dropLanes.size(); ++i)
                {
                    const auto& l = proc.song.dropLanes[(size_t) i];
                    if (! l.enabled) continue;
                    rows.push_back ({ i, juce::String (l.name), BbProcessor::dropKey (l.uid), BbProcessor::laneKeyDrop (l.uid), {}, {}, {}, {}, {}, {}, {} });
                }
            }
            else
                for (int i : bb::breakRowOrder (proc.song))
                {
                    if (i < bb::kNumBreakLanes)
                        rows.push_back ({ i, juce::String (bb::breakLaneName (i)), BbProcessor::breakKey (i), BbProcessor::laneKeyBreak (i), {}, {}, {}, {}, {}, {}, {} });
                    else
                    {
                        // a drop lane: empty in this breakdown unless ticked IN; same sound and sample as in the drops
                        const auto& l = proc.song.dropLanes[(size_t) (i - bb::kNumBreakLanes)];
                        rows.push_back ({ i, juce::String (l.name), BbProcessor::dropKey (l.uid), BbProcessor::laneKeyDrop (l.uid), {}, {}, {}, {}, {}, {}, {} });
                    }
                }
        }
    }
    for (auto& r : rows)
    {
        const int lane = r.lane;
        r.mute = std::make_unique<juce::TextButton> ("M");
        r.mute->setTooltip ("Mute this lane in this box");
        r.mute->onClick = [this, lane]
        {
            const int idx = proc.selectedIndex();
            bb::setLaneMuted (proc.song, idx, lane, ! bb::isLaneMuted (proc.song, idx, lane));
            ed.edited();
        };
        r.lock = std::make_unique<juce::TextButton> ("L");
        r.lock->setTooltip ("Lock this lane: DICE changes everything else");
        r.lock->onClick = [this, lane]
        {
            const int idx = proc.selectedIndex();
            if (bb::isLaneLocked (proc.song, idx, lane)) bb::unlockLane (proc.song, idx, lane);
            else bb::lockLane (proc.song, idx, lane, proc.genOptions());
            ed.edited();
        };
        r.solo = std::make_unique<juce::TextButton> ("S");
        r.solo->setTooltip ("Solo this lane in the preview");
        const int sk = r.soloKey;
        r.solo->onClick = [this, sk] { proc.setSoloKey (sk); refreshNotes(); };
        if (dropBox)
        {
            r.stdBtn = std::make_unique<juce::TextButton> ("STD");
            r.stdBtn->setTooltip ("Standard groove for this lane in this box (clap on 2 and 4 and so on). The dice leaves it alone. Click the lane name to set it for every drop");
            r.stdBtn->onClick = [this, lane]
            {
                const int idx = proc.selectedIndex();
                bb::setLaneStandard (proc.song, idx, lane, ! bb::isLaneStandard (proc.song, idx, lane));
                ed.edited();
            };
            addAndMakeVisible (*r.stdBtn);
            const auto role = proc.song.dropLanes[(size_t) lane].role;
            if (! bb::isKickRole (role) && role != bb::Role::KickTop && ! bb::isBassRole (role) && proc.song.boxes[(size_t) boxIndex].type != bb::BoxType::MixCheck)
            {
                r.inBtn = std::make_unique<juce::TextButton> ("IN");
                r.inBtn->setTooltip ("Include: this lane plays in this section from bar 1, whatever the energy or build-up (and right to the end of an outro). M still mutes it. Click the lane name to set it for every drop");
                r.inBtn->onClick = [this, lane]
                {
                    const int idx = proc.selectedIndex();
                    bb::setLaneIncluded (proc.song, idx, lane, ! bb::isLaneIncluded (proc.song, idx, lane));
                    ed.edited();
                };
                addAndMakeVisible (*r.inBtn);
            }
        }
        else if (bb::isExtraBreakLane (proc.song, lane))
        {
            r.inBtn = std::make_unique<juce::TextButton> ("IN");
            r.inBtn->setTooltip ("Include this lane in this breakdown: it follows the breakdown's shape (quiet in its pauses, busier in its build). Pick the lane for Comes In At, Density, Pitch and its own dice. Right-click the name for every breakdown");
            r.inBtn->onClick = [this, lane]
            {
                const int idx = proc.selectedIndex();
                bb::setLaneIncluded (proc.song, idx, lane, ! bb::isLaneIncluded (proc.song, idx, lane));
                ed.edited();
            };
            addAndMakeVisible (*r.inBtn);
        }
        if (bb::userPatternAllowed (proc.song, boxIndex, lane))
        {
            r.usrBtn = std::make_unique<juce::TextButton> ("USR");
            const auto nm = r.name;
            r.usrBtn->onClick = [this, lane, nm]
            {
                const int idx = proc.selectedIndex();
                bb::setUserPattern (proc.song, idx, lane, -1, 0);
                ed.setStatus (nm + " is generated again in this box (right-click the name for every drop or breakdown)");
                ed.edited();
            };
            addChildComponent (*r.usrBtn);
        }
        r.drag = std::make_unique<DragOut> ("", [this, lane] { return proc.laneMidiForDrag (lane); });
        r.drag->setTooltip (proc.dragMode == 2 ? "Drag this lane across the full song (drops and breakdowns), drop it at bar 1" : dropBox ? (proc.dragMode == 1 ? "Drag this lane of this section into Ableton at the box's first bar" : "Drag this lane into Ableton: one clip for the whole song (drops only), drop it at bar 1")
                                    : "Drag this lane of this breakdown into Ableton at the box's first bar, onto the same track as that sound's drop clip");
        for (juce::Component* c : { (juce::Component*) r.mute.get(), (juce::Component*) r.lock.get(), (juce::Component*) r.solo.get(), (juce::Component*) r.drag.get() })
            addAndMakeVisible (c);
    }
    resized();
    refreshNotes();
}

LaneGrid::LaneGrid (BbEditor& e, BbProcessor& p) : ed (e), proc (p)
{
    repairBtn.setTooltip ("REPAIR this box's groove: fills in hits a lane's pattern says are missing and takes out stray hits (phrase-end fills stay). "
                          "Added hits are outlined, taken-out hits show faint. Click again to undo; right-click for Straighten");
    repairBtn.setClickingTogglesState (false);
    repairBtn.onClick = [this]
    {
        if (boxIndex < 0 || boxIndex >= (int) proc.song.boxes.size()) return;
        repair (proc.song.boxes[(size_t) boxIndex].repMode != 0 ? 0 : 1);
    };
    repairBtn.onRightClick = [this]
    {
        if (boxIndex < 0 || boxIndex >= (int) proc.song.boxes.size()) return;
        const int m = proc.song.boxes[(size_t) boxIndex].repMode;
        juce::PopupMenu menu;
        menu.addSectionHeader ("REPAIR this box");
        menu.addItem (1, "Fill Gaps (misses filled in, strays out, fills kept)", true, m == 1);
        menu.addItem (2, "Straighten (every bar plays the main pattern, fills kept)", true, m == 2);
        menu.addItem (3, "Undo repair", m != 0);
        juce::Component::SafePointer<LaneGrid> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&repairBtn), [safe] (int r) { if (safe != nullptr && r >= 1 && r <= 3) safe->repair (r == 3 ? 0 : r); });
    };
    addChildComponent (repairBtn);
    lockBtn.setTooltip ("GROOVE LOCK: every 8-bar section becomes one groove all lanes follow - each lane plays the pattern most bars agree on, stray hits go, "
                        "off-grid hits snap to the 16th, and the lanes lock together (no closed hat on the open hat, no percussion on the kick's click). "
                        "Phrase-end fills stay. Works with or without REPAIR. Click again to undo");
    lockBtn.onClick = [this]
    {
        if (boxIndex < 0 || boxIndex >= (int) proc.song.boxes.size()) return;
        grooveLock (! proc.song.boxes[(size_t) boxIndex].lockOn);
    };
    lockBtn.onRightClick = lockBtn.onClick;
    addChildComponent (lockBtn);
}

void LaneGrid::grooveLock (bool on)
{
    if (boxIndex < 0 || boxIndex >= (int) proc.song.boxes.size()) return;
    if (! on)
    {
        bb::undoGrooveLock (proc.song, boxIndex);
        ed.setStatus ("Groove Lock undone");
    }
    else
    {
        bb::grooveLockBox (proc.song, boxIndex);
        const auto& b = proc.song.boxes[(size_t) boxIndex];
        if (b.lockAdd.empty() && b.lockDel.empty())
        {
            bb::undoGrooveLock (proc.song, boxIndex);
            ed.setStatus ("GROOVE LOCK: already locked - every lane holds one groove per section");
        }
        else
            ed.setStatus ("GROOVE LOCK: " + juce::String ((int) b.lockAdd.size()) + " hits in place (outlined), " + juce::String ((int) b.lockDel.size())
                          + " out (faint) - every 8-bar section plays one groove. Click again to undo");
    }
    ed.edited();
}

void LaneGrid::repair (int mode)
{
    if (boxIndex < 0 || boxIndex >= (int) proc.song.boxes.size()) return;
    if (mode == 0)
    {
        bb::undoRepair (proc.song, boxIndex);
        ed.setStatus ("Repair undone: the box plays as before");
    }
    else
    {
        bb::repairBox (proc.song, boxIndex, mode == 2);
        const auto& b = proc.song.boxes[(size_t) boxIndex];
        if (b.repAdd.empty() && b.repDel.empty())
        {
            bb::undoRepair (proc.song, boxIndex);
            ed.setStatus ("REPAIR: nothing to fix, every lane already holds its groove (or has too few bars to tell)");
        }
        else
            ed.setStatus (juce::String (mode == 2 ? "STRAIGHTEN: " : "REPAIR: ") + juce::String ((int) b.repAdd.size()) + " hits filled in (outlined), " + juce::String ((int) b.repDel.size())
                          + " taken out (faint). Click UNDO REPAIR to go back; locked, muted and your own pattern lanes are left alone");
    }
    ed.edited();
}

void LaneGrid::refreshNotes()
{
    notes = boxIndex >= 0 ? proc.boxNotes (boxIndex) : std::vector<bb::Note>();
    {
        const bool ok = boxIndex >= 0 && boxIndex < (int) proc.song.boxes.size() && ! rows.empty()
                        && proc.song.boxes[(size_t) boxIndex].type != bb::BoxType::MixCheck && proc.song.boxes[(size_t) boxIndex].type != bb::BoxType::Empty;
        repairBtn.setVisible (ok);
        lockBtn.setVisible (ok);
        if (ok)
        {
            const int m = proc.song.boxes[(size_t) boxIndex].repMode;
            repairBtn.setButtonText (m != 0 ? "UNDO REPAIR" : "REPAIR");
            repairBtn.setToggleState (m != 0, juce::dontSendNotification);
            const bool lk = proc.song.boxes[(size_t) boxIndex].lockOn;
            lockBtn.setButtonText (lk ? "UNDO LOCK" : "GROOVE LOCK");
            lockBtn.setToggleState (lk, juce::dontSendNotification);
        }
    }
    for (auto& r : rows)
    {
        r.mute->setToggleState (bb::isLaneMuted (proc.song, boxIndex, r.lane), juce::dontSendNotification);
        r.lock->setToggleState (bb::isLaneLocked (proc.song, boxIndex, r.lane), juce::dontSendNotification);
        r.solo->setToggleState (proc.getSoloKey() == r.soloKey, juce::dontSendNotification);
        if (r.stdBtn) r.stdBtn->setToggleState (bb::isLaneStandard (proc.song, boxIndex, r.lane), juce::dontSendNotification);
        if (r.inBtn) r.inBtn->setToggleState (bb::isLaneIncluded (proc.song, boxIndex, r.lane), juce::dontSendNotification);
        if (r.usrBtn)
        {
            const int up = bb::userPatternFor (proc.song, boxIndex, r.lane);
            r.usrBtn->setVisible (up >= 0);
            r.usrBtn->setToggleState (up >= 0, juce::dontSendNotification);
            if (up >= 0)
            {
                static const char* hum[3] = { "Humanise off", "Humanise: velocity", "Humanise: velocity + timing" };
                const auto& p = proc.song.patterns[(size_t) up];
                r.usrBtn->setTooltip ("Your pattern \"" + juce::String (p.name) + "\" (" + juce::String (p.bars) + (p.bars == 1 ? " bar, " : " bars, ") + hum[juce::jlimit (0, 2, p.humanise)]
                                      + ") plays wherever this lane plays; fills stay. Click to go back to generated in this box");
            }
            if (r.stdBtn) r.stdBtn->setVisible (up < 0);
        }
        bool has = false;
        for (auto& n : notes) if (n.lane == r.lane) { has = true; break; }
        r.drag->active = dropBox ? true : has;
    }
    repaint();
}

juce::Rectangle<int> LaneGrid::rowBounds (int i) const
{
    const int n = juce::jmax (1, (int) rows.size());
    const int rh = juce::jmin (36, (getHeight() - headerH - 6) / n);
    return juce::Rectangle<int> (4, headerH + 2 + i * rh, getWidth() - 8, rh);
}

int LaneGrid::rowAt (int y) const
{
    for (int i = 0; i < (int) rows.size(); ++i) if (rowBounds (i).contains (8, y)) return i;
    return -1;
}

void LaneGrid::resized()
{
    repairBtn.setBounds (getWidth() - 118, 1, 110, headerH - 2);
    lockBtn.setBounds (getWidth() - 240, 1, 118, headerH - 2);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto r = rowBounds (i);
        const int bh = juce::jlimit (14, 24, r.getHeight() - 4), y = r.getCentreY() - bh / 2;
        int x = r.getX() + nameW - 5 * (bh + 4) - 62;
        if (rows[(size_t) i].inBtn) rows[(size_t) i].inBtn->setBounds (x - bh - 9, y, bh + 6, bh);
        rows[(size_t) i].mute->setBounds (x, y, bh, bh); x += bh + 3;
        rows[(size_t) i].lock->setBounds (x, y, bh, bh); x += bh + 3;
        rows[(size_t) i].solo->setBounds (x, y, bh, bh); x += bh + 3;
        if (rows[(size_t) i].stdBtn) rows[(size_t) i].stdBtn->setBounds (x, y, bh + 12, bh);
        if (rows[(size_t) i].usrBtn) rows[(size_t) i].usrBtn->setBounds (x, y, bh + 12, bh);
        x += bh + 16;
        rows[(size_t) i].drag->setBounds (x, y, bh + 20, bh);
    }
}

void LaneGrid::paint (juce::Graphics& g)
{
    shinyPanel (g, getLocalBounds().toFloat(), 6.0f);
    g.setFont (wfont (11.0f, true));
    g.setColour (red);
    if (boxIndex < 0 || rows.empty())
    {
        g.setColour (grey);
        g.setFont (wfont (13.0f));
        g.drawText (boxIndex < 0 ? "Select a box on the timeline" : "Pick what this space should be (left)", getLocalBounds(), juce::Justification::centred);
        return;
    }
    const auto& b = proc.song.boxes[(size_t) boxIndex];
    const juce::String head = proc.dragMode == 2 ? juce::String ("LANES  -  FULL SONG: each lane drags across everything (drops and breakdowns), drop it at bar " + juce::String (proc.song.songStartBar)) : dropBox ? (proc.dragMode == 1 ? "DROP LANES  -  THIS SECTION: drag into Ableton at bar " + juce::String (proc.song.songStartBar + b.start) + ", onto the same tracks"
                                                          : "DROP LANES  -  each lane drags as ONE clip for the whole song (drops only), drop it at bar " + juce::String (proc.song.songStartBar))
                                      : "BREAKDOWN LANES  -  drag into Ableton at bar " + juce::String (proc.song.songStartBar + b.start) + ", onto the same tracks as the drops";
    g.drawText (head, juce::Rectangle<int> (10, 2, getWidth() - 262, headerH - 2), juce::Justification::centredLeft);
    const int nx = nameW + 8, nw = getWidth() - nx - 8;
    const double total = b.len * 4.0 + (bb::isBreak (b.type) ? 1.0 : 0.0);
    auto bx = [&] (double beat) { return (float) nx + (float) (beat / total) * (float) nw; };
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto r = rowBounds (i);
        const auto& row = rows[(size_t) i];
        g.setColour (i % 2 ? panel2.withAlpha (0.5f) : bg.withAlpha (0.5f));
        g.fillRect (r);
        if (i == hoverRow) { g.setColour (red.withAlpha (0.25f)); g.fillRect (r); }
        const bool picked = ed.selLane == row.lane && ed.selLaneDrop == dropBox;
        if (picked)
        {
            g.setColour (red.withAlpha (0.35f));
            g.fillRect (r.withWidth (nameW));
            g.setColour (red);
            g.fillRect (r.getX(), r.getY(), 3, r.getHeight());
        }
        const auto* lset = bb::laneSetFor (proc.song, boxIndex, row.lane);
        const bool custom = lset != nullptr && ! lset->isDefault();
        g.setColour (custom ? red.brighter (0.5f) : text);
        g.setFont (wfont (juce::jmin (13.0f, (float) r.getHeight() * 0.48f), true));
        const auto smp = proc.laneSampleName (row.key);
        const int textW = nameW - 6 * (juce::jlimit (14, 24, r.getHeight() - 4) + 4) - 68;   // (the (i) takes the first 15 px)
        {
            // (i): the lane's card
            const float d = juce::jmin (13.0f, (float) r.getHeight() - 6.0f);
            const juce::Rectangle<float> ic ((float) r.getX() + 4.0f, (float) r.getCentreY() - d / 2.0f, d, d);
            g.setColour (grey);
            g.drawEllipse (ic, 1.0f);
            g.setFont (wfont (d * 0.75f, true));
            g.drawText ("i", ic, juce::Justification::centred);
            if (bb::laneHeardUnsure (proc.song, boxIndex, row.lane))
            {
                // heard in the track, but not confidently: the lane stays out (tick IN for its standard groove)
                g.setColour (red.withAlpha (0.45f));
                g.fillEllipse ((float) (r.getX() + textW - 4), (float) r.getCentreY() - 2.5f, 5.0f, 5.0f);
            }
            g.setColour (custom ? red.brighter (0.5f) : text);
            g.setFont (wfont (juce::jmin (13.0f, (float) r.getHeight() * 0.48f), true));
        }
        if (smp.isNotEmpty() && r.getHeight() >= 26)
        {
            g.drawFittedText (row.name, r.withWidth (textW).withTrimmedLeft (21).withHeight (r.getHeight() / 2 + 2), juce::Justification::bottomLeft, 1);
            g.setColour (red.brighter (0.3f));
            g.setFont (wfont (10.0f));
            g.drawFittedText (smp, r.withWidth (textW).withTrimmedLeft (21).withTrimmedTop (r.getHeight() / 2 + 1), juce::Justification::topLeft, 1);
        }
        else
            g.drawFittedText (row.name + (smp.isNotEmpty() ? " *" : "") + (custom ? " " + juce::String::charToString ((juce::juce_wchar) 0x2022) : juce::String()), r.withWidth (textW).withTrimmedLeft (21), juce::Justification::centredLeft, 1);
        // bars
        g.setColour (line);
        for (int bar = 0; bar <= b.len; ++bar) g.drawVerticalLine ((int) bx (bar * 4.0), (float) r.getY(), (float) r.getBottom());
        const bool muted = bb::isLaneMuted (proc.song, boxIndex, row.lane);
        for (auto& n : notes)
        {
            if (n.lane != row.lane) continue;
            const float x = bx (n.beat), w = juce::jmax (2.0f, bx (n.beat + n.len) - x - 1.0f);
            const juce::Rectangle<float> nr (x, (float) r.getY() + 3.0f, w, (float) r.getHeight() - 6.0f);
            const bool added = (b.repMode != 0 && std::any_of (b.repAdd.begin(), b.repAdd.end(), [&] (const bb::Note& a) { return a.lane == n.lane && std::abs (a.beat - n.beat) < 1e-3; }))
                               || (b.lockOn && std::any_of (b.lockAdd.begin(), b.lockAdd.end(), [&] (const bb::Note& a) { return a.lane == n.lane && std::abs (a.beat - n.beat) < 1e-3; }));
            if (added)
            {
                // filled in by REPAIR: hollow
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.drawRect (nr.expanded (0.5f), 1.2f);
                continue;
            }
            g.setColour ((muted ? grey : red).withAlpha (0.35f + 0.65f * (float) n.vel / 127.0f));
            g.fillRect (nr);
        }
        std::vector<bb::Note> ghosts;
        if (b.repMode != 0) ghosts.insert (ghosts.end(), b.repDel.begin(), b.repDel.end());
        if (b.lockOn) ghosts.insert (ghosts.end(), b.lockDel.begin(), b.lockDel.end());
        if (! ghosts.empty())
            for (auto& d : ghosts)
            {
                // taken out by REPAIR: a faint ghost where it was
                if (d.lane != row.lane) continue;
                const float x = bx (d.beat), w = juce::jmax (2.0f, bx (d.beat + d.len) - x - 1.0f);
                g.setColour (grey.withAlpha (0.28f));
                g.fillRect (juce::Rectangle<float> (x, (float) r.getY() + 3.0f, w, (float) r.getHeight() - 6.0f));
            }
    }
    // bar numbers
    g.setColour (grey);
    g.setFont (wfont (9.5f));
    const int step = b.len <= 8 ? 1 : b.len <= 16 ? 2 : b.len <= 32 ? 4 : 8;
    for (int bar = 0; bar < b.len; bar += step)
        g.drawText (juce::String (proc.song.songStartBar + b.start + bar), juce::Rectangle<int> ((int) bx (bar * 4.0) + 2, getHeight() - 14, 30, 12), juce::Justification::centredLeft);
    if (proc.isBoxPreviewing() && proc.previewBeat() >= 0)
    {
        g.setColour (juce::Colours::white);
        g.fillRect (juce::Rectangle<float> (bx (proc.previewBeat()) - 1.0f, (float) headerH, 2.0f, (float) getHeight() - headerH - 16.0f));
    }
}

namespace
{
// a lane's card: read it, copy it
class LaneCardView : public juce::Component
{
public:
    explicit LaneCardView (const juce::String& text)
    {
        ed.setMultiLine (true);
        ed.setReadOnly (true);
        ed.setScrollbarsShown (true);
        ed.setCaretVisible (false);
        ed.setFont (wfont (12.5f));
        ed.setColour (juce::TextEditor::backgroundColourId, bg);
        ed.setColour (juce::TextEditor::textColourId, text2());
        ed.setColour (juce::TextEditor::outlineColourId, line);
        ed.setText (text, false);
        ed.moveCaretToTop (false);
        copy.onClick = [text, this] { juce::SystemClipboard::copyTextToClipboard (text); copy.setButtonText ("COPIED"); };
        addAndMakeVisible (ed);
        addAndMakeVisible (copy);
        setSize (500, 460);
    }
    void resized() override
    {
        ed.setBounds (getLocalBounds().withTrimmedBottom (36));
        copy.setBounds (getWidth() - 110, getHeight() - 30, 110, 26);
    }
private:
    static juce::Colour text2() { return juce::Colour (0xffe8e8e8); }
    juce::TextEditor ed;
    juce::TextButton copy { "COPY CARD" };
};
}

void LaneGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = rowAt (e.y);
    if (i >= 0 && e.x < 20 && ! e.mods.isPopupMenu())
    {
        // the (i) at the start of a lane: its card
        const auto txt = bb::laneCard (proc.song, boxIndex, rows[(size_t) i].lane);
        if (txt.empty()) return;
        auto r = rowBounds (i).withWidth (20);
        juce::CallOutBox::launchAsynchronously (std::make_unique<LaneCardView> (juce::String (txt)), r, this);
        return;
    }
    if (i < 0 || e.x >= nameW - 190) return;
    if (e.mods.isPopupMenu()) { laneMenu (i); return; }
    // click a lane name: pick it for the lane panel (click again to let go)
    const int lane = rows[(size_t) i].lane;
    if (ed.selLane == lane && ed.selLaneDrop == dropBox) ed.selectLane (-1, dropBox);
    else ed.selectLane (lane, dropBox);
}

void LaneGrid::laneMenu (int i)
{
    const auto key = rows[(size_t) i].key;
    const auto name = rows[(size_t) i].name;
    const int lane = rows[(size_t) i].lane;
    const bool drop = dropBox;
    juce::PopupMenu m;
    m.addSectionHeader (name + " sound");
    m.addItem (1, "Load a sample...");
    m.addItem (2, "Use the built-in sound", proc.laneSampleName (key).isNotEmpty());
    if (drop)
    {
        m.addSectionHeader (name + " groove");
        m.addItem (3, "Standard in every drop");
        m.addItem (4, "Back to generated in every drop");
        m.addItem (5, "Include (IN) in every drop");
        m.addItem (6, "Back to auto in every drop");
    }
    else if (bb::isExtraBreakLane (proc.song, lane))
    {
        m.addSectionHeader (name + " in breakdowns");
        m.addItem (7, "Include (IN) in every breakdown");
        m.addItem (8, "Out of every breakdown");
    }
    // your own patterns
    const int idx = proc.selectedIndex();
    juce::StringArray libFiles;
    if (bb::userPatternAllowed (proc.song, idx, lane))
    {
        m.addSectionHeader (name + " - your pattern");
        m.addItem (20, "Load pattern (MIDI file)...");
        juce::PopupMenu inSet, lib;
        for (int p = 0; p < (int) proc.song.patterns.size(); ++p) inSet.addItem (2000 + p, juce::String (proc.song.patterns[(size_t) p].name) + "  (" + juce::String (proc.song.patterns[(size_t) p].bars) + (proc.song.patterns[(size_t) p].bars == 1 ? " bar)" : " bars)"));
        for (auto& f : BbProcessor::patternFolder().findChildFiles (juce::File::findFiles, false, "*.mid;*.midi"))
            libFiles.add (f.getFullPathName());
        libFiles.sort (true);
        for (int f = 0; f < libFiles.size(); ++f) lib.addItem (3000 + f, juce::File (libFiles[f]).getFileNameWithoutExtension());
        if (inSet.getNumItems() > 0) m.addSubMenu ("Patterns in this set", inSet);
        if (lib.getNumItems() > 0) m.addSubMenu ("Pattern library", lib);
        const int up = bb::userPatternFor (proc.song, idx, lane);
        if (up >= 0)
        {
            const int h = proc.song.patterns[(size_t) up].humanise;
            juce::PopupMenu hm;
            hm.addItem (30, "Off (exactly as written)", true, h == 0);
            hm.addItem (31, "Velocity (accents, softer off-beats)", true, h == 1);
            hm.addItem (32, "Velocity + Timing", true, h == 2);
            m.addSubMenu ("Humanise \"" + juce::String (proc.song.patterns[(size_t) up].name) + "\" (follows the Humanise knob)", hm);
        }
        juce::PopupMenu back;
        back.addItem (40, "This box", up >= 0);
        back.addItem (41, "Every drop");
        if (bb::isExtraBreakLane (proc.song, drop ? bb::kNumBreakLanes + lane : lane))
        {
            back.addItem (42, "Every breakdown");
            back.addItem (43, "Drops and breakdowns");
        }
        m.addSubMenu ("Back to generated", back);
    }
    juce::Component::SafePointer<LaneGrid> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, key, name, lane, libFiles] (int r)
    {
        if (safe == nullptr) return;
        auto& song = safe->proc.song;
        const int bi = safe->proc.selectedIndex();
        if (r >= 2000 && r < 3000) { safe->usePattern (lane, name, r - 2000); return; }
        if (r >= 3000 && r - 3000 < libFiles.size()) { safe->loadPatternFile (lane, name, juce::File (libFiles[r - 3000])); return; }
        if (r >= 30 && r <= 32)
        {
            const int up = bb::userPatternFor (song, bi, lane);
            if (up < 0) return;
            song.patterns[(size_t) up].humanise = r - 30;
            static const char* hum[3] = { "off: exactly as written", "velocity", "velocity + timing" };
            safe->ed.setStatus ("\"" + juce::String (song.patterns[(size_t) up].name) + "\" humanise " + hum[r - 30] + " (everywhere it plays)");
            safe->ed.edited();
            return;
        }
        if (r >= 40 && r <= 43)
        {
            const int n = bb::setUserPattern (song, bi, lane, -1, r - 40);
            static const char* where[4] = { "this box", "every drop", "every breakdown", "every drop and breakdown" };
            safe->ed.setStatus (name + " is generated again in " + where[r - 40] + (n == 0 ? " (it had no pattern there)" : ""));
            safe->ed.edited();
            return;
        }
        if (r == 20)
        {
            safe->chooser = std::make_unique<juce::FileChooser> ("Pattern for " + name, BbProcessor::patternFolder().isDirectory() ? BbProcessor::patternFolder() : juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.mid;*.midi");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, lane, name] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile()) safe->loadPatternFile (lane, name, fc.getResult());
            });
            return;
        }
        if (r == 3 || r == 4)
        {
            bb::setLaneStandardEverywhere (safe->proc.song, lane, r == 3);
            safe->ed.setStatus (name + (r == 3 ? " plays its standard groove in every drop" : " is generated again in every drop"));
            safe->ed.edited();
            return;
        }
        if (r == 5 || r == 6)
        {
            bb::setLaneIncludedEverywhere (safe->proc.song, lane, r == 5);
            safe->ed.setStatus (name + (r == 5 ? " plays in every drop" : " comes in with the energy again in every drop"));
            safe->ed.edited();
            return;
        }
        if (r == 7 || r == 8)
        {
            bb::setBreakLaneIncludedEverywhere (safe->proc.song, lane, r == 7);
            safe->ed.setStatus (name + (r == 7 ? " plays in every breakdown, following each one's shape" : " is out of every breakdown"));
            safe->ed.edited();
            return;
        }
        if (r == 2) { safe->proc.clearLaneSample (key); return; }
        if (r != 1) return;
        safe->chooser = std::make_unique<juce::FileChooser> ("Sample for " + name, juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe, key] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || ! fc.getResult().existsAsFile()) return;
            juce::String err;
            if (! safe->proc.loadLaneSample (key, fc.getResult(), err)) safe->ed.setStatus (err, true);
        });
    });
}

static bool isMidiFile (const juce::String& f) { return f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi"); }

bool LaneGrid::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (isAudioFile (f) || isMidiFile (f)) return ! rows.empty();
    return false;
}

void LaneGrid::loadPatternFile (int lane, const juce::String& name, const juce::File& file)
{
    juce::String err;
    const int p = proc.loadPattern (file, err);
    if (p < 0) { ed.setStatus (err, true); return; }
    usePattern (lane, name, p);
}

void LaneGrid::usePattern (int lane, const juce::String& name, int pat)
{
    const int idx = proc.selectedIndex();
    if (pat < 0 || pat >= (int) proc.song.patterns.size() || ! bb::userPatternAllowed (proc.song, idx, lane)) return;
    const bool drop = bb::isDropType (proc.song.boxes[(size_t) idx].type);
    const bool breaksToo = bb::isExtraBreakLane (proc.song, drop ? bb::kNumBreakLanes + lane : lane);
    juce::PopupMenu m;
    const auto& p = proc.song.patterns[(size_t) pat];
    m.addSectionHeader ("\"" + juce::String (p.name) + "\" on " + name + ": where?");
    m.addItem (1, "This box");
    m.addItem (2, "All drops");
    if (breaksToo)
    {
        m.addItem (3, "All breakdowns");
        m.addItem (4, "Drops and breakdowns");
    }
    juce::Component::SafePointer<LaneGrid> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, lane, name, pat, idx] (int r)
    {
        if (safe == nullptr || r < 1 || r > 4) return;
        auto& song = safe->proc.song;
        const int n = bb::setUserPattern (song, idx, lane, pat, r - 1);
        const auto& up = song.patterns[(size_t) pat];
        static const char* where[4] = { "this box", "every drop", "every breakdown", "every drop and breakdown" };
        static const char* hum[3] = { "humanise off (your velocities are already varied)", "humanise: velocity (your notes were all at one velocity)", "humanise: velocity + timing" };
        safe->ed.setStatus (name + " plays \"" + juce::String (up.name) + "\" (" + juce::String (up.bars) + (up.bars == 1 ? " bar" : " bars") + ") wherever it plays in " + where[r - 1]
                            + (n > 1 ? " (" + juce::String (n) + " boxes)" : "") + ", " + hum[juce::jlimit (0, 2, up.humanise)] + ". Right-click the name to change it");
        safe->ed.edited();
    });
}

void LaneGrid::filesDropped (const juce::StringArray& files, int, int y)
{
    hoverRow = -1;
    const int i = rowAt (y);
    if (i < 0) return;
    for (auto& f : files)
        if (isMidiFile (f))
        {
            const int lane = rows[(size_t) i].lane;
            if (! bb::userPatternAllowed (proc.song, proc.selectedIndex(), lane))
            {
                ed.setStatus ("Your own patterns go on drop lanes, and on the IN lanes in breakdowns. The breakdown engine's own lanes (Kick, Snare, Clap, Hats...) stay as they are for now", true);
                return;
            }
            loadPatternFile (lane, rows[(size_t) i].name, juce::File (f));
            return;
        }
    for (auto& f : files)
        if (isAudioFile (f))
        {
            juce::String err;
            if (proc.loadLaneSample (rows[(size_t) i].key, juce::File (f), err)) ed.setStatus (rows[(size_t) i].name + " now plays " + juce::File (f).getFileName());
            else ed.setStatus (err, true);
            return;
        }
}

// ================================================================ lane manager
LaneManager::LaneManager (BbEditor& e, BbProcessor& p) : ed (e), proc (p)
{
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    addBtn.onClick = [this]
    {
        int uid = 1;
        for (auto& l : proc.song.dropLanes) uid = juce::jmax (uid, l.uid + 1);
        bb::DropLane l;
        l.uid = uid;
        l.name = "Perc " + std::to_string (uid);
        l.role = bb::Role::Conga;
        proc.song.dropLanes.push_back (l);
        rebuild();
        ed.edited (true);
    };
    resetBtn.onClick = [this] { proc.song.dropLanes = bb::defaultDropLanes(); rebuild(); ed.edited (true); };
    doneBtn.onClick = [this] { ed.showLaneManager (false); };
    for (auto* b : { &addBtn, &resetBtn, &doneBtn }) addAndMakeVisible (*b);
}

void LaneManager::rebuild()
{
    rows.clear();
    content.removeAllChildren();
    auto& lanes = proc.song.dropLanes;
    for (int i = 0; i < (int) lanes.size(); ++i)
    {
        Row r;
        const int uid = lanes[(size_t) i].uid;
        auto idxOf = [this, uid] { for (int k = 0; k < (int) proc.song.dropLanes.size(); ++k) if (proc.song.dropLanes[(size_t) k].uid == uid) return k; return -1; };
        r.on = std::make_unique<juce::ToggleButton>();
        r.on->setToggleState (lanes[(size_t) i].enabled, juce::dontSendNotification);
        r.on->setColour (juce::ToggleButton::tickColourId, red);
        r.on->onClick = [this, idxOf, t = r.on.get()] { const int k = idxOf(); if (k >= 0) { proc.song.dropLanes[(size_t) k].enabled = t->getToggleState(); ed.edited (true); } };
        r.name = std::make_unique<juce::TextEditor>();
        r.name->setText (lanes[(size_t) i].name, false);
        r.name->onTextChange = [this, idxOf, t = r.name.get()] { const int k = idxOf(); if (k >= 0) { proc.song.dropLanes[(size_t) k].name = t->getText().toStdString(); ed.edited (true); } };
        r.role = std::make_unique<juce::ComboBox>();
        for (int k = 0; k < (int) bb::Role::Count; ++k) r.role->addItem (bb::roleName ((bb::Role) k), k + 1);
        r.role->setSelectedId ((int) lanes[(size_t) i].role + 1, juce::dontSendNotification);
        r.role->onChange = [this, idxOf, t = r.role.get()] { const int k = idxOf(); if (k >= 0) { proc.song.dropLanes[(size_t) k].role = (bb::Role) (t->getSelectedId() - 1); ed.edited (true); } };
        r.note = std::make_unique<juce::Slider> (juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft);
        r.note->textFromValueFunction = [] (double v) { return noteName ((int) v) + " (" + juce::String ((int) v) + ")"; };
        r.note->valueFromTextFunction = [] (const juce::String& t) { return (double) t.fromFirstOccurrenceOf ("(", false, false).getIntValue(); };
        r.note->setRange (0, 127, 1);
        r.note->setValue (lanes[(size_t) i].note, juce::dontSendNotification);
        r.note->updateText();
        r.note->setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 22);
        r.note->setTooltip ("MIDI note this lane writes. C3 (60) plays a Simpler at the sample's own pitch");
        r.note->onValueChange = [this, idxOf, t = r.note.get()] { const int k = idxOf(); if (k >= 0) { proc.song.dropLanes[(size_t) k].note = (int) t->getValue(); ed.edited(); } };
        r.note->setEnabled (! lanes[(size_t) i].followsKey);
        r.keyTgl = std::make_unique<juce::ToggleButton> ("Key");
        r.keyTgl->setToggleState (lanes[(size_t) i].followsKey, juce::dontSendNotification);
        r.keyTgl->setColour (juce::ToggleButton::tickColourId, red);
        r.keyTgl->setTooltip ("Follows the song key: the note is the key's root in the octave on the right (Bass G1, Mid Bass G2, Screech G3 in G), and its patterns stay in the scale");
        r.keyOct = std::make_unique<juce::ComboBox>();
        for (int o = -1; o <= 6; ++o) r.keyOct->addItem ("Oct " + juce::String (o), o + 2);
        r.keyOct->setSelectedId (lanes[(size_t) i].keyOctave + 2, juce::dontSendNotification);
        r.keyOct->setEnabled (lanes[(size_t) i].followsKey);
        auto keyChanged = [this, idxOf, tg = r.keyTgl.get(), oc = r.keyOct.get(), nt = r.note.get()]
        {
            const int k = idxOf();
            if (k < 0) return;
            auto& l = proc.song.dropLanes[(size_t) k];
            l.followsKey = tg->getToggleState();
            l.keyOctave = oc->getSelectedId() - 2;
            bb::applyKey (proc.song);
            oc->setEnabled (l.followsKey);
            nt->setEnabled (! l.followsKey);
            nt->setValue (l.note, juce::dontSendNotification);
            nt->updateText();
            ed.edited();
        };
        r.keyTgl->onClick = keyChanged;
        r.keyOct->onChange = keyChanged;
        r.up = std::make_unique<juce::TextButton> ("^");
        r.up->onClick = [this, idxOf] { const int k = idxOf(); if (k > 0) { std::swap (proc.song.dropLanes[(size_t) k], proc.song.dropLanes[(size_t) k - 1]); rebuild(); ed.edited (true); } };
        r.down = std::make_unique<juce::TextButton> ("v");
        r.down->onClick = [this, idxOf] { const int k = idxOf(); if (k >= 0 && k + 1 < (int) proc.song.dropLanes.size()) { std::swap (proc.song.dropLanes[(size_t) k], proc.song.dropLanes[(size_t) k + 1]); rebuild(); ed.edited (true); } };
        r.del = std::make_unique<juce::TextButton> ("x");
        r.del->onClick = [this, idxOf] { const int k = idxOf(); if (k >= 0) { proc.song.dropLanes.erase (proc.song.dropLanes.begin() + k); rebuild(); ed.edited (true); } };
        for (juce::Component* c : { (juce::Component*) r.on.get(), (juce::Component*) r.name.get(), (juce::Component*) r.role.get(), (juce::Component*) r.note.get(),
                                    (juce::Component*) r.keyTgl.get(), (juce::Component*) r.keyOct.get(),
                                    (juce::Component*) r.up.get(), (juce::Component*) r.down.get(), (juce::Component*) r.del.get() })
            content.addAndMakeVisible (c);
        rows.push_back (std::move (r));
    }
    resized();
}

void LaneManager::paint (juce::Graphics& g)
{
    g.setColour (bg.withAlpha (0.97f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    g.setColour (red);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.4f);
    g.setFont (wfont (13.0f, true));
    g.drawText ("DROP LANES  -  on/off, name, sound type, MIDI note (or follows the song key), order", juce::Rectangle<int> (12, 6, getWidth() - 24, 20), juce::Justification::centredLeft);
}

void LaneManager::resized()
{
    view.setBounds (8, 30, getWidth() - 16, getHeight() - 76);
    const int rh = 30, w = view.getWidth() - 14;
    content.setSize (w, juce::jmax (view.getHeight(), (int) rows.size() * rh));
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        auto& r = rows[(size_t) i];
        const int y = i * rh + 3;
        r.on->setBounds (4, y, 26, 24);
        r.name->setBounds (34, y, 180, 24);
        r.role->setBounds (220, y, 170, 24);
        r.note->setBounds (396, y, 150, 24);
        r.keyTgl->setBounds (552, y, 56, 24);
        r.keyOct->setBounds (610, y, 80, 24);
        r.up->setBounds (w - 96, y, 28, 24);
        r.down->setBounds (w - 64, y, 28, 24);
        r.del->setBounds (w - 32, y, 28, 24);
    }
    addBtn.setBounds (8, getHeight() - 40, 120, 30);
    resetBtn.setBounds (136, getHeight() - 40, 130, 30);
    doneBtn.setBounds (getWidth() - 108, getHeight() - 40, 100, 30);
}

// ================================================================ editor
BbEditor::BbEditor (BbProcessor& p)
    : AudioProcessorEditor (&p), proc (p), timeline (*this, p), lanes (*this, p), lanePanel (*this, p), laneMgr (*this, p),
      dragAll ("DRAG ALL LANES", [this] { return proc.allLanesMidiForDrag(); }),
      dragBreaks ("ALL BREAKS", [this] { return proc.allBreaksMidiForDrag(); }),
      dragFull ("FULL SONG", [this] { return proc.fullSongMidiForDrag(); })
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true);

    learnBtn.setTooltip ("Put this plugin on your Main, press LEARN, then play your track in Ableton from its first bar");
    learnBtn.onClick = [this] { if (proc.isLiveLearning()) proc.stopLiveLearn(); else proc.startLiveLearn(); refreshButtons(); };
    fileBtn.setTooltip ("Choose a bounce of your track (starting at bar 1) - or drag it onto the timeline");
    fileBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose your track (a bounce from bar 1)", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (! fc.getResult().existsAsFile()) return;
            juce::String err;
            if (! proc.learnFromFile (fc.getResult(), err)) setStatus (err, true);
        });
    };
    for (auto& t : bb::templateNames()) templateBox.addItem (t, templateBox.getNumItems() + 1);
    templateBox.setSelectedId (1, juce::dontSendNotification);
    templateBox.setTooltip ("The structure to start from");
    scratchBtn.setTooltip ("Build an arrangement yourself: drag parts onto the timeline and stretch them bar by bar");
    scratchBtn.onClick = [this]
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (! proc.song.boxes.empty() && now > scratchConfirmUntil)
        {
            scratchConfirmUntil = now + 3000.0;
            scratchBtn.setButtonText ("CLICK AGAIN TO REPLACE");
            setStatus ("Starting from scratch replaces the current timeline - click again to confirm", true);
            return;
        }
        scratchConfirmUntil = 0.0;
        scratchBtn.setButtonText ("START FROM SCRATCH");
        proc.startScratch (templateBox.getText());
    };
    startBarLbl.setText ("Song bar 1 = Ableton bar", juce::dontSendNotification);
    startBarLbl.setFont (wfont (11.0f, true));
    startBarLbl.setColour (juce::Label::textColourId, grey);
    startBarLbl.setJustificationType (juce::Justification::centredRight);
    startBar.setRange (1, 999, 1);
    startBar.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 50, 24);
    startBar.setTooltip ("Where your track starts in Ableton's arrangement - used for PLAY WITH ABLETON and the drop bars");
    startBar.onValueChange = [this] { if (! updating) { proc.song.songStartBar = (int) startBar.getValue(); edited(); } };
    for (juce::Component* c : { (juce::Component*) &learnBtn, (juce::Component*) &fileBtn, (juce::Component*) &scratchBtn, (juce::Component*) &templateBox,
                                (juce::Component*) &startBarLbl, (juce::Component*) &startBar })
        addAndMakeVisible (c);

    addAndMakeVisible (timeline);
    for (auto& pt : partList())
    {
        auto b = std::make_unique<PartButton> (pt.first, pt.second);
        b->setButtonText (juce::String (bb::typeName (pt.first)).toUpperCase());
        b->setTooltip ("Drag onto the timeline, or click to add it after the selected box");
        const auto t = pt.first;
        const int len = pt.second;
        b->onClick = [this, t, len]
        {
            auto& s = proc.song;
            if (s.mode == bb::Mode::None) { s.mode = bb::Mode::Scratch; s.bpm = proc.getHostBpm(); }
            if (t == bb::BoxType::MixCheck) { const int mi = bb::addMixCheck (s, len); proc.selectedUid = s.boxes[(size_t) mi].uid; edited (true); return; }
            if (! s.scratch()) { setStatus ("On a learned track, shrink a box and drop a part into the empty space", true); return; }
            const int sel = proc.selectedIndex();
            const int idx = bb::addBox (s, t, len, sel >= 0 ? sel + 1 : -1);
            proc.selectedUid = s.boxes[(size_t) idx].uid;
            edited (true);
        };
        addAndMakeVisible (*b);
        parts.push_back (std::move (b));
    }

    title.setFont (wfont (16.0f, true));
    title.setColour (juce::Label::textColourId, text);
    info.setFont (wfont (11.5f));
    info.setColour (juce::Label::textColourId, grey);
    info.setJustificationType (juce::Justification::topLeft);
    for (auto t : { bb::BoxType::IntroHalf, bb::BoxType::IntroFull, bb::BoxType::Drop, bb::BoxType::SmallMini, bb::BoxType::Mini, bb::BoxType::Filler, bb::BoxType::Full, bb::BoxType::Outro })
        typeBox.addItem (bb::typeName (t), (int) t + 1);
    typeBox.setTooltip ("Change what this box is. A type picked here stays, whatever the length");
    typeBox.onChange = [this]
    {
        if (updating) return;
        const int idx = proc.selectedIndex();
        if (idx >= 0) { bb::setType (proc.song, idx, (bb::BoxType) (typeBox.getSelectedId() - 1)); edited (true); }
    };
    diceBtn.getProperties().set ("big", true);
    diceBtn.setTooltip ("A new pattern with the same settings");
    diceBtn.onClick = [this] { const int i = proc.selectedIndex(); if (i >= 0) { bb::diceNew (proc.song.boxes[(size_t) i]); edited(); } };
    diceBack.setTooltip ("Back to the previous dice result");
    diceBack.onClick = [this] { const int i = proc.selectedIndex(); if (i >= 0 && bb::diceBack (proc.song.boxes[(size_t) i])) edited(); };
    diceFwd.setTooltip ("Forward again");
    diceFwd.onClick = [this] { const int i = proc.selectedIndex(); if (i >= 0 && bb::diceForward (proc.song.boxes[(size_t) i])) edited(); };
    diceLbl.setFont (wfont (11.0f));
    diceLbl.setColour (juce::Label::textColourId, grey);
    diceLbl.setJustificationType (juce::Justification::centred);
    resetBoxBtn.setTooltip ("This box's settings back to default (the pattern history stays)");
    resetBoxBtn.onClick = [this]
    {
        const int i = proc.selectedIndex();
        if (i < 0) return;
        auto& b = proc.song.boxes[(size_t) i];
        b.s.clear(); b.muted.clear(); b.locked.clear(); b.standard.clear(); b.include.clear(); b.laneSets.clear();
        edited (true);
    };
    shapeBtn.setTooltip ("Drop in a breakdown you like (a WAV of just the breakdown): its shape is learned and used on this box");
    shapeBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a reference breakdown", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (! fc.getResult().existsAsFile()) return;
            juce::String err;
            if (! proc.learnShapeFromFile (fc.getResult(), err)) setStatus (err, true);
            else edited (true);
        });
    };
    for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &info, (juce::Component*) &typeBox, (juce::Component*) &diceBack, (juce::Component*) &diceBtn,
                                (juce::Component*) &diceFwd, (juce::Component*) &diceLbl, (juce::Component*) &resetBoxBtn })
        addAndMakeVisible (c);
    addChildComponent (shapeBtn);

    addAndMakeVisible (lanes);
    addAndMakeVisible (lanePanel);
    addChildComponent (laneMgr);

    previewBtn.setTooltip ("Play the selected box with the built-in sounds (or your samples)");
    previewBtn.onClick = [this] { proc.setBoxPreview (! proc.isBoxPreviewing()); refreshButtons(); };
    loopBtn.setTooltip ("Keep looping the box. Changes swap in as you make them");
    loopBtn.onClick = [this] { proc.setLooping (! proc.isLooping()); refreshButtons(); };
    underBtn.setTooltip ("Play your learned track underneath the preview, at this box's place in the song");
    underBtn.onClick = [this] { proc.setTrackUnder (! proc.isTrackUnder()); refreshButtons(); };
    syncBtn.setTooltip ("When Ableton plays, the whole song's MIDI plays in time with your arrangement");
    syncBtn.onClick = [this] { proc.setSync (! proc.isSync()); refreshButtons(); };
    lanesBtn.setTooltip ("Add, remove, rename and reorder the drop lanes");
    lanesBtn.onClick = [this] { showLaneManager (! laneMgr.isVisible()); };
    dragAll.setTooltip ("Every lane in one MIDI file, always the same tracks in the same order (blank where a box has nothing). On a breakdown: this breakdown, at its bar. On a drop: the whole song (drops only), at bar 1");
    dragBreaks.setTooltip ("Every breakdown in the song in one MIDI file, one track per lane, from bar 1");
    dragFull.setTooltip ("Everything in one MIDI file: intro, drops, breakdowns, outro and the mix check, every lane on its own track, from bar 1. Right-click: lining up and the lead-in");
    for (auto* d : { &dragAll, &dragBreaks, &dragFull })
        d->onRightClick = [this, d]
        {
            juce::PopupMenu m;
            auto& s = proc.song;
            if (! s.scratch())
            {
                m.addSectionHeader ("Bar 1 is " + juce::String (s.fileLeadSec, 2) + " s into the file");
                m.addItem (1, "Line up the MIDI with the audio file (carries that lead-in)", true, s.alignToFile);
            }
            else
            {
                m.addSectionHeader ("Whole-song MIDI: lead-in and tail (the Noise lane)");
                m.addItem (10, "Lead-in: none", true, s.leadInBeats < 0.05);
                m.addItem (11, "Lead-in: 1/2 bar", true, std::abs (s.leadInBeats - 2.0) < 0.05);
                m.addItem (12, "Lead-in: 1 bar", true, std::abs (s.leadInBeats - 4.0) < 0.05);
                m.addSeparator();
                m.addItem (20, "Tail: none", true, s.tailBeats < 0.05);
                m.addItem (21, "Tail: 1/2 bar", true, std::abs (s.tailBeats - 2.0) < 0.05);
                m.addItem (22, "Tail: 1 bar", true, std::abs (s.tailBeats - 4.0) < 0.05);
            }
            juce::Component::SafePointer<BbEditor> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (d), [safe] (int r)
            {
                if (safe == nullptr || r == 0) return;
                auto& sg = safe->proc.song;
                if (r == 1) sg.alignToFile = ! sg.alignToFile;
                if (r >= 10 && r <= 12) sg.leadInBeats = (r - 10) * 2.0;
                if (r >= 20 && r <= 22) sg.tailBeats = (r - 20) * 2.0;
                safe->setStatus (sg.scratch() ? "Whole-song MIDI: lead-in " + juce::String (sg.leadInBeats / 4.0) + " bar, tail " + juce::String (sg.tailBeats / 4.0) + " bar (the Noise lane swells in and fades out)"
                                              : (sg.alignToFile ? juce::String ("The MIDI lines up with the audio file") : juce::String ("The MIDI starts at bar 1 (no lead-in)")));
                safe->edited();
            });
        };
    for (juce::Component* c : { (juce::Component*) &previewBtn, (juce::Component*) &loopBtn, (juce::Component*) &underBtn, (juce::Component*) &syncBtn,
                                (juce::Component*) &lanesBtn, (juce::Component*) &dragAll, (juce::Component*) &dragBreaks, (juce::Component*) &dragFull })
        addAndMakeVisible (c);
    status.setFont (wfont (12.0f));
    status.setColour (juce::Label::textColourId, grey);
    addAndMakeVisible (status);
    keepLbl.setText ("Empty lanes:", juce::dontSendNotification);
    keepLbl.setFont (wfont (11.0f, true));
    keepLbl.setColour (juce::Label::textColourId, grey);
    keepLbl.setJustificationType (juce::Justification::centredRight);
    keepBox.addItem ("Silent message", 1);
    keepBox.addItem ("Tiny note", 2);
    keepBox.setTooltip ("Ableton skips empty lanes when you drag in all lanes, which shifts the rest. Empty lanes get a keep-alive so every lane lands on its own track. "
                        "Silent message: no sound, empty clips. If lanes still shift, choose Tiny note (one near-silent note on the lowest key)");
    keepBox.onChange = [this] { proc.keepAliveMode = keepBox.getSelectedId() - 1; setStatus (keepBox.getSelectedId() == 1 ? "Empty lanes get a silent message" : "Empty lanes get a tiny note"); };
    addAndMakeVisible (keepLbl);
    addAndMakeVisible (keepBox);
    dragLbl.setText ("Drops drag:", juce::dontSendNotification);
    dragLbl.setFont (wfont (11.0f, true));
    dragLbl.setColour (juce::Label::textColourId, grey);
    dragLbl.setJustificationType (juce::Justification::centredRight);
    dragBox.addItem ("Whole song", 1);
    dragBox.addItem ("This section", 2);
    dragBox.addItem ("Full song", 3);
    dragBox.setTooltip ("On a drop box: Whole song drags one clip covering every drop. This section drags just the selected box, as a clip covering only its bars (like a breakdown)");
    dragBox.onChange = [this]
    {
        proc.dragMode = juce::jlimit (0, 2, dragBox.getSelectedId() - 1);
        setStatus (proc.dragMode == 1 ? "Drop drags now give just the selected section"
                 : proc.dragMode == 2 ? "Lane arrows now give the lane across the full song (drops and breakdowns)" : "Drop drags now give the whole song");
        refreshButtons();
    };
    addAndMakeVisible (dragLbl);
    addAndMakeVisible (dragBox);
    keyLbl.setText ("KEY", juce::dontSendNotification);
    keyLbl.setFont (wfont (11.0f, true));
    keyLbl.setColour (juce::Label::textColourId, grey);
    keyLbl.setJustificationType (juce::Justification::centredRight);
    static const char* keyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int k = 0; k < 12; ++k) keyBox.addItem (keyNames[k], k + 1);
    scaleBox.addItem ("Minor", 1);
    scaleBox.addItem ("Major", 2);
    scaleBox.addItem ("Phrygian", 3);
    keyBox.setTooltip ("The song key: Bass, Mid Bass and Screech Stab play its root (G1, G2, G3 in G). Learning a track detects it");
    scaleBox.setTooltip ("The scale: pattern jumps on the key lanes stay in it");
    auto keyEdit = [this]
    {
        proc.song.key = keyBox.getSelectedId() - 1;
        proc.song.scale = scaleBox.getSelectedId() - 1;
        bb::applyKey (proc.song);
        setStatus ("Key: " + juce::String (bb::keyName (proc.song.key, proc.song.scale)) + " - Bass, Mid Bass and Screech Stab follow it");
        edited (true);
    };
    keyBox.onChange = keyEdit;
    scaleBox.onChange = keyEdit;
    addAndMakeVisible (keyLbl);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);

    setSize (W, H);   // last: resized() needs every component
    proc.addChangeListener (this);
    changeListenerCallback (nullptr);
    startTimerHz (30);
}

BbEditor::~BbEditor()
{
    stopTimer();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void BbEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient bgGr (juce::Colour (0xff131317), 0.0f, 0.0f, bg, 0.0f, (float) H, false);
    g.setGradientFill (bgGr);
    g.fillAll();
    juce::ColourGradient hg (juce::Colour (0xff1c1c22), 0.0f, 0.0f, juce::Colour (0xff0d0d10), 0.0f, 56.0f, false);
    g.setGradientFill (hg);
    g.fillRect (juce::Rectangle<int> (0, 0, W, 56));
    g.setColour (red.withAlpha (0.35f));
    g.fillRect (juce::Rectangle<int> (0, 54, W, 3));
    g.setColour (red);
    g.fillRect (juce::Rectangle<int> (0, 55, W, 1));
    g.setFont (wfont (13.0f, true));
    g.drawText ("WOLLER", juce::Rectangle<int> (16, 8, 100, 16), juce::Justification::centredLeft);
    g.setFont (wfont (26.0f, true));
    g.setColour (red.withAlpha (0.25f));
    g.drawText ("BREAKDOWN BUILDER", juce::Rectangle<int> (15, 23, 360, 30), juce::Justification::centredLeft);
    g.setColour (text);
    g.drawText ("BREAKDOWN BUILDER", juce::Rectangle<int> (14, 22, 360, 30), juce::Justification::centredLeft);
    g.setFont (wfont (13.0f, true));
    g.setColour (grey);
    g.drawText ("v" + BbProcessor::version(), juce::Rectangle<int> (306, 31, 80, 18), juce::Justification::centredLeft);
    // tempo
    const double bpm = proc.song.mode == bb::Mode::None ? proc.getHostBpm() : proc.song.bpm;
    g.setFont (wfont (20.0f, true));
    g.setColour (text);
    g.drawText (juce::String (bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM", juce::Rectangle<int> (W - 330, 8, 314, 24), juce::Justification::centredRight);
    g.setFont (wfont (11.0f));
    g.setColour (grey);
    g.drawText (proc.bpmSource(), juce::Rectangle<int> (W - 430, 34, 414, 14), juce::Justification::centredRight);
    // track name / mode in the middle
    g.setFont (wfont (12.0f, true));
    g.setColour (red.brighter (0.2f));
    juce::String mode;
    switch (proc.song.mode)
    {
        case bb::Mode::Learn:   mode = "LEARNED: " + proc.getTrackName(); break;
        case bb::Mode::File:    mode = "LEARNED: " + proc.getTrackName(); break;
        case bb::Mode::Scratch: mode = "FROM SCRATCH"; break;
        case bb::Mode::None:    mode = ""; break;
    }
    g.drawText (mode, juce::Rectangle<int> (420, 20, 360, 18), juce::Justification::centred);
    shinyPanel (g, kLeft.toFloat(), 6.0f);
    if (proc.song.scratch() || proc.song.mode == bb::Mode::None)
    {
        g.setFont (wfont (10.5f, true));
        g.setColour (grey);
    }
    else
    {
        // legend for the learned timeline
        g.setFont (wfont (11.0f));
        g.setColour (grey);
        g.drawText ("Red boxes = drops (kick sections, brighter = more energy). Dark boxes = breakdowns. Click a box to edit it, drag its edges to resize, right-click for split / merge / type.",
                    kPalette.withTrimmedLeft (6), juce::Justification::centredLeft);
    }
}

void BbEditor::resized()
{
    learnBtn.setBounds (14, 62, 190, 30);
    fileBtn.setBounds (212, 62, 140, 30);
    scratchBtn.setBounds (370, 62, 210, 30);
    templateBox.setBounds (586, 64, 180, 26);
    startBarLbl.setBounds (W - 330, 62, 170, 30);
    startBar.setBounds (W - 156, 63, 142, 28);
    timeline.setBounds (kTimeline);
    const int pw = (kPalette.getWidth() - 8 * 6) / 9;
    for (int i = 0; i < (int) parts.size(); ++i) parts[(size_t) i]->setBounds (kPalette.getX() + i * (pw + 6), kPalette.getY(), pw, kPalette.getHeight());
    lanes.setBounds (kLanes);
    laneMgr.setBounds (kLanes);
    layoutPanel();
    int x = 14;
    const int y = 770, h = 40;
    previewBtn.setBounds (x, y, 150, h); x += 156;
    loopBtn.setBounds (x, y, 80, h); x += 86;
    underBtn.setBounds (x, y, 136, h); x += 142;
    syncBtn.setBounds (x, y, 186, h); x += 206;
    dragAll.setBounds (x, y, 168, h); x += 172;
    dragBreaks.setBounds (x, y, 146, h); x += 150;
    dragFull.setBounds (x, y, 150, h); x += 156;
    lanesBtn.setBounds (W - 14 - 110, y, 110, h);
    status.setBounds (14, 816, W - 28 - 570, 36);
    dragLbl.setBounds (W - 14 - 560, 822, 100, 24);
    keyLbl.setBounds (722, 14, 36, 24);
    keyBox.setBounds (762, 13, 62, 26);
    scaleBox.setBounds (828, 13, 104, 26);
    dragBox.setBounds (W - 14 - 456, 821, 150, 26);
    keepLbl.setBounds (W - 14 - 270, 822, 100, 24);
    keepBox.setBounds (W - 14 - 166, 821, 166, 26);
}

void BbEditor::layoutPanel()
{
    const int x0 = kLeft.getX() + 12;
    title.setBounds (x0, kLeft.getY() + 6, kLeft.getWidth() - 24, 22);
    info.setBounds (x0, kLeft.getY() + 28, kLeft.getWidth() - 24, proc.song.boxes.empty() ? 60 : 34);
    const int ry = kLeft.getY() + 66;
    typeBox.setBounds (x0, ry, 150, 28);
    diceBack.setBounds (x0 + 158, ry, 28, 28);
    diceBtn.setBounds (x0 + 190, ry, 70, 28);
    diceFwd.setBounds (x0 + 264, ry, 28, 28);
    diceLbl.setBounds (x0 + 292, ry, 44, 28);
    resetBoxBtn.setBounds (x0 + 338, ry, 82, 28);
    // knobs in a row, then two columns of choices
    int kx = x0, ky = ry + 38;
    int nKnobs = 0;
    for (auto& c : ctls) nKnobs += c.knob != nullptr;
    const int kw = nKnobs >= 6 ? 70 : 82;
    int cy = ky;
    bool anyKnob = false;
    for (auto& c : ctls)
        if (c.knob != nullptr)
        {
            const int w = c.big ? 108 : kw;
            c.label->setBounds (kx, ky, w, 14);
            c.knob->setBounds (kx + (c.big ? 4 : 2), ky + 14, w - (c.big ? 8 : 4), c.big ? 96 : 70);
            kx += w + 2;
            anyKnob = true;
        }
    if (anyKnob) cy = ky + 96 + 16;
    int col = 0;
    // rows of three (four when there are many), squeezed down to 31 px, so they stay above the lane panel
    int nCombos = shapeBtn.isVisible() ? 1 : 0;
    for (auto& c : ctls) nCombos += c.box != nullptr ? 1 : 0;
    const int room = (kLeft.getBottom() - 98) - cy;
    const int nCols = ((nCombos + 2) / 3) * 31 > room ? 4 : 3;
    const int cw = nCols == 4 ? 99 : 136, gapX = nCols == 4 ? 5 : 6;
    const int nRows = (nCombos + nCols - 1) / nCols;
    const int pitch = nRows > 0 ? juce::jlimit (31, 40, room / nRows) : 40;
    const int lblH = pitch >= 38 ? 13 : 11, boxH = pitch - lblH - 3;
    for (auto& c : ctls)
        if (c.box != nullptr)
        {
            const int x = x0 + col * (cw + gapX);
            c.label->setBounds (x, cy, cw, lblH);
            c.label->setFont (wfont (nCols == 4 ? 9.5f : 11.0f, true));
            c.label->setMinimumHorizontalScale (0.7f);
            c.box->setBounds (x, cy + lblH, cw, boxH);
            if (++col == nCols) { col = 0; cy += pitch; }
        }
    if (shapeBtn.isVisible())
    {
        const int x = x0 + col * (cw + gapX);
        shapeBtn.setBounds (x, cy + lblH, cw, boxH);
    }
    lanePanel.setBounds (kLeft.getX() + 6, kLeft.getBottom() - 94, kLeft.getWidth() - 12, 88);
    for (int i = 0; i < (int) emptyBtns.size(); ++i)
        emptyBtns[(size_t) i]->setBounds (x0 + (i % 2) * 212, ry + 10 + (i / 2) * 40, 204, 32);
}

void BbEditor::deleteSelected()
{
    const int i = proc.selectedIndex();
    if (i < 0) return;
    const auto t = proc.song.boxes[(size_t) i].type;
    if (t == bb::BoxType::Empty && ! proc.song.scratch()) return;
    bb::removeBox (proc.song, i);
    const int n = (int) proc.song.boxes.size();
    proc.selectedUid = n == 0 ? -1 : proc.song.boxes[(size_t) juce::jlimit (0, n - 1, i)].uid;
    setStatus (juce::String (bb::typeName (t)) + (proc.song.scratch() || t == bb::BoxType::MixCheck ? " deleted" : " deleted - it left an empty space you can fill"));
    edited (true);
}

bool BbEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { deleteSelected(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
    {
        const int i = proc.selectedIndex();
        if (i >= 0 && proc.song.boxes[(size_t) i].repMode != 0) { bb::undoRepair (proc.song, i); setStatus ("Repair undone"); edited(); return true; }
    }
    return false;
}

void BbEditor::selectLane (int lane, bool drop)
{
    selLane = lane;
    selLaneDrop = drop;
    lanePanel.refresh();
    lanes.repaint();
    if (lane >= 0)
    {
        const juce::String nm = drop ? juce::String (proc.song.dropLanes[(size_t) lane].name) : juce::String (bb::breakRowName (proc.song, lane));
        setStatus (nm + ": set it up on its own in the lane panel (bottom left). Right-click a lane name for samples and more");
    }
}

void BbEditor::select (int uid)
{
    proc.selectedUid = uid;
    proc.songChanged();
}

void BbEditor::edited (bool rebuild)
{
    if (rebuild) builtFor = -1;
    proc.songChanged();
}

void BbEditor::setStatus (const juce::String& s, bool error)
{
    status.setText (s, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, error ? red : grey);
}

void BbEditor::showLaneManager (bool show)
{
    if (show) laneMgr.rebuild();
    laneMgr.setVisible (show);
    lanesBtn.setToggleState (show, juce::dontSendNotification);
}

void BbEditor::buildPanel()
{
    const int idx = proc.selectedIndex();
    const int uid = idx >= 0 ? proc.song.boxes[(size_t) idx].uid : -1;
    const auto type = idx >= 0 ? proc.song.boxes[(size_t) idx].type : bb::BoxType::Empty;
    // the Screech Riser settings only show when its lane is IN in this box
    bool srIn = false, acidIn = false, stabIn = false, vocalIn = false;
    if (idx >= 0)
        for (int li = 0; li < (int) proc.song.dropLanes.size(); ++li)
        {
            const auto rl = proc.song.dropLanes[(size_t) li].role;
            const bool in = bb::isLaneIncluded (proc.song, idx, bb::isDropType (type) ? li : bb::kNumBreakLanes + li);
            if (rl == bb::Role::ScreechRiser) srIn = srIn || in;
            if (rl == bb::Role::Acid) acidIn = acidIn || in;
            if (rl == bb::Role::Stab) stabIn = stabIn || in;
            if (rl == bb::Role::Vocal) vocalIn = vocalIn || in;
        }
    const bool sig = srIn || acidIn || stabIn;
    const int shown = (srIn ? 1 : 0) | (acidIn ? 2 : 0) | (stabIn ? 4 : 0) | (vocalIn ? 8 : 0);
    if (uid == builtFor && type == builtType && shown == builtShown) return;
    builtShown = shown;
    (void) sig;
    builtFor = uid;
    builtType = type;
    builtSr = srIn;
    for (auto& c : ctls) { removeChildComponent (c.label.get()); if (c.box) removeChildComponent (c.box.get()); if (c.knob) removeChildComponent (c.knob.get()); }
    ctls.clear();
    for (auto& b : emptyBtns) removeChildComponent (b.get());
    emptyBtns.clear();
    shapeBtn.setVisible (type == bb::BoxType::Full);
    const bool box = idx >= 0 && type != bb::BoxType::Empty;
    for (juce::Component* c : { (juce::Component*) &typeBox, (juce::Component*) &diceBack, (juce::Component*) &diceBtn, (juce::Component*) &diceFwd, (juce::Component*) &diceLbl, (juce::Component*) &resetBoxBtn })
        c->setVisible (box);
    typeBox.setVisible (box && type != bb::BoxType::MixCheck);
    if (idx >= 0 && type == bb::BoxType::Empty)
    {
        for (auto t : { bb::BoxType::Drop, bb::BoxType::SmallMini, bb::BoxType::Mini, bb::BoxType::Filler, bb::BoxType::Full, bb::BoxType::IntroHalf, bb::BoxType::IntroFull, bb::BoxType::Outro })
        {
            auto b = std::make_unique<juce::TextButton> ("MAKE IT: " + juce::String (bb::typeName (t)).toUpperCase());
            b->onClick = [this, t] { const int i = proc.selectedIndex(); if (i >= 0) { bb::fillEmpty (proc.song, i, t); edited (true); } };
            addAndMakeVisible (*b);
            emptyBtns.push_back (std::move (b));
        }
    }
    if (box)
    {
        for (auto& pd : bb::paramsFor (type))
        {
            if (pd.key.rfind ("sr", 0) == 0 && ! srIn) continue;
            if (pd.key.rfind ("acid", 0) == 0 && ! acidIn) continue;
            if (pd.key == "stabStyle" && ! stabIn) continue;
            if (pd.key.rfind ("vocal", 0) == 0 && ! vocalIn) continue;
            if (pd.key == "replicate" && proc.song.scratch()) continue;
            Ctl c;
            c.key = pd.key;
            c.label = std::make_unique<juce::Label>();
            c.label->setText (pd.label, juce::dontSendNotification);
            c.label->setFont (wfont (pd.key == "extreme" ? 12.0f : 10.5f, true));
            c.label->setColour (juce::Label::textColourId, pd.key == "extreme" ? red : grey);
            c.label->setJustificationType (pd.type == bb::ParamType::Knob ? juce::Justification::centred : juce::Justification::centredLeft);
            addAndMakeVisible (*c.label);
            const std::string key = pd.key;
            if (pd.type == bb::ParamType::Choice)
            {
                c.box = std::make_unique<juce::ComboBox>();
                if (key == "shape")
                {
                    for (size_t i = 0; i < proc.song.shapes.size(); ++i) c.box->addItem (juce::String (proc.song.shapes[i].name) + " (" + juce::String ((int) proc.song.shapes[i].bars.size()) + " bars)", (int) i + 1);
                    if (proc.song.shapes.empty()) { c.box->addItem ("learn a shape first", 1); c.box->setSelectedId (1, juce::dontSendNotification); c.box->setEnabled (false); }
                }
                else for (size_t i = 0; i < pd.choices.size(); ++i) c.box->addItem (pd.choices[i], (int) i + 1);
                auto* bx = c.box.get();
                c.box->onChange = [this, bx, key]
                {
                    if (updating) return;
                    const int i = proc.selectedIndex();
                    if (i < 0) return;
                    proc.song.boxes[(size_t) i].set (key, bx->getSelectedId() - 1);
                    if (key == "shape") proc.song.boxes[(size_t) i].set ("mode", 3);
                    edited();
                };
                addAndMakeVisible (*c.box);
            }
            else
            {
                c.big = key == "extreme";
                c.knob = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                c.knob->setRange (pd.minV, pd.maxV, 1.0);
                c.knob->setTextValueSuffix (pd.suffix);
                c.knob->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                c.knob->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
                c.knob->setColour (juce::Slider::textBoxTextColourId, text);
                c.knob->setColour (juce::Slider::textBoxHighlightColourId, redDim);
                c.knob->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
                c.knob->setDoubleClickReturnValue (true, pd.def);
                c.knob->setTooltip (key == "extreme" ? "0 = a simple breakdown, 100 = Restricted-style fake drops, thin kicks, long rolls, silent bars" : "Double-click to reset");
                auto* kn = c.knob.get();
                c.knob->onValueChange = [this, kn, key]
                {
                    if (updating) return;
                    const int i = proc.selectedIndex();
                    if (i < 0) return;
                    proc.song.boxes[(size_t) i].set (key, kn->getValue());
                    if (key == "energy") proc.song.boxes[(size_t) i].set ("energyAuto", 1);
                    edited();
                };
                addAndMakeVisible (*c.knob);
            }
            ctls.push_back (std::move (c));
        }
    }
    layoutPanel();
}

void BbEditor::refreshPanelValues()
{
    const int idx = proc.selectedIndex();
    updating = true;
    if (idx < 0)
    {
        title.setText (proc.song.boxes.empty() ? "GET STARTED" : "", juce::dontSendNotification);
        info.setText (proc.song.boxes.empty() ? "1. Drop a bounce of your track on the timeline, or\n2. Put this on your Main, press LEARN and play the track, or\n3. START FROM SCRATCH, or drag a part onto the timeline."
                                              : "Click a box on the timeline", juce::dontSendNotification);
        updating = false;
        return;
    }
    const auto& b = proc.song.boxes[(size_t) idx];
    const int a = proc.song.songStartBar + b.start, z = proc.song.songStartBar + b.end() - 1;
    title.setText (juce::String (bb::typeName (b.type)).toUpperCase() + "   bars " + juce::String (a) + "-" + juce::String (z) + "  (" + juce::String (b.len) + (b.len == 1 ? " bar)" : " bars)"),
                   juce::dontSendNotification);
    juce::String inf;
    if (b.type == bb::BoxType::Empty) inf = "An empty space. Pick what it should be below, or drag a part onto it.";
    else if (b.type == bb::BoxType::Full)
    {
        const auto mode = bb::fullMode (proc.song, idx);
        const auto lay = bb::fullLayout (proc.song, idx, proc.genOptions());
        inf = (mode == "follow" ? juce::String ("Following your kicks: it builds around your own fake drops.") : mode == "shape" ? juce::String ("Using a learned shape.")
                                                                                                                                 : juce::String ("Writing fake drops: Extreme sets how wild."))
              + "\nPlan: " + juce::String (lay);
    }
    else if (b.type == bb::BoxType::MixCheck)
        inf = "Every drop lane plays at once (the kick too), so you can balance them in one place. Variation 0 = the standard grooves; turn it up for your drops' patterns. Part of the whole-song clips.";
    else if (bb::isDropType (b.type))
    {
        if (b.type == bb::BoxType::Outro && ! proc.song.scratch()) inf = "Your track already has its outro, so nothing is written here.";
        else
        {
            const double e = bb::boxEnergy (proc.song, idx);
            inf = "Energy " + juce::String ((int) std::lround (e * 100)) + "%" + (b.geti ("energyAuto") == 0 ? " (auto: builds to the main drop)" : " (manual)")
                  + (b.start == bb::mainDropStart (proc.song) ? "  -  MAIN DROP" : "") + "\nPart of the whole-song clips. Changes here update the whole song.";
        }
    }
    else inf = "Drag it in at bar " + juce::String (a) + " onto the same tracks as the drops: it fills the gap they leave. Small minis are 1-3 bars, minis 4-6, fillers 7-12, full 13+.";
    info.setText (inf, juce::dontSendNotification);
    typeBox.setSelectedId ((int) b.type + 1, juce::dontSendNotification);
    diceLbl.setText (juce::String (b.histPos + 1) + "/" + juce::String ((int) b.hist.size()), juce::dontSendNotification);
    diceBack.setEnabled (b.histPos > 0);
    diceFwd.setEnabled (b.histPos + 1 < (int) b.hist.size());
    for (auto& c : ctls)
    {
        if (c.box != nullptr && c.box->isEnabled()) c.box->setSelectedId (b.geti (c.key) + 1, juce::dontSendNotification);
        if (c.knob != nullptr) c.knob->setValue (b.get (c.key), juce::dontSendNotification);
        if (c.key == "energy" && c.knob != nullptr && b.geti ("energyAuto") == 0)
            c.knob->setValue (std::round (bb::boxEnergy (proc.song, idx) * 100.0), juce::dontSendNotification);
    }
    updating = false;
}

void BbEditor::refreshButtons()
{
    updating = true;
    const bool learning = proc.isLiveLearning();
    learnBtn.setToggleState (learning, juce::dontSendNotification);
    if (learning)
    {
        const int s = (int) proc.learnedSeconds();
        learnBtn.setButtonText (s > 0 ? "STOP LEARNING (" + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2) + ")" : "WAITING FOR PLAY...");
    }
    else learnBtn.setButtonText (proc.isAnalysing() ? "LEARNING..." : "LEARN");
    if (scratchConfirmUntil > 0.0 && juce::Time::getMillisecondCounterHiRes() > scratchConfirmUntil)
    {
        scratchConfirmUntil = 0.0;
        scratchBtn.setButtonText ("START FROM SCRATCH");
    }
    previewBtn.setToggleState (proc.isBoxPreviewing(), juce::dontSendNotification);
    previewBtn.setButtonText (proc.isBoxPreviewing() ? "STOP" : "PREVIEW BOX");
    loopBtn.setToggleState (proc.isLooping(), juce::dontSendNotification);
    underBtn.setToggleState (proc.isTrackUnder(), juce::dontSendNotification);
    underBtn.setEnabled (proc.hasTrackAudio());
    syncBtn.setToggleState (proc.isSync(), juce::dontSendNotification);
    const int idx = proc.selectedIndex();
    dragAll.active = idx >= 0 && proc.song.boxes[(size_t) idx].type != bb::BoxType::Empty;
    dragAll.text = idx >= 0 && bb::isDropType (proc.song.boxes[(size_t) idx].type) && proc.dragMode == 0 ? "ALL LANES (SONG)" : "ALL LANES (BOX)";
    dragFull.active = ! proc.song.boxes.empty();
    dragFull.repaint();
    bool anyBreak = false;
    for (auto& b : proc.song.boxes) anyBreak = anyBreak || bb::isBreak (b.type);
    dragBreaks.active = anyBreak;
    dragAll.repaint();
    dragBreaks.repaint();
    startBar.setValue (proc.song.songStartBar, juce::dontSendNotification);
    keepBox.setSelectedId (proc.keepAliveMode + 1, juce::dontSendNotification);
    dragBox.setSelectedId (proc.dragMode + 1, juce::dontSendNotification);
    keyBox.setSelectedId (proc.song.key + 1, juce::dontSendNotification);
    scaleBox.setSelectedId (proc.song.scale + 1, juce::dontSendNotification);
    const bool showStart = proc.song.mode != bb::Mode::None;
    startBar.setVisible (showStart);
    startBarLbl.setVisible (showStart);
    for (auto& p : parts) p->setVisible (proc.song.scratch() || proc.song.mode == bb::Mode::None);
    updating = false;
}

void BbEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshButtons();
    buildPanel();
    refreshPanelValues();
    {
        // keep the picked lane while it still makes sense for the selected box
        const int idx = proc.selectedIndex();
        const bool drop = idx >= 0 && bb::isDropType (proc.song.boxes[(size_t) idx].type);
        const int n = drop ? (int) proc.song.dropLanes.size() : bb::numBreakRows (proc.song);
        if (selLane >= 0 && (idx < 0 || drop != selLaneDrop || selLane >= n || proc.song.boxes[(size_t) idx].type == bb::BoxType::Empty)) selLane = -1;
    }
    lanes.rebuild();
    lanePanel.refresh();
    if (laneMgr.isVisible() && laneMgr.getNumChildComponents() > 0) {}
    timeline.repaint();
    if (proc.getStatus().isNotEmpty()) setStatus (proc.getStatus(), proc.getStatus().startsWith ("Couldn't") || proc.getStatus().startsWith ("Not enough"));
    repaint (0, 0, W, 60);
    repaint (kPalette);
}

void BbEditor::timerCallback()
{
    if (proc.isLiveLearning() || proc.isAnalysing() || previewBtn.getToggleState() != proc.isBoxPreviewing()) refreshButtons();
    if (proc.isBoxPreviewing() || proc.isSync())
    {
        timeline.repaint();
        lanes.repaint();
    }
}

// ================================================================ lane panel

// ---------------------------------------------------------------- velocity shapes (opened from VEL in the lane panel)
namespace
{
juce::File accentPresetFile()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("WOLLER").getChildFile ("Breakdown Builder").getChildFile ("Accent Presets.txt");
}

std::vector<std::pair<juce::String, std::vector<int>>> allAccentPresets()
{
    std::vector<std::pair<juce::String, std::vector<int>>> v;
    for (auto& p : bb::accentPresets()) v.push_back ({ juce::String (p.first), p.second });
    juce::StringArray lines;
    accentPresetFile().readLines (lines);
    for (auto& l : lines)
    {
        if (! l.contains ("=")) continue;
        std::vector<int> st;
        for (auto& t : juce::StringArray::fromTokens (l.fromFirstOccurrenceOf ("=", false, false), ",", "")) if (t.isNotEmpty()) st.push_back (juce::jlimit (0, 100, t.getIntValue()));
        if (st.size() == 16 || st.size() == 32) v.push_back ({ l.upToFirstOccurrenceOf ("=", false, false).trim(), st });
    }
    return v;
}

// 16 or 32 bars you drag up and down (0-100 %)
class StepEditor : public juce::Component
{
public:
    std::vector<int> steps;
    std::function<void()> onChange;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.4f));
        if (steps.empty()) return;
        const float w = (float) getWidth() / (float) steps.size();
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const float h = (float) getHeight() * (float) steps[i] / 100.0f;
            g.setColour (i % 4 == 0 ? red.brighter (0.3f) : red.withAlpha (0.75f));
            g.fillRect (juce::Rectangle<float> ((float) i * w + 1.0f, (float) getHeight() - h, w - 2.0f, h));
        }
        g.setColour (line);
        for (size_t i = 0; i <= steps.size(); i += 4) g.drawVerticalLine ((int) ((float) i * w), 0.0f, (float) getHeight());
    }
    void mouseDown (const juce::MouseEvent& e) override { set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
private:
    void set (const juce::MouseEvent& e)
    {
        if (steps.empty()) return;
        const int i = juce::jlimit (0, (int) steps.size() - 1, (int) ((float) e.x / (float) getWidth() * (float) steps.size()));
        steps[(size_t) i] = juce::jlimit (0, 100, (int) std::lround ((1.0 - (double) e.y / getHeight()) * 100.0));
        repaint();
        if (onChange) onChange();
    }
};

class VelocityEditor : public juce::Component
{
public:
    VelocityEditor (BbEditor& e, BbProcessor& p, int boxIndex, int lane) : ed (e), proc (p), idx (boxIndex), ln (lane)
    {
        auto label = [this] (juce::Label& l, const char* t) { l.setText (t, juce::dontSendNotification); l.setFont (wfont (11.0f, true)); l.setColour (juce::Label::textColourId, grey); addAndMakeVisible (l); };
        label (shapeL, "Velocity"); label (rateL, "Rate"); label (waveL, "Shape"); label (depthL, "Depth"); label (phaseL, "Phase"); label (humL, "Humanise on top");
        label (softL, "Soft level"); label (everyL, "Alternate every"); label (startL, "Starts on"); label (presetL, "Preset"); label (lenL, "Length");
        for (auto* t : { "Humanised", "Flat", "Wavy", "Ramp Up", "Ramp Down", "Accent Pattern", "Alternate" }) shape.addItem (t, shape.getNumItems() + 1);
        for (auto* t : { "1 beat", "1/2 bar", "1 bar", "2 bars", "4 bars", "8 bars" }) rate.addItem (t, rate.getNumItems() + 1);
        for (auto* t : { "Sine", "Triangle", "Saw", "Random smooth" }) wave.addItem (t, wave.getNumItems() + 1);
        for (auto* t : { "Every hit", "16th", "8th", "Beat", "Bar" }) every.addItem (t, every.getNumItems() + 1);
        start.addItem ("Loud", 1); start.addItem ("Soft", 2);
        len.addItem ("1 bar (16 steps)", 1); len.addItem ("2 bars (32 steps)", 2);
        for (auto* c : { &shape, &rate, &wave, &every, &start, &len, &preset }) { addAndMakeVisible (*c); c->onChange = [this] { if (! updating) apply(); }; }
        for (auto* s : { &depth, &phase, &hum, &soft })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
            s->setRange (0.0, 100.0, 1.0);
            s->setTextValueSuffix (" %");
            s->onValueChange = [this] { if (! updating) apply(); };
            addAndMakeVisible (*s);
        }
        steps.onChange = [this] { if (! updating) apply(); };
        addAndMakeVisible (steps);
        presetName.setTextToShowWhenEmpty ("name", grey);
        addAndMakeVisible (presetName);
        save.onClick = [this]
        {
            const auto nm = presetName.getText().trim().replaceCharacter ('=', '-');
            if (nm.isEmpty() || steps.steps.empty()) return;
            auto f = accentPresetFile();
            f.getParentDirectory().createDirectory();
            juce::StringArray st;
            for (int v : steps.steps) st.add (juce::String (v));
            f.appendText (nm + "=" + st.joinIntoString (",") + "\n");
            loadPresets();
            ed.setStatus ("Accent preset \"" + nm + "\" saved (Music/WOLLER/Breakdown Builder/Accent Presets.txt) - it's in the Preset list in every project");
        };
        addAndMakeVisible (save);
        loadPresets();
        refresh();
        setSize (440, 250);
    }
    void resized() override
    {
        int y = 8;
        auto row = [&] (juce::Label& l, juce::Component& c, int h = 22) { l.setBounds (10, y, 120, h); c.setBounds (132, y, getWidth() - 142, h); y += h + 6; };
        row (shapeL, shape);
        const int s = shape.getSelectedId() - 1;
        for (auto* c : std::initializer_list<juce::Component*> { &rateL, &rate, &waveL, &wave, &depthL, &depth, &phaseL, &phase, &humL, &hum, &softL, &soft, &everyL, &every,
                                                                  &startL, &start, &presetL, &preset, &lenL, &len, &steps, &presetName, &save }) c->setVisible (false);
        auto show = [] (std::initializer_list<juce::Component*> cs) { for (auto* c : cs) c->setVisible (true); };
        if (s == 2) { show ({ &rateL, &rate, &waveL, &wave, &depthL, &depth, &phaseL, &phase }); row (rateL, rate); row (waveL, wave); row (depthL, depth); row (phaseL, phase); }
        if (s == 3 || s == 4) { show ({ &depthL, &depth }); row (depthL, depth); }
        if (s == 5)
        {
            show ({ &presetL, &preset, &lenL, &len, &steps, &presetName, &save });
            row (presetL, preset); row (lenL, len);
            steps.setBounds (10, y, getWidth() - 20, 60); y += 66;
            presetName.setBounds (10, y, getWidth() - 130, 22); save.setBounds (getWidth() - 114, y, 104, 22); y += 28;
        }
        if (s == 6) { show ({ &softL, &soft, &everyL, &every, &startL, &start }); row (softL, soft); row (everyL, every); row (startL, start); }
        if (s >= 2) { show ({ &humL, &hum }); row (humL, hum); }
    }
private:
    void loadPresets()
    {
        presets = allAccentPresets();
        const bool was = updating;
        updating = true;
        preset.clear (juce::dontSendNotification);
        preset.addItem ("(choose to load)", 1);
        for (size_t i = 0; i < presets.size(); ++i) preset.addItem (presets[i].first, (int) i + 2);
        preset.setSelectedId (1, juce::dontSendNotification);
        updating = was;
    }
    const bb::LaneSet& current() const
    {
        static const bb::LaneSet def;
        const auto* l = bb::laneSetFor (proc.song, idx, ln);
        return l != nullptr ? *l : def;
    }
    void refresh()
    {
        updating = true;
        const auto& l = current();
        shape.setSelectedId (l.velShape + 1, juce::dontSendNotification);
        rate.setSelectedId (l.velRate + 1, juce::dontSendNotification);
        wave.setSelectedId (l.velWave + 1, juce::dontSendNotification);
        depth.setValue (l.velDepth, juce::dontSendNotification);
        phase.setValue (l.velPhase, juce::dontSendNotification);
        hum.setValue (l.velHum, juce::dontSendNotification);
        soft.setValue (l.altSoft, juce::dontSendNotification);
        every.setSelectedId (l.altEvery + 1, juce::dontSendNotification);
        start.setSelectedId (l.altSoftFirst ? 2 : 1, juce::dontSendNotification);
        steps.steps = l.accent.empty() ? bb::accentPresets().front().second : l.accent;
        len.setSelectedId (steps.steps.size() == 32 ? 2 : 1, juce::dontSendNotification);
        steps.repaint();
        updating = false;
        resized();
    }
    void apply()
    {
        if (idx < 0 || idx >= (int) proc.song.boxes.size()) return;
        auto& l = bb::editLaneSet (proc.song, idx, ln);
        const int before = l.velShape;
        l.velShape = juce::jmax (0, shape.getSelectedId() - 1);
        l.velRate = juce::jmax (0, rate.getSelectedId() - 1);
        l.velWave = juce::jmax (0, wave.getSelectedId() - 1);
        l.velDepth = (int) depth.getValue();
        l.velPhase = (int) phase.getValue();
        l.velHum = (int) hum.getValue();
        l.altSoft = (int) soft.getValue();
        l.altEvery = juce::jmax (0, every.getSelectedId() - 1);
        l.altSoftFirst = start.getSelectedId() == 2;
        if (preset.getSelectedId() >= 2)
        {
            steps.steps = presets[(size_t) (preset.getSelectedId() - 2)].second;
            len.setSelectedId (steps.steps.size() == 32 ? 2 : 1, juce::dontSendNotification);
            preset.setSelectedId (1, juce::dontSendNotification);
        }
        const int want = len.getSelectedId() == 2 ? 32 : 16;
        if ((int) steps.steps.size() != want)
        {
            auto s2 = steps.steps;
            steps.steps.resize ((size_t) want);
            for (int i = 0; i < want; ++i) steps.steps[(size_t) i] = s2[(size_t) (i % (int) s2.size())];
        }
        l.accent = l.velShape == 5 ? steps.steps : std::vector<int>();
        steps.repaint();
        bb::tidyLaneSets (proc.song.boxes[(size_t) idx]);
        ed.edited();
        if (before != l.velShape) resized();
    }
    BbEditor& ed;
    BbProcessor& proc;
    int idx, ln;
    bool updating = false;
    std::vector<std::pair<juce::String, std::vector<int>>> presets;
    juce::Label shapeL, rateL, waveL, depthL, phaseL, humL, softL, everyL, startL, presetL, lenL;
    juce::ComboBox shape, rate, wave, every, start, len, preset;
    juce::Slider depth, phase, hum, soft;
    StepEditor steps;
    juce::TextEditor presetName;
    juce::TextButton save { "SAVE PRESET" };
};
}

LanePanel::LanePanel (BbEditor& e, BbProcessor& p) : ed (e), proc (p)
{
    title.setFont (wfont (12.5f, true));
    title.setColour (juce::Label::textColourId, text);
    addAndMakeVisible (title);
    back.setTooltip ("This lane's previous pattern");
    fwd.setTooltip ("Forward again");
    dice.setTooltip ("A new pattern for this lane only - every other lane stays as it is");
    reset.setTooltip ("This lane follows the box again");
    auto edit = [this] (std::function<void (bb::LaneSet&)> f)
    {
        const int idx = proc.selectedIndex();
        if (idx < 0 || ed.selLane < 0) return;
        f (bb::editLaneSet (proc.song, idx, ed.selLane));
        bb::tidyLaneSets (proc.song.boxes[(size_t) idx]);
        ed.edited();
    };
    dice.onClick = [this, edit] { const int uid = proc.selectedIndex() >= 0 ? proc.song.boxes[(size_t) proc.selectedIndex()].uid : 0; edit ([&] (bb::LaneSet& l) { bb::laneDiceNew (l, (uint32_t) (uid * 131 + ed.selLane)); }); };
    back.onClick = [edit] { edit ([] (bb::LaneSet& l) { bb::laneDiceBack (l); }); };
    fwd.onClick = [edit] { edit ([] (bb::LaneSet& l) { bb::laneDiceForward (l); }); };
    reset.onClick = [this]
    {
        const int idx = proc.selectedIndex();
        if (idx < 0 || ed.selLane < 0) return;
        bb::resetLaneSet (proc.song, idx, ed.selLane);
        ed.edited();
    };
    apply.onClick = [this]
    {
        const int idx = proc.selectedIndex();
        if (idx < 0 || ed.selLane < 0) return;
        const int n = bb::applyLaneSetEverywhere (proc.song, idx, ed.selLane);
        const bool drop = bb::isDropType (proc.song.boxes[(size_t) idx].type);
        ed.setStatus ("These lane settings now apply in " + juce::String (n + 1) + (drop ? " drop boxes (each keeps its own pattern)" : " breakdowns (each keeps its own pattern)"));
        ed.edited();
    };
    vel.setTooltip ("This lane's velocity shape: Humanised (as generated), Flat, Wavy, Ramp Up/Down, Accent Pattern (with presets you can save) or Alternate (loud/soft on every hit)");
    vel.onClick = [this]
    {
        const int idx = proc.selectedIndex();
        if (idx < 0 || ed.selLane < 0) return;
        juce::CallOutBox::launchAsynchronously (std::make_unique<VelocityEditor> (ed, proc, idx, ed.selLane), vel.getScreenBounds(), nullptr);
    };
    for (auto* b : { &back, &dice, &fwd, &reset, &apply, &vel }) addAndMakeVisible (*b);
    diceLbl.setFont (wfont (10.0f));
    diceLbl.setColour (juce::Label::textColourId, grey);
    diceLbl.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (diceLbl);
    static const char* names[kNum] = { "Energy", "Variation", "Density", "Level", "Pitch" };
    static const char* tips[kNum] = { "This lane's own energy: lower comes in later and plays sparser, higher earlier and busier; 85% and up plays from bar 1. Turn fully left (or double-click) to follow the box",
                                      "This lane's own variation. Turn fully left (or double-click) to follow the box",
                                      "Fewer or more hits: below 100% the weaker hits go, above 100% ghost 16ths join in. The pattern style stays",
                                      "This lane's velocity", "This lane's pitch in semitones (moves the MIDI note)" };
    for (int k = 0; k < kNum; ++k)
    {
        auto& kn = knobs[(size_t) k];
        kn.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        kn.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 13);
        kn.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        kn.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        kn.setColour (juce::Slider::textBoxTextColourId, text);
        kn.setTooltip (tips[k]);
        if (k == kEnergy || k == kVariation)
        {
            kn.setRange (-1.0, 100.0, 1.0);
            kn.setDoubleClickReturnValue (true, -1.0);
            kn.textFromValueFunction = [] (double v) { return v < 0 ? juce::String ("Box") : juce::String ((int) v) + " %"; };
        }
        else if (k == kPitch)
        {
            kn.setRange (-12.0, 12.0, 1.0);
            kn.setDoubleClickReturnValue (true, 0.0);
            kn.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) v) + " st"; };
        }
        else
        {
            kn.setRange (50.0, 150.0, 1.0);
            kn.setDoubleClickReturnValue (true, 100.0);
            kn.textFromValueFunction = [] (double v) { return juce::String ((int) v) + " %"; };
        }
        kn.valueFromTextFunction = [] (const juce::String& t) { return t.startsWithIgnoreCase ("box") ? -1.0 : (double) t.getIntValue(); };
        kn.onValueChange = [this, k] { if (! updating) changed (k, knobs[(size_t) k].getValue()); };
        addAndMakeVisible (kn);
        auto& lb = labels[(size_t) k];
        lb.setText (names[k], juce::dontSendNotification);
        lb.setFont (wfont (10.5f, true));
        lb.setColour (juce::Label::textColourId, grey);
        lb.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (lb);
    }
    entryLbl.setText ("Comes In At", juce::dontSendNotification);
    entryLbl.setFont (wfont (10.5f, true));
    entryLbl.setColour (juce::Label::textColourId, grey);
    addAndMakeVisible (entryLbl);
    rateLbl.setText ("Rate", juce::dontSendNotification);
    rateLbl.setFont (wfont (10.5f, true));
    rateLbl.setColour (juce::Label::textColourId, grey);
    addAndMakeVisible (rateLbl);
    for (auto* t : { "Standard", "1/4", "8ths off-beat", "1/8", "1/16", "1/32" }) rate.addItem (t, rate.getNumItems() + 1);
    rate.setTooltip ("How often this lane hits: Standard = its standard groove (Open Hat: every off-beat). Or a fixed grid; the note length follows it");
    rate.onChange = [this, edit] { if (! updating) edit ([this] (bb::LaneSet& l) { l.rate = juce::jmax (0, rate.getSelectedId() - 1); }); };
    addAndMakeVisible (rate);
    entry.setTooltip ("Auto: energy and build-up decide. Bar n: this lane comes in at that bar of the box, whatever the energy");
    entry.onChange = [this, edit] { if (! updating) edit ([this] (bb::LaneSet& l) { l.entry = juce::jmax (0, entry.getSelectedId() - 1); }); };
    addAndMakeVisible (entry);
    refresh();
}

void LanePanel::changed (int k, double v)
{
    const int idx = proc.selectedIndex();
    if (idx < 0 || ed.selLane < 0) return;
    auto& l = bb::editLaneSet (proc.song, idx, ed.selLane);
    const int iv = (int) std::lround (v);
    switch (k)
    {
        case kEnergy: l.energy = iv; break;
        case kVariation: l.variation = iv; break;
        case kDensity: l.density = iv; break;
        case kLevel: l.level = iv; break;
        default: l.pitch = iv; break;
    }
    bb::tidyLaneSets (proc.song.boxes[(size_t) idx]);
    ed.edited();
}

void LanePanel::refresh()
{
    const int idx = proc.selectedIndex();
    const bool boxOk = idx >= 0 && proc.song.boxes[(size_t) idx].type != bb::BoxType::Empty;
    setVisible (boxOk);
    if (! boxOk) return;
    const auto& b = proc.song.boxes[(size_t) idx];
    const bool drop = bb::isDropType (b.type), dropLike = drop && b.type != bb::BoxType::MixCheck;
    active = ed.selLane >= 0 && ed.selLaneDrop == drop;
    updating = true;
    const bb::LaneSet def;
    const auto* ls = active ? bb::laneSetFor (proc.song, idx, ed.selLane) : nullptr;
    const auto& l = ls != nullptr ? *ls : def;
    bool stdLane = false, locked = false;
    if (active)
    {
        stdLane = drop && bb::isLaneStandard (proc.song, idx, ed.selLane);
        locked = bb::isLaneLocked (proc.song, idx, ed.selLane);
        const juce::String nm = drop ? juce::String (proc.song.dropLanes[(size_t) ed.selLane].name) : juce::String (bb::breakRowName (proc.song, ed.selLane));
        title.setText ("LANE: " + nm.toUpperCase(), juce::dontSendNotification);
        title.setColour (juce::Label::textColourId, red.brighter (0.3f));
    }
    else
    {
        title.setText ("LANE: click a lane name", juce::dontSendNotification);
        title.setColour (juce::Label::textColourId, grey);
    }
    apply.setButtonText (drop ? "ALL DROPS" : "ALL BREAKS");
    apply.setTooltip (drop ? "Copy these lane settings to every drop box (each keeps its own pattern)" : "Copy these lane settings to every breakdown (each keeps its own pattern)");
    knobs[kEnergy].setValue (l.energy, juce::dontSendNotification);
    knobs[kVariation].setValue (l.variation, juce::dontSendNotification);
    knobs[kDensity].setValue (l.density, juce::dontSendNotification);
    knobs[kLevel].setValue (l.level, juce::dontSendNotification);
    knobs[kPitch].setValue (l.pitch, juce::dontSendNotification);
    entry.clear (juce::dontSendNotification);
    entry.addItem ("Auto", 1);
    for (int i = 1; i <= juce::jmin (b.len, 64); ++i) entry.addItem ("Bar " + juce::String (i), i + 1);
    entry.setSelectedId (juce::jlimit (0, b.len, l.entry) + 1, juce::dontSendNotification);
    rate.setSelectedId (l.rate + 1, juce::dontSendNotification);
    diceLbl.setText (l.hist.empty() ? juce::String ("-") : juce::String (l.histPos + 1) + "/" + juce::String ((int) l.hist.size()), juce::dontSendNotification);
    const bool hasVar = bb::hasParam (b.type, "variation");
    auto en = [] (juce::Component& c, bool on) { c.setEnabled (on); c.setAlpha (on ? 1.0f : 0.35f); };
    en (title, true);
    en (knobs[kEnergy], active && dropLike);        en (labels[kEnergy], active && dropLike);
    en (knobs[kVariation], active && hasVar && ! stdLane); en (labels[kVariation], active && hasVar && ! stdLane);
    en (knobs[kDensity], active && ! stdLane);      en (labels[kDensity], active && ! stdLane);
    en (knobs[kLevel], active);                     en (labels[kLevel], active);
    en (knobs[kPitch], active);                     en (labels[kPitch], active);
    const bool entryOk = dropLike || (! drop && ed.selLane >= bb::kNumBreakLanes);   // breakdowns: only the IN lanes (the engine lanes keep their own timing)
    en (entry, active && entryOk);                  en (entryLbl, active && entryOk);
    en (rate, active && entryOk);                   en (rateLbl, active && entryOk);
    en (dice, active && ! stdLane && ! locked);
    en (back, active && ! stdLane && ! locked && l.histPos > 0);
    en (fwd, active && ! stdLane && ! locked && l.histPos + 1 < (int) l.hist.size());
    en (diceLbl, active);
    en (reset, active && ls != nullptr);
    en (apply, active);
    en (vel, active);
    {
        static const char* shortNames[7] = { "VEL", "FLAT", "WAVY", "RAMP+", "RAMP-", "ACCENT", "ALT" };
        vel.setButtonText (shortNames[juce::jlimit (0, 6, l.velShape)]);
        vel.setToggleState (l.velShape != 0, juce::dontSendNotification);
    }
    updating = false;
    repaint();
}

void LanePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (active ? red.withAlpha (0.8f) : line);
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
}

void LanePanel::resized()
{
    const int x0 = 8;
    int x = x0;
    title.setBounds (x, 4, 112, 22); x += 114;
    back.setBounds (x, 4, 24, 22); x += 26;
    dice.setBounds (x, 4, 50, 22); x += 52;
    fwd.setBounds (x, 4, 24, 22); x += 25;
    diceLbl.setBounds (x, 4, 30, 22); x += 32;
    reset.setBounds (x, 4, 54, 22); x += 58;
    vel.setBounds (x, 4, 54, 22); x += 58;
    apply.setBounds (x, 4, getWidth() - x - 8, 22);
    int kx = x0;
    for (int k = 0; k < kNum; ++k)
    {
        labels[(size_t) k].setBounds (kx, 30, 60, 12);
        knobs[(size_t) k].setBounds (kx + 4, 41, 52, 44);
        kx += 62;
    }
    rateLbl.setBounds (kx + 6, 28, getWidth() - kx - 14, 10);
    rate.setBounds (kx + 6, 38, getWidth() - kx - 14, 19);
    entryLbl.setBounds (kx + 6, 58, getWidth() - kx - 14, 10);
    entry.setBounds (kx + 6, 68, getWidth() - kx - 14, 19);
}
