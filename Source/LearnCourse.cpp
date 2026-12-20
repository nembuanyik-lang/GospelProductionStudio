#include "Learn.h"

//==============================================================================
//  The course itself: modules, lessons and steps (Part 1: modules 1 to 4, Part 2: 5 to 10, Part 3: 11 to 14).
//
//  Targets: "id:..." is a component ID set in the code, "tip:..." matches the
//  start of a tooltip (the round transport buttons), anything else is the text
//  written on a button or tick box.
//==============================================================================
namespace Learn
{
    namespace
    {
        // Tasks used by many lessons
        Check onPage (const juce::String& page)       { return [page] (const Context& c) { return c.host.currentPage() == page && c.host.currentPanel().isEmpty(); }; }
        Check panelOpen (const juce::String& title)   { return [title] (const Context& c) { return c.host.currentPanel() == title; }; }
        Check showing (const juce::String& target)    { return [target] (const Context& c) { return c.isOnScreen (target); }; }
        Check practiceInStudio()                      { return [] (const Context& c) { return c.practiceOpen() && c.host.currentPage() == "studio"; }; }

        Step read (juce::String text, juce::String target = {}, juce::String where = {})
        {
            return { std::move (text), std::move (target), std::move (where), {}, {}, {} };
        }
        Step task (juce::String text, juce::String target, juce::String where, juce::String todo, Check check)
        {
            return { std::move (text), std::move (target), std::move (where), std::move (todo), std::move (check), {} };
        }
        Step openedBy (Step s, juce::String opener)   { s.opener = std::move (opener); return s; }

        std::vector<Module> build()
        {
            std::vector<Module> m;

            //==================================================================
            //  Module 1: Getting started
            //==================================================================
            {
                Module mod { "1. Getting started", "Find your way around, and make sure you can hear the app and play it from your keyboard.", {} };

                mod.lessons.push_back ({ "1.1", "A tour of the screen",
                    "Before you can serve with a tool, you need to know where everything is. This lesson walks you around the main window.", 3, {},
                {
                    read ("Welcome! Along the top of the window are the three main pages of the app. You will use them every day:\n"
                          "Song Library (your songs, lyrics and voice memos), Studio (where the music is made) and Engine & Devices (your sound card and keyboard).",
                          "id:tab.library"),
                    task ("The Song Library is where every song God gives you is kept: the title, key, tempo, lyrics and a voice memo of the melody.",
                          "id:tab.library", {}, "Click \"Song Library\" at the top.", onPage ("library")),
                    task ("The Studio is where you build the song: chords, the backing band, recording your voice, mixing.",
                          "id:tab.studio", {}, "Click \"Studio\".", onPage ("studio")),
                    task ("Engine & Devices shows whether your speakers, headphones and keyboard are working. Come here when there is no sound.",
                          "id:tab.engine", {}, "Click \"Engine & Devices\".", onPage ("engine")),
                    task ("Help answers questions in your own words, any time. You can also press F1.",
                          "id:btn.help", {}, "Open Help, then type a question such as \"record my voice\".", panelOpen ("Help")),
                    task ("Pages like Help open inside the window. To leave them, click \"Back\" at the top left, or press Esc.",
                          {}, {}, "Leave Help with Back or Esc.", [] (const Context& c) { return c.host.currentPanel().isEmpty(); }),
                    read ("Last, the Learn button (where you started this lesson) brings you back to the course whenever you want. "
                          "You can move this card by dragging its top edge if it covers something.", "id:btn.learn"),
                } });

                mod.lessons.push_back ({ "1.2", "Sound check: speakers and headphones",
                    "If you cannot hear the app, nothing else matters. Here you choose where the sound goes and test it.", 3, {},
                {
                    task ("Settings > Audio Setup chooses where the sound comes out: the laptop speakers, headphones, or your audio interface. "
                          "With an audio interface, choose its ASIO driver for the shortest delay.",
                          "id:btn.settings", {}, "Open Settings > Audio Setup and look at the output device.", panelOpen ("Audio & MIDI Setup")),
                    task ("Close Settings > Audio Setup, then go to the Engine & Devices page. The Audio Engine card shows the device in use and the delay (latency): under 15 ms is green and good for recording.",
                          "id:tab.engine", {}, "Go to Engine & Devices.", onPage ("engine")),
                    task ("The test tone plays a steady note (A 440 Hz) so you can check your speakers or headphones.",
                          "Test Tone (A 440 Hz)", "engine", "Turn on the test tone and listen.",
                          [] (const Context& c) { return c.studio().isTestToneOn(); }),
                    task ("Do you hear it? The Output meter on the right moves too. If the meter moves but you hear nothing, the sound is going to the wrong device: check Settings > Audio Setup again.",
                          "Test Tone (A 440 Hz)", "engine", "Turn the test tone off again.",
                          [] (const Context& c) { return ! c.studio().isTestToneOn(); }),
                    read ("If a note ever keeps sounding and will not stop, \"All Notes Off\" silences everything at once.", "All Notes Off", "engine"),
                } });

                mod.lessons.push_back ({ "1.3", "Your keyboard",
                    "Your MIDI keyboard is how you play chords, record piano parts and try ideas. The app finds it by itself.", 3, {},
                {
                    task ("Plug your USB or MIDI keyboard in before starting the app (or now: it is found within a few seconds). The MIDI card on Engine & Devices lists it.",
                          "id:tab.engine", {}, "Play a few notes on your keyboard (or on the keyboard at the bottom of the screen with the mouse).",
                          [] (const Context& c) { return c.studio().getMidiMessageCount() > c.start.midiMessages; }),
                    read ("The keyboard along the bottom of the window shows every key you play, and you can click it with the mouse. "
                          "It always plays the Piano (Keys) track of the open song."),
                    read ("On a small screen you can hide it to make room: \"Hide keyboard\" at the bottom. Your real keyboard still works when it is hidden.", "id:btn.keyboard"),
                    read ("Later, before recording with a microphone and interface, use \"Check recording delay...\" here once. It measures your interface so your voice lands exactly in time with the band.",
                          "Check recording delay...", "engine"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 2: Your songs
            //==================================================================
            {
                Module mod { "2. Your songs", "Write down a song the moment it comes: title, key, lyrics and a voice memo of the melody.", {} };

                mod.lessons.push_back ({ "2.1", "Create your practice song",
                    "Every lesson from here uses a \"Practice Song\", so your real songs stay untouched. You make it yourself, the way you will make every new song.", 3, {},
                {
                    task ("In the Song Library, \"+ New Song\" starts a new song. It appears at the top of the list on the left.",
                          "+ New Song", "library", "Click \"+ New Song\".",
                          [] (const Context& c) { return (int) c.host.getLibrary().getSongs().size() > c.start.songs || c.practiceSong() != nullptr; }),
                    task ("The title box is ready for typing.",
                          "id:song.title", "library", "Type the title: Practice Song",
                          [] (const Context& c) { return c.practiceSong() != nullptr; }),
                    task ("Key, tempo and time signature describe how the song is sung. The Studio and the backing band follow them.",
                          "id:song.key", "library", "Set the key to G major.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->key == "G major"; }),
                    task ("Tempo is the speed in beats per minute (BPM). Slow worship is around 60-75, praise around 100-120.",
                          "id:song.tempo", "library", "Set the tempo to 80 BPM.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->tempo == 80; }),
                    read ("Theme, Status (Idea, Written, Arranged...), Scripture and Notes help you find songs later. The search box at the top of the list searches titles, lyrics and scriptures. "
                          "Everything is saved by itself: there is no Save button to forget."),
                } });

                mod.lessons.push_back ({ "2.2", "Lyrics and sections",
                    "A song is made of sections: verses, choruses, a bridge. Writing them here also gives the Studio its map of the song.", 4, "practice:library",
                {
                    task ("\"+ Add Section\" adds a part of the song. Choose its type from the list.",
                          "+ Add Section", "library", "Add a Verse.",
                          [] (const Context& c) { auto* s = c.practiceSong(); if (s == nullptr) return false;
                                                  for (auto& x : s->sections) { if (x.type == "Verse") return true; }
                                                  return false; }),
                    task ("Type the words in the big box under the section name.",
                          "+ Add Section", "library", "Add a Chorus too, and type a line of words in it.",
                          [] (const Context& c) { auto* s = c.practiceSong(); if (s == nullptr) return false;
                                                  for (auto& x : s->sections) { if (x.type == "Chorus" && x.lyrics.trim().isNotEmpty()) return true; }
                                                  return false; }),
                    task ("Songs usually repeat: verse, chorus, verse, chorus.",
                          "+ Add Section", "library", "Make it four sections: Verse, Chorus, Verse, Chorus.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->sections.size() >= 4; }),
                    read ("\"Up\" and \"Down\" change the order, \"Remove\" deletes a section. When you open the song in the Studio, these sections become the coloured Sections lane above the chords."),
                } });

                mod.lessons.push_back ({ "2.3", "Catch the melody: voice memo",
                    "When a melody comes, sing it before it goes. A voice memo is the quickest way, straight from the laptop microphone.", 2, "practice:library",
                {
                    task ("\"Record Memo\" records from your microphone. Click it again (Stop) when you have finished singing.",
                          "Record Memo", "library", "Record a short memo: sing or hum a line, then stop.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && c.host.getLibrary().getMemoFile (s->id).existsAsFile(); }),
                    read ("\"Play\" plays it back. Each song keeps one memo; recording again replaces it, and \"Delete Memo\" removes it.", "Play", "library"),
                } });

                mod.lessons.push_back ({ "2.4", "Open the song in the Studio",
                    "The Studio is where the written song becomes music.", 2, "practice:library",
                {
                    task ("\"Open in Studio\" takes the selected song to the Studio page.",
                          "Open in Studio", "library", "Open the Practice Song in the Studio.", practiceInStudio()),
                    read ("At the top: the song title with its key, time signature, tempo and theme. Changes you make in the Studio (tempo, key) are saved back to the song."),
                    openedBy (read ("\"Versions\" keeps copies of the song from earlier (when it was opened, every 10 minutes, and any you save yourself). If something goes wrong, you can go back.",
                                    "Versions", "studio"), "Tracks"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 3: Chords
            //==================================================================
            {
                Module mod { "3. Playing and chords", "Control playback, set the tempo and key, and write the chords of your song.", {} };

                mod.lessons.push_back ({ "3.1", "Play, stop, metronome and loop",
                    "The transport buttons are like a music player's, with a metronome and a loop for practising one part again and again.", 4, "practice:studio",
                {
                    task ("The big round buttons control playback. Play starts from the playhead (the line across the timeline).",
                          "tip:Play / Pause", "studio", "Click Play.", [] (const Context& c) { return c.studio().isPlaying(); }),
                    task ("Stop stops. Pressing Stop twice returns to the start. The Space bar also plays and stops.",
                          "tip:Stop", "studio", "Stop playback.", [] (const Context& c) { return ! c.studio().isPlaying(); }),
                    task ("The metronome (click) keeps time while you play or record. Choose its sound and volume beside it; \"Count-in\" gives you a bar of clicks before recording starts.",
                          "tip:Metronome", "studio", "Turn the metronome on, then play to hear it.", [] (const Context& c) { return c.studio().isClickEnabled(); }),
                    task ("The loop plays the same bars again and again: perfect for practising a chorus or recording several takes. \"Loop from bar\" and \"Loop length\" choose which bars.",
                          "tip:Loop", "studio", "Turn the loop on.", [] (const Context& c) { return c.studio().isLooping(); }),
                    read ("Turn the metronome and loop off again whenever you like. Shortcuts: Space play/stop, Home back to the start, C metronome, L loop, R record.", "tip:Return to start", "studio"),
                } });

                mod.lessons.push_back ({ "3.2", "Tempo and key in the Studio",
                    "You can change the speed and key at any time, and everything (chords, band, harmony) follows.", 3, "practice:studio",
                {
                    task ("Tempo: the - and + buttons change it one BPM at a time, or type a number.",
                          "id:studio.tempo", "studio", "Change the tempo.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->tempo != c.start.tempo; }),
                    read ("\"Tap\": click it in time with the music (four taps or more) and the tempo follows your taps. Useful when you know the feel but not the number.", "Tap", "studio"),
                    task ("Key: choose the key the song is sung in. The chord palette on the right changes to the chords of that key.",
                          "id:studio.key", "studio", "Change the key to D major.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->key == "D major"; }),
                } });

                mod.lessons.push_back ({ "3.3", "Writing chords with the palette",
                    "The Chord Track is the heart of the song: the band, harmony singers and chord charts all read it.", 5, "practice:studio",
                {
                    read ("The \"Chords\" lane runs along the timeline under the sections. The Chord palette on the right shows the chords of your key, with numbers (1, 4, 5...) or names.",
                          "id:timeline.palette", "studio"),
                    read ("Click a chord in the palette to hear it. After a click, the palette also suggests strong chords to play next.", "id:chords.palette", "studio"),
                    task ("Double-click a chord to put it on the Chord Track at the playhead. The playhead then moves on, ready for the next chord.",
                          "id:chords.palette", "studio", "Double-click a chord in the palette.",
                          [] (const Context& c) { return c.chordCount() > c.start.chords; }),
                    task ("\"Length\" (under the palette) sets how long each new chord lasts: 1 bar, 2 beats...",
                          "id:chords.length", "studio", "Add chords until the Chord Track has at least four.",
                          [] (const Context& c) { return c.chordCount() >= 4; }),
                    task ("\"Progressions\" has ready-made gospel chord progressions. Choose one, then \"Insert at playhead\".",
                          "Progressions", "studio", "Insert a progression.",
                          [] (const Context& c) { return c.chordCount() >= c.start.chords + 2; }),
                    read ("Made a mistake? \"Undo\" (Ctrl+Z) takes back the last change. On the Chord Track, drag a chord to move it, drag its edge to change its length, or right-click it for more choices.",
                          "Undo", "studio"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 4: The band and drums
            //==================================================================
            {
                Module mod { "4. The band and drums", "Let a backing band play your chords, and write drum parts by hand.", {} };

                mod.lessons.push_back ({ "4.1", "Sections in the Studio",
                    "The band plays verses lighter and choruses fuller, so it needs to know where each section is.", 3, "practice:studio",
                {
                    read ("The Sections lane (the coloured bars at the top of the timeline) came from the lyrics you wrote in the Song Library.", "+ Section", "studio"),
                    task ("\"+ Section\" adds a section at the playhead; double-clicking in the lane does the same. Drag a section's edge to make it longer or shorter, and right-click it to rename it.",
                          "+ Section", "studio", "Make sure the song has at least two sections.",
                          [] (const Context& c) { return c.timelineSectionCount() >= 2; }),
                    read ("No room? Adding a section where one already is moves the rest of the song later, chords, band and recordings together. "
                          "For an intro: \"+ Section\" > \"Intro with the chords of the end of the chorus\". To put a bridge before the last chorus: right-click that chorus > "
                          "\"Insert a section before this one\". Then press Make the band.", "+ Section", "studio"),
                } });

                mod.lessons.push_back ({ "4.2", "Make the band",
                    "One click gives you bass, piano, organ, guitar and drums playing your chords in a gospel style, ready to sing over.", 5, "practice:studio",
                {
                    task ("\"Band...\" opens the backing band.", "Band...", "studio", "Click \"Band...\".", showing ("Make the band")),
                    openedBy (read ("\"Style\" chooses how the band plays: praise, worship ballad, shout, highlife, makossa... Each style shows its usual tempo. "
                                    "\"Players\" chooses who plays, and on which track.", "id:band.style", "studio"), "Band..."),
                    openedBy (read ("The switches shape the performance: following the sections, fills before each new section, an ending, answering the singer, drum variety, and the song growing from a sparer first verse to a lifted last chorus. Leave them all on to start.",
                                    "Answer the singer (short runs where the singer rests)", "studio"), "Band..."),
                    openedBy (task ("\"Make the band\" writes the parts on the tracks. You can make it again with another style at any time: the old band parts are replaced.",
                                    "Make the band", "studio", "Click \"Make the band\".", [] (const Context& c) { return c.hasBand(); }), "Band..."),
                    task ("Close the band window (click anywhere outside it) and listen.",
                          "tip:Play / Pause", "studio", "Play the song.", [] (const Context& c) { return c.studio().isPlaying(); }),
                    read ("A melody too: tick \"Melody player\" (Melody row) and choose Tenor Sax or Flute. It plays the melody in the Intro and short answers between your sung lines. To give it your melody, sing it, right-click the recording > \"Turn my singing into notes\"."),
                    read ("Good to know: \"Just my chords\" and Level \"Simple\" both leave out fills and runs, even when their boxes are ticked. \"Full band\" brings everything back. \"The song grows\" needs at least two verses and two choruses in the Sections lane."),
                    read ("\"Remove the band\" (in the same window) takes the band parts away again. Your own clips on the tracks are never removed."),
                } });

                mod.lessons.push_back ({ "4.3", "Drums by hand: the drum grid",
                    "Sometimes you want a particular beat. The drum grid lets you place every hit yourself.", 5, "practice:studio",
                {
                    task ("\"+ Track\" adds a track. Choose \"Drum Kit\" from the list (skip this if the song already has a Drums track).",
                          "+ Track", "studio", "Have a Drums track.", [] (const Context& c) { return c.hasTrackNamed ("Drums"); }),
                    task ("Double-click in an empty place on the Drums track: a one-bar clip is made and the drum grid opens below.",
                          {}, "studio", "Open the drum grid.", showing ("id:drums.groove")),
                    read ("Each row is a drum (kick, snare, hi-hat...), each column a step in the bar. Click a square to add a hit, click again to remove it.",
                          "id:drums.groove"),
                    read ("\"Groove\" (\"Start from a groove\" on a wide screen) fills the clip with a ready-made gospel or African groove. \"Add a fill\" puts a fill at the end, \"Repeat bar\" copies it on, "
                          "and \"Humanise\" makes it feel like a real drummer (Played by real drummers grooves are there too).", "Humanise"),
                    read ("\"Close\" closes the grid. Double-click a drum clip any time to open it again."),
                } });

                mod.lessons.push_back ({ "4.4", "Mute, solo and volume",
                    "While you work, you often want to hear one instrument alone, or silence one.", 3, "practice:studio",
                {
                    task ("Each track has small buttons at the left: M mutes it (silence), S solos it (only that track plays), R arms it for recording, A shows automation.",
                          "M", "studio", "Mute a track.", [] (const Context& c) { return c.anyTrackMuted(); }),
                    read ("The slider beside the buttons is the track's volume. The Mixer (top right) shows every track side by side with more controls.", "Mixer", "studio"),
                    task ("Muted tracks stay silent until you unmute them, so it is easy to forget.",
                          "M", "studio", "Unmute it again.", [] (const Context& c) { return ! c.anyTrackMuted(); }),
                    read ("Well done: you can now write a song, add chords and have a band play it. Next comes recording your own voice and instruments."),
                } });

                m.push_back (std::move (mod));
            }


            //==================================================================
            //  Module 5: Recording
            //==================================================================
            {
                Module mod { "5. Recording", "Record your voice, guitar and keyboard, keep the best takes, and fix single lines.", {} };

                mod.lessons.push_back ({ "5.1", "Get ready to record",
                    "A good recording starts before you press Record: the right track, the right input, and a healthy level.", 5, "practice:studio",
                {
                    read ("For singing you need a microphone and an audio interface (a sound card with a microphone input), and headphones, "
                          "so the band does not leak into the microphone. Choose the interface in Settings > Audio Setup first (lesson 1.2).", "id:btn.settings"),
                    read ("Only the laptop's own microphone for now? It works for ideas and practice: sit 20 to 30 cm from the laptop, switch off the fan and the air conditioner, "
                          "and close the windows. Wear earphones if you can: the microphone hears the speakers and records the band again (an echo). "
                          "After recording, right-click the recording: \"Remove the band that leaked in\", then \"Reduce background noise\", \"Normal\"."),
                    task ("Voices and guitars go on an audio track. \"+ Track\" and choose \"Audio track (vocals, guitar)\" at the bottom of the list.",
                          "+ Track", "studio", "Add an audio track.", [] (const Context& c) { return c.hasAudioTrack(); }),
                    task ("Right-click the new track's name and open \"Input\": choose the input your microphone is plugged into (for example \"Input 1\"). "
                          "\"Inputs as single channels\" is right for a voice or guitar.",
                          {}, "studio", "Choose an input for the audio track.", [] (const Context& c) { return c.audioTrackHasInput(); }),
                    task ("Click the track's R button to arm it (it turns red): the track is now ready to record and its meter shows your voice.",
                          {}, "studio", "Arm the audio track (R).", [] (const Context& c) { return c.audioTrackArmed(); }),
                    read ("Sing the loudest part of the song and watch the meter in the track header. Aim for about three quarters of the way up, never red: "
                          "turn the gain knob on your interface, not the fader in the app. "
                          "\"Monitoring\" in the same right-click menu chooses whether you hear yourself through the app; if your interface has direct monitoring, choose \"Off\"."),
                } });

                mod.lessons.push_back ({ "5.2", "Record a take",
                    "Each time you record over the same place, the app keeps it as a take, so you can sing it several times and keep the best.", 4, "practice:studio",
                {
                    read ("Turn the metronome on and choose a count-in (1 bar is good) so you know exactly when to start singing.", "id:studio.countin", "studio"),
                    task ("Put the playhead where you want to start (click in the ruler), then press Record (or the R key). You hear the count-in, then recording starts.",
                          "tip:Record", "studio", "Record a few lines.", [] (const Context& c) { return c.studio().isRecording() || c.recordingCount() > c.start.recordings; }),
                    task ("Stop when you have finished: the recording appears as a clip on the armed track.",
                          "tip:Stop", "studio", "Stop, and see your recording on the track.",
                          [] (const Context& c) { return ! c.studio().isRecording() && c.recordingCount() > c.start.recordings; }),
                    read ("Record again over the same place: it becomes Take 2. Right-click the clip and choose \"Takes\" to listen to each one, "
                          "and \"Keep this take, delete the others...\" when you have chosen."),
                    read ("To sing a chorus several times in a row, turn the loop on over the chorus and press Record: every pass becomes a take."),
                } });

                mod.lessons.push_back ({ "5.3", "Fix one line: punch-in",
                    "When one line is wrong, you do not need to sing the whole song again. Punch-in records only between two points.", 3, "practice:studio",
                {
                    read ("Set the loop range (\"Loop from bar\" and \"Loop length\") around the line to fix. The punch uses the same range.", "id:studio.loopstart", "studio"),
                    task ("\"Punch\" turns punch-in on.", "Punch", "studio", "Turn Punch on.", [] (const Context& c) { return c.studio().isPunchEnabled(); }),
                    read ("Start playing a few bars before the line and press Record: you hear yourself and the band, but only the punch range is recorded. "
                          "The rest of your take stays as it was. Turn Punch off when you have finished.", "Punch", "studio"),
                } });

                mod.lessons.push_back ({ "5.4", "Comp: the best of each take",
                    "Often take 1 has the best verse and take 3 the best chorus. Comping joins the best parts into one perfect performance.", 3, "practice:studio",
                {
                    read ("Record at least two takes in the same place (lesson 5.2)."),
                    task ("Right-click the recording and choose \"Comp takes (choose the best of each part)...\". The comp editor opens below the timeline with every take.",
                          {}, "studio", "Open the comp editor (needs two takes or more).", showing ("Make comp")),
                    read ("Drag across a take to choose that part of it, then the next part from another take. Listen, then \"Make comp\" joins your choices into one clip.",
                          "Make comp"),
                } });

                mod.lessons.push_back ({ "5.5", "Record your keyboard",
                    "Playing a part on your keyboard records notes, not sound, so you can fix any wrong note afterwards.", 4, "practice:studio",
                {
                    read ("Instrument tracks (Piano, Organ, Bass...) record what you play on your MIDI keyboard. Arm the Piano track with its R button."),
                    task ("Press Record, play a few bars with the band, then Stop.",
                          "tip:Record", "studio", "Record some notes on an instrument track.", [] (const Context& c) { return c.noteCount() > c.start.notes && ! c.studio().isRecording(); }),
                    task ("Double-click the new clip: the piano roll opens below. Each bar is a note: drag to move it, drag its end to make it longer, double-click to add one, and the Delete key removes the selected notes.",
                          {}, "studio", "Open the piano roll.", showing ("Fit to chords")),
                    read ("\"Check notes\" marks notes that clash with the Chord Track, and \"Fit to chords\" moves them onto chord notes. \"Close\" closes the piano roll.", "Check notes"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 6: Harmony and choir
            //==================================================================
            {
                Module mod { "6. Harmony and choir", "Turn one recorded voice into a choir, and choose every harmony note yourself if you want.", {} };

                mod.lessons.push_back ({ "6.1", "Make the harmonies",
                    "From your lead vocal and the Chord Track, the app sings alto, tenor and more, so you can hear the choir before you teach it.", 5, "practice:studio",
                {
                    read ("You need a recorded lead vocal (lesson 5.2) and chords on the Chord Track (lesson 3.3)."),
                    task ("Right-click the vocal recording and choose \"Harmony and choir stacks...\".",
                          {}, "studio", "Open the harmony window.", showing ("Make the harmonies")),
                    read ("Choose a ready-made choir (for example \"Full choir: alto, tenor and bass\" or \"Gospel trio\"), or tick the parts you want yourself.",
                          "Make the harmonies"),
                    task ("\"Make the harmonies\" sings each part on a new track under your vocal.",
                          "Make the harmonies", "studio", "Make the harmonies, then play the song.", [] (const Context& c) { return c.hasHarmony(); }),
                    read ("\"Send them to a Choir bus\" puts all the harmony tracks on one fader, so the whole choir gets louder or softer together. "
                          "\"Remove the harmony tracks\" takes them away again.", "Remove the harmony tracks"),
                } });

                mod.lessons.push_back ({ "6.2", "Choose the harmony notes yourself",
                    "The automatic notes follow the chords, but a choir director sometimes wants a different line. You can change any note.", 4, "practice:studio",
                {
                    read ("Open the harmony window again (right-click the vocal, \"Harmony and choir stacks...\"). The lower part shows each harmony's notes."),
                    read ("Click a note to choose it. The arrow buttons move it one step up or down; \"Chord note\" jumps to the next note of the chord. You can also drag it."),
                    read ("\"Automatic\" gives a note back to the app, and \"Reset all edits\" undoes every change. Press \"Make the harmonies\" again to hear your new lines."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 7: Editing and fixing
            //==================================================================
            {
                Module mod { "7. Editing and fixing", "Cut and move recordings, correct pitch and timing, and fix notes.", {} };

                mod.lessons.push_back ({ "7.1", "Cut, move and copy",
                    "Editing is like working with paper: cut out a piece, move it, copy the chorus to the end.", 4, "practice:studio",
                {
                    read ("Click a clip to select it. Drag it left or right to move it, or to another track. Drag its left or right edge to shorten it."),
                    task ("Put the playhead inside a clip, select the clip and press S (or right-click, \"Split at playhead\"): it becomes two clips.",
                          {}, "studio", "Split a clip.", [] (const Context& c) { return c.clipCount() > c.start.clips; }),
                    read ("Right-click a clip for Copy, Paste here, Duplicate, Rename and Delete. Ctrl+Z (Undo) takes back any mistake.", "Undo", "studio"),
                    read ("\"Clip gain, pitch and speed...\" in the same menu makes one clip louder or softer, without touching the rest of the track."),
                } });

                mod.lessons.push_back ({ "7.2", "Vocal tuning",
                    "Gentle pitch correction pulls slightly flat or sharp notes into tune, while keeping the voice natural.", 3, "practice:studio",
                {
                    task ("Right-click the vocal track's name and choose \"Vocal tuning (correct the pitch)...\".",
                          {}, "studio", "Turn vocal tuning on for a vocal track.", [] (const Context& c) { return c.hasVocalTuning(); }),
                    read ("It follows the song's key. Lower \"Strength\" for a more natural sound; full strength and a fast speed give the modern hard-tuned effect. "
                          "Listen with it on and off to compare."),
                } });

                mod.lessons.push_back ({ "7.3", "Timing correction",
                    "When a recorded part rushes or drags, timing correction lines it up with the beat.", 3, "practice:studio",
                {
                    task ("Right-click a recording and choose \"Timing correction (line up to the beat)...\".",
                          {}, "studio", "Correct the timing of a recording.", [] (const Context& c) { return c.hasTimingCorrection(); }),
                    read ("\"Strength\" chooses how much to correct: lower keeps the human feel, full is exactly on the beat. Press Apply and listen; the original is kept, so you can switch it off again."),
                } });

                mod.lessons.push_back ({ "7.4", "Fix notes in the piano roll",
                    "Any instrument part, played by you or by the band, can be changed note by note.", 3, "practice:studio",
                {
                    task ("Double-click a piano, bass or organ clip (a band part is fine) to open the piano roll.",
                          {}, "studio", "Open the piano roll.", showing ("Fit to chords")),
                    read ("\"Draw\" adds notes with a click, \"Select\" chooses and moves them (the Delete key removes the selected notes). \"Edit\" has quantise, transpose, velocity (how hard notes are played) and more.", "Draw"),
                    read ("\"Check notes\" marks notes that do not fit the chords; \"Fit to chords\" corrects them. \"Close\" when you have finished.", "Check notes"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 8: Mixing
            //==================================================================
            {
                Module mod { "8. Mixing", "Balance the instruments and voices, add effects, and compare with songs you love.", {} };

                mod.lessons.push_back ({ "8.1", "The mixer",
                    "Mixing is making every part heard: the voice clear on top, the band supporting it.", 4, "practice:studio",
                {
                    task ("\"Mixer\" shows every track side by side.", "Mixer", "studio", "Open the mixer.", showing ("+ Bus")),
                    openedBy (read ("Each strip has a fader (volume), a pan knob (left and right), M and S, and a meter. Start with every fader down a little, then bring up the lead voice first and build the band around it.",
                          "+ Bus"), "Mixer"),
                    openedBy (read ("A simple order that works: voice, then bass and drums together, then piano and organ, then guitar. Keep the master meter out of the red. "
                                    "While the mixer is open the same button says \"Tracks\": click it to go back to the timeline.", "Tracks", "studio"), "Mixer"),
                } });

                mod.lessons.push_back ({ "8.2", "Vocal chain and effects",
                    "A vocal chain (EQ, compressor, de-esser, reverb) makes a home recording sound polished in one click.", 3, "practice:studio",
                {
                    task ("Right-click the vocal track's name and open \"Vocal chain\". Choose one that matches the singer (for example \"Lead vocal: warm worship\", or \"Choir and backing vocals\").",
                          {}, "studio", "Put a vocal chain on a vocal track.", [] (const Context& c) { return c.hasVocalChain(); }),
                    read ("\"Effects\" in the same menu adds single effects (built-in, or your VST3 plugins) and opens their windows. "
                          "Every effect can be turned off for a moment to compare, and \"Remove the vocal chain\" takes the whole chain off."),
                } });

                mod.lessons.push_back ({ "8.3", "Buses and ducking",
                    "A bus groups several tracks on one fader, like all the choir voices. Ducking lets the music dip under a voice automatically.", 4, "practice:studio",
                {
                    openedBy (task ("In the mixer, \"+ Bus\" adds a group bus (choir, band, drums...).", "+ Bus", "studio", "Add a bus.", [] (const Context& c) { return c.busCount() > 0; }), "Mixer"),
                    read ("Right-click a track's name and choose \"Output\" to send it into the bus. The bus fader then moves all its tracks together."),
                    read ("\"Duck under another track\" (same menu) makes this track get quieter whenever another plays: the band under a spoken word, or the bass under the kick drum."),
                } });

                mod.lessons.push_back ({ "8.4", "Compare with a reference song",
                    "Comparing your mix with a professional song you love is the quickest way to hear what to change.", 3, "practice:studio",
                {
                    openedBy (task ("In the mixer, the master strip has \"Analyser\".", "Analyser", "studio", "Open the Analyser.",
                          [] (const Context& c) { return c.host.currentPanel().startsWith ("Analyser"); }), "Mixer"),
                    openedBy (read ("\"B: Reference\" loads a finished song; \"A: Your mix\" is yours. Switch between them while playing: the picture shows where your mix has too much or too little bass, middle or treble.",
                          "B: Reference"), "Mixer|Analyser"),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 9: Mastering and release
            //==================================================================
            {
                Module mod { "9. Mastering and release", "Give the song its final polish and loudness, export it, and prepare it for distributors.", {} };

                mod.lessons.push_back ({ "9.1", "Mastering",
                    "Mastering is the last polish on the whole song: even, clear and as loud as other songs, without distortion.", 4, "practice:studio",
                {
                    openedBy (task ("Open the mixer and click \"Mastering\" on the master strip.", "Mastering", "studio", "Open the Mastering page.",
                          [] (const Context& c) { return c.host.currentPanel().startsWith ("Mastering"); }), "Mixer"),
                    openedBy (task ("\"Mastering on\" switches it on for the whole song.", "Mastering on", {}, "Turn mastering on.", [] (const Context& c) { return c.masteringOn(); }), "Mixer|Mastering"),
                    openedBy (read ("\"Set loudness for the whole song\" listens through the whole song by itself (it takes a moment) and sets the level to match streaming services.", "Set loudness for the whole song"), "Mixer|Mastering"),
                    openedBy (read ("\"Compare: hear before\" lets you hear the song without mastering, to be sure it is better, not just louder.", "Compare: hear before"), "Mixer|Mastering"),
                } });

                mod.lessons.push_back ({ "9.2", "Export MP3 or WAV",
                    "Export makes a file you can send on WhatsApp, play in church, or give to a radio station.", 3, "practice:studio",
                {
                    task ("\"Export\" opens the export page.", "Export", "studio", "Open the Export page.",
                          [] (const Context& c) { return c.host.currentPanel().startsWith ("Export"); }),
                    openedBy (read ("\"The whole song (mix)\" makes one file. Choose MP3 for sharing or WAV for the best quality. "
                          "\"Each track on its own (stems)\" is for another studio or a mix engineer.", "The whole song (mix)"), "Export"),
                    openedBy (read ("Tick \"Ready to share\" for even loudness, then \"Export\". \"Open folder\" shows the file.", "Open folder"), "Export"),
                } });

                mod.lessons.push_back ({ "9.3", "Release package for distributors",
                    "DistroKid, TuneCore, Boomplay and Audiomack all ask for the same things. The release package puts them together and checks them.", 4, "practice:studio",
                {
                    openedBy (task ("On the Export page, \"Release package for distributors...\".", "Release package for distributors...", {}, "Open the release package.",
                          [] (const Context& c) { return c.host.currentPanel().startsWith ("Release package"); }), "Export"),
                    openedBy (read ("Fill in the details (artist name, songwriter, year, genre), the lyrics come from the Song Library, and \"Choose cover art...\" adds the picture (a square 3000 x 3000 picture is best).",
                          "Choose cover art..."), "Export|Release package for distributors..."),
                    openedBy (read ("\"Make the release package\" checks everything and makes a folder with the master, cover and details, ready to upload.", "Make the release package"), "Export|Release package for distributors..."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 10: Keeping your work safe
            //==================================================================
            {
                Module mod { "10. Keeping your work safe", "Go back to earlier versions, survive power cuts, and keep a backup.", {} };

                mod.lessons.push_back ({ "10.1", "Versions",
                    "Try bold ideas without fear: the app keeps copies of your song, and you can go back to any of them.", 3, "practice:studio",
                {
                    openedBy (task ("\"Versions\" beside the song title lists the copies.", "Versions", "studio", "Open Versions.",
                                    [] (const Context& c) { return c.host.currentPanel().startsWith ("Versions"); }), "Tracks"),
                    openedBy (task ("Before a big change, save your own version with a name you will recognise, such as \"Before the choir\".",
                          "Save a version now...", {}, "Save a version with a name.", [] (const Context& c) { return c.hasNamedVersion(); }), "Tracks|Versions"),
                    openedBy (read ("To go back, choose a version and \"Go back to this version\". The song as it is now is kept too, as \"Before going back\", so nothing is ever lost.",
                          "Go back to this version"), "Tracks|Versions"),
                } });

                mod.lessons.push_back ({ "10.2", "Power cuts and backups",
                    "Power cuts happen. The app is built so they cost you seconds, not songs.", 3, {},
                {
                    read ("The song is saved by itself every few seconds while you work, and a version is kept every 10 minutes. There is no Save button to forget."),
                    read ("If the power goes, start the app again: \"Welcome back\" offers to open the song. A recording that was cut off is rescued onto a track called \"Rescued recording\"."),
                    read ("Once a week, copy the folder Documents\\Gospel Production Studio to a flash drive or Google Drive. If the laptop is ever lost or broken, your songs are safe."),
                    read ("That is the end of Part 2: you can now make a whole song. Part 3 (modules 11 to 14) takes you to mastery: more tools, "
                          "two complete songs from start to release, the craft of arranging and mixing, and fixing problems yourself."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Part 3, Module 11: More tools
            //==================================================================
            {
                Module mod { "11. More tools", "The tools a master uses every day: progressions, African grooves, a real drummer's feel, automation, your own sounds, learning songs by ear, shaping the band, Psalmist, and three tools from FL Studio: piano roll helpers, patterns and the slicer, the gospel keys: electric piano and organ, the built-in bass, and the key change.", {} };

                mod.lessons.push_back ({ "11.1", "Progressions and Chords to notes",
                    "Chords on the Chord Track are the song's plan: they make no sound by themselves. Here you write a progression and make the keys and bass play it.", 5, "practice:studio",
                {
                    openedBy (read ("Remember: the Chord Track is a map, not an instrument. The band (\"Band...\"), \"Chords to notes...\" or your own playing turn it into sound. "
                          "If you insert a progression and hear nothing, this is why.", "id:chords.palette", "studio"), "id:chords.tab.palette"),
                    task ("\"Progressions\" lists gospel progressions by name (2-5-1, the 1-4 shout, the Sunday turnaround...). Choose one and listen with \"Hear\".",
                          "Progressions", "studio", "Open the Progressions tab.", showing ("Insert at playhead")),
                    openedBy (task ("Click in the ruler where the progression should start, then \"Insert at playhead\". The chords are in the key of the song.",
                          "Insert at playhead", "studio", "Insert a progression.", [] (const Context& c) { return c.chordCount() >= c.start.chords + 2; }), "Progressions"),
                    task ("\"Chords to notes...\" writes the chords as real notes: \"Keys and Bass\", \"Keys only\" or \"Bass only\". RH and LH (above it) choose the voicing. Use it OR the band, not both: it replaces the band's piano and bass.",
                          "Chords to notes...", "studio", "Turn the chords into notes, then press Play.", [] (const Context& c) { return c.noteCount() > c.start.notes; }),
                    read ("\"Anticipate (push early)\" plays each chord a little before the beat, the way gospel players push. "
                          "Changed the chords or the key? Run \"Chords to notes...\" (or \"Make the band\") again: the notes are only rewritten when you ask.", "Anticipate (push early)", "studio"),
                    read ("\"My Progressions\" keeps your own: select chords on the Chord Track, then \"Save selected chords\". Your favourite turnaround is then one click away in every song.", "My Progressions", "studio"),
                } });

                mod.lessons.push_back ({ "11.2", "Grooves from Cameroon and Africa",
                    "Makossa, bikutsi, njang, assiko, highlife: the app knows the rhythms of home, for the drums and for the whole band.", 5, "practice:studio",
                {
                    read ("First the time signature: most styles are 4/4, but bikutsi is 6/8 and njang 12/8. Choose it here before you choose the groove.", "id:studio.timesig", "studio"),
                    task ("Open the drum grid: double-click a clip on the Drums track (or an empty place on it).",
                          {}, "studio", "Open the drum grid.", showing ("id:drums.groove")),
                    task ("\"Groove\" lists the grooves in groups: Church, Cameroon (Makossa, Assiko, Bend skin, Mangambeu, Bikutsi, Njang), West Africa, Central Africa and Fills. Grooves for another time signature are under \"Other time signatures\".",
                          "id:drums.groove", "studio", "Fill the clip with an African groove.", [] (const Context& c) { return c.noteCount() > c.start.notes; }),
                    read ("In the same Groove menu, \"Show the African percussion rows\" adds congas, djembe, talking drum, shakers and bells to the grid. With the African Percussion pack downloaded (Sounds) they are real recordings.", "id:drums.groove"),
                    task ("The band plays these styles too. \"Band...\", then choose Makossa, Bikutsi, Assiko or Highlife as the Style.",
                          "Band...", "studio", "Open the band window.", showing ("Make the band")),
                    openedBy (read ("Each style shows its usual tempo: makossa sits around 110-125, a worship ballad 60-75. Make the band and listen: the bass, guitar and piano play the style's patterns, not just the drums.",
                          "id:band.style", "studio"), "Band..."),
                } });

                mod.lessons.push_back ({ "11.3", "A real drummer's feel",
                    "A grid of perfect hits sounds like a machine. Real drummers lean on some notes and play a little late or early.", 4, "practice:studio",
                {
                    task ("Open the drum grid again (double-click a drum clip).", {}, "studio", "Open the drum grid.", showing ("Humanise")),
                    read ("\"Humanise\" has three kinds of choice. \"A little, at random\" adds small changes. The \"feel\" choices (Gospel, Soul, Highlife, Afrobeat...) move each hit the way real drummers of that style play. \"Back to the grid\" undoes it.", "Humanise"),
                    read ("\"Groove\", then \"Played by real drummers\", has whole grooves played by real drummers, ready to use as they are."),
                    read ("Click a hit with the right mouse button to make it an Accent, Soft, or a Ghost note (very soft). A few ghost notes on the snare between the backbeats is the sound of a live gospel drummer."),
                    task ("Listen with the band: the difference is most clear on the hi-hat.", "tip:Play / Pause", "studio", "Play the song.", [] (const Context& c) { return c.studio().isPlaying(); }),
                } });

                mod.lessons.push_back ({ "11.4", "Automation: changes during the song",
                    "A song breathes: the organ swells into the chorus, the guitar drops out for a quiet verse, the song fades at the end. Automation does that for you.", 5, "practice:studio",
                {
                    task ("Press A on a track (the small button beside M, S and R): a line for its Volume appears under it.",
                          "A", "studio", "Show a track's automation line.", [] (const Context& c) { return c.hasAutomationLane(); }),
                    task ("Choose what to change (Volume, Pan, Reverb send, or an effect setting) and click on the line to add points. Drag a point to move it; right-click it to delete it.",
                          {}, "studio", "Add automation points.", [] (const Context& c) { return c.hasAutomation(); }),
                    read ("Or press \"Write\" (beside Punch) and move the track's fader while the song plays: your movements are written as automation. Press Write again to stop writing.", "Write", "studio"),
                    read ("Ideas: lift the organ 3 dB in each chorus, pull the band down under a spoken word, pan two guitars apart, and a slow fade at the end. Press A again to hide the line."),
                } });

                mod.lessons.push_back ({ "11.5", "More sounds: packs, your samples and plugins",
                    "The app's own sounds are only the start. Download real instruments, use your own recordings, or add VST3 plugins you own.", 4, {},
                {
                    task ("\"Sounds\" opens the Sound Library: real piano, drums, bass, guitars, African percussion and more, downloaded once (use Wi-Fi). A tick shows what you have.",
                          "id:btn.sounds", {}, "Open the Sound Library.", panelOpen ("Sound Library")),
                    read ("Your own sounds: choose the instrument \"My Sounds\" on a track, then drag WAV files onto its panel. A one-shot (a clap, a shout of \"Hallelujah\") goes on one key; a note from an instrument is spread over the keyboard."),
                    task ("\"Plugins\" finds the VST3 plugins on the computer (Kontakt, a synth, effects you bought). Press \"Scan for plugins\" once; they then appear in the instrument menu and in Effects.",
                          "id:btn.settings", {}, "Open Settings > Plugins.", panelOpen ("Plugins")),
                    read ("Plugins run inside the app; a heavy one can make the sound crackle on a small laptop. If that happens, see lesson 14.2."),
                } });

                mod.lessons.push_back ({ "11.6", "Learn a song by ear: chords and stems",
                    "To minister a song you heard, you need its chords, and often a version without the singer. The app finds both from the recording.", 5, "practice:studio",
                {
                    read ("Import the song onto a track: drag the MP3 from your folder onto a track, or right-click a track, \"Import audio file at the playhead...\". Put it at bar 1 and set the Tempo to the song's tempo."),
                    read ("Right-click the recording, \"Find the chords (put them on the Chord Track)...\". Read the list: \"not sure\" means check that chord by ear. Then \"Put them on the Chord Track\". Rich gospel chords come out simplified: add the 7ths and 9ths yourself."),
                    read ("Right-click the recording again, \"Split into stems (voice, drums, bass, other)...\". Four tracks appear: mute Voice to sing over it, or solo Bass to learn the bass line. It works without internet, so the parts are not perfectly clean."),
                    read ("Use this to learn and to practise. A song by someone else is theirs: ask permission before you record and release your own version of it."),
                } });

                mod.lessons.push_back ({ "11.7", "Shape the band: keep, remove, replace",
                    "The band is your session musicians. You decide how much each one plays, with what sound, and where they rest.", 6, "practice:studio",
                {
                    task ("Open \"Band...\". Each player has its own row: the track it plays on, how much it plays, and its sound.",
                          "Band...", "studio", "Open the band window.", showing ("Just my chords")),
                    openedBy (read ("\"Plays\": Simple holds your chords (no runs or fills), Normal is the style as it is, Busy adds notes (bass octaves, piano and guitar on every eighth, more hi-hat). For example: simple piano under a busy bass.",
                          "id:band.level.0", "studio"), "Band..."),
                    openedBy (read ("\"Sound\" changes the instrument but keeps the notes: Grand or Upright piano, finger or pick bass, electric or nylon guitar. \"Just my chords\" switches off every run, fill and answer in one click.",
                          "Just my chords", "studio"), "Band..."),
                    openedBy (read ("\"Who plays where...\" chooses the players for each section. Example: Verse 1 with only piano and bass, the drums coming in at the chorus. A gentle start makes the chorus feel big.",
                          "id:band.where", "studio"), "Band..."),
                    openedBy (task ("Leave \"Keep the band parts I have edited\" on: a part you changed by hand is never replaced. Choose your settings and press \"Make the band\".",
                          "Make the band", "studio", "Make the band.", [] (const Context& c) { return c.hasBand(); }), "Band..."),
                    read ("Right-click any band clip for quick changes to that one player: play it simpler, normally or busier, change its sound, play it again, or remove it. The other players are not touched."),
                    read ("The guitar alone (Band..., only Guitar ticked): it picks like a worship guitarist, a bass note on each chord and the strings ringing over each other. Try it on an Intro in Worship ballad."),
                    read ("Just your chords on one instrument, no band: right-click the track > Play the Chord Track > Worship picking (or Held chords, Soft strum, Flowing piano, Bass roots). It keeps the track's sound and follows your chord changes."),
                } });

                mod.lessons.push_back ({ "11.8", "Psalmist: songs from your phone",
                    "Songs are often born on the phone in Psalmist. The Psalmist button brings them into the Studio, and sends your finished mix back.", 4, "practice:library",
                {
                    read ("In Psalmist on the phone: Backup, \"Save full backup\". Send the .zip to the laptop (WhatsApp, email, cable or Google Drive)."),
                    task ("\"Psalmist\" (beside + New Song) has \"Import songs from Psalmist...\". Pick the file, tick the songs, Import. Words, key, tempo, scripture and story come across.",
                          "id:btn.psalmist", "library", "Open the Psalmist menu (then close it, or import a backup if you have one).", [] (const Context&) { return true; }),
                    read ("The first time you open an imported song in the Studio, the chords from the Chord Chart or Melody Writer go onto the Chord Track and the melody onto a \"Melody\" track. Phone recordings Windows cannot play are kept in the song's folder, under \"From Psalmist\"."),
                    read ("\"Send ... to Psalmist\" makes a .zip in Documents\\Gospel Production Studio\\To Psalmist, with your mix if you like. On the phone: Backup, Restore, pick it, and choose \"Add what's missing\". Never \"Replace\": it would remove the phone's other songs."),
                } });

                mod.lessons.push_back ({ "11.9", "Piano roll helpers: chords, strum, arpeggio",
                    "Tools from FL Studio's piano roll: draw a whole chord with one click, never hit a wrong note, strum like a guitarist, and turn chords into arpeggios.", 5, "practice:studio",
                {
                    read ("Open a MIDI clip in the piano roll (double-click it). Its \"Edit\" menu now starts with \"Chords and arpeggios\".", "Edit", "studio"),
                    read ("\"Draw (B) makes\": one note, a chord of the key (3 notes), a 7th chord of the key (4 notes), or the Chord Track's chord at that place. Choose one, then each click of the Draw tool puts down the whole chord.", "Edit", "studio"),
                    read ("\"Stay in the key\": a note you draw always lands on a note of the song's key. \"Show other tracks' notes faintly\" shows the piano, bass and the rest behind your notes, so your part fits with them."),
                    read ("Select a chord (or nothing, for every chord in the clip), then \"Strum\": down or up, quick like a guitar or slow like a harp. The notes start one after another."),
                    read ("\"Arpeggiate\" plays each chord one note at a time: up, down, or up and down, in 8ths, 16ths or triplets. A gentle 8th-note arpeggio on a held chord is a classic worship piano intro."),
                } });

                mod.lessons.push_back ({ "11.10", "Patterns: make it once, use it everywhere",
                    "A groove or a riff often repeats through the song. A pattern keeps all its copies the same, so one change fixes them all.", 4, "practice:studio",
                {
                    read ("Right-click a MIDI clip (a drum groove, a bass riff), then \"Pattern\", \"Make it a pattern\". Its name becomes \"Pattern 1\"."),
                    read ("\"Repeat it\" 2, 4 or 8 times, or to the end of the song: the copies are placed one after another. Duplicating a pattern (Ctrl+D) also makes a linked copy."),
                    read ("Now open any copy and change a note: every copy changes the same way. That is the strength of patterns: fix the groove once."),
                    read ("One copy should be different (a fill in the last bar)? Right-click it, \"Pattern\", \"Make this copy unique\". It is then on its own."),
                } });

                mod.lessons.push_back ({ "11.11", "The slicer: chop a recording onto the keys",
                    "From FL Studio's Slicex: a drum loop, a choir \"Amen\", a shout or a vocal phrase cut into pieces that you play from the keyboard.", 4, "practice:studio",
                {
                    read ("Right-click an audio clip (a recording or an imported loop), then \"Slice it onto the keys\": where the hits are (drums, claps, words), every beat, every half beat, or every bar."),
                    read ("A new track \"Slices: ...\" appears. Each piece is on its own key from C3 up, played by My Sounds. Its clip plays the pieces in order, so at first it sounds the same as the recording, which is muted."),
                    read ("Open the slices clip in the piano roll and move the notes: repeat the \"Amen\", swap two drum hits, make a stutter. Or play the pieces live from your keyboard (arm the track with R)."),
                    read ("Slicing works on a recording at its own speed. If a loop follows the song's tempo, right-click it, Loop, and stop that first."),
                } });

                mod.lessons.push_back ({ "11.12", "The gospel keys: electric piano and organ",
                    "The Rhodes and the organ are the heart of gospel. Both are built into the app, made from the way the real instruments work, so they need no download.", 5, "practice:studio",
                {
                    read ("Click the instrument line under a track's name (for example under Piano) and choose \"Electric Piano (Rhodes)\". Play softly: round and bell-like. Play hard: it growls (the bark)."),
                    read ("Presets: Classic Suitcase, Gospel Ballad, Neo-Soul, Bright Bark, Worship Shimmer, Mellow, Old-School Funk. Then shape it: Tone, Bell (the ding), Bark, Tremolo speed and depth (the sound moving left and right), Amp drive and Ring length. The sustain pedal works."),
                    read ("The band can use it too: \"Band...\", Piano row, Sound: \"Electric Piano (Rhodes)\". A Rhodes under a worship ballad or neo-soul praise is a classic sound.", "Band...", "studio"),
                    read ("The Gospel Organ has nine drawbars: pull them out (drag down) to add each sound. \"88 8000 000\" is the classic gospel registration; all out is the praise-break shout. Percussion adds the ping on the first note of a phrase."),
                    read ("Leslie: Slow for ballads and worship, Fast for the shout and the climax. Switch from slow to fast just before a big moment: the horn speeds up in a second, the drum takes a few seconds. Your keyboard's mod wheel switches it too. Drive adds the growl of the tube amplifier."),
                } });

                mod.lessons.push_back ({ "11.13", "The built-in bass",
                    "The bass holds the song together. The app's own Electric Bass is built from the way a real string vibrates, so it needs no download and answers to how you play.", 5, "practice:studio",
                {
                    read ("Click the instrument line under the Bass track's name and choose \"Electric Bass (built-in)\". Play softly: round and warm. Play hard: louder, with a brighter attack."),
                    read ("Presets: Gospel Finger, Old-School (flatwound), Bridge Growl, Pick, Slap (praise break), Muted Thump, Modern Gospel Sub, and Makossa / Highlife for our own grooves."),
                    read ("Shape it: Pickup (neck is deep and round, bridge is tight), Pluck (fingers or a pick), Slap, Mute (a palm on the strings for short thumpy notes), Sub (extra low end: check it on headphones), Amp drive, Punch (keeps every note even) and Ring length."),
                    read ("Slides: move your keyboard's pitch wheel while a note is held; the note bends up to two semitones, like a bassist sliding into a note."),
                    read ("The band uses it whenever the finger bass pack is not downloaded. To choose it yourself: \"Band...\", Bass row, Sound: \"Electric Bass (built-in)\".", "Band...", "studio"),
                } });

                mod.lessons.push_back ({ "11.14", "Key change: lift the last chorus",
                    "Moving the last chorus up a step is one of the strongest moments in gospel: the same song, suddenly brighter and higher. The app does it in two clicks.", 5, "practice:studio",
                {
                    read ("Right-click the section where the new key starts (in the Sections lane, for example the last Chorus), then \"Key change from here\". Choose \"Up a half step\" or \"Up a whole step\": the menu shows which key you will be in."),
                    read ("From there the chords keep their numbers (1, 4, 5...) and sound in the new key. A gold \"Key\" tag on the ruler shows where the key changes, and the chord palette follows the key under the playhead."),
                    read ("Your piano, bass, organ and guitar notes after that point move to the new key by themselves; drums stay as they are. \"Make the band\" again also plays each part of the song in its own key."),
                    read ("Recordings (voices, guitar) cannot change key: record them after setting the key change, or sing those lines again. Plan the key change before you record."),
                    read ("A good lift: the bar before the change, put the 5 chord of the NEW key (a chord's right-click menu has \"Key change from here\" too). To undo, right-click there again and \"Remove the key change here\", or press Undo."),
                } });

                mod.lessons.push_back ({ "11.15", "Real rooms: the room reverb",
                    "Reverb is the room your song lives in. A real church makes a voice sound warm and big; a cheap reverb makes it sound metallic. The app now builds real rooms: a plate, a studio, a chapel, a church, a concert hall and a cathedral.", 6, "practice:studio",
                {
                    read ("Open the Mixer. Each track has a Reverb send: turn it up on the voice and the piano, keep it low on the bass and the kick (they get muddy in a big room)."),
                    read ("The \"Reverb (shared)\" track holds the Room reverb. Double-click it. Start with the preset \"Church (warm, clear words)\"."),
                    read ("Length: if the words blur into each other, make it shorter. Pre-delay 20 to 40 ms keeps the voice in front of the room. Low cut at 150 Hz or more stops the room from booming."),
                    read ("Tone: darker for a soft ballad, brighter for a praise song. Width 0 puts the room in the middle; 1 spreads it wide."),
                    read ("A real room: \"Load a room recording...\" takes a WAV impulse response, the recorded answer of a real church or hall to one click. Free ones exist online (for example the OpenAIR library). \"Built-in room\" goes back."),
                    read ("Listen: play the chorus with the send at 0, then turn it up slowly until you just hear the room, then a little less. Too much reverb is the most common beginner mistake."),
                } });

                mod.lessons.push_back ({ "11.16", "SFZ instruments: free pianos, strings and orchestras",
                    "Musicians around the world share sampled instruments in the SFZ format: real pianos, strings, brass, whole orchestras, many of them free. The app plays them on any track.", 8, "practice:studio",
                {
                    read ("On a track, right-click the name > Change instrument > \"Free SFZ instruments to download...\". Next to Splendid Grand Piano (77 MB, light enough for any laptop) press \"Download and install\"."),
                    read ("The button counts the megabytes. When it is done the piano is unpacked on this computer and put on your track by itself."),
                    read ("Instruments from elsewhere: download, unzip ALL of it into a folder that will stay, then Change instrument > \"Load an SFZ instrument...\" and choose the .sfz file."),
                    read ("Play softly and hard: good SFZ pianos have several recordings for each loudness. Volume, Tone, Release and Touch in the Instrument window work as for the built-in pianos."),
                    read ("Next time it is in the list under \"SFZ instruments (your downloads)\". For a ballad, the Orchestral Strings (VSCO 2) pack in Sounds gives held strings (lesson 11.32)."),
                    read ("Trumpets, horns, strings and choir: in the same list, \"Orchestra: brass, strings, choir, flutes\" (1.3 GB once). After it installs, choose Trumpets, Brass Section (stabs), String Section, Choir (aahs)... on any track. Play harder for brighter brass. The same download has Flute, Flutes, Clarinet, Oboe and a church pipe organ."),
                    read ("Saxophones: \"Saxophones (MTG)\" in the same list (110 MB): Tenor, Alto, Soprano, Baritone. A pad needs no download: Change instrument > Worship Pad, and hold whole chords."),
                    read ("Licences: CC0 and public domain need nothing; CC BY means you name the creator in your song notes when you publish."),
                } });

                mod.lessons.push_back ({ "11.18", "The phone remote: record from the microphone stand",
                    "When you sing, the laptop is often far away. Your phone becomes the remote: play, record, markers, and the chords and lyrics in big letters.", 6, "practice:studio",
                {
                    read ("Click \"Remote\" at the top, then \"Turn the phone remote on\". A QR code appears."),
                    read ("Put the phone on the same Wi-Fi as the laptop (or turn on the laptop's hotspot), open the camera, point it at the code and tap the link. The first time, Windows asks to allow the app on the network: choose Allow."),
                    read ("On the phone, open Record: tap the track to record on (for your voice, an audio track such as Lead Vocal), then the big Record button. Stop when the take is done."),
                    read ("While you sing, tap \"Marker\" at a line you want to sing again. Red flags appear on the laptop's ruler; tap one in the phone's list to go back there."),
                    read ("Lyrics shows the words of the section you are in, with the chord now and the next chord. A+ makes the words bigger."),
                    read ("Mixer: drag a fader to turn the band down, the knob to pan, M and S to mute and solo; the click volume is at the bottom. Turn the phone sideways to see every track."),
                    read ("Record: the microphone meter says Too quiet, Good level or Too loud. Aim for Good level before you record. Each marker has \"Record from here\" to sing a line again."),
                } });

                mod.lessons.push_back ({ "11.36", "The Studio Remote as an app on your phone",
                    "Install the phone remote with its own icon and window, already paired, one tap away.", 5, "practice:studio",
                {
                    read ("On the laptop click Remote, turn it on, then \"Install on the phone...\". Note the address it shows (for example http://192.168.43.120:8765)."),
                    read ("On the phone, in Chrome, open chrome://flags and search \"Insecure origins treated as secure\". Type that address exactly, choose Enabled, tap Relaunch."),
                    read ("Open the address (or scan the code) and pair with the 4-digit code. On Songs tap \"Install the app\" (or Chrome's menu, Install app)."),
                    read ("Open Studio Remote from the home screen: its own window, already paired. Play, Record, sections, mixer and the words work."),
                    read ("If the laptop is off, the app says \"The Studio is not reachable\". Start the Studio and its remote, then Try again."),
                    read ("If the Remote window says the address changed, do the Chrome step again with the new address and reinstall the app."),
                } });

                mod.lessons.push_back ({ "11.35", "Psalmist's Studio remote: everything over Wi-Fi",
                    "Psalmist controls the Studio, sends it your songs and receives the finished ones, with no cable and no WhatsApp.", 6, "practice:studio",
                {
                    read ("On the laptop click Remote (top right) and turn the remote on. A QR code and a 4-digit code appear."),
                    read ("In Psalmist: More, Studio remote. Scan the code (or type the address and the code). When Chrome asks to reach devices on your network, press Allow."),
                    read ("Psalmist says \"Connected\". Press Play in Psalmist: the Studio plays. Sections, faders, Record and the words work too."),
                    read ("If Chrome does not let Psalmist in, Psalmist opens the Studio's own phone page instead, already paired and on Songs. Everything works there; \"< Psalmist\" at the top takes you back."),
                    read ("In Psalmist: Studio remote, Songs, \"Choose songs to send\". On the laptop the import window opens with those songs."),
                    read ("In the Studio: Export, \"Send to Psalmist...\", tick \"Send to Psalmist over Wi-Fi too\" and make the file."),
                    read ("In Psalmist: Studio remote, Songs, Receive. The finished song arrives with its tracks to rehearse with and its release details."),
                } });

                mod.lessons.push_back ({ "11.34", "Psalmist and the Studio: from your phone and back",
                    "Your song comes from Psalmist with its recording and chords timed to it; the finished song goes back with its tracks to rehearse with.", 7, "practice:library",
                {
                    read ("On the phone, in Psalmist, choose the song and \"Send to Studio\". Psalmist saves a file."),
                    read ("Still on the phone, open the Studio remote (scan the code under Remote on the laptop), go to Songs, tap \"Send from Psalmist\" and choose that file. The import window opens on the laptop."),
                    read ("Choose \"Chords from Psalmist's Key & Chords reading\" and Import. Open the song in the Studio: your recording, the chords in time with it, a marker for each part."),
                    read ("Make it yours: change the key, the tempo, the chords; add a key change for the last chorus; make the band; record; mix and master."),
                    read ("Export, \"Send to Psalmist...\": tick Backing track and your choir parts, then \"Make the file for Psalmist\"."),
                    read ("On the phone: Remote, Songs, \"Get the finished song\", then restore it in Psalmist. The song shows your final chords, and \"Tracks to rehearse with\" plays in Stage mode."),
                } });

                mod.lessons.push_back ({ "11.33", "The synthesizer: modern sounds for your songs",
                    "Synth pads, plucks, synth bass, the amapiano log drum and the bright DX7 and M1 pianos, all built in.", 6, "practice:studio",
                {
                    read ("+ Track > \"Bright Electric Piano (DX7 style)\". Play a soft chord, then a hard one: harder is brighter, with a glassy ding. This is the electric piano of countless gospel ballads."),
                    read ("Double-click the track name to open its window. In Sound, try \"Bright Piano (M1 style)\": a cutting piano that sits on top of a busy praise band."),
                    read ("+ Track > \"Synthesizer: plucks and arps\". Play short notes on the Worship Pluck: the echo answers in time with your song. Turn Echo up or down."),
                    read ("Under a worship chorus, choose Sound > Pads > Supersaw Praise Pad and hold the chords. Lower Brightness until it sits behind the piano."),
                    read ("For amapiano: Band... > style Amapiano worship, Bass row > Sound: Log Drum (amapiano) and 808. Make the band: the bass line is the sliding log drum."),
                    read ("Bass and lead sounds play one note at a time: overlap two notes and the second glides from the first. Glide sets how slowly."),
                } });

                mod.lessons.push_back ({ "11.32", "Real strings under your worship",
                    "Recorded string sections that hold a chord as long as the song needs, with a slow swell for ballads.", 5, "practice:studio",
                {
                    read ("Click Sounds, find \"Orchestral Strings (VSCO 2)\" and press Download. It is downloaded once."),
                    read ("Open your song, press Band..., and in the Organ row's Sound box choose \"Strings: slow swell (VSCO 2)\". Press Make the band and play the chorus: the strings rise in under the piano."),
                    read ("Hold one chord for two bars: the strings keep sounding, they do not stop when the recording ends."),
                    read ("Want them on their own track? + Track > Orchestra > String Section (VSCO 2). Play low notes (cellos and basses) with your left hand and the melody high (violins) with your right."),
                    read ("Keep them felt, not heard: turn the Strings track down until you only miss them when you mute them."),
                } });

                mod.lessons.push_back ({ "11.31", "More band styles: choose the feel of your song",
                    "The band now plays modern worship, neo-soul, gospel funk, reggae, two-step, South African, amapiano, zouk and three styles in 3/4.", 5, "practice:studio",
                {
                    read ("Open your song and press Band.... The first time, the style suits your tempo: at 65 BPM, Worship ballad."),
                    read ("Try \"Worship build (toms)\" for a slow song that grows: the floor tom pulses, the piano plays on each beat in the chorus. Press Make the band and play the chorus."),
                    read ("Now try \"Neo-soul gospel\" at 70-90 BPM: lazy 16ths and ghost notes. Hear how the same chords feel completely different."),
                    read ("A hymn in 3 (Amazing Grace)? Set the Time signature to 3/4 first. Then choose \"Gospel waltz (3/4)\" or \"3/4 hymn\": bass on one, piano on two and three."),
                    read ("Not sure? Read the line under the Style box: it tells you the feel and the tempo each style is written for."),
                } });

                mod.lessons.push_back ({ "11.30", "Mixing tools: EQ, compression, tape, punch, width",
                    "The five tools engineers use on almost every mix, each with a starting point to learn from.", 7, "practice:studio",
                {
                    read ("Drums: add Punch (\"Drums: more attack\"), then a Classic compressor (\"Drums: parallel (big but natural)\"). Switch each Off and On: the drums get bigger without getting flat."),
                    read ("Bass: add a Channel EQ (\"Bass guitar: clear\") and Tape warmth (\"Bass: round\"). The bass is heard on small speakers too."),
                    read ("Keys and guitars: Channel EQ \"Make room for the vocal\" leaves a gap around 2.5 kHz where the words live. Your voice comes forward without turning it up."),
                    read ("Pads and choir: Stereo width \"Wider keys and pads\". Then set it to 0 % for a moment: if the mix still sounds good in mono, it is a good mix."),
                    read ("The whole band on a bus (a folder or group): Classic compressor \"Band or group: glue\": 1-3 dB on the bar is enough."),
                } });

                mod.lessons.push_back ({ "11.29", "Flex Time: move a late note without playing it again",
                    "A recording is good except one chord or one word that came late. Move just that note.", 5, "practice:studio",
                {
                    read ("Right-click your recording > \"Flex Time (move notes and words)...\". A marker sits at the start of every note."),
                    read ("Play the song (Space) and watch the gold playhead. Find the note that is late."),
                    read ("Drag its marker to the left until it sits on the grid line. Only that note moves; the others stay as you played them. Play again to hear it."),
                    read ("A whole bar a bit loose? Drag a box around its markers, set \"How much\" to 70 % and press \"Line up selected\": tighter, but still you."),
                    read ("Changed your mind? Undo, or \"Back as played\". Close the window: your changes stay."),
                } });

                mod.lessons.push_back ({ "11.28", "Clear words: level rider, echo and better harmonies",
                    "The last tools for a professional vocal: every word at one level, an echo that waits for the gaps, and harmonies that stay in the key.", 6, "practice:studio",
                {
                    read ("Choose a vocal chain again on your vocal track: it now has a Vocal level rider before the compressor. Play the song and open the rider: the bar goes green when it lifts a soft word, orange when it calms a strong one."),
                    read ("Turn the reverb and Delay sends of the voice up a little (the Mixer). The shared Delay is now a Vocal echo: open it on the Delay track and try \"Worship ballad: dotted 1/8, soft\". Notice the echoes wait for the gaps between your lines (Ducking)."),
                    read ("Harmonies: right-click your recording > Harmony and choir stacks. Choose \"Gospel trio: third above and third below\" with 1 singer and make them. Listen to a fast run: the harmony follows every step in the key, and the words are as clear as yours."),
                    read ("Before you record: arm the track and sing your loudest line. If a red bar says \"Too loud\", turn the gain down on the microphone or sound card until it stays away."),
                } });

                mod.lessons.push_back ({ "11.27", "Fix the notes: the pitch editor",
                    "Every note you sang on a grid. Correct the ones that are out of tune, keep the rest exactly as you sang them.", 7, "practice:studio",
                {
                    read ("Right-click your vocal recording > \"Fix the notes (pitch editor)...\". Wait a moment while the whole recording is studied."),
                    read ("Each bar is one sung note; the white line is your voice. A bar between two rows is out of tune; the small number on it says by how many cents."),
                    read ("Play the song (Space). When you hear a wrong note, double-click its bar: it moves to the nearest note of the key. Play again to hear it."),
                    read ("Drag a bar up or down to choose the note yourself. Hold Alt while dragging for small steps (a few cents)."),
                    read ("A shaky long note: select it and move \"Straighten\" to about 40 %. Too much sounds robotic; keep some life in it."),
                    read ("For the whole song: set \"How much\" to 70 % and press \"Correct all to the key\". Keep \"Blue notes are OK\" ticked for gospel runs. Undo takes back your last change."),
                } });

                mod.lessons.push_back ({ "11.26", "Overdub: build a beat one sound at a time",
                    "Like FL Studio and Ableton: the loop keeps going round and every pass is added on top of the last.", 5, "practice:studio",
                {
                    read ("Set Loop from bar to 1 and Loop length to 2 bars. Press R on the Drums track."),
                    read ("Turn on \"Overdub\" (next to Loop length). Choose \"To 1/16 notes\" in \"Line up each layer\" so your hits land on the grid."),
                    read ("Press Record. After the count-in, play only the kick (the lowest pads or keys) on beats 1 and 3. Keep the loop going."),
                    read ("Next time round you hear your kick: add the snare on 2 and 4. Then the hi-hats on every eighth note. The display shows LAYER 1, 2, 3."),
                    read ("Press Stop. Did one layer go wrong? Press Undo once: only the last layer comes off. Record again to play it again."),
                    read ("Do the same on a keyboard track: the chords first, then a bass line, then a little melody on top."),
                } });

                mod.lessons.push_back ({ "11.25", "A professional vocal sound: EQ, two-stage compression, de-esser",
                    "The new vocal tools do what an engineer does to a voice. Put them on your recording and learn what each control changes.", 6, "practice:studio",
                {
                    read ("Right-click your vocal track's name > Vocal chain. Choose \"Lead vocal: warm worship\" for a ballad like Here I Am to Worship, or \"Recorded on a laptop microphone\" if you sang into the laptop."),
                    read ("Open the Vocal EQ (click its name in the track's effects). The gold curve shows the sound: the drop on the left is the Low cut (no rumble), the dip is Mud, the rise is Presence, the shelf on the right is Air. Play and move Presence up and down to hear your words come forward and go back."),
                    read ("Open the Vocal compressor. Sing or play the song and watch the two bars: \"Catching peaks\" moves only on your loudest notes; \"Smoothing\" works gently all the time. A few dB on each is right."),
                    read ("Turn Smoothing up to 8, then down to 2: your soft lines come forward or fall back, and the loud ones stay in place. Turn Warmth up to hear the voice get fuller and rounder; stop before it sounds rough."),
                    read ("Open the De-esser and watch \"Turning the S down\": it moves on the S, SH and T sounds, not on your bright high notes."),
                    read ("Compare: switch each effect Off and On while the song plays. Keep the settings you prefer; Undo takes back any change."),
                } });

                mod.lessons.push_back ({ "11.24", "Your own playing: make it flow, and a band around it",
                    "Play the song on your MIDI keyboard, make it sound like a pianist with a pedal, then let the band join you.", 5, "practice:studio",
                {
                    read ("Record the chords of the verse on the Grand Piano track (R, then Record). When you stop, the app asks \"Make your playing flow?\": choose \"Pedal and connect\"."),
                    read ("Listen: the chords now join smoothly, like a pianist holding the sustain pedal, and the last chord rings out. Right-click the recording to add or remove the pedal, or connect the notes, any time."),
                    read ("Then it asks \"Find the chords you played?\": yes. Your chords appear on the Chord Track and in the palette. Correct any wrong one by clicking it."),
                    read ("Press Band...: keep \"Leave out what I played myself\" ticked and press Make the band. The bass, drums, organ and the rest play around your piano instead of doubling it."),
                    read ("More room: press Hide on the chord palette (or the Palette button on the Chords row). The tracks get the whole width."),
                } });

                mod.lessons.push_back ({ "11.23", "Duplicate tracks and work faster with the keys",
                    "Try a second piano part with the same sound, give the strings the organ's effects, and move clips without the mouse.", 3, "practice:studio",
                {
                    read ("Right-click the piano track's name > \"Duplicate this track, empty\". A \"Piano (copy)\" appears below with the same sound and effects: record a second part on it."),
                    read ("\"Duplicate this track (with its notes and recordings)\" copies the part too: change a few notes on the copy and compare the two with M and S."),
                    read ("Right-click a track > \"Copy its sound and effects\", then right-click another > \"Paste the sound and effects of ...\". The second track keeps its notes but sounds like the first."),
                    read ("Keys: select a clip and press the right arrow: it moves one grid step (Shift + arrow: one bar). Up and down arrows choose the track above or below. Home and End go to the start and end of the song. Ctrl+X cuts."),
                } });

                mod.lessons.push_back ({ "11.22", "Dynamics: softer verses, bigger choruses",
                    "A song breathes: quieter in the verse, lifting in the chorus. Set it per section, and move several clips at once.", 4, "practice:studio",
                {
                    read ("Right-click Verse 1's label > \"Levels in this section...\". Pull the strings to the left (softer) and leave the piano at normal. Far left is silent. Play: the strings are softer only in that verse."),
                    read ("For one track in every section: right-click its name > \"Levels per section...\". For example strings soft in the verses, louder in the choruses, silent in the bridge."),
                    read ("The band too: right-click a section > \"The band in this section\" > Soft, Full, or Stops (you sing alone there). Press Make the band again to hear it."),
                    read ("The fader in the Mixer still sets each track for the whole song; the section levels go up or down from there, and they move and copy with their sections."),
                    read ("Several clips: Ctrl+click them (or Shift+drag a box), then drag one and they all move; Delete, Ctrl+C, Ctrl+V and Ctrl+D work on all of them. Ctrl+A selects every clip."),
                } });

                mod.lessons.push_back ({ "11.21", "Copy a verse, paste a chorus: working on bars",
                    "Build Verse 2 and Chorus 2 in seconds instead of entering everything again.", 4, "practice:studio",
                {
                    read ("The Sections and Chords rows now stay at the top while you scroll down through the tracks, so you always see where you are in the song."),
                    read ("Copy a whole section: right-click its label (Verse 1) > \"Copy this section to the end of the song\". The chords, the band, your notes, recordings and volume moves all come. Do the same with Chorus 1 and you have Verse, Chorus, Verse, Chorus."),
                    read ("Or put it in a particular place: \"Copy this section after...\" > Chorus 1."),
                    read ("Any bars: drag across the bar numbers (or an empty part of the tracks) to select them, shown in gold. Ctrl+C copies, Ctrl+V pastes at the playhead and moves the rest later, Ctrl+D duplicates, Delete empties them. Right-click inside the gold for more, like deleting the bars or pasting over others. Esc lets go."),
                    read ("Only the chords: right-click a section > \"Copy the chords only\", then right-click another section > \"Paste the copied chords here\"."),
                } });

                mod.lessons.push_back ({ "11.20", "Tempo changes, folders, MIDI files and problem reports",
                    "Four tools of a professional studio: a song that speeds up or slows down, tidy folders of tracks, MIDI files to and from other musicians, and a report when something goes wrong.", 6, "practice:studio",
                {
                    read ("Tempo part-way: right-click the bar numbers at the bar where it changes > \"Change the tempo from bar N...\". Type the new tempo; choose \"All at once\" (a last chorus that lifts) or \"Gradually over 4 bars\" (slowing down at the end). A blue tag shows it on the ruler: click it to change or remove it."),
                    read ("Time signature part-way: the same menu > \"Change the time signature from bar N...\". For a single 2/4 bar, choose 2/4 and \"For 1 bar, then back\". The band plays the right number of beats in each bar."),
                    read ("Folders: \"+ Track\" > \"Folder\", tick Alto, Tenor and Soprano, name it Choir. Click the folder line to shut it: one thin line shows where the choir sings, and the screen has room for the band. M and S on the folder mute or solo all of them."),
                    read ("MIDI files: \"+ Track\" > \"Import a MIDI file\" brings a .mid from another musician in as tracks, each with a sound you can change, and its tempo and sections if you like. Export page > \"MIDI file...\" saves your song's notes, the band and the chords for another studio or a notation program."),
                    read ("If the app ever closes by itself: open it again, your song comes back. If it says it closed because of an error, press \"Show the problem report\" > \"Copy the report\" and send it to whoever helps you with the app. After a freeze, Help > \"Report a problem...\" does the same."),
                } });

                mod.lessons.push_back ({ "11.19", "Move around the song smoothly",
                    "On a laptop touchpad, a light touch should move the song a little, not throw you to the other end.", 3, "practice:studio",
                {
                    read ("Up and down through the tracks: two fingers on the touchpad (or the mouse wheel) over the tracks or the track names. Each small movement glides a short way."),
                    read ("Left and right through the song: the same movement over the bar numbers at the top, or hold Shift. Ctrl + wheel zooms in and out around the mouse."),
                    read ("To go far, drag the grey bar at the right or the bottom. Clicking beside it moves half a screen, once, so a tap never runs to the end."),
                    read ("While the song plays you can look elsewhere: the view waits 3 seconds after you scroll before it follows the playhead again."),
                } });

                mod.lessons.push_back ({ "11.17", "Repeat a section and keep a backup",
                    "Two habits of a working producer: build the song by repeating sections, and never keep your only copy on one laptop.", 5, "practice:studio",
                {
                    read ("Sing the chorus twice: right-click the section name Chorus at the top of the song > \"Repeat this section after itself\" (or click it and press Ctrl+D). The second chorus comes with its chords, band, recordings and key change; the bridge and outro move later."),
                    read ("Then change only what should be different: for example, record a new lead for the second chorus, or lift its key."),
                    read ("Backup: Song Library > \"Backup\" > choose a USB drive or your Google Drive folder. From then on every save is copied there by itself. Check the \"Last backup\" line now and then."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 12: Project - a worship ballad from idea to release
            //==================================================================
            {
                Module mod { "12. Project: a worship ballad", "Make one complete song, start to finish, the way a producer does. Each lesson is one stage; do them in order, on the Practice Song.", {} };

                mod.lessons.push_back ({ "12.1", "Plan: the song before the music",
                    "Producers decide the key, tempo and shape before playing a note. It saves hours later.", 5, "practice:library",
                {
                    read ("The key is chosen for the singer, not the keyboard. Sing the highest note of the chorus comfortably and strongly: if it strains, move the key down. Most worship leaders sit well in C, D, Eb or G.", "id:song.key", "library"),
                    task ("A worship ballad breathes slowly: 60 to 75 BPM. Set the Practice Song's tempo for a ballad.",
                          "id:song.tempo", "library", "Set a tempo between 60 and 75.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->tempo >= 60 && s->tempo <= 75; }),
                    task ("The shape: Intro, Verse, Chorus, Verse, Chorus, Bridge, Chorus, Chorus, Ending. Add sections until the song has at least six (+ Add Section).",
                          "+ Add Section", "library", "Give the song at least six sections.",
                          [] (const Context& c) { auto* s = c.practiceSong(); return s != nullptr && s->sections.size() >= 6; }),
                    read ("Write the scripture and where the song came from (Notes). When you minister it, or when a journalist asks, the story is the song's strength.", "id:song.title", "library"),
                } });

                mod.lessons.push_back ({ "12.2", "Foundation: chords and band",
                    "The foundation is the chords and a band that serves the voice: soft in the verse, full in the chorus, carrying the bridge.", 6, "practice:studio",
                {
                    read ("Check the sections on the timeline match your plan (they came from the Song Library). The bridge is often 4 or 8 bars; drag a section's edge to change it.", "+ Section", "studio"),
                    openedBy (task ("Write the chords for every section. A ballad loves slow changes (one chord a bar, two in the turnaround) and rich chords: maj7, add9, a sus4 resolving.",
                          "id:chords.palette", "studio", "Have at least eight chords on the Chord Track.", [] (const Context& c) { return c.chordCount() >= 8; }), "id:chords.tab.palette"),
                    task ("\"Band...\", Style \"Worship ballad\", players: Piano, Bass, Organ, Drums (soft). Leave \"The song grows\" on: the first verse stays sparse.",
                          "Band...", "studio", "Make the band.", [] (const Context& c) { return c.hasBand(); }),
                    task ("Listen to the whole song with your eyes closed. Does the chorus lift? Does the bridge go somewhere new? Change the chords, not the band, until it does.",
                          "tip:Play / Pause", "studio", "Play the song.", [] (const Context& c) { return c.studio().isPlaying(); }),
                } });

                mod.lessons.push_back ({ "12.3", "Voices: lead and choir",
                    "The voice is the message. Record the lead until it is honest, then build the choir around it.", 8, "practice:studio",
                {
                    read ("Record the lead vocal (lessons 5.1 and 5.2): three or four full takes, with the band quiet in your headphones and the click on. Sing to God, not to the microphone.", "tip:Record", "studio"),
                    read ("Comp the best lines into one take (lesson 5.4). Punch in only the line that is still wrong (5.3). Tune gently (7.2): a little correction keeps it human."),
                    task ("Make the choir: right-click the lead, \"Harmony and choir stacks...\" (lesson 6.1). For a ballad, alto and tenor in the chorus only keeps the verses intimate.",
                          {}, "studio", "Have harmony parts in the song.", [] (const Context& c) { return c.hasHarmony(); }),
                    read ("Real singers always beat generated voices: if you have a choir, record each part on its own track, two takes each, and pan the takes a little left and right."),
                } });

                mod.lessons.push_back ({ "12.4", "Finish: mix, master, release",
                    "Finishing is a skill: knowing when it is good, and getting it to people.", 6, "practice:studio",
                {
                    read ("Mix in this order (module 13 has more): lead vocal first, then bass and kick, then piano and organ, then the choir under the lead. Put the vocal chain on the lead (8.2) and the choir in a bus (8.3).", "Mixer", "studio"),
                    read ("Compare with a song you love (8.4), at the same volume. Fix the biggest difference first, usually too much low end or a buried voice."),
                    task ("Master (9.1): Mastering on, then \"Set loudness for the whole song\".", {}, "studio", "Turn mastering on.", [] (const Context& c) { return c.masteringOn(); }),
                    read ("Export a test MP3 (9.2) and listen on a phone and in a car. Change, then export again. When it sounds right everywhere, save a version called \"Final\" (10.1) and make the release package (9.3)."),
                    read ("You have made a complete song, start to finish. The next module shows you the craft that makes the next one better."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 13: The craft - arranging, mixing and working fast
            //==================================================================
            {
                Module mod { "13. The craft", "Knowing the buttons is not the same as making it sound great. These lessons are about the decisions: arranging, mixing, loudness, and speed.", {} };

                mod.lessons.push_back ({ "13.1", "Arranging: verses breathe, choruses lift",
                    "An arrangement is a story told with instruments. If everything plays all the time, nothing stands out.", 5, "practice:studio",
                {
                    read ("Rule 1: every section adds or takes away something. Verse 1: piano and voice. Verse 2: add bass and soft drums. Chorus: organ and full drums. Bridge: change the drum pattern or drop the drums. Last chorus: everything, plus the choir."),
                    read ("Rule 2: leave space for the voice. When the singer sings, the instruments stay low and simple; the runs and fills go in the gaps. \"Answer the singer\" in the band window does exactly this.", "Band...", "studio"),
                    read ("Rule 3: change the energy before the listener expects it. A fill, a crash and one beat of silence before the chorus make it feel bigger than any amount of volume."),
                    task ("Practise: mute one instrument in the first verse (or delete its clip there) and listen to the chorus arrive.",
                          "M", "studio", "Mute a track and listen.", [] (const Context& c) { return c.anyTrackMuted(); }),
                    read ("Remember to unmute it (M again), or move it into the arrangement with clips instead of mute."),
                } });

                mod.lessons.push_back ({ "13.2", "A praise song: energy and drive",
                    "Praise is the other half of a gospel album: fast, joyful, made for dancing. It needs different decisions from a ballad.", 5, "practice:studio",
                {
                    task ("Praise lives at 100 to 130 BPM; makossa praise around 115. Set the Studio's tempo for praise.",
                          "id:studio.tempo", "studio", "Set a tempo between 100 and 130.", [] (const Context& c) { const auto t = c.tempo(); return t >= 100 && t <= 130; }),
                    read ("Short chord loops (two or four chords repeating) make people dance. Save the harmonic surprises for the bridge or a vamp."),
                    task ("\"Band...\": Style Praise, Makossa or Highlife. Tick Guitar: in African praise, the guitar is the lead instrument.",
                          "Band...", "studio", "Make the band in a praise style.", [] (const Context& c) { return c.hasBand(); }),
                    read ("The vamp: at the end, loop the last chorus or a two-chord section (lesson 3.1) and let the lead call while the choir answers. Turn \"The song grows\" off in praise, so the band is full from the start."),
                } });

                mod.lessons.push_back ({ "13.3", "Mixing: the voice on top",
                    "A good gospel mix has one rule above all: every word is heard, and the band is felt, not fought.", 6, "practice:studio",
                {
                    openedBy (read ("Start with every fader at the same place. Set the lead voice first, then bring each instrument up until you hear it, and stop. Mix at a low volume: if it works quiet, it works loud.", "+ Bus"), "Mixer"),
                    read ("Cut, do not boost. If the voice is buried, the piano and organ are usually too strong between 300 and 2000 Hz: lower them there with their EQ rather than raising the voice."),
                    read ("Bass and kick share the bottom. Duck the bass under the kick (lesson 8.3) and remove the low rumble from everything else (the vocal chain's EQ already does it for voices)."),
                    read ("Reverb gives space, but too much puts the singer far away. Use the Reverb send rather than a reverb on each track, so everything is in the same room. Less on the lead, more on the choir."),
                    read ("Take breaks. After an hour your ears lie. Listen the next morning, and on the phone and car before you call it finished."),
                } });

                mod.lessons.push_back ({ "13.4", "How loud? Mastering for streaming",
                    "Louder is not better. Streaming services turn loud songs down, and an over-squeezed master sounds tired.", 4, "practice:studio",
                {
                    read ("Streaming (Spotify, YouTube, Boomplay, Audiomack) plays songs at about -14 LUFS. \"Set loudness for the whole song\" aims for this, with the peaks kept under -1 dB so phones do not distort."),
                    openedBy (read ("Use \"Compare: hear before\" at the same loudness: the master should sound clearer and fuller, not just louder. If the drums lose their punch, it is too loud.", "Compare: hear before"), "Mixer|Mastering"),
                    read ("For a CD or for playing in church from a laptop, a little louder (-10 to -9 LUFS) is fine. Export a separate WAV for that."),
                } });

                mod.lessons.push_back ({ "13.5", "Working fast",
                    "When ideas come, the tool must not slow you down. These habits make you twice as quick.", 3, "practice:studio",
                {
                    read ("Keep your hands on the keyboard: Space play and stop, Home back to the start, R record, C click, L loop, S split, Delete removes the clip, Ctrl+Z undo. Ctrl and the mouse wheel zoom."),
                    openedBy (task ("\"Fit\" shows the whole song on the screen. Use it often to see where you are.", "Fit", "studio", "Press Space to play, then Space again to stop.",
                          [] (const Context& c) { return c.studio().isPlaying(); }), "Tracks"),
                    read ("Save your favourite progressions (lesson 11.1) and build a template song: your usual tracks, vocal chains and buses. Before a new song, save a version of the template, then rename it."),
                    read ("Work in passes: first all the chords, then all the band, then all the vocals. Jumping between jobs is slower than finishing one."),
                } });

                m.push_back (std::move (mod));
            }

            //==================================================================
            //  Module 14: Fixing problems yourself
            //==================================================================
            {
                Module mod { "14. Fixing problems yourself", "Every studio has problems. A master knows where to look. Here are the common ones and their fixes.", {} };

                mod.lessons.push_back ({ "14.1", "No sound",
                    "Silence has only a few causes. Check them in order and you will find it in a minute.", 4, {},
                {
                    task ("First: is the sound going to the right place? Engine & Devices, test tone. Hear it? The app is fine; the problem is in the song.",
                          "id:tab.engine", {}, "Go to Engine & Devices.", onPage ("engine")),
                    read ("No test tone? Open Settings > Audio Setup. The output must be the speakers or headphones you are using. With an interface, choose its ASIO driver; unplugging it while the app runs may need a restart of the app.", "id:btn.settings"),
                    read ("Only one track is silent? Check M (muted) and S (another track soloed silences the rest), the track's volume, and the master fader in the Mixer."),
                    read ("Chords that do not play? The Chord Track has no sound of its own (lesson 11.1). A MIDI track with no clips plays nothing either; your keyboard plays only the armed track (R)."),
                    read ("A note that will not stop? Press \"All Notes Off\" on Engine & Devices.", "All Notes Off", "engine"),
                } });

                mod.lessons.push_back ({ "14.2", "Crackles, clicks and delay",
                    "Crackles mean the laptop cannot keep up; delay means it is working with too much in hand. One setting balances the two.", 4, {},
                {
                    task ("The buffer size in Settings > Audio Setup is the balance: small (128) is quick to respond but works the laptop hard; big (512, 1024) is safe but delayed.",
                          "id:btn.settings", {}, "Open Settings > Audio Setup and look at the buffer size.", panelOpen ("Audio & MIDI Setup")),
                    read ("Crackles: make the buffer bigger, plug in the charger (laptops slow down on battery), close the browser and WhatsApp, and freeze heavy plugins by exporting that track and muting the original."),
                    read ("Delay when you play the keyboard or hear yourself: a smaller buffer, and the ASIO driver of your interface. Recording with a big buffer is fine: the app moves the recording back by itself."),
                    task ("If recordings still land late, \"Check recording delay...\" measures it with a cable from an output to an input and corrects it for good.",
                          "Check recording delay...", "engine", "Open the recording delay check.", panelOpen ("Recording delay")),
                } });

                mod.lessons.push_back ({ "14.3", "Missing or simple sounds",
                    "If an instrument sounds thin, or a drum does not sound, its sound pack is probably missing.", 3, {},
                {
                    task ("Open \"Sounds\": each pack shows whether it is downloaded. The piano, drums and bass packs make the biggest difference.",
                          "id:btn.sounds", {}, "Open the Sound Library.", panelOpen ("Sound Library")),
                    read ("Until a pack is downloaded the app always plays a built-in sound, so nothing is ever silent. If a pack was downloaded but sounds wrong, press its Remove, then download it again (a connection cut during the download can damage it)."),
                    read ("Moved the songs to a new laptop? Download the sound packs there too: they are kept apart from the songs, in the app's own folder."),
                } });

                mod.lessons.push_back ({ "14.4", "Keeping the studio healthy",
                    "Small habits keep years of songs safe and the app working well.", 3, {},
                {
                    read ("\"Settings > Check for updates\" looks for a new version of the app. Updates fix problems and add tools; your songs and sounds are kept.", "id:btn.settings"),
                    read ("Every week, copy Documents\\Gospel Production Studio to a flash drive or Google Drive. Versions (lesson 10.1) protect against mistakes; only a copy protects against a stolen or broken laptop."),
                    read ("Before a big change to a finished song, save a version with a name. Delete songs you will never use; keep everything else."),
                    read ("You have finished the whole course. A master is not someone who knows every button, but someone who finishes songs. Make one song a month and you will grow with every one. God bless your ministry!"),
                } });

                m.push_back (std::move (mod));
            }

            return m;
        }
    }

    const std::vector<Module>& course()
    {
        static const std::vector<Module> c = build();
        return c;
    }

    const Lesson* findLesson (const juce::String& id)
    {
        for (auto& mod : course())
            for (auto& l : mod.lessons)
                if (l.id == id) return &l;
        return nullptr;
    }

    int lessonCount()
    {
        int n = 0;
        for (auto& mod : course()) n += (int) mod.lessons.size();
        return n;
    }

    //==========================================================================
    //  The handbook: the same lessons as a page to print or save as PDF
    //==========================================================================
    namespace
    {
        juce::String html (const juce::String& t)
        {
            return t.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;").replace ("\n", "<br>");
        }
    }

    juce::String handbookHtml (const juce::String& version)
    {
        juce::String h;
        h << "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\"><title>Gospel Production Studio Handbook</title><style>\n"
             "@page { size: A4; margin: 18mm 16mm; }\n"
             "body { font-family: 'Segoe UI', Arial, sans-serif; font-size: 11.5pt; line-height: 1.5; color: #1d1d22; max-width: 760px; margin: 0 auto; padding: 24px; }\n"
             "h1 { font-size: 30pt; margin: 0 0 4px; letter-spacing: 0.02em; } .sub { color: #a07a1c; font-weight: 700; letter-spacing: 0.25em; font-size: 10pt; }\n"
             ".cover { border-bottom: 3px solid #c9a033; padding: 40px 0 24px; margin-bottom: 24px; }\n"
             "h2 { font-size: 18pt; border-bottom: 2px solid #c9a033; padding-bottom: 4px; margin-top: 34px; page-break-before: always; }\n"
             "h2.first { page-break-before: auto; }\n"
             "h3 { font-size: 13.5pt; margin: 22px 0 2px; page-break-after: avoid; } .meta { color: #8a8a96; font-size: 9.5pt; margin-bottom: 6px; }\n"
             ".why { font-style: italic; margin: 4px 0 8px; } ol { padding-left: 22px; margin: 6px 0; } li { margin: 0 0 7px; page-break-inside: avoid; }\n"
             ".try { display: block; margin-top: 3px; padding: 4px 8px; background: #f6efd9; border-left: 3px solid #c9a033; font-weight: 600; }\n"
             ".box { border: 1px solid #ddd3b5; background: #fbf8ef; padding: 10px 14px; border-radius: 6px; } table { border-collapse: collapse; }\n"
             "td { padding: 3px 14px 3px 0; vertical-align: top; } .toc { padding-left: 30px; } .toc li { margin: 0 0 3px; } .lesson { page-break-inside: avoid; }\n"
             "@media print { .noprint { display: none; } body { padding: 0; } }\n"
             "</style></head><body>\n";
        h << "<div class=\"cover\"><div class=\"sub\">GOSPEL PRODUCTION STUDIO</div><h1>Handbook</h1>"
             "<div>Every lesson of the Learn course, to read, print and keep beside the laptop. Version " << html (version) << ".</div></div>\n";
        h << "<p class=\"noprint box\">To keep this handbook as a PDF or print it: press <b>Ctrl+P</b>, then choose <b>Save as PDF</b> or your printer.</p>\n";
        h << "<div class=\"box\"><b>How to use this handbook.</b> Each lesson matches a lesson in the app (the Learn button). "
             "Read it here, then do it in the app: the lesson card there shows you each button with \"Show me\". "
             "Lessons use a song called \"Practice Song\", so your real songs are never changed.</div>\n";

        h << "<h2 class=\"first\">Contents</h2><ol class=\"toc\">";
        for (auto& mod : course())
        {
            h << "<li><b>" << html (mod.title.fromFirstOccurrenceOf (". ", false, false)) << "</b>: ";
            juce::StringArray names;
            for (auto& l : mod.lessons) names.add (l.id + " " + l.title);
            h << html (names.joinIntoString (", ")) << "</li>";
        }
        h << "<li><b>Quick reference</b>: shortcuts and where your files are</li></ol>\n";

        for (auto& mod : course())
        {
            h << "<h2>" << html (mod.title) << "</h2><p>" << html (mod.intro) << "</p>\n";
            for (auto& l : mod.lessons)
            {
                h << "<div class=\"lesson\"><h3>" << html (l.id + "  " + l.title) << "</h3><div class=\"meta\">About " << l.minutes << " minutes"
                  << (l.startWith == "practice:studio" ? " &middot; with the Practice Song open in the Studio" : l.startWith == "practice:library" ? " &middot; with the Practice Song in the Song Library" : "")
                  << "</div><div class=\"why\">" << html (l.why) << "</div><ol>";
                for (auto& st : l.steps)
                {
                    h << "<li>" << html (st.text);
                    if (st.task.isNotEmpty())
                        h << "<span class=\"try\">Try it: " << html (st.task) << "</span>";
                    h << "</li>";
                }
                h << "</ol></div>\n";
            }
        }

        h << "<h2>Quick reference</h2><h3>Keyboard shortcuts</h3><table>"
             "<tr><td><b>Space</b></td><td>Play / stop</td></tr><tr><td><b>Home</b></td><td>Back to the start</td></tr>"
             "<tr><td><b>R</b></td><td>Record</td></tr><tr><td><b>C</b></td><td>Metronome on / off</td></tr><tr><td><b>L</b></td><td>Loop on / off</td></tr>"
             "<tr><td><b>S</b></td><td>Split the selected clip at the playhead</td></tr><tr><td><b>Ctrl+Z / Ctrl+Y</b></td><td>Undo / redo</td></tr>"
             "<tr><td><b>F1</b></td><td>Help: ask a question in your own words</td></tr><tr><td><b>Esc</b></td><td>Leave a page such as Help or Export</td></tr></table>"
             "<h3>Where your work is kept</h3><p>Everything is in <b>Documents\\Gospel Production Studio</b>: each song in its own folder under <b>Songs</b>, "
             "with its recordings and a <b>Versions</b> folder of earlier copies. Copy the whole folder to a flash drive or Google Drive once a week.</p>"
             "<h3>When something goes wrong</h3><p>No sound: Engine &amp; Devices, then the test tone (lesson 1.2). A note will not stop: All Notes Off. "
             "A mistake: Ctrl+Z, or Versions (lesson 10.1). A power cut: start the app again and choose \"Open the song\" (lesson 10.2).</p>\n";
        h << "</body></html>\n";
        return h;
    }

    juce::File writeHandbook (const juce::File& file, const juce::String& version)
    {
        file.getParentDirectory().createDirectory();
        return file.replaceWithText (handbookHtml (version), false, false, "\n") ? file : juce::File();
    }

    juce::StringArray checkCourse()
    {
        juce::StringArray problems;
        juce::StringArray ids;
        for (auto& mod : course())
        {
            if (mod.lessons.empty()) problems.add (mod.title + ": no lessons");
            for (auto& l : mod.lessons)
            {
                if (ids.contains (l.id)) problems.add ("lesson " + l.id + " twice");
                ids.add (l.id);
                if (l.steps.size() < 2) problems.add (l.id + ": too few steps");
                if (l.title.isEmpty() || l.why.isEmpty()) problems.add (l.id + ": no title or purpose");
                if (l.startWith.isNotEmpty() && l.startWith != "practice:library" && l.startWith != "practice:studio")
                    problems.add (l.id + ": unknown start " + l.startWith);
                for (size_t i = 0; i < l.steps.size(); ++i)
                {
                    const auto& s = l.steps[i];
                    const auto where = l.id + " step " + juce::String ((int) i + 1);
                    if (s.text.trim().isEmpty()) problems.add (where + ": no text");
                    if (s.task.isNotEmpty() != (s.check != nullptr)) problems.add (where + ": a task needs a check (and a check a task)");
                    if (s.where.isNotEmpty() && s.where != "library" && s.where != "studio" && s.where != "engine") problems.add (where + ": unknown page " + s.where);
                    if (s.text.length() > 420) problems.add (where + ": text too long for the coach card");
                }
            }
        }
        return problems;
    }
}
