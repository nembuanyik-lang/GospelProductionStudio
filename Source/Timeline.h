#pragma once

#include "StudioEngine.h"
#include "StudioLookAndFeel.h"
#include "ChordTrack.h"
#include "Grooves.h"
#include "SmoothScroll.h"
#include "RangeEdit.h"
#include "TrackTools.h"

class TimelineView;

//==============================================================================
//  Bar ruler with playhead and loop band.
//==============================================================================
class TimelineRuler final : public juce::Component
{
public:
    explicit TimelineRuler (TimelineView& o) : owner (o) {}

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Drag { none, position, loopStart, loopEnd, loopMove, loopNew, range };
    Drag drag = Drag::none;
    double dragStartBeat = 0.0, origLoopStart = 0.0, origLoopEnd = 0.0;
    // 1.49: three rows, so nothing sits on top of anything: bar numbers, then tags and markers, then the loop
    static constexpr float tagTop = 17.0f, tagH = 13.0f, loopTop = 31.0f;
    bool isInLoopStrip (int y) const   { return y >= (int) loopTop - 1; }

    // Tempo, time-signature and key-change tags along the top (1.27)
    struct Tag { juce::Rectangle<float> area; int kind = 0; double beat = 0.0; };      // kind: 0 tempo, 1 time signature, 2 key
    std::vector<Tag> tags;
    int pendingTagKind = -1;            // a tag clicked: its window opens on mouse-up (1.28)
    double pendingTagBeat = 0.0;
    void paintTempoTags (juce::Graphics&, te::Edit&);
    void showRulerMenu (double beat);

    TimelineView& owner;
};

//==============================================================================
//  The name, colour and buttons at the left of one track.
//==============================================================================
class TrackHeader final : public juce::Component
{
public:
    TrackHeader (TimelineView&, te::Track&);

    void refresh();
    te::Track& getTrack() const   { return track; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void showMenu();
    float meterLevel = 0.0f;
    friend class TimelineView;

    TimelineView& owner;
    te::Track& track;
    te::AudioTrack* audioTrack = nullptr;
    bool isInstrument = false;

    juce::Label name;
    juce::TextButton muteButton { "M" }, soloButton { "S" }, armButton { "R" }, autoButton { "A" };
    juce::TextButton autoParamButton;           // which setting the automation lane shows (Step 13)
    void showAutomationMenu();
    juce::Slider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::TextButton addSectionButton { "+ Section" };
};

//==============================================================================
//  Track lanes with clips: select, move, trim, copy, delete.
//==============================================================================
class TimelineLanes final : public juce::Component, public juce::TooltipClient
{
public:
    explicit TimelineLanes (TimelineView& o) : owner (o) { setWantsKeyboardFocus (true); }
    juce::String getTooltip() override;     // 1.49: a chord's full name when its block is too short to show it

    void paint (juce::Graphics&) override;
    void paintContent (juce::Graphics&);
    void paintRange (juce::Graphics&);
    int paintPass = 0;                                   // 1: tracks only, 2: the fixed rows only (1.28)
    bool laneInPass (int i) const;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Drag { none, move, trimStart, trimEnd, fadeIn, fadeOut, range, box };
    std::vector<std::pair<te::Clip::Ptr, double>> groupStarts;     // a group being moved: each clip's start (1.29)
    juce::Point<float> boxStart;
    juce::Rectangle<float> boxArea;

    // Chord lane
    int  chordAt (juce::Point<int>, const std::vector<ChordTrack::Event>&) const;
    juce::Rectangle<float> chordBounds (const ChordTrack::Event&) const;
    void showChordMenu (const ChordTrack::Event&);
    void showChordQuickMenu (double beat);
    void paintChords (juce::Graphics&);
    juce::ValueTree dragChord;
    double chordOrigStart = 0.0, chordOrigEnd = 0.0;

    std::map<te::EditItemID, std::unique_ptr<te::SmartThumbnail>> thumbnails;
    std::map<te::EditItemID, juce::File> thumbnailFiles;
    friend class TimelineView;

    te::Clip* clipAt (juce::Point<int>, int& laneIndex) const;
    juce::Rectangle<float> clipBounds (te::Clip&, int laneIndex) const;
    void showClipMenu (te::Clip&);
    void showLaneMenu (int laneIndex, double beat);

    TimelineView& owner;
    Drag drag = Drag::none;
    double dragStartBeat = 0.0, origStart = 0.0, origEnd = 0.0;
    bool dragStarted = false;     // a clip, section or chord only moves after the mouse travels a few pixels (1.26)
    int dragTargetLane = -1;
};

//==============================================================================
//  The whole arrangement view.
//==============================================================================
class TimelineView final : public juce::Component,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer,
                           private juce::ScrollBar::Listener
{
public:
    explicit TimelineView (StudioEngine&);
    ~TimelineView() override;

    void editChanged();                     // call after a song is opened or closed
    void releaseEdit();                     // call before the song is closed

    // Geometry ---------------------------------------------------------------
    static constexpr int headerWidth = 230, rulerHeight = 48, sectionLaneHeight = 34, chordLaneHeight = 38, folderHeight = 30;
    // 1.47: track height, Small / Medium / Large (Shift+Up and Shift+Down, or the Rows button)
    static inline int trackHeight = 66;
    static constexpr int trackHeights[3] { 48, 66, 96 };
    int trackSize = 1;
    void setTrackSize (int size);
    std::function<void()> onToggleClickLoop;     // 1.47: the click and loop settings fold away
    void setClickLoopShown (bool);
    static constexpr int chordLane = 1, firstTrackLane = 2;

    te::Edit* getEdit() const               { return engine.getEdit(); }
    StudioEngine& getEngine()               { return engine; }

    double timeToBeat (te::TimePosition) const;
    te::TimePosition beatToTime (double) const;
    float  beatToX (double beat) const      { return (float) ((beat - scrollBeats) * pxPerBeat); }
    double xToBeat (float x) const          { return scrollBeats + x / pxPerBeat; }
    double snap (double beat) const;
    double barStartAt (double beat) const;      // 1.27: bars follow time-signature changes
    int fixedRowsHeight() const             { return getLaneY (firstTrackLane); }   // 1.28: Sections + Chords stay at the top

    // A stretch of bars selected (1.28): drag across the bar numbers or an empty part of the tracks, or click a section
    double rangeStart = -1.0, rangeEnd = -1.0;
    bool hasRange() const                   { return rangeEnd > rangeStart + 1.0e-6; }
    void setRange (double from, double to);
    void setRangeFromDrag (double a, double b);     // whole bars from a to b
    void clearRange();
    void showRangeMenu (double beat);
    void copyRange();
    void clearRangeContents();
    void deleteRangeBars();
    void duplicateRange();
    void pasteBarsAt (double beat, bool over);
    void copySectionTo (te::Clip& section, double at);
    void copySectionChords (te::Clip& section);
    void pasteChordsAt (double at, double until);
    void afterBigChange();
    void showLevelsWindow (te::Clip* section, te::AudioTrack* track);   // 1.29: levels per section (one section, or one track)

    // Several clips selected (1.29): Ctrl/Shift+click, Shift+drag a box, Ctrl+A
    juce::Array<te::Clip::Ptr> extraSelection;
    bool isClipSelected (const te::Clip*) const;
    void toggleClipSelection (te::Clip*);
    juce::Array<te::Clip::Ptr> selectedClips() const;
    void selectAllClips();
    void selectClipsIn (juce::Rectangle<float> areaInLanes);
    juce::Array<te::Clip::Ptr> clipboardClips;
    void remakeBandIfThere();                                          // the band, made again with its settings (if the song has one)
    juce::String lastSectionMixSignature;
    void nudgeSelectedClips (int direction, bool wholeBar);     // 1.30: arrow keys
    void selectNeighbourTrack (int direction);
    TrackTools::Sound soundClipboard;
    // Played parts (1.31)
    void afterRecording();
    juce::Array<te::Clip::Ptr> playedPartsForChords();
    void offerChordsFrom (juce::Array<te::Clip::Ptr>, std::function<void()> then);
    bool watchingRecording = false, askedChordsForBand = false;
    int ticksUntilRecordingCheck = 0;
    juce::Array<juce::uint64> clipsBeforeRecording;                           // 1.30: a track's sound and effects, to paste on another
    RangeEdit::Copied barsClipboard;
    std::vector<RangeEdit::ChordCopy> chordsClipboard;
    bool lastCopyWasBars = false;
    int screenY (int lane) const;                   // a lane's top on screen (the fixed rows don't scroll)
    int laneAtScreenY (int y) const;
    double beatsPerBarAt (double beat) const;
    int    barNumberAt (double beat) const;      // counted from 1
    double getBeatsPerBar() const;
    double getPlayheadBeat() const;

    int  getNumLanes() const                { return (int) lanes.size(); }
    te::Track* getLane (int i) const        { return juce::isPositiveAndBelow (i, (int) lanes.size()) ? lanes[(size_t) i] : nullptr; }
    juce::String getLaneFolder (int i) const { return juce::isPositiveAndBelow (i, (int) laneFolders.size()) ? laneFolders[(size_t) i] : juce::String(); }   // a folder line (1.27)
    void newFolderWindow (te::AudioTrack* preselected, const juce::String& intoFolder = {});   // 1.27: group tracks in a folder
    void toggleFolder (const juce::String& id);
    int  getLaneY (int i) const;
    int  getLaneHeight (int i) const;       // a track with its automation lane open is taller
    int  laneAtY (int y) const;
    int  getContentHeight() const;
    int  scrollY = 0;

    // Selection -------------------------------------------------------------
    te::Clip::Ptr selectedClip;
    te::Track* selectedTrack = nullptr;
    void selectClip (te::Clip*);
    void selectTrack (te::Track*);

    // Actions -----------------------------------------------------------------
    void beginUndoStep();
    void deleteSelectedClip();
    void duplicateSelectedClip();
    void copySelectedClip();
    void pasteClip();
    void addTrackMenu();
    void addSectionAt (double beat);
    void zoomAround (double factor, float x);
    void scrollBy (double beats);
    void askTempoChange (double beat);           // 1.27: tempo and time-signature changes part-way
    void importMidiFile();                       // 1.27: a .mid file: its parts become instrument tracks
    static void importMidiFileAt (juce::Component::SafePointer<TimelineView>, const juce::File&);
    void askTimeSigChange (double beat);
    void glideBy (double beats, double pixelsY);     // smooth scrolling (1.26): wheel, touchpad, scroll bar clicks
    void wheelScroll (const juce::MouseWheelDetails&, bool sideways);
    void noteUserScroll()                   { lastUserScroll = juce::Time::getMillisecondCounter(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;   // over the track names
    void zoomToFit();
    void rebuildHeaders();
    void refreshAll();

    std::function<void()> onTracksChanged;
    std::function<void (double bpm)> onSongTempo;            // bar 1: the song's own tempo and time signature (the Studio's boxes)
    std::function<void (int num, int den)> onSongTimeSig;
    std::function<void (const juce::String& keyName)> onSongKey;   // "D major"
    std::function<void (te::MidiClip*)> onOpenClip;          // piano roll (Step 7)
    void openClip (te::Clip*);
    void insertGroove (te::AudioTrack&, const Grooves::Groove&, double beat);
    void splitAtPlayhead();
    void showClipSettings (te::Clip&);
    std::function<void (te::WaveAudioClip*)> onOpenComp;
    void importAudioTo (te::AudioTrack&, bool asLoop = false);
    te::Clip* importFileAt (te::AudioTrack&, const juce::File&, double beat, bool asLoop);
    void loopMenuChosen (te::WaveAudioClip&, int menuResult);

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    juce::Point<int> getDropPoint() const        { return dropPoint; }
    std::function<juce::File()> getMemoFile;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Point<int> dropPoint { -1, -1 };
    juce::String lastLoopMessage;
    int loopCheckTick = 0;
    double loopSignature = 0.0;
    juce::uint32 loopSignatureTime = 0;

    // Chords (Step 6) --------------------------------------------------------
    std::function<Theory::Key()> getKey;
    Theory::Display chordDisplay = Theory::Display::both;
    std::vector<juce::ValueTree> selectedChords;
    std::function<void (const Theory::Chord*)> onChordSelected;
    std::function<void()> onTogglePalette, onSaveSelection, onChordsChanged;
    void setPaletteShown (bool);                        // 1.31: the Palette button shows whether it is open
    bool isPaletteShown() const             { return paletteShown; }
    bool paletteShown = true;

    int chordFollowTick = 0;     // 1.46: how often the Chord Track players are checked
    Theory::Key currentKey() const          { return getKey ? getKey() : Theory::Key(); }     // the song's key
    Theory::Key keyAt (double beat);                                                         // with key changes
    Theory::Key keyAtPlayhead()             { return keyAt (getPlayheadBeat()); }
    void keyChange (double beat, int delta);           // delta 0 with remove: back to the key before
    void removeKeyChange (double beat);
    void selectChord (const juce::ValueTree&, bool extend);
    void clearChordSelection();
    void deleteSelectedChords();
    void reharmoniseSelection (Theory::Level);
    void auditionChord (const Theory::Chord&, bool arpeggio = false, double beat = -1.0);   // beat: whose key (-1 = playhead)
    std::vector<ChordTrack::Event> getSelectedChordEvents() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void updateScrollbars();
    juce::String trackSignature() const;

    StudioEngine& engine;
    std::vector<te::Track*> lanes;
    std::vector<juce::String> laneFolders;      // the folder id of a folder line, else empty (1.27)

    double pxPerBeat = 18.0, scrollBeats = 0.0;
    int snapMode = 2;    // 0 off, 1 half beat, 2 beat, 3 bar
    te::Clip::Ptr clipboard;
    juce::String lastSignature;
    double lastPlayhead = -1.0;

    juce::TextButton addTrackButton { "+ Track" }, undoButton { "Undo" }, redoButton { "Redo" }, fitButton { "Fit" }, bandButton { "Band..." };
    juce::TextButton clickLoopButton { "Click & loop" }, rowsButton { "Rows: M" };
    void openBand();
    juce::ComboBox snapBox;
    juce::Slider zoomSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };

    TimelineRuler ruler { *this };
    TimelineLanes lanesView { *this };
    juce::Component headerHolder;
    juce::OwnedArray<juce::Component> headers;
    juce::OwnedArray<juce::Component> automationLanes;      // children of lanesView (Step 13)
    SmoothScroll::GentleScrollBar hScroll { false }, vScroll { true };
    juce::Rectangle<int> toolbarArea, cornerArea;

    // Smooth scrolling (1.26)
    struct Glide final : juce::Timer { std::function<void()> tick; void timerCallback() override { tick(); } } glide;
    double glideBeats = 0.0, glideY = 0.0, smoothY = 0.0;
    juce::uint32 lastUserScroll = 0;        // follow-the-playhead waits a moment after you scroll by hand
    void glideTick();

    friend class TimelineRuler;
    friend class TimelineLanes;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimelineView)
};
