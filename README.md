# Gospel Production Studio

**Current build: version 1.19.0.** Runs on Tracktion Engine. All 22 steps of the original plan are done; now working through the improvement plan (Steps 23 to 49) from the professional review.

Stage 0 set up the GitHub build and produced the first version of the studio: the **Studio Shell**. It opens with the professional interface, connects to your audio device, plays a test tone, and detects your keyboard (YPT-240), which you can then play.

---

## How it is built: GitHub (same as the Academy)

GitHub's computers compile the studio and produce a ready-to-install **Setup .exe**. You do **not** need Visual Studio on your laptop.

### Step 1: Create the repository (one time only)

1. On github.com, create a new repository named **GospelProductionStudio** (Private is fine).
2. Upload **everything** in this folder, including the hidden **`.github`** folder (it holds the build workflow). From a laptop, drag the whole folder contents onto the upload page.

### Step 2: Build and install

1. Open the repository, go to **Actions**, choose **Build Windows Installer**, then click **Run workflow**.
2. Wait about 15 to 25 minutes. A green tick means it succeeded.
3. Open **Releases** (on the repository's main page), download **GospelProductionStudio-Setup-0.1.0.exe**, and run it.
4. If Windows SmartScreen appears, click **More info**, then **Run anyway** (the app is not code-signed yet).

If the workflow shows a red X, open the failed step, copy the error lines (or take a screenshot) and send them to Claude.

### Updating later

For each new step, upload the changed files Claude sends and run the workflow again. Each run creates a new Release.

### Optional: build on the laptop

`setup.bat` and `build.bat` build the studio locally. This needs Visual Studio Community with **Desktop development with C++** and **C++ CMake tools**, plus Git for Windows. It is only needed for fast testing later; GitHub is the normal route.

---

## Automatic updates

From version 0.4.0 the app updates itself from your GitHub Releases:

- A few seconds after it opens, the app quietly checks GitHub. If a newer build exists, a gold bar appears: **Update Now** downloads the new Setup, installs it and reopens the app.
- The **Updates** button (top right) checks at any time and tells you if you are up to date.
- Each GitHub run has its own build number, so even a fix-only rebuild is offered as an update.

**Important:** the app can only see releases of a **public** repository. If yours is private, make it public: GitHub > your repository > **Settings** > **General** > scroll to **Danger Zone** > **Change visibility** > **Public**.

---

## The plan and where we are

| Plan step | Status |
|---|---|
| Stage 0 and 1: Steps 1 to 8 | Done |
| 9. Audio recording with takes and punch-in | Done |
| 10. Comping and audio editing | Done |
| 11. VST3 plugin hosting | Done |
| 12. Vocal chain (EQ, de-esser, compression, reverb) with presets | **Done in 0.18.0** (de-esser, one-click vocal chains, ASIO) |
| 13. Pitch and timing correction | **Done in 0.19.0** (Vocal tuning + timing correction) |
| 14. Full mixer, buses and sidechain | **Done in 0.20.0** (group buses, sidechain ducking) |
| 15. Automation | Done |
| 16. Analysers and comparison against a reference track | **Done in 0.21.0** |
| 17. Mastering page with loudness meters | Done |
| 18. Release package and song details for distributors | **Done in 0.22.0**. Stage 3 complete |
| 19. Harmony generator and choir stacks | **Done in 0.23.0** |
| 20. Backing players that follow your chords | **Done in 0.24.0** (and a built-in guitar) |
| 21. African and Cameroonian groove pack | **Done in 0.25.0** (grooves, percussion, balafon, band styles) |
| 22. Chord detection, stem separation and the help assistant | **Done in 1.0.0**. The plan is complete |

Built along the way, outside the plan: the drum grid, My Sounds and loops that follow the tempo. The older test sections below keep the numbers they were delivered with (for example "Step 16 test: Vocal tuning" is plan Step 13).

---

## Settings menu and a clearer mixer test (1.50.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Look at the top bar | Song Library, Studio, Engine & Devices on the left; Remote, Learn, Help, Sounds and Settings on the right |
| 2 | Press Settings | A menu: Audio & MIDI Setup, Plugins, Engine & Devices, Check for updates; each opens what it says |
| 3 | Learn lesson 1.2 (Audio Setup) | The lesson points at the Settings button |
| 4 | Open the Mixer | Each fader has a dB scale beside it (+6, 0, -6, -12, -24, -48) that matches the fader's dB number |
| 5 | Long track names (for example "Brass Section (stabs)") | The whole name shows, in smaller letters if needed |
| 6 | Play loudly | The meters are wider; the red light on top and the peak line still work |

---

## Readable short chords and a tidy ruler test (1.49.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Put half-bar and one-beat chords such as C7(b9), F#m7b5, Ebmaj9 on the Chord Track | Each block shows its chord, smaller or on two lines when short (root above, the rest below), never cut off with "..." |
| 2 | Rest the mouse on a short chord | A tip shows its full name and number, and how many beats it lasts |
| 3 | Add a tempo change and a time-signature change at bar 1 and half a bar later, and a marker | The bar numbers, the tags and the markers sit in separate rows; no tag covers another or a bar number |
| 4 | Drag the loop in the lower row of the ruler; click a tag | The loop moves; the tag opens as before |

---

## Missing sounds and the computer's load test (1.48.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Move a song's SFZ sound file (or a recording) to another folder, then open the song | After the sounds load, "Something in this song is missing" lists each track and what is missing, in plain words |
| 2 | Press "Find the files..." and choose the folder you moved them to | The files are found and put back; the tracks play again; "Nothing is missing now" |
| 3 | A sound that is not downloaded | The message offers "Open Sounds" |
| 4 | Look at a track whose sound file is missing | Its line under the name is red |
| 5 | Play a song | The position box shows "Load NN%" at the bottom right: green, orange from 50 %, red from 80 % |
| 6 | Make the computer too busy (many heavy tracks, small buffer) | A red line at the top says the sound crackled and what to do (Freeze, or a bigger buffer in Audio Setup) |
| 7 | Help > search "missing" | Explains the check and Find the files |

---

## More room for the tracks, more shortcuts test (1.47.0)

On the 1366x768 laptop, open a song with many tracks.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Look at the Studio | One line for the song title; one transport row (the metronome button is beside Loop); no click/loop row; the tracks start higher than before |
| 2 | Press "Click & loop" above the tracks | The click sound, volume, count-in, loop bars and layers row appears; press again and it folds away; it stays as you left it next time |
| 3 | Press "Rows" (or Shift+Up / Shift+Down) | Tracks are Small (name and buttons only), Medium or Large; Small shows about twice as many tracks |
| 4 | Press + and - | The view zooms in and out |
| 5 | Select a track, press Shift+M, then Shift+S | The track mutes (M lights), then solos; press again to undo each |
| 6 | Press Ctrl+S | The song line says "Saved" for a moment |
| 7 | Open the chord palette | It is narrower than before; the tracks keep more width |
| 8 | Help > "What are the keyboard shortcuts?" | Every shortcut is listed |

---

## Play the Chord Track, the obedient Band, the sound that connects (1.46.0)

A song in E at 72 BPM, 4/4, with an Intro. On the Chord Track: E, B, F#m, E, B, A (1, 5, 2m, 1, 5, 4), half a bar each. A track with the Clean Electric Guitar.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click the guitar track > Play the Chord Track > Worship picking | A clip "Chords: Worship picking (Here I Am to Worship)" appears on that track; the guitar keeps its sound |
| 2 | Play it | A low bass note starts each chord, then the strings one by one, ringing over each other; no short "tick tick"; the last chord fades on |
| 3 | Change F#m to C#m on the Chord Track | Within a second the guitar plays C#m there |
| 4 | Try Held chords on a piano track, Bass roots on a bass track, Soft strum on the guitar | Each plays exactly your chords; chords join with no gap |
| 5 | Ctrl+Z | The "Chords:" clip goes; your own clips stay |
| 6 | New song, Band... | No player is ticked; Make the band is greyed until you tick one; lighter sections, fills, ending, answers, drum variety and growth are off |
| 7 | Tick only Guitar, Make the band (your guitar track is empty) | The band plays on your guitar track with your electric guitar sound (not the style's), picking with a bass note on each chord, also in the Intro |
| 8 | Put a few notes of your own on the guitar track, Make the band again | Your notes stay; the band plays on a new track "Guitar (band)" with the same sound |
| 9 | Worship ballad with Piano: play the last chord | Chords join with no gap; the last chord fades on instead of stopping dead |
| 10 | Praise (mid tempo) | The guitar's short "chicks" are still short |

---

## Studio Remote as an installable app test (1.45.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open http://<laptop>:8765/manifest.json, /icon-192.png, /icon-512.png, /icon-maskable-512.png and /sw.js in a browser | Each opens with the right type; the manifest has id, start_url, scope, display standalone and the three icons |
| 2 | Phone: set the Chrome flag for the address (Remote > "Install on the phone..."), relaunch, open the remote | Chrome's menu shows "Install app"; the page's "Install the app" button (Songs tab) installs it |
| 3 | Open the installed Studio Remote from the phone's home screen | It opens in its own window (no address bar), already paired; Play, Stop, Record, sections, mixer and words work |
| 4 | Close the Studio on the laptop, open the installed app | "The Studio is not reachable" shows with Try again; after starting the Studio, Try again connects |
| 5 | Phone without the flag: open the remote, tap "Install the app" | The steps show, with the exact address and a Copy button |
| 6 | Restart the laptop and the Studio on the same hotspot | The address and port are the same as before; the installed app still connects |
| 7 | Psalmist's Studio remote (More > Studio remote) | Still connects and works exactly as before |

---

## Opened from Psalmist test (1.44.0)

Needs Psalmist v194. First on the laptop: Remote (top right), turn it on. Same Wi-Fi.

| # | Test | Pass when |
|---|------|-----------|
| 1 | In Psalmist: More > Studio remote, type the address and code, Connect | Psalmist connects directly, or (when Chrome blocks it) opens the Studio's phone page, already paired, on Songs |
| 2 | Look at Connections on the laptop | The pairing line says "opened from Psalmist" |
| 3 | On the Studio page: Play, Stop, sections, faders, "Send from Psalmist", "Get the finished song" | All work as on the Studio's own page |
| 4 | Tap "< Psalmist" at the top | Psalmist opens again |
| 5 | Scan the laptop's QR code with the camera instead | The Studio page opens without the "< Psalmist" button |

---

## Connections log test (1.43.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Remote (top right), turn it on; scan the code with the phone's camera and open the Studio's phone page | "Connections" lists the phone's requests ("from the Studio's own page", Chrome version, answer 200) |
| 2 | In Psalmist: More > Studio remote, type the address and code | Either nothing new appears (the phone's browser stopped Psalmist before it reached the laptop) or Psalmist's lines appear "from https://…" with their answers |
| 3 | Press Copy, paste into a message | The lines are there, newest first; the pairing key never appears |
| 4 | Clear | The list empties |

---

## Psalmist's Studio remote test (1.42.0)

First on the laptop: Remote (top right), turn the phone remote on. Laptop and phone on the same Wi-Fi.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Import a Psalmist "Send to Studio" file of a song with a Key & Chords reading, choose the reading | The chords sit on the Chord Track in time with the recording; markers show the parts (guessed names end with "?"); a key change appears where Psalmist heard one |
| 2 | In the Studio change the key, the tempo and some chords, add a key change for the last chorus, export, restore in Psalmist | Psalmist shows the new key and tempo and the Studio's chords on the words, with "[Last Chorus · key of …]"; the song's history in Psalmist still has the earlier version |
| 3 | Export with Backing track and Alto part ticked, restore in Psalmist | The song shows "Tracks to rehearse with": Finished song, Backing track, Alto part; each plays in Stage mode |
| 4 | Fill the Release page (artist, songwriters, release date, cover), export, restore in Psalmist | Psalmist's release plan shows "From the Gospel Production Studio" with the credits, the release day is set, and Arrangement, Recording, Mixing and mastering are ticked |
| 5 | Untick "Recording" in Psalmist, restore the same file again | It stays unticked |
| 6 | In Psalmist: More > Studio remote, scan the Studio's code (or type the address and code), Allow | "Connected to <laptop name>"; Play, Stop, Record, sections, faders and words work from Psalmist |
| 7 | In Psalmist: Studio remote > Songs > Choose songs to send | The Studio's Psalmist import window opens on the laptop with those songs |
| 8 | In the Studio: export a song with "Send to Psalmist over Wi-Fi"; in Psalmist: Songs tab > Receive | The finished song arrives in Psalmist with its tracks and release details, and leaves the list |
| 9 | Psalmist's Stage mode with "Follow the Studio" on, play the song in the Studio | The words in Psalmist move to each section as the Studio plays it |
| 10 | The Studio's own phone page (Remote's QR code): Songs, "Send from Psalmist", then "Get the finished song" | The import window opens on the laptop; the waiting finished song downloads |

---

## Psalmist v187 link test (1.41.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Import a Psalmist "Send to Studio" file of a song with a Key & Chords reading, choose the reading | The chords sit on the Chord Track in time with the recording; markers show the parts (guessed names end with "?"); a key change appears where Psalmist heard one |
| 2 | In the Studio change the key, the tempo and some chords, add a key change for the last chorus, export, restore in Psalmist | Psalmist shows the new key and tempo and the Studio's chords on the words, with "[Last Chorus · key of …]"; the song's history in Psalmist still has the earlier version |
| 3 | Export with Backing track and Alto part ticked, restore in Psalmist | The song shows "Tracks to rehearse with": Finished song, Backing track, Alto part; each plays in Stage mode |
| 4 | Fill the Release page (artist, songwriters, release date, cover), export, restore in Psalmist | Psalmist's release plan shows "From the Gospel Production Studio" with the credits, the release day is set, and Arrangement, Recording, Mixing and mastering are ticked |
| 5 | Untick "Recording" in Psalmist, restore the same file again | It stays unticked |
| 6 | Phone remote: "Send from Psalmist" with a Psalmist file | The Studio's import window opens with the songs |
| 7 | Phone remote: "Get the finished song" | The phone downloads the zip; restoring it in Psalmist adds the song and tracks |
| 8 | A song whose singer slowed down: open it after importing with the reading | The tempo follows the singer (tempo changes on the ruler); the chords stay with the recording to the end |
| 9 | Export > "Send to Psalmist..." on a song with no recorded voice | Only "The finished song" is offered, with a note that the other tracks need a recorded voice |

Where things are: Export > "Send to Psalmist..." (finished song and tracks to rehearse with); Song Library > Psalmist (import, or send with an MP3); phone remote > Songs ("Send from Psalmist", "Get the finished song"). The lead voice is the track called Lead Vocal (or any track with vocal or voice in its name); choir parts are the tracks Harmony and choir stacks made.

---

## Synthesizer test (1.40.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | + Track > Bright Electric Piano (DX7 style); play soft, then hard | Bell-like electric piano; harder is brighter, with a ding |
| 2 | Its window (double-click the track name) > Sound > Bright Piano (M1 style) | A bright, cutting piano; the controls change to suit it |
| 3 | + Track > Synthesizer: pads; hold a chord, move Brightness and Space | A wide, lush pad; darker / brighter, drier / bigger |
| 4 | Synthesizer: plucks and arps; short notes | Plucked notes with an echo in time with the song |
| 5 | Synthesizer: lead; overlap two notes | Only one note sounds and it glides to the second |
| 6 | Band... with Amapiano worship, Bass row Sound: Log Drum (amapiano) and 808 | The bass line is a sliding, knocking log drum |
| 7 | Band... Bass row Synth Bass, Organ row Synthesizer: pads, Piano row DX7 piano | Each player uses its synth sound |

---

## Orchestra packs test (1.39.0)

First run "Build sound packs" in GitHub Actions once (it adds the three VSCO 2 packs to the release "sounds-v1"). Its log says, for each section, how many recordings it found, e.g. "violins (sustain): 54 regions" or "not found, left out". If anything is left out, send me that part of the log. A pack that cannot be made is skipped; the other packs are still published.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Sounds: Orchestral Strings, Brass and Woodwinds (VSCO 2) | Listed with their size; Download installs them |
| 2 | + Track > Orchestra > String Section (VSCO 2), hold a chord for 10 seconds | Low notes are cellos and basses, high notes violins; the chord keeps sounding |
| 3 | Strings: slow swell (VSCO 2) | The chord rises in slowly and fades slowly |
| 4 | Band... > Organ row > Sound: String Section (VSCO 2), Make the band | The long chords are played by the strings |
| 5 | Brass Stabs and Pizzicato Strings | Short notes, no hanging tail |
| 6 | Melody player: Flute (VSCO 2) | Plays the intro and answers on the flute |

---

## More band styles test (1.38.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | A new song at 65 BPM, press Band... | The style box already shows Worship ballad |
| 2 | Style "Modern worship (driving 8ths)", Make the band | Steady 8th bass, ride and floor tom, big strums |
| 3 | Style "Reggae praise (one drop)" | Kick only on beat three; piano and guitar on the off-beats |
| 4 | Time signature 3/4, Band... | Gospel waltz, 3/4 hymn and 3/4 worship can be chosen; the band plays in 3 |
| 5 | Neo-soul, Gospel funk, Two-step, South African, Amapiano, Zouk | Each sounds different; verses lighter than choruses |

---

## Mixing tools test (1.37.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Add effect > Channel EQ on any track | Six bands with a gold curve; each starting point changes the curve |
| 2 | Add effect > Classic compressor, play drums | "Turning down" moves; Smooth / Punchy / Glue sound different; Mix 40 % keeps the natural hits |
| 3 | Tape warmth on bass or drums, Drive up | Fuller and rounder, not much louder |
| 4 | Punch on drums: Attack +, then Ring - | Hits sharper / shorter |
| 5 | Stereo width on a pad: 150 %, then 0 % | Wider / mono; the bass stays in the middle |

---

## Flex Time test (1.36.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a recording > "Flex Time (move notes and words)..." | A marker appears at the start of each note or word, over the waveform and the bar grid |
| 2 | Drag one marker earlier, press Play | That note is heard earlier; the notes around it are unchanged; its attack is crisp |
| 3 | Select several markers, "Line up selected" at 100 % and at 60 % | They go onto the grid / part of the way |
| 4 | Double-click where a marker is missing; right-click a marker | A marker is added / removed |
| 5 | Open the pitch editor on the same recording and change a note | The moved timing stays |
| 6 | Clip menu > "Back to the timing as played" | The recording is exactly as played |

---

## Vocal Part 3 test (1.35.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Harmony and choir stacks > "Gospel trio", 1 singer, on a recording with a fast run | The harmony follows each step of the run in the key; the words are clear |
| 2 | Harmonies over rich chords (maj9, 7) on the Chord Track | No clashing seconds between the parts (they sing root, third, fifth) |
| 3 | Vocal chain on a vocal track | Four effects: Vocal EQ, De-esser, Vocal level rider, Vocal compressor |
| 4 | Open the Vocal level rider and play | The bar moves green on soft words, orange on strong ones |
| 5 | A new song's Delay track | It is a Vocal echo: in time with the tempo, quieter while the voice sings |
| 6 | Arm an audio track and sing too loud into the microphone | A red bar says "Too loud" at the top; a very quiet take says to turn the gain up |

---

## Pitch editor test (1.34.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a vocal recording > "Fix the notes (pitch editor)..." | After "Studying the whole recording", the sung notes appear as bars with the pitch line through them |
| 2 | Double-click an out-of-tune note, press Play | The bar moves onto the nearest note of the key; a moment later you hear it in tune |
| 3 | Drag a note up two rows (Alt: small steps) | The note is heard two semitones higher, with its vibrato |
| 4 | Select a shaky note, Straighten 60 % | The pitch line through it gets steadier |
| 5 | "Correct all to the key" at 70 %, "Blue notes are OK" ticked | Every note moves most of the way to the key; blue notes stay |
| 6 | Close and open the editor again | Your changes are still there; the clip menu shows "[on]" |
| 7 | Clip menu > "Back to the notes as sung" | The recording is exactly as you sang it |
| 8 | Clip menu > "Tune the whole recording to the key..." | The editor opens with every note already corrected |

---

## Overdub test (1.33.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Loop 2 bars, R on a drum track, Overdub on, press Record | After the count-in the loop goes round and round; the display shows LAYER 1, 2, 3... |
| 2 | Play a kick in pass 1, a snare in pass 2 | The kick plays back in pass 2 while you add the snare; both are in one clip under the loop |
| 3 | Stop, then Undo once | Only the last layer comes off |
| 4 | "Line up each layer: To 1/16 notes" | Notes land on the 1/16 grid; "As played" keeps your timing |
| 5 | Overdub on with an audio (voice) track armed, press Record | It records takes as usual and says why |
| 6 | Overdub off | Record works exactly as before |

---

## Vocal sound test (1.32.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a vocal track > Vocal chain > "Lead vocal: warm worship" | Three effects appear in order: Vocal EQ, De-esser, Vocal compressor; the voice goes to the reverb |
| 2 | Open the Vocal EQ, choose a starting point, move Presence and Air | The gold curve changes with each control; the words come forward with Presence |
| 3 | Open the Vocal compressor and play a sung part | "Catching peaks" moves only on loud notes; "Smoothing" moves gently; the voice does not get louder or quieter when you turn the controls (the level is given back) |
| 4 | Turn Warmth from 0 to 10 | The voice gets fuller and rounder, not louder |
| 5 | Play a bright high note and an S word through the De-esser | "Turning the S down" moves on the S, not on the bright note |
| 6 | Vocal chain menu | Two new chains: "Lead vocal: powerful singer" and "Recorded on a laptop microphone" |

---

## Played parts test (1.31.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Record chords on a piano track with the MIDI keyboard (no pedal), stop | "Make your playing flow?" appears; "Pedal and connect" makes the chords join smoothly and the last chord ring out |
| 2 | Right-click a played MIDI clip > "Add sustain pedal" / "Connect the notes" / "Remove the sustain pedal" | Each works; Undo takes it back |
| 3 | After recording, with no chords on the Chord Track | "Find the chords you played?" puts them on the Chord Track; the palette shows them |
| 4 | Empty Chord Track + a played part, press Band... | It first offers to find the chords, then opens the Band window |
| 5 | Make the band with "Leave out what I played myself" ticked | The band does not add its piano on your piano track; it plays the other parts; the message says what was left to you |
| 6 | Press "Hide" on the chord palette | The palette folds away, the tracks use the whole width; the gold "Palette" button on the Chords row brings it back |

---

## Tracks and keys test (1.30.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a track > "Duplicate this track (with its notes and recordings)" | "<name> (copy)" just below, with the same clips, sound, effects, volume, pan and colour |
| 2 | "Duplicate this track, empty" | The copy has the sound and effects but no clips |
| 3 | Right-click the organ > "Copy its sound and effects", right-click the piano > "Paste the sound and effects of Organ" | The piano track now plays the organ with its effects, its notes unchanged |
| 4 | Paste them onto a voice track | Only the effects are added |
| 5 | Select a clip, press the right arrow; Shift + right arrow | It moves one grid step; one bar |
| 6 | Up / down arrows | The track above / below is selected and kept on screen |
| 7 | Ctrl+X on a clip, then Ctrl+V | The clip is cut and pasted at the playhead |
| 8 | Home / End | The playhead goes to the start / the end of the song |

---

## Dynamics test (1.29.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click Verse 1's label > "Levels in this section..." > strings slider to the left > Done | The strings are softer only in Verse 1; a tag on the strings track shows the change; the Mixer fader did not move |
| 2 | Same window: a track slider far left | That track is silent in that section only |
| 3 | Right-click a track name > "Levels per section..." | One slider per section for that track |
| 4 | Move or copy that section (1.28 tools) | Its levels move or copy with it |
| 5 | "All back to normal" | The track sounds as before everywhere |
| 6 | Right-click a section > "The band in this section" > Soft, then Make the band | The band plays lighter and quieter there; "Stops": the band rests there; "Full": it plays like a chorus |
| 7 | Ctrl+click two clips, drag one | Both move together; Undo puts them back |
| 8 | Shift+drag a box over empty space across several clips | They are all selected |
| 9 | With several selected: Delete / Ctrl+C then Ctrl+V / Ctrl+D | All removed / all pasted at the playhead on their own tracks / all duplicated after |
| 10 | Ctrl+A | Every clip selected |

---

## Copy and paste test (1.28.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Scroll down through many tracks | The ruler, Sections and Chords rows stay at the top; the tracks scroll under them |
| 2 | Right-click Verse 1's label > "Copy this section to the end of the song" | A new Verse at the end with the same chords, band, notes and recordings |
| 3 | Right-click a section > "Copy this section after..." > Chorus 1 | The copy is right after Chorus 1; everything after it moved later |
| 4 | Drag across bar numbers 9 to 12 | Bars 9-12 shown in gold |
| 5 | Ctrl+C, click bar 17, Ctrl+V | The 4 bars are pasted at bar 17, the rest moved later; Undo takes it away |
| 6 | Select bars, press Delete | The bars are empty (chords, notes, recordings gone), the section labels stay |
| 7 | Right-click inside the gold > "Delete these bars" | The bars are gone and the rest of the song moves earlier |
| 8 | Right-click a section > "Copy the chords only", right-click another > "Paste the copied chords here" | The second section has the first one's chords |
| 9 | Click a section label, then Ctrl+D | The section is duplicated straight after itself |

---

## Professional tools test (1.27.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click the bar numbers at bar 9 > "Change the tempo from bar 9..." > 90 > All at once | A blue "90 BPM" tag at bar 9; from there the click and the band play faster; chords and sections keep their bars |
| 2 | Same at the last bar > 50 > "Gradually over 4 bars before" | A slope on the ruler; the song slows down smoothly over those bars |
| 3 | Right-click the bar numbers at bar 5 > "Change the time signature from bar 5..." > 2/4 > "For 1 bar, then back" | Bar 5 is half as long, bar 6 is 4/4 again; Make the band plays 2 beats in bar 5 |
| 4 | Click a blue or violet tag > "Remove this change" | The change is gone; Undo brings it back |
| 5 | A song with a recorded voice: add a tempo change before it, with "Stretch" chosen for the song | The voice is stretched to the new tempo and stays with the beat |
| 6 | "+ Track" > "Import a MIDI file (.mid)..." (or drag a .mid onto the tracks) | A window lists each part with a sound; Import makes the tracks; the file's tempo, time signature, key and markers come if ticked |
| 7 | Export page > "MIDI file..." | A .mid in the export folder with every instrument track, the band and (if chosen) the chords; it opens in another program with the same tempo and bars |
| 8 | Right-click a MIDI clip > "Save this clip as a MIDI file..." | The clip alone as a .mid |
| 9 | "+ Track" > "Folder (group tracks)..." > tick 3 tracks > name Choir | A Choir folder line with the 3 tracks under it |
| 10 | Click the folder line; press its M; right-click > Send its tracks to a new bus | It shuts (a thin line shows where they play) and opens; M mutes all 3; a bus with one fader for them |
| 11 | Right-click a track > Move up / Move down at the edge of a folder | It leaves the folder; a track outside steps over a whole folder |
| 12 | Help > "Report a problem..." | A window with a report (version, computer, song, last clicks) and "Copy the report" |
| 13 | After the app has closed by itself, open it again | "Welcome back" says it closed because of an error and offers "Show the problem report" |

---

## Smooth navigation test (1.26.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Studio, a song with many tracks: a light two-finger movement on the touchpad over the tracks | The tracks move a short way and glide; they never jump to the top, bottom or middle |
| 2 | Same movement over the bar numbers at the top (or with Shift held) | The song moves left or right a little at a time |
| 3 | Two fingers over the track names | The tracks scroll; the track volume does not change |
| 4 | Tap beside the thumb of the scroll bar (right or bottom), and hold the tap | It moves half a screen once and stops, even while you hold |
| 5 | Ctrl + a small touchpad movement | A small zoom, not a big jump |
| 6 | Touch a section or clip lightly without moving | It is selected but does not move; a real drag still moves it |
| 7 | Play the song and scroll away from the playhead | The view stays where you put it for 3 seconds before following again |
| 8 | Piano roll and drum grid: the same light touchpad movements | Small, steady steps; no flying to the end |

---

## Melody tools test (1.25.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Record yourself singing or humming a tune; right-click the recording > "Turn my singing into notes..." > Tenor Sax (or Flute) > Make the melody | A new track "Melody (Tenor Sax)" plays your tune; repeated syllables on one note stay separate notes |
| 2 | Same, with "Line up with the beat: Eighths" and "Keep the notes in the song's key" | The notes sit on the beat and in the key; fix any in the piano roll |
| 3 | A song with an Intro section and a Melody track: Band... > tick "Melody player" > Make the band | A "Lead (...)" track plays the end of the chorus melody in the Intro |
| 4 | Same, with a lead vocal or melody | Short answers in the gaps between the sung lines; the piano no longer plays its own answers there |
| 5 | Untick "Melody player", Make the band | The melody player's part is gone |

---

## Pad, flutes and saxophones test (1.24.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Change instrument > Worship Pad; hold a chord | It swells in softly, wide in stereo, and fades out slowly after you let go |
| 2 | Try each preset (Warm Worship, Air, Soft Strings, Deep Swell, Dark Prayer, Bright Praise) | Each has its own colour; the sliders change brightness, width, movement, shimmer, swell, fade and space |
| 3 | Orchestra installed: Change instrument > Free instruments (installed) | Flute (solo), Flutes (section), Clarinet, Oboe, Church Organ (pipes, full / soft) are listed and play |
| 4 | Free SFZ instruments to download > Saxophones (MTG) > Download and install | Tenor, Alto, Soprano, Baritone Sax appear; a note held for several seconds keeps sounding |
| 5 | Band... > Organ row's sound box | Worship Pad is listed; with it, the organ part plays on the pad |

---

## Organ and band window test (1.23.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | A song with an organ the band made (still on "Gospel Full"): Band... > Worship ballad > Make the band | The organ becomes "Soft Worship Pad": soft and warm under the piano |
| 2 | Hold a chord on the organ (any setting) | A living, slightly shimmering tone, with a sense of room around it |
| 3 | Choose your own organ setting, then Make the band again | Your setting stays |
| 4 | Band... > Organ row's sound box (orchestra installed) | String Section, Choir (aahs), Violins, Cellos, Horns are listed; choosing one and Make the band plays the organ part on it |
| 5 | Band... > "Just my chords", then "Full band" | The boxes tick again and Simple levels go back to Normal |

---

## Professional phone remote test (1.22.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Play the song with the phone on the Play screen | Bar.beat, the beat lights and the gold NOW chord change exactly with what you hear |
| 2 | Watch the gold NOW card | A dark bar along its bottom fills up until the next chord |
| 3 | Tap a section in the coloured strip or in Jump to | The laptop jumps there at once; the white line moves to it |
| 4 | Record screen: sing into the microphone | The meter moves and says Too quiet, Good level or Too loud |
| 5 | Drop a marker, then "Record from here" | The laptop goes back to the marker and records |
| 6 | Mixer: drag a fader, turn a knob, double-tap a fader | Volume and pan change on the laptop; double-tap returns to 0 dB / centre; the meters move while playing |
| 7 | Turn the phone sideways on the Mixer | All tracks and the Master fit across the screen |
| 8 | Songs screen | Shows "Connected to" your laptop and the Wi-Fi delay |
| 9 | Record with a 1-bar count-in | The phone shows a big 4-3-2-1 countdown |

---

## Phone remote test (1.21.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Click "Remote" > "Turn the phone remote on" | A QR code, an address and a 4-digit code appear; Windows asks to allow the app on the network: Allow |
| 2 | Phone on the same Wi-Fi: scan the code, tap the link | The remote opens and connects (green dot) without typing the code |
| 3 | Play tab: Play, then the section arrows | The laptop plays; it jumps to the next and previous section; bar, chord now and next follow |
| 4 | Record tab: tap Lead Vocal, then Record, then Stop | The laptop records a take on that track |
| 5 | Tap Marker while playing | A red flag appears on the laptop's ruler; it is in the phone's marker list |
| 6 | Lyrics tab | The words of the current section are highlighted, A+ makes them bigger |
| 7 | Mixer tab: move a slider, tap M | The track's volume and mute change on the laptop |
| 8 | Songs tab: tap another song | It opens in the Studio |
| 9 | "New code" in the Remote window | The phone must pair again with the new code |
| 10 | Press M in the Studio; right-click the flag | A marker is added; "Delete this marker" removes it |

---

## Repeat a section and backups test (1.20.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click the Chorus section name > "Repeat this section after itself" | A second Chorus follows the first, with its chords, band and recordings; the Bridge moves later |
| 2 | Click a section name and press Ctrl+D | Same as test 1 (no empty copy on top of the next section any more) |
| 3 | Ctrl+Z | The song is as before |
| 4 | Song Library > Backup > Choose the backup folder > your USB drive | A message says how many songs were backed up; the drive has a "Gospel Production Studio backup" folder |
| 5 | Change a song, wait about half a minute | "Last backup" time is updated |
| 6 | Free SFZ instruments: open a song that used a downloaded piano | The piano still plays; downloads now live in AppData\Local\GospelProductionStudio\SFZ, not in Documents |

---

## Softer breaths test (1.19.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a vocal recording > "Soften the breaths" > Normal | A message says how many breaths were made 10 dB softer |
| 2 | Play it | The breaths between lines are quieter; the singing and word endings sound the same |
| 3 | "Soften the breaths" > Almost silent | Breaths nearly gone (from the recording, not softened twice) |
| 4 | "Back to the breaths as recorded" | The original breaths are back |
| 5 | Reduce background noise after softening | The menu no longer shows [on] for breaths; soften them again if you want |

---

## A more professional band test (1.18.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Your song, Band... > Make the band again | The parts are rewritten |
| 2 | Listen to the piano across chord changes | The chords move smoothly; no chord suddenly jumps an octave up or down |
| 3 | Listen to piano, organ and guitar together | Organ is a soft pad under the piano, guitar picks above it: clearer, less "noise" |
| 4 | Where the singer rests (answers) | Short answers near the chords, not high runs at the top of the keyboard |
| 5 | Drums | The groove feels relaxed; on Worship ballad the snare sits slightly behind the beat |

---

## Brass, strings and choir test (1.17.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Free SFZ instruments list > "Orchestra: brass, strings and choir" > "Download and install" | It counts to about 1350 MB, installs, then asks which instrument to put on the track |
| 2 | Choose "Trumpets (short, punchy)" | The track is called "Trumpets (short, punchy)"; play hard: a bright, quick trumpet |
| 3 | Another track: Change instrument | "Free instruments (installed)" lists the pianos you installed and the 11 orchestra instruments |
| 4 | "String Section", hold a chord | Long, smooth strings |
| 5 | "Choir (aahs)" | A choir singing "aah" |

---

## One-click free instruments test (1.16.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a track name > Change instrument > "Free SFZ instruments to download..." | Four pianos have "Download and install"; the orchestras have "Open its download page" |
| 2 | "Download and install" next to Splendid Grand Piano | The button counts "... of about 76 MB"; then "Installing..." |
| 3 | When it finishes | The piano is on the track (named "Splendid Grand Piano"), the Instrument window shows Ready |
| 4 | Play softly and hard | Soft is gentle, hard is loud and bright |
| 5 | Open the list again | Splendid shows "Installed: use it on this track" |
| 6 | Turn off the internet and press "Download and install" on another | A clear message and "Try again" |
| 7 | Headroom or Salamander | Before loading, the app says how much memory it needs and asks |

---

## Making room test (1.15.0): an intro before the song, a section in between

| # | Test | Pass when |
|---|------|-----------|
| 1 | A song whose verse starts at bar 1: "+ Section" > "Intro with the chords of the end of the chorus" | A message says the song moved 4 bars later; a 4-bar Intro is in front with the chorus's last 4 chords |
| 2 | Look at the verse and chorus | Their chords and sections are 4 bars later, unchanged |
| 3 | Press Make the band, play from the start | The band plays the Intro, then the song as before |
| 4 | Right-click the last Chorus > "Insert a section before this one" > Bridge | An 8-bar Bridge appears; the last Chorus moves 8 bars later |
| 5 | Recordings and piano notes after the new section | They moved with their sections (still in time with the chords) |
| 6 | Undo | The song is back as it was |
| 7 | Learn, lesson 4.1 | It explains making room |

---

## SFZ instruments test (1.14.0): your own downloads

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a track name > Change instrument > "Free SFZ instruments to download..." | A list of 7 free instruments with sizes and licences; "Open its download page" opens the browser |
| 2 | Download Splendid Grand Piano, unzip it all into Documents\SFZ | A folder with a .sfz file and its samples |
| 3 | Change instrument > "Load an SFZ instrument...", choose the .sfz | The track is called "Splendid Grand Piano"; the Instrument window shows "Loading samples... %" then "Ready" |
| 4 | Play softly, then hard | Soft is gentle, hard is bright and loud (different recordings) |
| 5 | Close and reopen the song | The track still plays the same instrument |
| 6 | Change instrument on another track | "Splendid Grand Piano" is in the list under "SFZ instruments (your downloads)" |
| 7 | Rename the SFZ folder, reopen the song | The Instrument window says the file is not where it was; the track plays Studio Keys |
| 8 | Load a very large SFZ (for example Salamander) | A question says how much memory it needs before loading |
| 9 | Learn, lesson 11.16 | It explains SFZ instruments |

---

## Room reverb test (1.13.0): real rooms

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open a song made before 1.13, open the Mixer, double-click the effect on "Reverb (shared)" | It is "Room reverb", set to Church; the song still has its reverb |
| 2 | Turn up the lead vocal's Reverb send, play | The voice sounds like it is in a church: warm, no metallic ring |
| 3 | Presets: Studio room, then Cathedral | Studio room is short and close; Cathedral rings for several seconds |
| 4 | Length to 0.5, then 2 | The tail gets shorter, then much longer |
| 5 | Width to 0 with headphones | The room sits in the middle; at 1 it is wide |
| 6 | "Load a room recording..." and choose a WAV impulse response | The label shows its name; the song sounds in that room. "Built-in room" goes back |
| 7 | On a track, Effects > add "Room reverb" | It starts as a Vocal plate, mixed under the dry sound |
| 8 | Learn, lesson 11.15 | It explains the rooms |

---

## Echo and howl test (1.12.0): recording without headphones

| # | Test | Pass when |
|---|------|-----------|
| 1 | Laptop speakers on, no headphones. Arm an audio track (R) | A message explains the echo and howl; your voice is not played through the speakers (no howl) |
| 2 | Record a verse with the band playing from the speakers | On playback the band sounds doubled (an echo) |
| 3 | Right-click the recording, "Remove the band that leaked in (recorded without headphones)" | After a few seconds a message says how much quieter the band's copy is and how late it arrived; the echo is gone, the voice stays |
| 4 | Right-click again, "Back to the recording with the band in it" (or Undo) | The echo is back |
| 5 | Do step 3 on a recording made with headphones | It says the band could not be heard and changes nothing |

---

## Laptop microphone and harmonies test (1.11.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Record a verse with the laptop microphone, with a fan on | The recording has a clear hiss or hum between phrases |
| 2 | Right-click the recording, "Reduce background noise", "Normal" | A message says how far the noise was under the voice; between phrases it is much quieter, the voice sounds the same |
| 3 | Right-click again, "Reduce background noise", "Back to the original recording" | The noise is back (Undo does the same) |
| 4 | Make harmonies ("Full choir") from the cleaned recording | Alto, tenor and bass are clearly heard, a little under the lead |
| 5 | Listen where the chords change under a held or wobbly note | The harmonies change with the chord; no note sounds wrong against the chord |

---

## Key change test (1.10.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Make the band in a song with chords. Right-click the last Chorus in the Sections lane, "Key change from here", "Up a whole step" | A message names the new key, the bar and how many notes moved; a gold "Key" tag appears on the ruler at that section |
| 2 | Look at the chords after the tag | Their names are in the new key (numbers unchanged) |
| 3 | Play across the change | The music lifts a step; the drums carry on unchanged |
| 4 | Put the playhead after the change | The chord palette says "Key of" the new key |
| 5 | "Band...", "Make the band" again | The chorus is still in the new key |
| 6 | Right-click the same section, "Key change from here", "Remove the key change here" (or Undo) | Back in the song's key; the notes move back |
| 7 | Learn, lesson 11.14 | It explains the key change |

---

## Built-in bass test (1.9.0)

| # | Test | Pass when |
|---|------|-----------|
| 1 | Click the instrument line under the Bass track's name, choose "Electric Bass (built-in)" | The track stays "Bass"; the window shows Preset, Tone, Pickup, Pluck, Slap, Mute, Sub, Amp drive, Punch, Ring length, Volume |
| 2 | Play a low E softly, then hard | Soft: round and warm; hard: louder with a brighter attack |
| 3 | Hold a low note | It rings for several seconds and fades; letting go stops it quickly |
| 4 | Presets "Slap (praise break)", then "Muted Thump" | Slap: bright and clacky; Muted: short and thumpy |
| 5 | Hold a note and move the pitch wheel up | The note slides up (up to two semitones) |
| 6 | Play the same note fast, many times | No clicks between the notes |
| 7 | "Band...", Bass row, Sound: Electric Bass (built-in), Make the band | The band's bass part plays on it |
| 8 | Learn, lesson 11.13 | It explains the built-in bass |

---

## Gospel keys test (1.8.0): electric piano and organ

| # | Test | Pass when |
|---|------|-----------|
| 1 | Click the instrument line under a track's name, choose "Electric Piano (Rhodes)" | The track is called Electric Piano; the window shows Preset, Tone, Bell, Bark, Tremolo, Amp drive, Ring length, Volume |
| 2 | Play middle C softly, then hard | Soft: round and bell-like; hard: louder with a growl (bark) |
| 3 | Hold a low note | It rings for many seconds and fades slowly; high notes fade sooner |
| 4 | Hold the sustain pedal, play and let go of a chord | It keeps ringing until the pedal is released |
| 5 | Preset "Classic Suitcase" (tremolo on), headphones on | The sound moves between left and right |
| 6 | "Band...", Piano row, Sound: Electric Piano (Rhodes), Make the band | The band's piano part plays on the electric piano |
| 7 | Gospel Organ: drawbars 88 8000 000, Leslie Slow then Fast | Slow: gentle swirl; Fast: the horn speeds up in about a second, the drum more slowly |
| 8 | Organ Drive at 1 on a big chord | A warm growl, not harsh fuzz |
| 9 | Learn, lesson 11.12 | It explains the electric piano and the organ |

---

## FL Studio ideas test (1.7.0): piano roll helpers, patterns, slicer

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open a MIDI clip in the piano roll, Edit > "Draw (B) makes" > "A chord of the key", click in the grid | Three notes of a chord of the key are drawn at once (on D in C major: D F A) |
| 2 | Edit > "Draw (B) makes" > "The Chord Track's chord at that place", click | The Chord Track's chord at that bar is drawn |
| 3 | Edit > "Stay in the key", Draw one note on a black key that is not in the key | It lands on the nearest note of the key |
| 4 | Edit > "Show other tracks' notes faintly" | The other tracks' notes show faintly behind (untick to hide) |
| 5 | Select a chord, Edit > Strum > "Down, quick" | The notes start one after another, low to high; the ends stay |
| 6 | Select a held chord, Edit > Arpeggiate > "Up in 8ths" | The chord becomes notes one after another, low to high, in 8ths |
| 7 | Right-click a drum or bass clip > Pattern > "Make it a pattern", then "Repeat it 4 times" | Four copies follow it, named "Pattern 1" |
| 8 | Change a note in one copy | All copies change the same way |
| 9 | Pattern > "Make this copy unique", change it | Only that copy changes |
| 10 | Right-click an audio clip (a drum loop or a vocal) > "Slice it onto the keys" > "Where the hits are" | A new "Slices: ..." track; pressing Play sounds the same as before (the original is muted) |
| 11 | Open the slices clip, move some notes | The pieces play in the new order; the keyboard plays the pieces (C3 and up) |
| 12 | Learn, lessons 11.9 to 11.11 | They explain all of this |

---

## Band control test (1.6.0): keep, remove, replace

| # | Test | Pass when |
|---|------|-----------|
| 1 | A song with chords and sections, "Band...", press "Just my chords", "Make the band" | No piano runs, bass walk-ups or drum fills; the band still plays the style |
| 2 | Bass "Plays": Simple, Make the band | The bass plays the root on each chord change and the middle of the bar, nothing else |
| 3 | Bass "Plays": Busy, Make the band | The bass bounces between root and octave, with pickups into each chord |
| 4 | Piano "Sound": Upright Piano, Make the band | The Piano track shows Upright Piano; the notes are the same |
| 5 | "Who plays where...", Verse 1, untick Drums and Organ, Make the band | No drums or organ in Verse 1; they come in at the chorus |
| 6 | Open the band's bass clip, delete some notes, close it, "Make the band" again | The bass you edited is kept (the window says so); the other players are remade |
| 7 | Right-click the bass clip, "Play it simpler" | Only the bass changes |
| 8 | Right-click the organ clip, "Remove this player" | The organ is gone; Ctrl+Z brings it back |
| 9 | Close the song, open it again, "Band..." | Your choices (style, Plays, Sound, Who plays where) are still there |
| 10 | Learn, lesson 11.7 | "Shape the band" walks through all of this |

---

## Learn (Part 3) test (1.5.0): mastery

| # | Test | Pass when |
|---|------|-----------|
| 1 | Click Learn | 14 modules and 61 lessons; modules 11 to 14 (More tools, Project: a worship ballad, The craft, Fixing problems yourself) are at the end |
| 2 | Lesson 11.1 | Step 1 explains that the Chord Track makes no sound by itself; "Insert at playhead" and "Chords to notes..." tick their tasks; Play now sounds |
| 3 | Lesson 11.2, step 3 (drum grid open), choose Makossa | The task ticks |
| 4 | Lesson 11.4: press A on a track, then click on its line | Both tasks tick |
| 5 | Lesson 12.1: set the tempo to 70 and add sections up to six | Both tasks tick |
| 6 | Lesson 13.2: set the Studio tempo to 115 | The task ticks |
| 7 | Lesson 14.2, step 4, "Show me" | Engine & Devices opens and "Check recording delay..." glows |
| 8 | The lesson list on the right | Each step shows a whole first sentence (no lone "Remember:" or "2.") |
| 9 | Learn, "Print the handbook" | All 61 lessons are in it |

---

## Psalmist link test (1.4.0): import and export files

| # | Test | Pass when |
|---|------|-----------|
| 1 | Psalmist on the phone: Backup, "Save full backup". Send the .zip to the laptop | The file is on the laptop |
| 2 | Song Library, "Psalmist", "Import songs from Psalmist...", pick the .zip | A list of your songs with key, tempo, chords and recordings; new songs are ticked |
| 3 | Click "Import" | A summary; the songs are in the Song Library with words, key, tempo and scripture |
| 4 | Open an imported song that has a Chord Chart or Melody Writer chords | Sections and chords are on the Chord Track; a "Melody" track has the tune if you wrote one |
| 5 | A phone recording (WebM or M4A) | Kept in the song's folder under "From Psalmist" (Windows cannot play it yet) |
| 6 | Change the words, then "Psalmist", "Send ... to Psalmist", "Include an MP3" | A file "<song> - for Psalmist.zip" in Documents\Gospel Production Studio\To Psalmist |
| 7 | On the phone: Backup, Restore, pick that file, "Add what's missing" | The song shows the new words and a "Studio mix" memo; your other songs are untouched |
| 8 | A song made in the Studio, sent to Psalmist | It appears as a new song on the phone |

---

## Learn (Part 2) test: the whole course and the handbook

| # | Test | Pass when |
|---|------|-----------|
| 1 | Click Learn | 10 modules and 34 lessons: Recording, Harmony and choir, Editing and fixing, Mixing, Mastering and release, Keeping your work safe have joined |
| 2 | Lesson 5.1 with a microphone and interface | "+ Track" audio track, Input, R: each task ticks by itself |
| 3 | Lesson 5.2: record a few lines and stop | Both tasks tick when the recording appears |
| 4 | Lesson 8.1, step 2, "Show me" | The mixer opens by itself and "+ Bus" glows |
| 5 | Lesson 9.1, step 3, "Show me" (mixer closed) | The mixer opens, then the Mastering page, then "Set loudness for the whole song" glows |
| 6 | Lesson 9.3, step 3, "Show me" | Export, then the release package open by themselves; "Make the release package" glows |
| 7 | Lesson 10.1: save a version called "Before the choir" | The task ticks |
| 8 | A step whose button only appears after an earlier step (for example 6.1 step 3 before opening the harmony window), "Show me" | A short note: follow the step before first |
| 9 | Learn, "Print the handbook" | The handbook opens in your web browser: contents, every lesson with "Try it" boxes, and a quick reference. Ctrl+P, "Save as PDF" |

---

## Learn (Part 1) test: the course inside the app

| # | Test | Pass when |
|---|------|-----------|
| 1 | Look at the top bar | A gold "Learn" button beside Help |
| 2 | Click Learn | The course: 4 modules, 14 lessons, a progress bar "0 of 14 lessons done", and lesson 1.1 described on the right |
| 3 | "Start this lesson" | The page closes and a card appears at the bottom right: "Lesson 1.1, Step 1 of 7" |
| 4 | "Show me" | The Song Library button glows gold for a few seconds |
| 5 | Next, then do each "Your turn" (click Studio, Engine & Devices, open Help...) | Each task gets a green tick by itself, and Next turns gold |
| 6 | Press Next without doing a task | A gentle "Not done yet" note; pressing Next again skips it |
| 7 | Drag the card by its top edge | It moves and stays where you put it |
| 8 | Finish the lesson | "Lesson 1.1 done" with "Next lesson"; in Learn, 1.1 has a green tick and the bar moves |
| 9 | Lesson 2.1 | You make the "Practice Song" yourself (+ New Song, title, key G major, 80 BPM): each step ticks |
| 10 | Lesson 4.2, step 4, "Show me" | The band window opens by itself and "Make the band" glows |
| 11 | Close the app in the middle of the course, start again, Learn | Your ticks are still there; the first lesson not done is selected |
| 12 | In Learn, "Start the course again" | All ticks cleared; your songs are untouched |

---

## Step 34 test: A livelier band

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open a song with chords and sections (Verse 1, Chorus, Verse 2, Chorus), click "Band..." | Three new switches: "Answer the singer", "Drum variety", "The song grows", all ticked |
| 2 | Make the band, play the whole song | The first verse has no guitar or organ (only piano, bass, drums); they come in at the chorus |
| 3 | Listen to each new section | A cymbal crash on the first beat of every section; the band gets a little louder in the bar before it |
| 4 | Listen to a chorus closely | Soft "ghost" taps on the snare between the main beats; an open hi-hat at the end of every 4 bars |
| 5 | Listen to the last chorus | Louder than the first, the piano sparkles an octave higher, a crash every 4 bars |
| 6 | No melody yet: listen at the end of each 4-bar phrase in a verse or chorus | A short run on the piano (or guitar, or a bass walk), ending on a note of the chord |
| 7 | Record or draw a melody on a track called "Melody" (or "Lead", "Vocal"), then Make the band again | The runs now fall in the gaps where the singer breathes, never on top of the singing |
| 8 | Untick the three switches, Make the band | The band plays as before Step 34 (steady, the same every bar) |
| 9 | A long song (5 minutes or more) | The piano stays in the middle of the keyboard to the end (it used to climb higher and higher; fixed) |

---

## Steps 43-44 test: Versions, backups and recovery

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open a song in the Studio | A "Versions" button at the right of the song title |
| 2 | Versions | A list with "When the song was opened" (and earlier ones) |
| 3 | "Save a version now...", type "Before the choir", Enter | It appears at the top, in gold, with your name |
| 4 | Make a change (delete a track), then Versions, choose "Before the choir", "Go back to this version", "Go back" | The song is back as it was, the deleted track returns. The list also has "Before going back..." with your changed song |
| 5 | Work 10+ minutes on a song | A "During work (every 10 minutes)" version appears |
| 6 | **Power cut test:** open a song, wait 15 s, then switch the laptop off at the button (or end the app in Task Manager) | Starting again says "Welcome back... did not close properly"; "Open the song" opens it with your work |
| 7 | **Power cut while recording:** arm a track, record 20 s, then end the app in Task Manager during the recording | Starting again mentions the recording; after "Open the song" it is on a track "Rescued recording" where you started |
| 8 | Close the app normally, start again | No "Welcome back" message |
| 9 | Song folder (Documents/Gospel Production Studio/Songs/...) | A "Versions" folder with small .tracktionedit files |

---

## Step 33 test: Editable harmony notes

| # | Test | Pass when |
|---|------|-----------|
| 1 | Right-click a sung clip > Harmony and choir stacks | The panel is taller; under the picture: "Click a coloured note in the picture to change it" and buttons ▲ ▼ Chord note ▲ Chord note ▼ Automatic, Reset all edits |
| 2 | Click a coloured note (e.g. a blue Tenor note) | A gold frame around it; the line says e.g. "Tenor, note 1 of 16 (melody A3): sings D3" |
| 3 | Press ▲ twice (or the Up key) | The note moves up; the line says "sings E3, moved by hand (the app chose D3)"; a white edge marks it |
| 4 | "Chord note ▼" (or Shift + Down) | It jumps to the next lower note of the chord |
| 5 | Drag a note up or down | It follows the mouse in semitones |
| 6 | Left / Right keys | Go to the previous / next note of that part |
| 7 | "Make the harmonies", play | The parts sing your changed notes; the rest as before |
| 8 | Close the panel and open it again | Your changes are still there; "Automatic" undoes one, "Reset all edits" all |

---

## Step 28 test: Recording delay

You need: your audio interface, and one cable (guitar or mic cable) from **Output 1** to **Input 1**.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Engine & Devices: a new row "Recording delay fix: not measured" and a button "Check recording delay..." | Both are there |
| 2 | Speakers down, cable in, Input 1 gain at the middle, press "Start the check" | After about 3 seconds: "Measured round trip: ... ms. Your driver reports ... ms. So recordings land ... ms late" |
| 3 | Press "Measure again" two or three times | The numbers stay the same (within 0.1 ms) |
| 4 | Press "Use ... ms correction", remove the cable | "Recording delay fix" on the Engine page shows the value |
| 5 | Close and reopen the app | The correction is still there |
| 6 | Record yourself clapping along to the click, zoom in | The claps sit on the beat lines (before, they were slightly after) |
| 7 | Without the cable, press Start | It says the test sound did not come back (nothing breaks) |

Change the interface, the driver (ASIO/Windows) or the buffer size? Measure again.

---

## Licence

Gospel Production Studio is free software under the **GNU AGPL version 3** (LICENSE.md). It is built on
JUCE (AGPLv3), Tracktion Engine (GPLv3), the ASIO SDK (GPLv3) and LAME (LGPL); all credits are in NOTICES.md,
which the installer also copies next to the app. Because the source code is in this public repository,
sharing the app and its releases follows these licences at no cost.

---

## Logo test

| # | Test | Pass when |
|---|------|-----------|
| 1 | Run the new Setup file | The installer window shows the gold level-meter cross |
| 2 | Desktop shortcut, Start menu, taskbar while the app runs | All show the logo instead of the plain Windows program icon |
| 3 | Top-left of the app | The logo, "GOSPEL" and "PRODUCTION STUDIO" in gold |
| 4 | Settings > Apps (uninstall list) | The logo next to Gospel Production Studio |

The logo files for posters, flyers and social media are in the Branding folder (see Branding/README.txt).

---

## Step 32 test: Real drummers

The GitHub build now reads the Groove MIDI Dataset (Google LLC, CC BY 4.0: about 1,150 performances by 10 drummers) and builds the feels into the app. In the build log, the step "Real-drummer feel" lists each style with how late or early its snare is, e.g. "Gospel: 40 performances; snare on 2 and 4 +6 ms". Please send me that part of the log.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Drum grid on a Drum Kit track: Humanise | A menu: "A little, at random", then "Feel of real drummers" with Gospel, Soul, Funk, Highlife, Afrobeat, Afro-Cuban, Reggae... and "Back to the grid" |
| 2 | Start from "Praise (mid tempo)", choose "Gospel feel", play | It sounds played: snare and hi-hat sit like a real drummer's; the bottom line says how many performances the feel comes from |
| 3 | A Cameroon groove (e.g. Makossa) with "Afrobeat feel" or "Highlife feel" | Works on African grooves too |
| 4 | "Back to the grid" | The timing is exact again |
| 5 | Groove, "Played by real drummers", Gospel 1 | Two bars played by a real drummer fill the clip |
| 6 | Drum Kit track with the African Percussion pack downloaded: a groove with congas or shakers | The congas and shakers are the recordings (before this step they were built-in on the Drum Kit) |
| 7 | Undo after a feel | Back to before |

---

## Step 31 test: Recorded African percussion

**First, once:** run "Build sound packs" again on GitHub (Actions tab). Its log lists, for each percussion sound, how many recordings it found, e.g. "63 conga open -> 6 recordings" or "-> built-in". Please send me that part of the log.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Before downloading: a track with African Percussion | Shows "African Percussion (built-in sound)" and sounds exactly as before |
| 2 | Sounds: download "African Percussion" (Percussion group) | Downloads; size shown |
| 3 | Play a Makossa or Assiko groove on the African Percussion track (drum grid, "Groove") | Congas, shakers, bells and claps are real recordings; djembe and talking drum are the built-in sounds |
| 4 | Play soft and hard notes on the conga rows | Hard hits sound different (not only louder) |
| 5 | Balafon track: play a scale | Recorded balafon; any note outside its range still sounds (built-in) |
| 6 | Open a song from before with percussion or balafon | Same volume; recorded where the pack has the sound |
| 7 | Listen honestly | Tell me any sound that is too loud, too soft or the wrong instrument |

---

## Step 30 test: Recorded guitars

**First, once:** on GitHub open Actions, choose "Build sound packs", press "Run workflow" and wait for the green tick (it rebuilds all the packs on GitHub's computers, about 30-60 minutes). Then build the installer as usual.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Before downloading: "+ Track", choose Clean Electric Guitar | The track is called "Guitar" and shows "Clean Electric Guitar (built-in sound)". It plays the same guitar as before |
| 2 | Sounds (top right) | A "GUITARS" group with Clean Electric Guitar and Nylon Guitar, each with its size |
| 3 | Download Clean Electric Guitar, then play the guitar track | The "(built-in sound)" note goes away and you hear a real recorded electric guitar. Soft and hard notes sound different, not just quieter |
| 4 | Make the band (Band...) with Guitar ticked, play it | The band's guitar uses the recorded guitar |
| 5 | Open a song made before this version that has a guitar track | Same volume as before; it now plays the recorded guitar if the pack is downloaded |
| 6 | Download Nylon Guitar; change a track to Nylon Guitar | A soft classical guitar for worship ballads |
| 7 | Listen honestly | Tell me if any notes sound out of tune, too quiet or noisy: the nylon recording is older (2008), and I can swap or fix notes |

---

## Step 27 test: Tests on GitHub

Every run of "Build Windows Installer" now also runs the app's automatic tests (about 120 checks) on Windows.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Run the workflow from the Actions tab and wait for it to finish | A green tick. The run's page shows "Automatic tests passed" with "Summary: ... ok, 0 FAILED" |
| 2 | Open the Releases page | The new release is there and says "All automatic tests passed on Windows" |
| 3 | On the run's page, under Artifacts | "test-results-1.0.5" holds the full list of checks |

**If you see a red cross:** the run's page says which checks FAILED. The Release is not published, so the app's Updates button will not offer that build. The installer is still under Artifacts for checking. Send me the failed lines (or the test-results file) and I will fix them.

---

## Step 26 test: Small fixes

| # | Test | Pass when |
|---|------|-----------|
| 1 | Look at the top-left title and the bottom line | Only the page name (STUDIO, SONG LIBRARY) and "Press F1 for help · Space to play or stop": no "Stage" or "Step 22 of 22" |
| 2 | Click "+ Track" and choose Gospel Organ in a song that already has an Organ track | The new track is called "Organ 2" |
| 3 | Change that track's instrument to Grand Piano | The track is renamed "Piano" (or "Piano 2") |
| 4 | Rename a track yourself (e.g. "Sister Grace solo"), then change its instrument | Your name stays |
| 5 | Open a song from an earlier version that has a track called "Instrument 6" | It now shows the instrument's name, e.g. "Organ" |
| 6 | Open the Mixer on your 1366 x 768 laptop with 12 or more tracks | Strips narrow a little so about 14 fit; the rest are a short scroll away |
| 7 | GitHub build log | No warnings from the app's own code |

---

## Step 25 test: Disk clean-up

| # | Test | Pass when |
|---|------|-----------|
| 1 | Split a recording into stems twice, delete the first set of stem tracks, save, close, open the song again | The song line shows "Cleaned away 4 old files (... freed)" for a few seconds, and the song's Audio/Stems folder only holds the stems still on tracks |
| 2 | Open the same song again | No clean-up message: nothing left to clean |
| 3 | Check your own recordings, imported songs and loops in the Audio folder | All still there: only unused files in the Stems, Harmony, Tempo and Timed folders are ever removed |
| 4 | Remove all the harmony parts of a song, close and open it | The empty Harmony folder is gone too |

---

## Step 24 test: Safe closing

| # | Test | Pass when |
|---|------|-----------|
| 1 | Nothing running | Close the app: it closes at once, as before, and the song is saved |
| 2 | Still working | Start "Split into stems" on a long song (or Make the harmonies, an export, a sound pack download), then close the app: a box says what is still working, with "Close when finished", "Stop and close" and "Keep working" |
| 3 | Close when finished | The title bar says "closing when the work is finished...". When it is done (the stems appear), the app saves and closes by itself |
| 4 | Stop and close | The app stops the work and closes within a few seconds. Open the song again: no half-made stems or harmonies are left |
| 5 | Keep working | The box closes and the work carries on |
| 6 | Recording | Close while recording: the take is finished and kept in the song |
| 7 | After a power cut | Files that were half-written when the computer switched off are cleaned away the next time the song opens |

---

## Step 23 test: Recordings follow tempo changes

| # | Test | Pass when |
|---|------|-----------|
| 1 | The question | In a song with a recording, change the Tempo: a box asks "Stretch them" or "Leave them". It is asked once per song |
| 2 | Stretch them | Change the tempo with + a few times: after about a second the song line says "Stretching N recordings to ... BPM", then the clips get shorter or longer and stay on the same bars. Play: the voice stays with the band and the click, at the same pitch |
| 3 | Back again | Return to the tempo you recorded at: the untouched original recording plays again |
| 4 | Leave them | Right-click the Tempo > "Stay where they are in time", change the tempo: recordings do not move at all (for an imported song you want to learn) |
| 5 | Loops | Loops that follow the tempo still follow it as before |
| 6 | Timing correction | A recording with timing correction, stretched to a new tempo, then "Remove timing correction": the uncorrected take comes back, stretched to the current tempo |

---

## Plan Step 22 test: Chord detection, stems and the help assistant

| # | Test | Pass when |
|---|------|-----------|
| 1 | Find the chords | Import a song (or record one) at bar 1, with the song's Tempo set to match. Right-click the clip > "Find the chords (put them on the Chord Track)...": after a few seconds the panel lists the chords bar by bar with their numbers, the key the music seems to be in, and the recording's tempo |
| 2 | Tempo warning | If the song's tempo is different from the recording's, the panel says so (set the Tempo, line the clip up with bar 1, try again) |
| 3 | On the Chord Track | "Put them on the Chord Track" replaces the chords in that range. Ctrl+Z takes them away. Chords marked "not sure" are worth checking by ear |
| 4 | MIDI | Right-click a MIDI clip > "Find the chords...": works the same, from the notes |
| 5 | Stems | Right-click a stereo song > "Split into stems (voice, drums, bass, other)..." > "Split into stems": the percentage counts up, then four tracks appear under it (Voice, Drums, Bass, Other) and the original is muted. Solo each one |
| 6 | Stems add up | Un-mute the original and mute the four stems, then swap: it sounds the same |
| 7 | Help | "Help" at the top (or F1): type a question in English or French ("how do I record my voice", "comment enregistrer", "makossa", "distrokid"). The best answers are listed; click one to read the steps |

---

## Plan Step 21 test: African and Cameroonian groove pack

| # | Test | Pass when |
|---|------|-----------|
| 1 | Groove menu | Open a Drums clip (drum grid) > "Groove": grooves are grouped under Church, Cameroon, West Africa, Central Africa and Fill. Other time signatures are in their own submenu |
| 2 | Cameroon | Makossa (classic), Makossa (modern dance), Assiko (Bassa, bottle), Bend skin, Mangambeu (Bamileke); in 6/8 Bikutsi (6/8, fast); in 12/8 Njang (North-West) |
| 3 | West and Central Africa | Highlife (Ghana classic), Ghana praise (kpanlogo feel), Afrobeat, Nigerian praise (Igbo, ogene), Yoruba praise (talking drum), Soukous / Ndombolo, Rumba congolaise, African 12/8 worship (bell); fills: djembe and talking drum, congas |
| 4 | Percussion rows | Choosing an African groove adds rows under Kick: djembe, congas, talking drum (high, low, rise, fall), bells, shaker, tambourine, claves (bottle), woodblock. "Show the African percussion rows" in the Groove menu shows them on any clip |
| 5 | Sound | Press Play: the Drum Kit plays the congas, shakers, bells and talking drum itself (no download needed). The talking drum rise and fall really bend the pitch |
| 6 | Own track | "+ Track" > "African Percussion" for a separate percussion track (its own fader), or "Balafon" for a melodic balafon you play on the keys |
| 7 | Band styles | "Band..." has new styles: Bikutsi praise, Assiko praise, Bend skin praise, Mangambeu praise, Njang worship (12/8), Nigerian praise (Igbo), Yoruba praise (talking drum), Afrobeat praise, Soukous praise, Congolese rumba worship, African 12/8 worship. Makossa praise and Highlife praise now use the new grooves |
| 8 | Fills | With an African style, the fill before a new section is djembe slaps ending with a talking drum call, then a crash |

---

## Plan Step 20 test: Backing band that follows your chords

Put chords on the Chord Track (a progression from the palette is quickest) and, if you like, Verse and Chorus in the Sections lane.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | "Band..." (next to Snap): the panel says how many chords it will play, in which key and bars, and lists your sections |
| 2 | Styles | Praise (mid tempo), Worship ballad, Gospel shout (fast), Praise shuffle, Makossa praise, Highlife praise, Afro-worship, Hymn (traditional), 6/8 worship, 12/8 slow gospel. Styles for another time signature are greyed out. Each has a one-line description with a tempo range |
| 3 | Players | Bass, Piano, Organ, Guitar, Drums. Each shows the track it will play on, or "new track" |
| 4 | Make | "Make the band": one clip "Band: <style>" on each player's track; missing tracks are added (Guitar gets the new Gospel Guitar). Press Play: everyone follows the chords |
| 5 | Sections | With "Follow the sections": verses and intro lighter (fewer notes, softer), choruses, bridges and vamps fuller |
| 6 | Fills | In the bar before each new section: the bass walks up to the new chord, the piano plays a run up to it, the drums play a fill and a crash lands on the new section |
| 7 | Ending | The last chord: everyone plays it together and holds it, with a crash |
| 8 | Editable | Open any band clip in the piano roll (or the drum grid): every note can be changed |
| 9 | Again | Change chords or style and press "Make the band" again: the band clips are replaced, no extra tracks. "Chords to notes" clips on those tracks are replaced too; your own clips are kept and the panel tells you if they overlap |
| 10 | Remove | "Remove the band" removes only the band's clips; Ctrl+Z brings them back |
| 11 | Guitar | "+ Track" > "Clean Electric Guitar" or "Nylon Guitar": play the on-screen keyboard. Short notes sound muted ("chick"), long notes ring |

---

## Plan Step 19 test: Harmony generator and choir stacks

Record (or import) one lead vocal, with chords on the Chord Track.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Right-click the vocal clip > "Harmony and choir stacks...". The panel shows the key, how many chords it follows and "Melody: N notes, from ... to ..." |
| 2 | Preview | The box shows the melody in gold and each ticked part in its colour. Tick and untick parts: the preview changes at once |
| 3 | Ready-made | "Choose a ready-made choir...": Full choir, Big choir, Gospel trio, Close harmony, Duet, Thirds and sixths, Lead sings low, Unison choir. Each ticks its parts and sets the singers |
| 4 | Make | "Make the harmonies": the percentage counts up, then one track per part appears under the lead (Alto, Tenor, Bass...), all through a Choir bus (or the bus the lead already uses) |
| 5 | In tune | Play: every part sings the words of the lead on its own notes, in tune with the chords. The bass follows slash chords (C/E gives E) |
| 6 | A real choir | Singers 3, Tight - loose 70 %: each part is wider in stereo and sounds like several people. Tight 0 % with 1 singer sounds like one clean studio singer |
| 7 | Tone | Tenor, bass and octave below sound deeper and darker than the lead, not like the lead slowed down |
| 8 | Follow new chords | Change a chord on the Chord Track, open the panel again, "Make the harmonies": the same tracks are updated (no new tracks), following the new chord. Your fader levels and effects on them stay |
| 9 | No chords | On a song with an empty Chord Track, the parts follow the key (the panel says so) |
| 10 | Remove | "Remove the harmony tracks" removes them; Ctrl+Z brings them back |
| 11 | Refused | A clip with several takes, or one played faster, says what to do first |

---

## Plan Step 18 test: Release package for distributors

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Export > "Release package for distributors...". Left: the song's details. Right: cover, "Ready for the stores?" and "Make the release package" |
| 2 | Filled in | Title, lyrics (from the song's lyrics), release date (4 weeks from today) are filled in. The artist name is remembered for the next song |
| 3 | Details | Version, Featuring, Songwriters (real full names), Producer, Mixed and mastered by, Label, Sub-genre (Contemporary Gospel, Praise & Worship, African Gospel, Makossa Gospel...), Language (English, French, Pidgin, Ewondo, Duala...), ISRC, UPC, Clean/Explicit, copyright lines, preview start |
| 4 | Checks | Red lines first: "feat." in the title, a missing songwriter, a wrong ISRC (12 characters, like CM-ABC-26-00001) or UPC (the last digit is checked), a cover that is not square or too small. Orange: release less than a week away, cover under 3000 |
| 5 | Cover | "Choose cover art...": a square JPG or PNG. Bigger than 3000 x 3000 is saved as 3000 x 3000 |
| 6 | Make it | "Make the release package": a few seconds later a folder in Documents/Gospel Production Studio/Releases with: the master WAV (24-bit, 44.1 kHz), a 320 kbps MP3 with the title, artist, songwriter, copyright, ISRC and cover inside, "Cover (3000x3000).jpg", "Lyrics.txt", "Song details.txt" |
| 7 | Audio checked | After it is made: length, peaks (red if the master clips), loudness, and silence at the start (orange if more than 2 s) |
| 8 | Accents | A title like "Jesus est la" with French accents shows correctly in the MP3 on a phone |
| 9 | Saved | Close and open the page again: everything you typed is still there (it is saved with the song) |

---

## Plan Step 16 test: Analysers and reference track

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Mixer > Master strip > "Analyser". The page shows Spectrum, Tone balance, Stereo and Loudness |
| 2 | Live | Press Play on the page: the gold curve moves with the music (deep bass on the left, air on the right); Loudness "Now" and "Since you pressed Play" fill in |
| 3 | Whole song | "Measure my whole mix": a few seconds later the white curve shows the whole song and "Measured: -14.5 LUFS, 132 s" |
| 4 | Reference | "Choose a reference song..." (an MP3 or WAV of a gospel song you like). Its blue curve appears, with "Reference -9.8 LUFS, played down 4.7 dB to match your mix" |
| 5 | A/B | While playing, click "B: Reference" and "A: Your mix": the switch is smooth (no click) and both play equally loud, so you compare the sound and not the volume |
| 6 | Line up | "Reference starts at": move it so the reference's chorus plays when your chorus plays |
| 7 | In words | Below: "Bass: 3.2 dB more than the reference...", "Loudness: your mix is 4.7 dB quieter... Mastering can bring it up", "Stereo: narrower" |
| 8 | Tone balance | Five bars (Bass, Low mids, Mids, Presence, Air): green = close to the reference, orange = a little off, red = far off |
| 9 | Safe | Export the song with "B: Reference" on: the file has only your mix. Leaving the page always switches back to A. The reference is remembered with the song (not copied into it) |

---

## Plan Step 14 test: Buses and sidechain

| # | Test | Pass when |
|---|------|-----------|
| 1 | New bus | Mixer > "+ Bus" (top right): Choir bus, Vocal bus, Band bus, Drum bus or an empty Bus. It appears after the tracks, with its own effects and fader ("Choir bus" comes with EQ and a glue compressor) |
| 2 | Send into it | Under each track's name in the Mixer, click "-> Master" and choose the bus. The track now shows "-> Choir bus"; the bus shows "Bus - 2 tracks". Also from the track menu in the timeline: "Output" |
| 3 | One fader | Moving the bus fader turns all its tracks up or down together; muting the bus mutes them all; effects on the bus act on the blend |
| 4 | Remove | Click the bus name > "Remove the bus": its tracks go straight to the master again. Ctrl+Z works |
| 5 | Export | Stems: tracks in a bus come out together as one stem named after the bus |
| 6 | Ducking | Right-click the Bass track > "Duck under another track (sidechain)" > Drums. The bass dips a little on each kick (the header says "(ducks)") |
| 7 | Voice over music | On a music track or bus, duck under the voice track with "Music dips under the voice (smooth)": the music drops while someone speaks and comes back after |
| 8 | How | "How": Gentle, Kick pushes the bass (tight), Music dips under the voice (smooth), Strong pump (dance praise). "Off" removes it |

---

## Plan Step 13 test: Timing correction

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Right-click a recorded clip (voice, guitar, drums) > "Timing correction (line up to the beat)...". A panel opens next to the clip |
| 2 | Note starts | "Found N note starts": grey marks show where each word or note starts now, gold marks where it will go, over the grid lines |
| 3 | Grid | "Line up to": 1/4, 1/8, 1/8 triplets (shuffle, 12/8), 1/16, 1/16 triplets |
| 4 | Strength | 100 % = exactly on the grid (stiff); 40-60 % tightens but keeps the human feel |
| 5 | Leave alone | Note starts already within 10 ms (or what you choose) are not touched |
| 6 | Find | "More note starts" for soft singing, "Fewer" if it finds breaths or noises |
| 7 | Apply | Press Apply, play: late and early words are now tighter, the voice sounds the same (nothing cut, no clicks) |
| 8 | Again | Apply again with other settings: it always starts from the original recording. "Remove timing correction" brings the original back; Ctrl+Z also works |
| 9 | Safe | A clip played faster or slower, a loop that follows the tempo, or a clip with several takes says what to do first instead |

---

## Plan Step 12 test: Vocal chain, de-esser and ASIO

| # | Test | Pass when |
|---|------|-----------|
| 1 | Vocal chain | Right-click a vocal track > "Vocal chain": choose "Lead vocal: warm worship". The track gets EQ, Compressor and De-esser, and its Rev and Dly knobs in the Mixer are set (-12 and -24 dB) |
| 2 | Kinds of voice | Also: bright and modern, low voice (men), high voice (women, children), choir and backing vocals, preaching and spoken word |
| 3 | Change | Choosing another chain replaces the first one (never two sets). "Remove the vocal chain" takes it off. Ctrl+Z undoes |
| 4 | Fine tune | Each part opens with its own presets ("Starting point..."); effects you added yourself are left alone |
| 5 | De-esser | Mixer > "+ Effect" > De-esser. Sing "sister, Jesus saves": the bar "Turning the S down" moves on S sounds only, and the S is softer while the vowels sound the same |
| 6 | Settings | Frequency (about 5.5 kHz for men, 7.5 kHz for women), Threshold (lower = acts more), Range (the most it turns down) |
| 7 | ASIO | Audio Setup > "Audio device type" now lists **ASIO**. With your audio interface's ASIO driver, latency drops below 10 ms. (If ASIO is not listed, open the GitHub build log, step "Download the ASIO SDK", and send it to Claude) |

---

## Stage 2, Step 18 test: Your own sounds and loops

| # | Test | Pass when |
|---|------|-----------|
| 1 | My Sounds | "+ Track" > "My Sounds (your own samples)": a new track and its window open, saying "No sounds yet" |
| 2 | Add | "Add sounds..." (choose several files) or drag audio files onto the window: each sound gets its own key, from C3 up. The files are copied into the song's "Sounds" folder |
| 3 | Hit | A choir "hey!", horn stab or cymbal swell set to "Hit" plays all the way through on its key, even with a short tap |
| 4 | Melodic | One note of a flute or a voice "ooh" set to "Melodic": it covers two octaves and plays in tune ("recorded on C5" shows the note it found) |
| 5 | Edit | Change a sound's key, volume or name (double-click the name); "Play" lets you hear it; "Remove"; Ctrl+Z brings it back |
| 6 | Drop on track | Drag audio files onto the My Sounds track in the timeline: they are added to its sounds |
| 7 | Import a loop | Right-click an audio track > "Import a loop (follows the song's tempo)...": a loop named like "Shaker 96bpm" is placed at the playhead and fills at least 4 bars |
| 8 | Tempo | Change the song tempo: after a moment the loop is remade and still fits its bars, with no drift (thin lines show where it repeats) |
| 9 | Its tempo | Right-click the loop > Loop: "twice as fast", "half as fast" or "Type its tempo..." if the guess was wrong |
| 10 | Key | Loop > "Its key" (found from names like "Guitar riff G"), then "Follow the song's key": change the song key and the loop moves to it |
| 11 | Repeat | Loop > Repeat 1, 2, 4, 8 times or "to the end of the song" |
| 12 | Drop | Drag an audio file from your folder onto an audio track (or empty space for a new track). A loop with its tempo in the name follows the tempo by itself |
| 13 | Stop | Loop > "Follows the song's tempo (click to stop)": it plays at its own speed again |

---

## Stage 2, Step 17 test: Drum programming

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Double-click a clip on the Drums track (or right-click the lane > "New empty clip here"): the drum grid opens with Crash, Ride, Hats, Toms, Snare, Clap, Kick, Tambourine, Shaker, Cowbell |
| 2 | Hits | Click a box: the drum plays and the box lights up. Click again: it goes. Drag along a row to paint many. Shift-click: accent (white dot). Right-click: Accent / Normal / Soft / Ghost |
| 3 | Hear | Click a drum name on the left: you hear that drum |
| 4 | Groove | "Start from a groove": Gospel 16ths (ghost notes), Praise shuffle, Church shuffle, Makossa, Highlife, Afro-worship... 6/8 worship and Bikutsi are under "Other time signatures" (or show directly in a 6/8 song) |
| 5 | Length | The bars box (1, 2, 4, 8, 16 bars) makes the clip longer. "Repeat bar" copies bar 1 (or the chosen bar) to the end |
| 6 | Fill | Click a bar number at the top to choose it, then "Add a fill": Snare roll, Toms down, Triplet run, Kick and snare build, Stop (break), Crash on the next 1 |
| 7 | Swing | Swing 0 to 100 %: the off-beats move late (66 % is a full shuffle). The boxes stay where they are; play to hear it |
| 8 | Feel | "Humanise": small changes in timing and strength so it does not sound like a machine |
| 9 | Play | Press Play: the column being played is highlighted and the grid follows the song |
| 10 | Undo | Ctrl+Z / Ctrl+Y work inside the grid. Esc or "Close" returns to the tracks |
| 11 | Piano roll | "Piano roll" opens the same clip in the piano roll; its "Drum grid" button brings you back |

---

## Stage 2, Step 16 test: Vocal tuning

| # | Test | Pass when |
|---|------|-----------|
| 1 | Add | Right-click Lead Vocal > "Vocal tuning (correct the pitch)...": the Vocal tuning window opens. (Also in Effects and in the Mixer's "+ Effect") |
| 2 | Key | "Key" says "Follow the song" with the song's key, for example "Ab major". Change the song's key: it follows |
| 3 | Watch | Play a recorded vocal: the grey line is what was sung, the gold line is what you hear; "Singing G4 +23 cents -> heard G4 (in tune)" |
| 4 | Natural | Strength 80 %, Speed "natural": flat or sharp notes come into tune, but slides and vibrato stay human |
| 5 | Runs | "Notes: key + blue notes" lets gospel runs use the b3 and b7 without being pulled to the wrong note |
| 6 | Robotic | Speed all the way right ("robotic"), Strength 100 %: the hard, stepped effect |
| 7 | Voice | "Lower voice (men)" for low singers, so the low notes are found |
| 8 | Off | "On" button switches it off to compare; Ctrl+Z undoes changes; settings are saved with the song |
| 9 | In time | The tuned voice stays in time with the band (the delay is compensated automatically) |

---

## Stage 2, Step 15 test: Mastering

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Mixer > on the Master strip press **Mastering** (gold when it is on). The Mastering page opens with "Back" |
| 2 | Start | Choose a starting point, for example "Worship ballad": Mastering turns on and the sliders move |
| 3 | Set loudness | Choose the loudness ("Streaming -14 LUFS" for YouTube, Spotify and Boomplay; "Loud -11" for an uptempo song) and press **Set loudness for the whole song**: after a few seconds it says "Done: the whole song measures ... LUFS" |
| 4 | Meters | Play the song: the big number shows the loudness now; "Highest peak" never goes above -1 dB |
| 5 | Compare | Press "Compare: hear before" while playing: you hear the song without mastering at the same loudness, so you judge the real difference. Press again for after |
| 6 | Tone | Warmth (body), Clarity (voices forward), Air (sparkle): each changes the sound gently. Double-click a slider to reset it |
| 7 | Glue and width | Glue makes the band sound together (the "Glue working" bar moves on loud parts); Width makes it wider |
| 8 | Push | Push up: louder; if the "Limiter working" bar goes past about 6 dB, a note says to lower Push |
| 9 | Export | Export the song: the Export page says "Loudness is set by Mastering", and the MP3 sounds like the mastered song |
| 10 | Off | Untick "Mastering on": the song plays as mixed. Everything is saved with the song |

---

## Stage 2, Step 14 test: Bounce and export

**Before building:** this step changes the Windows workflow once (it adds the MP3 encoder). Replace the text of `.github/workflows/build-windows.yml` with `build-windows-workflow.txt`.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | In the Studio press **Export**: the Export page opens with "Back" |
| 2 | MP3 of the song | "The whole song", "MP3 320 kbps", "Ready to share" ticked, fill in Artist, press Export: a progress bar, then "Done!". "Open folder" shows the MP3 in Documents\Gospel Production Studio\Exports\(song name) |
| 3 | Play it | The MP3 plays on the phone and in WhatsApp, at a similar loudness to songs on streaming services, with the title and artist shown |
| 4 | Smaller file | "MP3 192 kbps": the file is about 40% smaller |
| 5 | Studio master | "WAV 24-bit": a large WAV with the full quality |
| 6 | Stems | "Each track on its own", WAV 24-bit: one file per track ("Song - Lead Vocal.wav" and so on), all the same length from the start of the song, so another studio can line them up |
| 7 | Loop | Set the loop around the chorus, choose "Only the loop range": just the chorus is saved |
| 8 | Stop | Press Stop during a long export: it stops and no half-made file is left |
| 9 | Too loud | Push a fader far up and export "as mixed" (Ready to share unticked): a message says which part clips and what to do |
| 10 | Freeze | Right-click a heavy track (many plugins) > "Freeze": it shows FROZEN and the computer works less. "Unfreeze" to change it again |
| 11 | Names | Exporting again never overwrites: the new file is called "Song (2).mp3" |

---

## Fixes in 0.12.1

| # | Fix | Check |
|---|-----|-------|
| 1 | Sound Library, Plugins and Audio & MIDI Setup open as pages inside the window, with a "Back" button (Esc works too). They can no longer open behind the main window | Open each one from the top bar, then press Back |
| 2 | Plugin windows always stay in front of the main window | Open a VST3 plugin's window, click the main window: the plugin stays visible |
| 3 | The organ no longer distorts into noise on chords: the overdrive was far too hot. Drive now adds warmth at the normal setting and growl only when turned up | Play big chords on the Organ track: clean and warm. Turn Drive up in the organ panel for grit |

---

## Stage 2, Step 13 test: Automation

| # | Test | Pass when |
|---|------|-----------|
| 1 | Show a lane | Click **A** on a track: a lane opens under it showing "Volume" as a dashed line |
| 2 | Draw | Click in the lane at bar 9 (high), bar 13 (low): a line joins the points. Play: the volume follows the line, and the fader moves by itself |
| 3 | Edit points | Drag a point (it shows the value, for example "-12.0 dB"); hold Shift to move without snapping; double-click or right-click a point to remove it |
| 4 | Choose the setting | Click "Volume" in the track header: choose Pan, Reverb send, Delay send, or a setting of an effect or plugin (for example EQ > Mid gain 2). A dot marks settings that already have a line |
| 5 | Last chorus lift | On Choir draw the volume a little higher from the last chorus; on Lead Vocal raise "Reverb send" on the final note |
| 6 | Record by hand | Turn on **Write** (red), play the song and move a fader in the Mixer (or a track's volume slider): when you let go, the movement has become points in the lane. Turn Write off when done |
| 7 | Clear | Right-click in the lane > "Remove all points on this line" |
| 8 | Hide | Click A again (or right-click > Hide): the lane closes, the automation still plays. The A turns gold on tracks that have automation |
| 9 | Undo and save | Ctrl+Z undoes point changes; switching songs and back keeps everything |

---

## Stage 2, Step 12 test: The mixer

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | In the Studio press **Mixer** (or X): every track has a strip, then Reverb and Delay (shared), and Master on the right. "Tracks" (or X) goes back |
| 2 | Faders | Play the song and move a fader: that part gets louder or softer, the meter moves, the dB value shows. Double-click: back to 0 dB |
| 3 | Meters | Green while normal, amber near the top, red when too loud. The little bar at the top of a meter turns red after clipping (click it to clear) |
| 4 | Pan | Turn Pan on the organ left and the piano right: they separate in headphones |
| 5 | Shared reverb | Turn "Rev" up on Lead Vocal and Choir: they sound as if in the same church. Turn it fully left (or double-click) for "off" |
| 6 | Shared delay | Turn "Dly" up on Lead Vocal: echoes in time with the song |
| 7 | Reverb room | Click "Reverb" on the Reverb strip: choose a starting point (Small room, Church, Big cathedral) |
| 8 | Built-in effects | On Lead Vocal click "+ Effect" > "EQ (4 bands)", then choose the starting point "Lead vocal: clear"; add "Compressor" > "Lead vocal: gentle" |
| 9 | Plugin effects | "+ Effect" also lists your VST3 effects (Step 11) |
| 10 | Effect options | Right-click an effect on a strip: open, turn off (it shows crossed out), move earlier or later, remove |
| 11 | Master | "+ Effect" on Master works on the whole song (for example a gentle compressor) |
| 12 | Mute and solo | M and S on a strip work, and match the tracks view |
| 13 | Undo | Ctrl+Z undoes fader, pan, send and effect changes |
| 14 | Saved | Switch to another song and back: every fader, send and effect is as you left it |

---

## Stage 2, Step 11 test: Plugins (VST3)

Before testing: install at least one free VST3 instrument (for example Spitfire LABS) and one VST3 effect (for example Valhalla Supermassive or TDR Nova) with their own installers. They go into C:\Program Files\Common Files\VST3.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Scan | Press **Plugins** at the top, then "Scan for plugins": it says "Checking 1 of N..." and then lists each plugin as Instrument or Effect, "Ready" |
| 2 | A faulty plugin | If a plugin crashes or hangs while being checked, the studio keeps running: that plugin shows "Failed" and is skipped next time ("Try failed again" retries it) |
| 3 | Other folders | "Add a folder..." for plugins kept somewhere else (for example D:\VST3): they are found too |
| 4 | Plugin instrument | Right-click Keys > Change instrument > "Your plugins (VST3)" > pick one: its own window opens, the track shows its name, and your MIDI keyboard plays it |
| 5 | Open it again | Click the instrument name under the track name: the plugin's window opens |
| 6 | New plugin track | "+ Track" > "Plugin instrument (VST3)": a new track with that instrument |
| 7 | Effect | Right-click Lead Vocal > Effects > pick a reverb: its window opens and the track shows "+1 FX" |
| 8 | Effect order | Add a second effect, then Effects > "1. ..." > "Move later": the order changes (you hear the difference with EQ then reverb, or reverb then EQ) |
| 9 | Bypass and remove | Effects > the effect > "Turn off (bypass)" shows "(off)"; "Remove" takes it away; Ctrl+Z brings it back |
| 10 | Saved with the song | Change a knob in a plugin, switch to another song and back: the plugin and its settings are still there |
| 11 | Song from another computer | If a plugin is not installed, the track says "(not installed)" in orange, nothing crashes, and its settings stay safe in the song until you install it |

---

## Stage 2, Step 10 test: Comping and audio editing

| # | Test | Pass when |
|---|------|-----------|
| 1 | Comp editor | Record 3 takes in a loop, right-click the clip > "Comp takes...": each take is a row with its waveform and a Listen button |
| 2 | Pick the best parts | Drag across take 2 where it was best, click take 3 for another part: the Comp row shows T1, T2, T3 blocks |
| 3 | Make the comp | Press "Make comp": a new take "Comp" is added and selected; playing the song plays the chosen parts with smooth joins |
| 4 | Split | Click a clip, put the playhead where you want to cut and press S (or right-click > Split): two clips, no click at the cut |
| 5 | Trim | Drag a clip's left or right edge: the clip gets shorter or longer |
| 6 | Fades | Drag the small square at a clip's top-left (fade in) or top-right (fade out): a shaded corner appears and the sound fades. Right-click > Fades for the shape |
| 7 | Crossfade | Drag one clip so it overlaps another on the same track: the overlap blends smoothly |
| 8 | Clip gain | Right-click > "Clip gain, pitch and speed...": move Gain; the clip shows "dB" and the waveform grows or shrinks |
| 9 | Normalise | Right-click > Normalise: a quiet clip becomes full level (peak -1 dB) |
| 10 | Pitch | In the same window, move Pitch by +2: the clip sounds a tone higher, same speed; the clip shows "+2.0" |
| 11 | Speed | Move Speed to 90% with "Keep pitch" ticked: slower, same key, the clip gets longer. Untick it for the tape effect (slower and lower) |
| 12 | Undo | Ctrl+Z reverses each edit |

---

## Stage 2, Step 9 test: Audio recording

Before testing: plug in the audio interface, open **Audio & MIDI Setup**, choose it, and tick its input channels.
Use headphones while recording so the speakers do not leak into the microphone.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Choose an input | Right-click Lead Vocal > Input: your interface's inputs are listed; choose the microphone input. The track shows "In: ..." |
| 2 | Mono or stereo | Input > "Inputs as single channels" for a microphone or guitar; "stereo pairs" for a stereo keyboard |
| 3 | Arm and meter | Press R on Lead Vocal: it turns red and a level meter moves when you sing. Green is good, orange is loud, red is too loud: turn the interface gain down |
| 4 | Hear yourself | Monitoring > Auto: you hear your voice while armed. If you hear a delay, choose Off and use the interface's direct monitoring knob |
| 5 | Record | Press Record (R): after the count-in, a red band grows on the armed track; Stop: the recording appears as a clip with its waveform |
| 6 | Voice and keys together | Arm Lead Vocal (R) and also Keys (R): one recording captures both |
| 7 | Files are safe | The recordings are WAV files in the song's own folder (Documents\Gospel Production Studio\Songs\...) |
| 8 | Takes | Turn on Loop, arm a track and record through the loop 3 times: one clip says "Take 3/3". Right-click it > Takes: pick the best take and hear it |
| 9 | Keep a take | Right-click > "Keep this take, delete the others..." keeps the one you hear |
| 10 | Punch in/out | Set the loop range over the bar to fix, turn **Punch** on (the range turns red), start a bar or two before it and record: only the red range is replaced |
| 11 | Voice memo | Right-click an audio track > "Place the song's voice memo at the playhead": the memo you sang in the Song Library becomes a clip |
| 12 | Import | Right-click an audio track > "Import audio file at the playhead...": WAV, MP3, FLAC or OGG becomes a clip (a copy is kept with the song) |
| 13 | Undo | Ctrl+Z removes a recording or an import |

---

## Stage 1, Step 8 test: Instruments and grooves

**One-time setup on GitHub (no data from your phone):** create the workflow file
`.github/workflows/build-sound-packs.yml` (copy it from `build-sound-packs-workflow.txt`),
upload the `tools` folder, then in Actions run **Build sound packs** once. It makes the
release "sounds-v1" with the packs. The repository must be public for the app to download them.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Sound Library | The **Sound Library** button (top right) lists Grand Piano, Grand Piano (full detail), Electric Bass, Drum Kit and Upright Piano, each with its size |
| 2 | Download once | **Download** shows progress, then INSTALLED. Close and reopen the app: still installed, nothing downloads again. **Remove** frees the space |
| 3 | New song layout | A new song opens with Keys (Grand Piano), Organ (Gospel Organ), Bass (Electric Bass), Drums (Drum Kit), Lead Vocal and Choir |
| 4 | Grand Piano | Soft and hard playing sound different (velocity layers); the sustain pedal holds notes; letting go gives the gentle damper sound |
| 5 | Instrument settings | Click the instrument name under a track name (or right-click the track > Instrument settings) |
| 6 | Organ drawbars | Drag the drawbars down and up while holding a chord: the sound changes at once. Double-click a drawbar for 0/8 |
| 7 | Organ presets | Gospel Full, Gospel Classic, Praise Break (Shout), Sweet Ballad, Soft Worship Pad, Comping Stabs, Soul Classic, Flute Lead, Bright Choir Lift |
| 8 | Leslie | Slow / Fast buttons, or the **mod wheel** on your keyboard: the horn speeds up in about a second, the drum takes a few seconds (the light shows Slow/Fast) |
| 9 | Percussion | Turn on Percussion: the first note of a phrase "pings"; notes played legato do not re-trigger it |
| 10 | Piano / bass / drums settings | Volume, Tone, Release and Touch change the sound |
| 11 | Change instrument | Right-click a track > Change instrument. **+ Track** offers every instrument. Older songs keep Studio Keys until you change it |
| 12 | Not downloaded yet | A track whose pack is not installed says "(not downloaded)" in orange and plays the simple Studio Keys sound |
| 13 | Grooves | Right-click the Drums lane > Insert groove: the groove fills from that bar to the end of the section. 6/8 and 12/8 grooves appear in 6/8 and 12/8 songs |
| 14 | Drum mapping | With a groove playing, the kick, snare, hi-hat and toms sound in the right places |
| 15 | Saved | Instrument choice and all settings come back when the song is reopened |

---

## Stage 1, Step 7 test: Piano roll

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open | Double-click a clip (or right-click > Open in piano roll, or select it and press Enter). A new empty clip opens straight away |
| 2 | Room for notes | While the piano roll is open the metronome card folds away. **Split** shows the timeline above (on big screens); **Close** or Esc returns |
| 3 | Plays the right sound | Opening a clip arms its track: clicking the keys on the left, or a note, plays that track's sound |
| 4 | Chords behind the notes | The chord strip is under the bar numbers; the gold rows are the tones of each chord, the brighter row is its root |
| 5 | Check notes | White dot = chord tone. Red = clashes (outside the chord and the key). Notes pushed a little early are judged by the chord they sound over |
| 6 | Fit to chords | Moves red notes onto the nearest chord tone (selected notes, or all) |
| 7 | Draw | Press B (Draw): click to add a note, drag to set its length. V goes back to Select, where double-click adds a note |
| 8 | Edit notes | Drag to move (snaps to the grid, any pitch), drag an edge to resize, Alt-drag copies, right-click deletes, drag on empty space box-selects, Shift adds |
| 9 | Grid and length | Grid 1/4 to 1/32, triplets, bar or off; new notes use the last length (or the length chosen) |
| 10 | Velocity | Drag the bars in the lane at the bottom; starting on a selected note changes all selected notes together |
| 11 | Edit menu | Quantise (100%, 75%, 50%, with ends), Transpose, Velocity, Legato, Humanise, Select clashing notes, Copy, Paste, Duplicate |
| 12 | Keys | Up / Down transpose (Shift = octave), Left / Right move by the grid, Q quantise, Ctrl+A / C / V / D, Delete, Ctrl+Z / Ctrl+Y. Space still plays |
| 13 | Clip grows | Drawing past the end of the clip extends it to the next bar line |
| 14 | Zoom and scroll | Ctrl + wheel zooms across, Alt + wheel zooms the note height, the wheel scrolls notes, Shift + wheel scrolls across; **Fit** shows the whole clip |
| 15 | Playback | While playing, the gold playhead moves and the view follows it |
| 16 | Timeline follows | Changes appear at once in the clip on the timeline, and are saved with the song |

---

## Stage 1, Step 6 test: Chord Track and gospel palette

| # | Test | Pass when |
|---|------|-----------|
| 1 | Chords lane | Under Sections there is a **Chords** lane; the **Palette** button on it shows or hides the chord palette on the right |
| 2 | Key follows the song | The palette title shows the song's key; change the key at the top and every chord name changes with it (numbers stay the same) |
| 3 | Display choice | The box at the top of the palette switches between **Numbers and names**, **Numbers only** and **Names only**, on the palette and on the timeline |
| 4 | Hear a chord | One click on a chip plays the chord on the Keys sound; Shift-click plays it as an arpeggio |
| 5 | Add at the playhead | Double-click a chip: the chord is placed at the playhead (length from **Length**) and the playhead moves on, ready for the next one |
| 6 | Next suggestions | The gold **Next** row shows strong moves after the chord you clicked, added, or the one under the playhead |
| 7 | Palette groups | In the key, Sevenths, Gospel favourites, Passing diminished, Secondary dominants, Tritone substitutions, Borrowed and backdoor, Tension and endings |
| 8 | Build any chord | The row under the palette (degree, chord type, slash bass) with **Hear** and **Add** makes any chord |
| 9 | Progressions | The Progressions tab has 12 categories (including **African and Cameroonian**: makossa, assiko, highlife, bikutsi, bend-skin, seben, soukous). Choose Simple, Rich or Advanced gospel, **Hear** it, then **Insert at playhead** (it starts on the next bar line) |
| 10 | Edit on the timeline | Drag a chord to move it, drag its edges to change its length; double-click a chord to hear it as an arpeggio |
| 11 | Chord menu | Right-click a chord: Hear, Change chord type (7 groups), Slash bass, Reharmonise, Save, Delete |
| 12 | Reharmonise | Click the first chord, Shift-click the last, right-click: **Advanced gospel** adds approach chords (for example 3(7b9) before 6m, #4°7 before 5) |
| 13 | My Progressions | Save selected chords with a name; they appear in My Progressions in any key, and stay after the app is closed |
| 14 | Voicings | RH (Close, Spread, Gospel rootless, Shell, Fourths, Upper structure, Cluster) and LH (Root, Root + 5th, Octave) change how chords sound |
| 15 | Chords to notes | **Chords to notes...** writes the chords as real notes on Keys and Bass; press Play to hear the band follow the chords. Run it again after changes: it replaces, never doubles |
| 16 | Delete and undo | Select a chord and press Delete; Ctrl+Z brings it back |
| 17 | Saved with the song | Close and reopen the app: the chords are still on the song |

Detecting chords automatically from a recording stays in **Step 22**, as planned.

---

## Stage 1, Step 5 test: Tracks and timeline

| # | Test | Pass when |
|---|------|-----------|
| 1 | Starter tracks | A **new** song opened in the Studio has Keys, Bass, Drums, Lead Vocal and Choir |
| 2 | Sections | The Sections lane shows the song's lyrics sections (Intro, Verse 1, Chorus 1...) as coloured blocks |
| 3 | Ruler | Clicking the ruler moves the gold playhead; while playing, the timeline follows it |
| 4 | Loop by dragging | Dragging along the lower half of the ruler sets the loop; its edges can be dragged; the loop fields update |
| 5 | Record a take | Record (R) on the armed track (red R): after stopping, the take appears as a clip with your notes drawn inside |
| 6 | Arm another track | Clicking R on another instrument track makes the keyboard play and record there |
| 7 | Move clips | Drag a clip along the track and onto another track; it snaps to the beat (or bar / half beat / off) |
| 8 | Trim clips | Drag a clip's left or right edge to shorten or lengthen it |
| 9 | Clip menu | Right-click a clip: Rename, Duplicate, Copy, Delete |
| 10 | Shortcuts | Ctrl+D duplicate, Ctrl+C / Ctrl+V copy and paste at the playhead, Delete removes, Ctrl+Z / Ctrl+Y undo and redo |
| 11 | Empty clip | Double-click an instrument lane to add a one-bar clip (it is filled in the piano roll, Step 7) |
| 12 | Tracks | + Track adds instrument or audio tracks; right-click a track name for Rename, Colour, Move up/down, Delete |
| 13 | Mute / Solo / Volume | M and S work while playing; the volume slider changes the level (double-click for 0 dB) |
| 14 | Zoom and scroll | Ctrl + mouse wheel zooms, Shift + wheel scrolls sideways, **Fit** shows the whole song |
| 15 | Sections editing | Sections can be moved, resized, renamed, recoloured; + Section adds a new one |
| 16 | Autosave | Changes are saved every 10 seconds and when the app closes |
| 17 | Updates | **Updates** button answers (up to date, or offers the new version) |

---

## Stage 1, Step 4 test: Studio (transport, metronome, tempo, key)

Open a song in the Song Library and click **Open in Studio**.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Open in Studio | The Studio tab opens with the song's title, key, time signature and tempo |
| 2 | Play / Stop | Play (Space) counts bars and beats (1.1, 1.2...) and the beat lights move; Stop halts; Stop again returns to 1.1 |
| 3 | Metronome | The click is heard in time; beat 1 sounds higher and louder when "Accent beat 1" is on |
| 4 | Click sounds | Click, Woodblock, Rim and Cowbell each sound different; the volume slider works |
| 5 | Tempo | Changing tempo changes the click speed at once; the Song Library shows the new tempo |
| 6 | Tap tempo | Tapping Tap 4 times in time sets the tempo |
| 7 | 6/8 and 12/8 | 6/8 shows 6 beats (1 and 4 larger) and clicks all six; tempo is counted in dotted quarters |
| 8 | Key | Changing the key here updates the song in the Library (and the other way round) |
| 9 | Keyboard | The YPT-240 and the on-screen keys play the Studio Keys sound on every page |
| 10 | Record | Record (R) gives the count-in (1 bar by default), then records what you play on the keyboard |
| 11 | Playback | After stopping, Play from the start plays back what you recorded |
| 12 | Loop | Loop (L) repeats bars 1 to 4 (or the bars you set) |
| 13 | Clear Takes | Removes the recorded takes after asking |
| 14 | Saved | Close and reopen the app, open the song in the Studio: tempo, metronome settings and takes are kept |

The timeline that shows your takes as notes arrives in Step 5. The Song Library and Engine & Devices tests from earlier steps still apply.

---

## Stage 1, Step 3 test: Song Library

Your songs are saved in **Documents\\Gospel Production Studio\\Songs**, with one folder per song (song.json + memo.wav).

| # | Test | Pass when |
|---|------|-----------|
| 1 | Opens on Library | The app opens on the **Song Library** tab; the **Engine & Devices** tab shows the Stage 0 cards |
| 2 | New song | **+ New Song** adds "Untitled song" with today's date and puts the cursor in the title |
| 3 | Details | Title, date, key, tempo, time signature, theme, status, scripture and notes can all be set |
| 4 | Autosave | Edits save on their own within about 1 second; closing and reopening the app keeps everything |
| 5 | Lyrics | Sections can be added (Verse, Chorus, Bridge, Vamp...), typed into, moved up/down and removed |
| 6 | Numbering | Two verses show as "Verse 1" and "Verse 2" automatically |
| 7 | Voice memo | **Record Memo** records from the mic, shows the timer; **Stop Recording** saves it; **Play** plays it back |
| 8 | Replace memo | Recording again asks before replacing the old memo |
| 9 | Search | Typing a word from the lyrics finds the song |
| 10 | Filters | Status and theme filters narrow the list; the count shows "x of y songs" |
| 11 | Status colours | The list shows a coloured status chip for each song |
| 12 | Delete | **Delete Song** asks first, then moves the song to the Recycle Bin |
| 13 | Ten songs | Enter 10 of your real received songs: the list stays fast and tidy |

If the memo records silence, open **Audio & MIDI Setup** and choose the microphone input, and check Windows **Settings > Privacy > Microphone** allows desktop apps.

---

## Stage 0 test (Engine & Devices tab)

Tick each item on **your own computer**.

| # | Test | Pass when |
|---|------|-----------|
| 1 | Build | GitHub workflow finishes with a green tick |
| 2 | Install | The Setup .exe installs and the app opens from the desktop icon |
| 3 | Interface | Dark studio interface with gold accents; window resizes cleanly |
| 4 | Audio device | The Audio Engine card shows **Running**, your device name, and the sample rate |
| 5 | Test tone | **Test Tone** plays a steady tone and the Output meter moves; clicking it again stops the tone |
| 6 | Keyboard detected | The YPT-240 (USB) shows **Connected** in the MIDI Keyboards card |
| 7 | Keyboard plays | Pressing keys lights the on-screen keys gold, plays sound, and shows the note name |
| 8 | Velocity | Soft and hard key presses show different velocity numbers and volumes |
| 9 | Sustain | If a sustain pedal is connected, notes ring while it is held |
| 10 | Hot-plug | Unplugging the keyboard and plugging it back in: it reconnects without restarting the app |
| 11 | Setup window | **Audio & MIDI Setup** opens, and you can change the device and buffer size |
| 12 | Memory | Close and reopen the app: your audio settings are remembered |
| 13 | Latency | Shown in green or amber at buffer size 256 or lower |
| 14 | Microphone (when the interface arrives) | Speaking into the mic moves the Input meter |
| 15 | All Notes Off | Stops any stuck notes and the test tone |

**Note on latency:** with laptop sound (Windows Audio), latency of 20 to 40 ms is normal. The audio interface with its ASIO driver brings it under 10 ms. ASIO support is switched on in Stage 2.

---

## Project layout

```
GospelProductionStudio\
  CMakeLists.txt           build recipe
  .github\workflows\       GitHub build: makes the Setup .exe
  installer\               Windows installer script
  setup.bat, build.bat     optional local build
  Source\
    Main.cpp               application and main window
    MainComponent.*        main window, pages, audio and MIDI
    Song.*, SongLibrary.*  song data and safe saving
    MemoRecorder.*         voice memo record and playback
    SongListPanel.*        library list, search, filters
    SongEditor.*           song details, voice memo, lyrics
    SectionEditor.h        one lyrics section card
    LibraryPage.h          Song Library page
    StudioEngine.*         Tracktion Engine: devices, song project, transport, metronome
    StudioKeysPlugin.h     Studio Keys instrument inside the engine
    ClickSounds.*          metronome sounds (click, woodblock, rim, cowbell)
    StudioPage.*           Studio page: transport, tempo, key, metronome, loop
    TransportButton.h      drawn transport buttons
    Timeline.*             tracks, ruler, clips, sections, chords lane, loop, zoom, undo
    Theory.*               gospel harmony: chord types, numbers and names, voicings, palette, progression library
    ChordTrack.*           chords stored in the song, and Chords to notes
    ChordPanel.*           chord palette, progressions and My Progressions
    PianoRoll.*            piano roll: notes, velocity, quantise, chord check
    DrumGrid.*             drum grid: boxes per drum, grooves, fills, swing, humanise
    MySounds.*             your own samples on keys (hits and melodic sounds)
    Loops.*                loops that follow the song's tempo and key
    Sfz.*                  SFZ instruments: reading, sample loading, shared cache
    SamplerPlugin.*        Gospel Sampler: piano, bass and drum packs
    OrganPlugin.*          Gospel Organ: drawbars, percussion, vibrato, Leslie
    Instruments.*          the instrument list and where sound packs live
    SoundLibrary.*         Sound Library window: download packs once
    InstrumentPanel.*      instrument settings window (drawbars etc.)
    Grooves.*              drum grooves: church, Cameroon, West and Central Africa, fills
    Takes.*                choosing takes on recorded clips
    AudioEdit.*            split, fades, normalise, pitch and speed, comp plans and comp rendering
    CompEditor.*           the comping window: pick the best parts of each take
    PluginHost.*           VST3 plugins: safe scanning, the Plugins window, plugin windows
    Mixing.*               shared reverb and delay, sends, built-in effects and their starting points
    MixerView.*            the mixer: channel strips, meters, master
    Automation.*           which settings can change during the song, recording by hand
    AutomationLane.*       the line under a track: draw, drag and remove points
    Exporter.*             renders the mix, stems or loop in the background; loudness, clipping check
    ExportPage.*           the Export page
    Mp3Encoder.*           MP3 files (LAME), when the build includes it
    Loudness.h             loudness in LUFS, as streaming services measure it
    MasterPlugin.*         mastering: tone, glue, width, look-ahead limiter, compare
    MasteringPage.*        the Mastering page and "Set loudness for the whole song"
    VocalTunePlugin.*      vocal tuning: pitch finder, correction to the key, its window
    Timing.*               timing correction: line a recording up with the beat
    Harmony.*              harmony generator and choir stacks from one sung melody
    TempoFollow.*          recordings stretched (or kept in place) when the song's tempo changes
    BackgroundWork.*       all background work in one list: asked about, stopped and waited for when closing
    SongFiles.*            which files a song uses; deletes unused stem, harmony, tempo and timing copies on opening
    WavFiles.h             writes WAV files the current JUCE way
    SongSafety.*           versions of each song, repairing a half-saved song file, recovery after a power cut (Steps 43-44)
    LatencyCheck.*         measures the recording delay with a cable and corrects every recording (Step 28)
    Branding/              the logo: icon (SVG, PNG, Windows .ico) and full logo for dark and light backgrounds
    RealFeel.*             real-drummer feels and grooves (RealFeel.cpp is made by tools/make_feel.py in the GitHub build)
    Backing.*              the backing band: styles, players, fills and endings from the Chord Track
    GuitarPlugin.*         Gospel Guitar: plucked-string guitar (clean electric and nylon), no download
    Percussion.*           African percussion and balafon by synthesis (also played by the Drum Kit)
    ChordDetect.*          chord detection from recordings and MIDI clips (chroma, key, tempo, best path)
    Stems.*                stem separation: voice, drums, bass and other (harmonic/percussive + stereo)
    Help.*                 the help assistant: questions in everyday words, English and French
    RenderTest.*           developer check: renders each instrument to WAV
  tools\make_sound_packs.py builds the sound packs (run by the GitHub workflow)
    Updater.*              automatic updates from GitHub Releases
    Dialogs.h              confirmation boxes
    StudioLookAndFeel.h    colours, fonts and the professional theme
    LevelMeter.h           input and output meters
    StudioKeys.h           simple built-in sound (used until a pack is downloaded)
  libs\                    downloaded engine (created by setup.bat)
  build\                   compiled output (created by build.bat)
```

---

## What comes next

**Step 35: Key changes.** A key change at any bar (for the classic gospel lift up a semitone or a tone in the last chorus): the chord palette, the band, the harmony singers and the chord names all follow the new key from that bar, with a one-click "Lift the last chorus" button.

(Stage 6, your test week: Step 28 hardware checks and Step 29 listening review, is waiting for when you have your audio interface and keyboard ready.)
