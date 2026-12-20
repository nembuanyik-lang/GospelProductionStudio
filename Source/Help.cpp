#include "Help.h"
#include "CrashReport.h"
#include "StudioLookAndFeel.h"

namespace Help
{
    const std::vector<Topic>& topics()
    {
        static const std::vector<Topic> t {
            // ---- Songs ----------------------------------------------------------
            { "How do I start a new song?", "new song create nouveau chanson start begin",
              "1. Click Song Library at the top.\n2. Press \"+ New Song\".\n3. Type the title, then choose Key, Tempo, Time signature, Theme and Status.\n4. Press \"Open in Studio\" to start recording and arranging.\n\nEverything is saved by itself.", "Songs" },
            { "How do I keep a melody idea before I forget it?", "voice memo idea melody record quickly memo idee",
              "1. Song Library: choose the song (or make a new one).\n2. Press \"Record Memo\" and sing or play the idea.\n3. Press it again to stop. \"Play\" listens back.\n\nThe memo stays with the song. You can write the lyrics underneath, section by section (Verse, Chorus, Bridge...).", "Songs" },
            { "How do I write the lyrics?", "lyrics words paroles sections verse chorus",
              "In the Song Library, under the song's details:\n1. Press \"+ Add Section\" and choose Verse, Chorus, Bridge...\n2. Type the words in the box.\n3. Use Up and Down to change the order.\n\nThe lyrics are used again in the Release package (Lyrics.txt).", "Songs" },
            { "How do I find a song again?", "search find song library filter status theme chercher",
              "Song Library: type in the search box (title, lyrics or scripture). Use the two boxes under it to show only one status (Idea, Written, Recorded...) or one theme.", "Songs" },

            // ---- Recording -------------------------------------------------------
            { "How do I record my voice?", "record voice sing vocal microphone enregistrer voix micro chanter",
              "1. Plug in your microphone (an audio interface or the laptop's input) and check it in Settings > Audio Setup.\n2. In the Studio, on the Lead Vocal track press R (record arm). The meter moves when you sing.\n3. Choose a Count-in (1 bar is good) and turn on the Click if you want the beat.\n4. Press the red Record button, sing, then press Stop.\n\nRecord again over the same place: each pass becomes a new take.", "Recording" },
            { "How do I record only one part again (punch-in)?", "punch in fix mistake correct part replace re-record",
              "1. Set the loop around the part to fix (Loop from bar, Loop length).\n2. Press \"Punch\".\n3. Arm the track (R) and press Record: only the loop part is recorded; the rest of the take is kept.", "Recording" },
            { "How do I choose the best take?", "takes best take choose comp comping meilleure prise",
              "Right-click the clip > \"Takes\" and pick one, or \"Comp takes (choose the best of each part)...\" to take the verse from take 2 and the chorus from take 3. \"Keep this take, delete the others...\" tidies up.", "Recording" },
            { "My recording is late or out of time. How do I fix the timing?", "timing late early rhythm beat quantise audio correction tempo decale",
              "Right-click the recording > \"Timing correction (line up to the beat)...\".\n1. Choose the grid (1/8, 1/16, triplets).\n2. Strength 40-60 % tightens but keeps the feel; 100 % is exactly on the grid.\n3. Press Apply. \"Remove timing correction\" brings back the original.", "Recording" },
            { "I hear an echo or a howl when I record or play back", "echo howl whistle feedback loop larsen double band twice speakers delay hear myself late",
              "The microphone hears the laptop's speakers. While recording, the sound goes mic > speakers > mic (a howl), and the band is recorded a second time, a little late (an echo on playback). Best: wear headphones or earphones. The app no longer plays your voice through the laptop's speakers while you record. For a recording that already has the band in it: right-click it, \"Remove the band that leaked in\" (do it before changing the band). Keep the click quiet too: it leaks in the same way.", "Recording" },
            { "How do I control the app from my phone (phone remote)?", "phone remote control mobile wifi qr code control from phone android iphone record from mic stand teleprompter lyrics",
              "Click \"Remote\" at the top > \"Turn the phone remote on\". Connect the phone to the same Wi-Fi as the laptop (or the laptop's hotspot), open the phone's camera, point it at the QR code and tap the link. No internet and nothing to install.\nThe first time, Windows asks to allow the app on the network: choose Allow.\nOn the phone: Play (play, record, sections, loop, click, markers, chord now and next), Lyrics (the words of the section you are in, large), Record (choose the track, record, stop, undo, count-in, markers), Mixer (volume, mute, solo, click volume), Songs (open a song).\nTip: \"Add to Home screen\" in the phone's browser menu. \"New code\" in the Remote window disconnects all phones.\nThe phone follows the music with its own clock, matched to the laptop's, so the chords change on the beat. If the phone still looks a little early or late with your speakers, open Songs on the phone and move \"Display timing\".", "Recording" },
            { "What are the red flags (markers) on the ruler?", "marker markers flag red redo mark part ruler m key",
              "Markers point to a place in the song, for example a line to sing again. Press M in the Studio (or tap Marker on the phone remote) to drop one where the song is playing. Click a flag to jump there; right-click it to delete it, or to delete all markers.", "Arranging" },
            { "How do I repeat a section, like singing the chorus twice?", "repeat section chorus twice again duplicate copy section ctrl d double",
              "Right-click the section name at the top (for example Chorus) > \"Repeat this section after itself\", or click it and press Ctrl+D.\nA second Chorus appears right after the first, with its chords, the band, your recordings, key change and volume moves. Everything after it (Bridge, Outro) moves later to make room. Ctrl+Z undoes it.", "Arranging" },
            { "How do I keep a backup of my songs?", "backup back up copy usb flash google drive onedrive lost stolen broken laptop safe save",
              "Song Library > \"Backup\" (top right) > \"Choose the backup folder...\". Choose your USB drive, or the Google Drive or OneDrive folder on this laptop.\nEvery song (recordings, lyrics, voice memos, versions) is copied there now, and again a little after each save, automatically. Only what changed is copied, so it is quick. If the USB drive is not plugged in, it waits and backs up next time.\nNothing is ever deleted from the backup. To bring a song back, copy its folder from the backup into Documents\\Gospel Production Studio\\Songs.", "Saving" },
            { "My breathing between the lines is too loud. How do I make it softer?", "breath breaths breathing inhale gasp between lines softer quiet remove vocal noise",
              "Right-click the vocal recording > \"Soften the breaths\" > A little (6 dB), Normal (10 dB) or Almost silent (20 dB). The app finds each breath between your sung lines and lowers it smoothly; your singing, word endings and consonants stay as they were.\nBest order: Reduce background noise first, then Soften the breaths, then the Vocal chain (its compressor would make breaths louder).\n\"Back to the breaths as recorded\" undoes it. Keep a little breath: it sounds human.", "Recording" },
            { "The band sounds busy, noisy, or a chord jumps high or low. What do I do?", "band noise busy jump high low octave clutter messy extra melody professional voicing",
              "Since 1.18 the band plays like session players: each chord moves as little as possible from the last, the organ is a soft pad under the piano, the guitar picks above it, answers stay near the chords and the drummer is relaxed. On an older song press Band... > Make the band again.\nStill too much? In Band...: style Worship ballad, \"Just my chords\", Level Simple, and switch off the players you do not need (piano, bass and drums are enough for a verse).\nNote: \"Just my chords\" and Level \"Simple\" both leave out the fills and runs, even if their boxes are ticked. \"Full band\" (next to \"Just my chords\") brings everything back: fills, growth, drum variety and Normal levels.", "Band" },
            { "The organ sounds harsh, or I want strings or a choir instead of the organ", "organ harsh bad loud gritty sound replace strings choir pad band organ player soft worship ballad",
              "Since 1.23 the band chooses an organ setting that suits the style: the soft \"Soft Worship Pad\" under a worship ballad, the full sound only for a shout (an organ setting you chose yourself is never changed). The organ itself sounds more like a real tonewheel organ (its real gear tuning, the faint leak between wheels, the Leslie cabinet in a room).\nStrings or a choir instead: in Band..., the Organ row's sound box lists your installed String Section, Choir (aahs), Violins, Cellos and Horns (install the free orchestra first: Change instrument > \"Free SFZ instruments to download...\"). Choose one and press Make the band: the organ part (long, held chords) is played on it.\nStill too present? Lower the Organ track by 6 to 10 dB: in a ballad it should be felt, not heard.", "Band" },
            { "How do I play a melody (not only chords)?", "melody lead line tune flute sax violin play melody notes sing to notes hum convert voice to midi",
              "Three ways. 1. Play it: + Track > an instrument track, call it Melody, Change instrument > Flute, Tenor Sax, Violins..., click R, press Record and play (a MIDI keyboard, or \"Show keyboard\" with the computer keys). 2. Sing it: record your voice singing or humming the tune, right-click the recording > \"Turn my singing into notes (melody on flute, sax...)\", choose the instrument and press \"Make the melody\": the notes go onto a new Melody track. Keep the notes in the song's key and Line up (Eighths) tidy it. 3. Let the band's melody player do it (see the next question).\nFix notes in the piano roll: double-click the clip.", "Band" },
            { "Can the band have a sax or flute that plays between my lines?", "melody player lead sax flute violin answers fills between lines intro melody band lead",
              "Yes: Band... > Melody row > tick \"Melody player\", choose its sound (Tenor Sax, Flute... or \"Best installed\"), then Make the band. It plays the melody in the Intro (the end of your chorus melody, from a track called Melody; without one, its own line on the chords) and short answers where the singer rests. While it answers, the piano and guitar leave those gaps to it. Ballads get long, singing answers; praise styles quicker runs. For a real sax, install \"Saxophones (MTG)\" first (Change instrument > Free SFZ instruments to download...).", "Band" },
            { "Is there a pad, a flute or a saxophone?", "pad synth pad worship pad ambient carpet flute flutes sax saxophone tenor alto soprano baritone clarinet oboe church organ pipe organ woodwinds",
              "Pad: built in, no download. Change instrument > Worship Pad. Presets: Warm Worship Pad, Air Pad (shimmer), Soft Strings Pad, Deep Swell, Dark Prayer Pad, Bright Praise Pad. Hold whole chords; Swell in and Fade out set how slowly chords arrive and leave. The band's organ player can play it too: Band... > Organ row > Worship Pad.\nFlute, clarinet, oboe and church pipe organ: in the orchestra download (if you already installed it, they are already there): Change instrument > Free instruments (installed) > Flute (solo), Flutes (section), Clarinet, Oboe, Church Organ (pipes, full or soft).\nSaxophones: Change instrument > \"Free SFZ instruments to download...\" > \"Saxophones (MTG)\" (110 MB): Tenor, Alto, Soprano and Baritone Sax, real recordings. Play a little harder for a brighter tone.", "Instruments" },
            { "Are there trumpets, horns, strings or a choir?", "trumpet trumpets brass horn horns trombone strings violin cello choir aahs orchestra sonatina section stabs pad",
              "Yes, in one free download: right-click a track name > Change instrument > \"Free SFZ instruments to download...\" > \"Orchestra: brass, strings and choir\" > \"Download and install\" (1.3 GB, once). Then choose on any track: Trumpets (long notes or short, punchy), French Horns, Trombones, Brass Section (stabs or long notes), String Section, String Section (pizzicato), Violins, Cellos, Choir (aahs). They are under \"Free instruments (installed)\" in the instrument lists.\nTips: brass stabs on the off-beats of a praise chorus; long strings under a ballad, held for the whole chord; play harder for a brighter, faster brass attack.", "Instruments" },
            { "How do I add an intro (or a bridge) when the song already starts at bar 1?", "intro add section insert bars room before song move later bridge outro shift push empty bars",
              "Click \"+ Section\" (Sections lane):\n- \"Intro with the chords of the end of the chorus\": the whole song moves 4 bars later and a 4-bar Intro appears in front, with the chorus's last 4 chords.\n- \"Intro with no chords yet\": the same, with an empty Intro to fill on the Chord Track.\nTo put a section between two others, right-click the later one > \"Insert a section before this one\". Sections, chords, key changes, the band, notes, recordings, volume moves and tempo changes all move together. Then press Make the band so the band plays the new part. Changed your mind? Undo.", "Sections" },
            { "How do I use an SFZ instrument I downloaded (piano, strings, orchestra)?", "sfz sample library download free piano strings orchestra salamander vsco splendid instrument load import sforzando",
              "Free ones in one click: Change instrument > \"Free SFZ instruments to download...\" > \"Download and install\" (Splendid Grand, Headroom, Salamander, Greg Sullivan e-pianos). They are installed on this computer (not in Documents, so OneDrive never copies them) and put onto your track.\nOthers:\n1. Download it and unzip ALL of it into a folder that will stay (for example Documents\\SFZ). Keep the .sfz files next to their sample folders.\n2. On a track: right-click the name > Change instrument > \"Load an SFZ instrument...\" (or \"+ Track\" > \"SFZ instrument (your download)\"), and choose the .sfz file.\n3. The track is named after it, and it appears in the instrument lists next time.\nVery large instruments ask before loading (they use memory). If you move the folder, choose the file again.\nFor good free ones: Change instrument > \"Free SFZ instruments to download...\". Kontakt (.nki) and SoundFont (.sf2) files are different formats and do not open here.", "Instruments" },
            { "How do I make my song sound like it was recorded in a church or hall (reverb)?", "reverb room church hall cathedral plate echo space ambience wet big sound impulse response convolution salle eglise",
              "Every song has a shared reverb (the \"Reverb (shared)\" track): turn up a track's Reverb send in the Mixer to put it in the room. Since 1.13 it is a real room: double-click the Room reverb on that track to open it.\n- Preset: Vocal plate, Studio room, Chapel, Church, Concert hall, Cathedral.\n- Length: shorter keeps the words clear; longer is grander.\n- Pre-delay: a short gap before the room answers, so the voice stays in front (20 to 40 ms).\n- Tone: darker is warmer, brighter is more open. Low cut keeps the bass out of the room (no mud).\n- \"Load a room recording...\": a WAV impulse response of a real church or hall (many are free online). \"Built-in room\" goes back.\nTip: one shared room for everyone sounds like one band in one place. A lead vocal can have its own \"Room reverb\" (Vocal plate) as an effect.", "Mixing" },
            { "My recording with the laptop microphone sounds poor or noisy", "laptop microphone mic noise noisy hiss fan hum background poor quality unclear muddy clean bruit souffle micro",
              "Right-click the recording, \"Reduce background noise\", then \"Normal\" (\"Strong\" for a very noisy room). It lowers the fan, hiss and hum; \"Back to the original recording\" undoes it. When recording: sit 20 to 30 cm from the laptop, switch off fans and the air conditioner, and turn off Windows' own microphone effects (Settings > Sound > your microphone > Audio enhancements: Off). For real clarity a USB audio interface and a microphone make the biggest difference. Harmonies made from a cleaned recording are cleaner too.", "Recording" },
            { "My harmonies are too quiet or sound off-key", "harmony harmonies quiet soft cannot hear off key wrong notes choir tenor alto out of tune",
              "Make them again after updating (1.35): the harmonies now follow fast runs step by step in the key, sing the plain chord (root, third, fifth: no clashing 9ths or 7ths), keep the consonants as you sang them so the words stay clear, and the singers of a stack are tighter together. For the most natural sound use small moves: \"Gospel trio: third above and third below\" or \"Close harmony: alto and tenor\" with 1 singer. The bass part moves your voice far down and never sounds as real; use it softly, or play the bass line instead. Harmonies are as loud as the lead before their faders (about 3 dB under it), and each harmony note follows the chord under it. Check that the Chord Track has the song's real chords at the right places: harmonies are built from them. If the recording is noisy, first right-click it, \"Reduce background noise\". A single wrong note can be moved by hand in the Harmony window.", "Recording" },
            { "How do I make my voice in tune (pitch correction)?", "tune pitch autotune off key flat sharp justesse accorder voix",
              "Right-click the vocal track > \"Vocal tuning (correct the pitch)...\".\n- Strength: how much it pulls to the right note.\n- Speed: fast is the modern effect, slow is natural.\n- It follows the song's key.\nStart with Strength 60-80 % and Speed 60 ms.\nFor the most natural result, right-click the recording itself > \"Tune the whole recording to the key...\" or \"Fix the notes (pitch editor)...\": every note is studied first and you can check and change each one.", "Recording" },
            { "How do I make harmonies or a choir from my voice?", "harmony choir alto tenor bass backing vocals harmonie chorale voix",
              "Right-click your sung clip > \"Harmony and choir stacks...\".\n1. Tick the parts (Alto, Tenor, Bass, Third above...) or choose a ready-made choir.\n2. Singers in each part: 2-3 for a choir sound. Tight - loose for how live it sounds.\n3. Press \"Make the harmonies\". Each part gets its own track through a Choir bus.\n\nThe parts follow the chords on your Chord Track, so put the chords there first.", "Recording" },
            { "How do I import an audio file or a loop?", "import audio file wav mp3 loop drag drop importer",
              "Drag the file from your folder onto a track, or right-click a track > \"Import audio file at the playhead...\". For a loop that should follow the song's tempo and key: \"Import a loop (follows the song's tempo)...\".", "Recording" },

            // ---- Chords and notes --------------------------------------------------
            { "How do I put chords in the song?", "chords chord track palette progression accords grille",
              "1. In the Studio, the Chords lane is under the Sections.\n2. Open the Chord palette (right side). Click a chord to hear it, then \"Add\" or drag it onto the Chords lane.\n3. \"Progressions\" has ready gospel progressions: choose one and place it.\n\nChords are stored as numbers in the key (1, 4, 5...), so changing the Key moves them all.", "Chords" },
            { "How do I find the chords of a recording or a song I want to learn?", "find chords detect recognise chord detection learn song accords trouver reconnaitre",
              "1. Import the song (or record it) onto a track, starting at bar 1.\n2. Set the song's Tempo to the recording's tempo (the panel tells you if it differs).\n3. Right-click the clip > \"Find the chords (put them on the Chord Track)...\".\n4. Read the list (\"not sure\" means check by ear) and press \"Put them on the Chord Track\".\n\nIt also works on MIDI clips. It hears major, minor, 7, maj7, m7, sus4, dim and slash chords; rich gospel chords come out simplified.", "Chords" },
            { "How do I turn the chords into piano and bass notes?", "chords to notes piano bass write notes voicing",
              "Chord palette > \"Chords to notes...\": it writes the Chord Track as notes on the Keys and Bass tracks, with the voicing you choose (Gospel, Shell, Spread...). For a full band with rhythm, use \"Band...\" instead.", "Chords" },
            { "How do I edit notes (piano roll)?", "piano roll midi notes edit velocity quantise",
              "Double-click a MIDI clip (or right-click > Open in piano roll). Click to add a note, drag to move or lengthen, right-click to delete. Quantise lines notes up with the grid; the chord check shows notes outside the chord.", "Chords" },
            { "How do I change the key or the tempo?", "key tempo bpm change transpose tonalite vitesse",
              "At the top of the Studio: Key (chords and band follow it) and Tempo (type it, use - and +, or Tap in time). The Time signature is next to it.", "Chords" },

            // ---- Band, drums and instruments -------------------------------------------
            { "Which band style should I choose? My song is in 3/4 (Amazing Grace)", "band style choose which 3/4 waltz hymn reggae neo soul funk amapiano zouk south african modern worship two-step quartet tempo",
              "Band... picks a style written for your song's tempo the first time (65 BPM: Worship ballad). Change it in the Style box; each style shows its feel and tempo underneath.\nSince 1.38:\n- Modern worship (driving 8ths), 120-140: today's worship anthem. Worship build (toms), 65-80: a slow song that grows.\n- Neo-soul gospel, 70-90: laid back, rich piano. Gospel funk (fast praise), 100-120: choir-praise funk.\n- Reggae praise (one drop), Gospel two-step (quartet), South African praise, Amapiano worship, Zouk praise.\n- In 3/4 (set the Time signature to 3/4 first): Gospel waltz, 3/4 hymn and 3/4 worship (driving). Hymns like Amazing Grace are in 3/4.\nStyles written for another time signature are greyed out.\nSince 1.46 the Band follows your choices: a new song starts with no player ticked and the extras (lighter sections, fills, ending, answers, drum variety, growth) off until you switch them on. A track you set up keeps your sound: the Band never changes it, and never writes over notes of your own there (it plays on a track of its own, such as \"Guitar (band)\", with your sound). In worship styles each chord rings into the next and the last chord fades on. A guitar playing without the piano picks like a worship guitarist on his own (as in the intro of Here I Am to Worship): a low bass note on each chord, the strings ringing over each other.\nTo hear your chords on one instrument without the Band: right-click its track > Play the Chord Track, and choose Held chords, Worship picking, Soft strum, Flowing piano or Bass roots. It plays exactly your chords with the track's own sound and follows when you change a chord.", "Band" },
            { "How do I get a backing band to play my chords?", "band backing players accompaniment orchestra musicians groupe accompagnement",
              "1. Put chords on the Chord Track (and Verse/Chorus in the Sections lane).\n2. Press \"Band...\" next to Snap.\n3. Choose a style (Praise, Worship ballad, Modern worship, Neo-soul, Reggae, Makossa, Bikutsi, Assiko, Njang, 3/4 hymn...) and the players (Bass, Piano, Organ, Guitar, Drums).\n4. Press \"Make the band\".\n\nVerses are lighter and choruses fuller, there are fills before each new section and an ending on the last chord. Every note can be edited.", "Band" },
            { "How do I program drums?", "drums beat programming groove rhythm batterie rythme",
              "Double-click a clip on the Drums track: the drum grid opens.\n- Click a box to add a hit, Shift-click for an accent.\n- \"Groove\" starts from a ready groove (Church, Cameroon, West Africa, Central Africa).\n- \"Add a fill\", \"Humanise\", \"Repeat bar\", and Swing for a shuffle feel.", "Band" },
            { "Where are the makossa, bikutsi and other African rhythms?", "makossa bikutsi assiko bend skin njang mangambeu highlife afrobeat soukous rumba african cameroon rythmes africains",
              "In the drum grid press \"Groove\": the Cameroon group has Makossa, Assiko, Bend skin, Mangambeu, Bikutsi (6/8) and Njang (12/8); West Africa has Highlife, Ghana praise, Afrobeat, Igbo and Yoruba praise; Central Africa has Soukous and Rumba. In \"Band...\" the same styles play with bass, piano, organ and guitar.\n\nTip: choose the right time signature first (6/8 for bikutsi, 12/8 for njang).", "Band" },
            { "How do I add congas, shakers, talking drum or bells?", "percussion congas shaker talking drum bell djembe tambourine percussions",
              "The Drum Kit plays them itself. In the drum grid: Groove > \"Show the African percussion rows\". For a separate track: \"+ Track\" > \"African Percussion\". There is also a Balafon you play on the keys.", "Band" },
            { "How do I choose or change an instrument?", "instrument sound piano organ guitar bass change sound instrument",
              "Click the instrument name under the track's name (or right-click the track). Choose Grand Piano, Gospel Organ, Electric Bass, Clean Electric or Nylon Guitar, Drum Kit, African Percussion, Balafon... For the organ, the panel has drawbars and presets.", "Band" },
            { "Can I change the notes the harmony parts sing?", "harmony edit note change move alto tenor bass soprano wrong note voice choir part",
              "Yes. Right-click the lead vocal clip > Harmony and choir stacks. In the picture, click a coloured note of a part: the line under the picture says which note it sings. Use the arrows (or the Up and Down keys) to move it a semitone, \"Chord note\" (or Shift + arrow) to jump to the next note of the chord, or drag it up or down. Left and Right keys go to the next note. A white edge shows the notes you moved. \"Automatic\" gives the chosen note back to the app; \"Reset all edits\" clears them all. Then press \"Make the harmonies\" to hear them sung. Your changes are kept with the clip.", "Recording" },
            { "Licence and credits", "licence license credits copyright open source agpl gpl source code who made sounds",
              "Gospel Production Studio is free software under the GNU AGPL version 3, built on JUCE (AGPLv3), Tracktion Engine (GPLv3), the ASIO SDK (GPLv3) and LAME (LGPL). Its source code is at github.com/nembuanyik-lang/GospelProductionStudio. Sounds: Salamander Grand Piano by Alexander Holm (CC BY 3.0), MuldjordKit drums by Lars Muldjord and the DrumGizmo team (CC BY 4.0), FreePats and the Versilian Community Sample Library (CC0). Real-drummer feels: Groove MIDI Dataset by Google LLC (CC BY 4.0). The full list is in NOTICES.md in the app's folder.", "Setup" },
            { "How do I learn to use the app?", "learn course lesson lessons tutorial teach training beginner start how to use step by step guide practice handbook master mastery advanced part 3",
              "Click \"Learn\" at the top of the window. The course has 14 modules in three parts. Part 1 and 2 (modules 1 to 10): getting started, songs, chords, the band, recording, harmony, editing, mixing, mastering and release, keeping your work safe. Part 3, mastery (11 to 14): more tools, a complete worship ballad from idea to release, the craft of arranging and mixing, and fixing problems yourself. Start a lesson and a small card shows one step at a time: \"Show me\" makes the right button glow, and \"Your turn\" tasks tick themselves when you have done them. Lessons use a \"Practice Song\", so your real songs are never changed. Your progress is kept, so you can stop and continue later. Drag the card by its top edge if it covers something. \"Print the handbook\" on the Learn page opens every lesson in your web browser: press Ctrl+P to print it or save it as a PDF.", "Setup" },
            { "How do I make the band play less (or more), or remove what I don't want?", "band simple busy less more runs fills remove instrument player section verse drums only just my chords who plays where edit keep",
              "Open \"Band...\":\n- \"Just my chords\": no runs, fills, answers or drum variety; only your chords in the style's rhythm.\n- \"Plays\" for each player: Simple (holds the chords), Normal, or Busy.\n- Untick a player to leave it out.\n- \"Who plays where...\": choose the players for each section (for example no drums in Verse 1).\nThen press \"Make the band\".\n\nOr right-click one band clip: play it simpler, normally or busier, change its sound, play it again, or remove this player. A band part you edited by hand is kept when you make the band again (\"Keep the band parts I have edited\").", "Band" },
            { "How do I change the band's piano, bass or guitar sound?", "band sound instrument change replace piano upright bass pick guitar nylon",
              "In \"Band...\" choose the player's \"Sound\" (Grand or Upright piano, Studio Keys, finger or pick bass, electric or nylon guitar), then \"Make the band\". Or right-click the band clip, \"Change its sound\". The notes stay the same. Sounds marked \"download in Sounds\" play a simple built-in sound until you download their pack.", "Band" },
            { "How do I draw a whole chord, strum or arpeggiate in the piano roll?", "piano roll chord one click draw triad seventh strum arpeggio arpeggiate stay in key ghost other tracks fl studio",
              "In the piano roll, open \"Edit\":\n- \"Draw (B) makes\": a chord of the key, a 7th chord, or the Chord Track's chord. Each click of Draw then puts down the whole chord.\n- \"Stay in the key\": drawn notes never fall outside the key.\n- \"Show other tracks' notes faintly\": see the other parts behind yours.\n- \"Strum\": down or up, quick or slow, for the selected chords (or all).\n- \"Arpeggiate\": up, down, up and down, in 8ths, 16ths or triplets.", "Editing" },
            { "How do patterns work (copies that change together)?", "pattern patterns linked copies repeat loop groove riff unique fl studio",
              "Right-click a MIDI clip > \"Pattern\" > \"Make it a pattern\", then \"Repeat it\" (2, 4, 8 times or to the end). Ctrl+D of a pattern also makes a linked copy. Change the notes in any copy and all of them change. To change one copy on its own: \"Pattern\" > \"Make this copy unique\".", "Editing" },
            { "How do I chop a loop or a vocal into pieces I can play (slicer)?", "slicer slice chop cut pieces keys loop drum vocal amen shout sample fl studio slicex",
              "Right-click an audio clip > \"Slice it onto the keys\": where the hits are, every beat, every half beat or every bar. A new track \"Slices: ...\" plays each piece on its own key from C3 up, and its clip plays them in order (the original clip is muted). Move the notes in the piano roll to make new patterns, or play the pieces from your keyboard.", "Editing" },
            { "How do I change key in the middle of a song (last chorus higher)?", "key change modulate modulation last chorus higher up a step half step whole step lift transpose part of the song",
              "Right-click the section where the new key starts (Sections lane), or a chord, then \"Key change from here\" and choose Up a half step or Up a whole step. The chords keep their numbers and sound in the new key; your piano, bass, organ and guitar notes after that point move with it (not the drums). A gold \"Key\" tag shows on the ruler. Recordings cannot change key, so record voices after setting the key change. To take it away: right-click there, \"Remove the key change here\", or Undo. To move the whole song, change Key at the top instead.", "Chords" },
            { "How do I get a better bass sound?", "bass sound electric bass finger pick slap muted sub deep low end weak thin built-in makossa",
              "Click the instrument line under the Bass track's name and choose \"Electric Bass (built-in)\". It is built into the app (no download). Choose a preset (Gospel Finger, Slap for the praise break, Muted Thump, Modern Gospel Sub, Makossa / Highlife...), then shape it with Pickup, Pluck (fingers or pick), Slap, Mute, Sub, Amp drive, Punch and Ring length. Play softly for a warm note, hard for punch; the pitch wheel slides. For the band: \"Band...\", Bass row, Sound: Electric Bass (built-in).", "Setup" },
            { "How do I get a Rhodes (electric piano) sound?", "rhodes electric piano epiano wurli suitcase tremolo bark neo soul keys sound fender",
              "Click the instrument line under a track's name and choose \"Electric Piano (Rhodes)\". It is built into the app (no download). Choose a preset (Classic Suitcase, Gospel Ballad, Neo-Soul, Bright Bark, Worship Shimmer...), then shape it with Tone, Bell, Bark (the growl when you play hard), Tremolo, Amp drive and Ring length. For the band: \"Band...\", Piano row, Sound: Electric Piano (Rhodes).", "Setup" },
            { "The bass drags, echoes or sounds doubled", "bass double doubled two basses echo echoing drag dragging blur muddy overlapping band makossa chords to notes noise behind",
              "Two bass parts are probably playing at once: the band's bass and a \"Chords (from Chord Track)\" clip from Chords to notes, or a clip of your own on the Bass track. Look at the Bass track: it should have one clip at each place. Click \"Band...\" then \"Make the band\" again: it removes the Chords to notes clips. Delete or mute any other clip there. Since version 1.5.1, Chords to notes replaces the band's piano and bass by itself, so they never play together.", "Band" },
            { "How do I bring my songs from Psalmist on my phone?", "psalmist phone app import export backup zip json setlist link send songs lyrics chords melody memo",
              "On the phone, open Psalmist, go to Backup and choose \"Save full backup\" (it makes a .zip with your songs and recordings). Send that file to the laptop (WhatsApp, email, cable or Google Drive). In the Song Library, click \"Psalmist\", then \"Import songs from Psalmist...\" and pick the file. Tick the songs you want and click Import. The words, key, tempo, scripture and story come across; the chords (from the Chord Chart or the Melody Writer) and the melody go onto the tracks the first time you open the song in the Studio. Recordings made on the phone are WebM or M4A, which Windows cannot play yet: they are kept in the song's folder under \"From Psalmist\". Importing the same song again updates it.", "Setup" },
            { "How do I send a song back to Psalmist?", "psalmist send back export phone zip restore finished song chords key tempo release backing track choir parts rehearse stage mode",
              "The finished work goes back complete: the final key, tempo and chords (from the Chord Track, with key changes written like [Last Chorus, key of E] in the label), the words, the release details and the tracks.\nBest: in the Studio, Export, \"Send to Psalmist...\". Tick the tracks to rehearse with: Backing track (no lead voice), Instrumental, each choir part from Harmony and choir stacks, Guide vocal. The finished MP3 always goes. The file is saved in Documents\\Gospel Production Studio\\To Psalmist.\nGet it on the phone: tick \"Send to Psalmist over Wi-Fi too\" and in Psalmist use Studio remote, Songs, Receive (or send the file by WhatsApp or Google Drive). In Psalmist restore it: the song is added or updated by itself (Psalmist keeps the earlier version in the song's history), and the tracks appear under \"Tracks to rehearse with\".\nFrom the Song Library (Psalmist, \"Send ... to Psalmist\") the song goes with its chords and, if you choose, an MP3, but no rehearsal tracks.\nWhat Psalmist ticks in its release plan: Arrangement (chords and band), Recording (recorded vocals), Mixing (mastered and exported), Art (cover and credits on the Release page).", "Setup" },
            { "Psalmist's Studio remote: control the Studio and send songs from Psalmist over Wi-Fi", "psalmist studio remote wifi more connect pair code allow local network receive send songs outbox follow stage",
              "Since 1.42 Psalmist (More > Studio remote) talks to the Studio directly. On the laptop click Remote and turn it on; in Psalmist scan the code (or type the address and the 4-digit code) and press Allow when Chrome asks about the local network.\n- Play, Stop, Record, sections, faders and the words work from Psalmist, as with the Studio's own phone page.\n- Songs > Choose songs to send: Psalmist sends its \"Send to Studio\" file and the import window opens on the laptop.\n- To get a finished song: in the Studio, Export, \"Send to Psalmist...\" with \"Send to Psalmist over Wi-Fi too\" ticked (or Song Library, Psalmist, Send, \"Send over Wi-Fi\"). In Psalmist: Studio remote, Songs, Receive. It arrives with its tracks and release details and leaves the list; the file stays in Documents\\Gospel Production Studio\\To Psalmist.\n- Stage mode with \"Follow the Studio\" moves the words to each section as the Studio plays.\nThe laptop and phone must be on the same Wi-Fi; the 4-digit code protects everything.\nPsalmist cannot connect? Open Remote on the laptop and look at Connections while you try: if nothing appears, the phone's browser stopped Psalmist before it reached the laptop (a Chrome setting, or something Psalmist must change); if lines appear, press Copy and send them to whoever helps you.\nSince 1.44, when Chrome does not let Psalmist talk to the laptop, Psalmist opens the Studio's own phone page instead (already paired, on Songs). Connections then shows \"opened from Psalmist\", and \"< Psalmist\" at the top of that page goes back to Psalmist.\nInstall the Studio Remote as an app on an Android phone (1.45): Chrome installs apps only from https addresses, so on the phone open chrome://flags, search \"Insecure origins treated as secure\", type the laptop's address exactly as the Remote window shows it (for example http://192.168.43.120:8765), choose Enabled and Relaunch. Then open the address and choose Install app (Chrome's menu, or \"Install the app\" on the remote's Songs tab). Remote > \"Install on the phone...\" shows these steps with the address and a Copy button. The app belongs to that one address: the Studio keeps port 8765 and last time's laptop address, and the Remote window says plainly when either changed (then redo the steps). A router's \"address reservation\" (static DHCP) keeps the laptop's address the same. When the laptop is off, the app opens and says \"The Studio is not reachable\" with Try again.", "Setup" },
            { "Psalmist's Key & Chords reading: chords timed to my recording", "psalmist key chords reading timed recording send to studio markers parts guessed key change wifi phone upload",
              "In Psalmist, \"Send to Studio\" saves a file with your song, its recording and its Key & Chords reading. Bring it to the laptop: on the phone open the Studio remote (Remote), Songs, \"Send from Psalmist\" and choose that file: the import window opens on the laptop. (Or Psalmist, \"Import songs from Psalmist...\" in the Song Library.)\nChoose \"Chords from Psalmist's Key & Chords reading (timed to the recording)\". Open the song in the Studio: the recording is on a track called \"Psalmist recording\", lined up so its first beat is bar 1; the song takes the reading's tempo (following the singer if they speed up or slow down); the chords are on the Chord Track; a marker shows each part (a name Psalmist only suggested ends with \"?\"); a key change is added where Psalmist heard one.\nThese chords are a starting point: change them in the Studio, and what goes back to Psalmist is the finished version.", "Setup" },
            { "How do I make the band sound more alive?", "band livelier alive answer singer fills runs licks ghost notes crash open hihat build grows sparse verse last chorus lift same every bar boring",
              "Click \"Band...\" in the Studio. Three switches make the band sound like musicians listening to each other. \"Answer the singer\": short piano or guitar runs, or a bass walk, in the gaps where the singer rests (from a track called Melody, Lead or Vocal; with no melody yet, at the end of each 4-bar phrase). \"Drum variety\": a crash at each new section, an open hi-hat at the end of each phrase, soft ghost notes on the snare in choruses. \"The song grows\": the first verse is sparer (no guitar or organ yet), the band builds into each new section, and the last chorus lifts. Untick them for a steady band. Then click \"Make the band\" again.", "Band" },
            { "How do I make the drums feel like a real drummer?", "humanise humanize feel real drummer groove timing late early accents gospel highlife afrobeat swing",
              "In the drum grid, click Humanise. \"A little, at random\" adds small changes. The \"feel\" choices (Gospel, Soul, Highlife, Afrobeat...) move each hit the way real drummers play that style: the snare a little late or early, the hi-hat stronger on the beat. It works on any groove, African ones too. \"Back to the grid\" puts the timing back. For grooves played by real drummers, click Groove, then \"Played by real drummers\". The feels and grooves come from the Groove MIDI Dataset by Google LLC (Magenta), licensed CC BY 4.0.", "Band" },
            { "How do I get recorded congas, shakers, bells and balafon?", "percussion recorded real congas shakers bells agogo balafon download pack djembe talking drum",
              "Open Sounds (top right) and download \"African Percussion\". African Percussion tracks, the drum grid's percussion rows and the Balafon then play recordings of congas, shakers, cabasa, tambourine, agogo bells, cowbell, claves, woodblock and claps. The djembe and talking drum keep the built-in sound (there is no free recording of them yet), and so does any sound the pack does not have. Until it is downloaded, everything plays the built-in percussion.", "Band" },
            { "How do I get the real recorded guitars?", "guitar recorded real samples electric nylon download pack sound library built-in",
              "Open Sounds (top right) and download \"Clean Electric Guitar\" or \"Nylon Guitar\" in the Guitars group. Until a guitar pack is downloaded, guitar tracks and the band's guitar play the built-in guitar, so songs always have a guitar. Once it is downloaded, every Clean Electric or Nylon Guitar track plays the recorded guitar, including songs you made before.", "Band" },
            { "Is there a synthesizer? Synth pads, plucks, synth bass, the amapiano log drum, the bright DX7 or M1 piano", "synth synthesizer synthesiser pad pluck arp lead brass synth bass 808 log drum amapiano dx7 m1 bright piano electric piano fm korg yamaha workstation",
              "Yes, built in since 1.40, nothing to download. + Track (or Change instrument):\n- Bright Electric Piano (DX7 style): the bright, bell-like electric piano of so many gospel, makossa and highlife records. Play harder for more bark.\n- Bright Piano (M1 style): the thin, cutting piano of praise and dance music.\n- Synthesizer: pads, plucks and arps, lead.\n- Synth Bass, and Log Drum (amapiano) and 808.\nIn the instrument window (double-click the track name), choose a Sound: Pads, Plucks, Keys, Leads, Brass, Bass, Log drum. Then shape it: Brightness, Swell in, Fade out, Glide, Chorus, Echo (in time with the song), Space.\nIn Band...: the Bass row can play Synth Bass or the Log Drum (great with the Amapiano worship style), the Organ row a synth pad, the Piano row the DX7 or M1 piano. The melody player can use the synth lead.", "Instruments" },
            { "How do I get real orchestral strings that hold a long chord?", "strings violin cello orchestra vsco real long held chord swell pizzicato brass horn flute oboe clarinet orchestral pack",
              "Since 1.39: Sounds > \"Orchestral Strings (VSCO 2)\" > Download (also Orchestral Brass and Orchestral Woodwinds). Real recorded sections, free (CC0).\n- String Section (VSCO 2): violins, violas, cellos and basses in one, each playing its own range. A held chord lasts as long as you hold it.\n- Strings: slow swell (VSCO 2): the same strings rising in slowly, lovely under a worship ballad.\n- Pizzicato Strings, Violins, Cellos.\n- Brass Section, Brass Stabs (praise hits), French Horn. Flute, Oboe, Clarinet.\nUse: + Track > Orchestra > String Section (VSCO 2), or in Band... choose it in the Organ row's Sound box: the organ's long chords are played by the strings. Play harder for a stronger section. The melody player can use the Flute, Oboe, Violins or Cellos.", "Instruments" },
            { "Why is my piano or drum kit silent or simple?", "download sound pack missing silent sound library telecharger",
              "The real piano, bass and drum sounds are downloaded once: press \"Sounds\" at the top and download the packs (do it on Wi-Fi). Until then a simple keyboard sound plays.", "Band" },
            { "How do I use my own samples?", "my sounds samples own sounds sampler echantillons",
              "Choose the instrument \"My Sounds\", then drag your WAV files onto the panel. One-shot sounds go on keys one by one; a melodic sound is spread over the keyboard from its note.", "Band" },
            { "How do I use VST3 plugins?", "vst vst3 plugin third party kontakt effects external",
              "Press \"Settings\" at the top > Plugins, and scan the computer. Then use a plugin as an instrument (track instrument menu) or as an effect in the track's effects.", "Band" },

            // ---- Mixing --------------------------------------------------------------
            { "How do I make the vocal sound professional?", "vocal chain eq compressor de-esser reverb mix voice voix pro",
              "Right-click the vocal track > Vocal chain and choose the one that fits the singer (for example \"Lead vocal: warm worship\", \"Lead vocal: powerful singer\" or \"Recorded on a laptop microphone\"). It adds the Vocal EQ, the de-esser and the two-stage Vocal compressor with good settings, and sends the voice to the shared reverb. Then adjust: more reverb for worship, less for fast praise.", "Mixing" },
            { "Which effects should I use to mix like a professional?", "mixing effects channel eq classic compressor tape warmth punch transient stereo width parallel compression drums bus glue",
              "Right-click a track > Effects > Add effect. The mixing tools (1.37), each with starting points:\n- Channel EQ: six bands with a curve (low cut, low shelf, two bells, high shelf, high cut). Start from \"Kick drum\", \"Bass guitar: clear\", \"Piano: clear\", \"Make room for the vocal\"...\n- Classic compressor: Smooth (opto) for voices, bass and strings; Punchy (FET) for drums and guitars; Glue (bus) for a group or the band. \"Mix\" below 100 % is parallel compression: big but natural drums.\n- Tape warmth: rounded peaks, a little low-end bump, a softer top. Lovely on drums, bass and keys.\n- Punch: more or less attack on each hit, more or less ring after it.\n- Stereo width: wider pads, keys and choirs; the bass stays in the middle. 0 % = mono, to check your mix.\nThe whole song's final polish (loudness, limiter) is in Mastering on the Master.", "Mixing" },
            { "How do I move one note or word that is early or late (Flex Time)?", "flex time timing early late move note word drag quantise line up grid audio recording",
              "Right-click the recording > \"Flex Time (move notes and words)...\". A marker is put at the start of every note, word and hit.\n- Drag a marker left or right: only that note moves; the sound on each side stretches to fit and every other note stays where you played it. The first moment of each note (the attack) is never stretched, so it stays crisp.\n- \"Snap to the grid while dragging\" makes it jump to the grid lines (hold Alt to move freely). Left/Right arrows nudge the selected markers by 5 ms (Alt: 1 ms).\n- Select several (drag a box around them, or Ctrl+A) and press \"Line up selected\": they go onto the grid (1/8 notes, 1/16...). \"How much\" at 60-80 % keeps your feel.\n- A note it missed: double-click there to add a marker. A wrong marker: right-click it (or Delete).\nYou hear the changes a moment later. \"Back to the timing as played\" in the clip menu undoes it all. Flex Time and the pitch editor work together: fixing the notes later keeps your moved timing.", "Recording" },
            { "What are the Vocal echo and the Vocal level rider?", "vocal echo delay level rider riding volume words clear ducking tempo throw",
              "Vocal echo: an echo in time with the song (choose 1/4, dotted 1/8, 1/8... it follows the tempo). Each echo is softer and darker so it never fights the words, and \"Ducking\" makes the echoes quieter while you sing and opens them up in the gaps between lines. \"Width\" sends them left and right in turn. The shared Delay of every new song is a Vocal echo, and the vocal chains send to it.\nVocal level rider: rides the volume of your voice like an engineer on the fader, so soft words and strong lines sit at one level and every word is heard. It only follows while you sing (in pauses it holds still). It is in every vocal chain, before the compressor; the bar shows how far it is turning the voice up (green) or down (orange).", "Mixing" },
            { "The red bar says my microphone is too loud", "too loud clipping red distortion microphone gain quiet input level recording",
              "While a track is armed for recording, the app watches your microphone. If it reaches the top (clipping), a red bar says \"Too loud\": that part of the recording is distorted for good and no effect can repair it. Turn the gain knob down on your microphone or sound card (or move further from the microphone) and sing it again. If a take stays very quiet, it tells you to turn the gain up. Aim for \"Good level\" on the track's meter: the loudest notes in the yellow, never in the red.", "Recording" },
            { "How do I fix a wrong note or put a note in tune (pitch editor)?", "pitch editor fix notes flat sharp out of tune tuning melodyne correct note wrong note justesse faux",
              "Right-click your vocal recording > \"Fix the notes (pitch editor)...\". The whole recording is studied first, then every sung note appears as a bar on a keyboard grid, with the pitch line of your voice through it.\n- Drag a note up or down to move it by semitones (hold Alt for a few cents at a time). Up/Down arrows move the selected notes.\n- Double-click a note (or \"Correct selected\") puts it on the nearest note of the song's key. \"Correct all to the key\" does every note.\n- \"How much\": 100 % = exactly on the note; 60-80 % keeps it natural.\n- \"Blue notes are OK\" keeps the b3 and b7 of gospel runs.\n- \"Straighten\" removes drift and wobble from the selected notes (0 % = as sung).\nYou hear the changes a moment later: press Play (or Space). Notes you did not touch stay exactly as sung. \"Back to the notes as sung\" in the clip's menu undoes it all. Best order: noise reduction and breaths first, then fix the notes.", "Recording" },
            { "What is the difference between Tune the whole recording and Vocal tuning?", "tune whole recording vocal tuning auto tune live correction difference",
              "\"Tune the whole recording to the key...\" (right-click the recording) studies every note first, then corrects each note as a whole and opens the pitch editor so you can check it: fast runs and long notes are judged on all of their sound, your vibrato and slides stay, and you can undo any note. The \"Vocal tuning\" effect corrects live while the song plays (it can only hear the last moment), which suits a quick check or the robotic effect.", "Recording" },
            { "How do I build a beat or a riff layer by layer (overdub)?", "overdub layer layers loop beat build kick snare hihat add on top fl studio ableton cycle repeat",
              "1. Set the loop around the bars (Loop from bar, Loop length), for example 2 bars.\n2. Press R on the drum or keyboard track.\n3. Turn on \"Overdub\" (next to Loop length) and press Record.\n4. The loop keeps going round. Play the kick; next time round you hear it and add the snare; then the hi-hats... The display shows LAYER 1, 2, 3.\n5. Press Stop (or Space) when the part is complete.\nEach pass round the loop is one Undo, so a wrong layer comes off alone. \"Line up each layer\" moves what you play to the nearest 1/8 or 1/16; \"As played\" keeps your timing. A note still held when the loop goes round ends with the loop. Your voice is never layered: audio tracks record takes as usual (Overdub only works on keyboard and drum tracks).", "Recording" },
            { "What do the Vocal EQ and Vocal compressor controls do?", "eq compressor peak control smoothing warmth low cut mud presence air controls",
              "Vocal EQ: Low cut removes rumble and thumps under the voice. Mud cut takes out the boxy sound (around 300 Hz). Presence brings the words forward (around 3.5 kHz). Air adds a soft shine on top. The curve at the top shows what you are doing.\nVocal compressor: Peak control is a fast first stage that catches only sudden loud notes and shouts. Smoothing is a slow, gentle second stage that brings soft and strong lines closer; it lets go quickly after a short loud word and slowly after a long strong passage, so it does not pump. Warmth adds a little tube-like colour. The level lost is given back automatically, so the controls change how even the voice is, not how loud. The two bars show how much each stage is working: a few dB is normal; more than 10 dB all the time is too much.", "Mixing" },
            { "The de-esser makes my bright voice dull", "de-esser dull bright high notes ee s sibilance",
              "Since 1.32 the de-esser compares the hiss with the body of the voice under it. A real S is hiss about as strong as the voice; a bright sung vowel or a high note has some top too, but far below its body, so it is left bright. If an S still sounds harsh, choose the starting point \"Lead vocal: bright (more control)\" or \"Strong (very harsh S)\".", "Mixing" },
            { "How do I open the mixer?", "mixer faders volume pan levels melangeur",
              "Press \"Mixer\" (top right of the Studio). Each track has a fader, pan, mute, solo, effects and sends to the shared reverb and delay. The master strip has the meter and the Analyser.", "Mixing" },
            { "How do I group tracks (choir bus, drum bus)?", "bus group buses choir bus submix groupe",
              "In the mixer press \"+ Bus\" and choose Choir, Vocal, Band or Drum. Then click a track's output line (under its fader) and choose the bus. One fader then controls the whole group.", "Mixing" },
            { "How do I make the bass duck under the kick (sidechain)?", "sidechain duck ducking pump kick bass",
              "Right-click the track that should get quieter (for example Bass) > \"Duck under another track (sidechain)\" and choose what it ducks under (Drums) and how (Kick tight, Gentle...).", "Mixing" },
            { "How do I make the volume change during the song (automation)?", "automation volume change fade write draw automatisation",
              "Press A on the track to show its line, choose the setting (Volume, Pan...) and click to add points. Or press \"Write\" and move the fader while the song plays.", "Mixing" },
            { "How do I compare my mix with a professional song?", "reference analyser compare mix spectrum loudness comparer",
              "Mixer > master strip > \"Analyser\". Choose a reference song, then switch A (your mix) and B (the reference) while playing. The tone balance bars tell you what is too strong or too weak.", "Mixing" },
            { "How do I split a song into voice, drums and bass (stems)?", "stems separate split voice drums bass instrumental karaoke remove vocals separer",
              "Right-click a stereo recording > \"Split into stems (voice, drums, bass, other)...\" and press \"Split into stems\". Four tracks appear under it; the original is muted. Mute the Voice to sing along.\n\nIt works without internet, so it is less clean than online AI tools: some of each part is heard in the others.", "Mixing" },

            // ---- Release -------------------------------------------------------------
            { "How do I export an MP3 or WAV?", "export mp3 wav bounce render share whatsapp exporter",
              "Press \"Export\" (top of the Studio). Choose the whole song or the loop, WAV or MP3, and press Export. The file goes to Documents/Gospel Production Studio/Exports. \"Each track on its own (stems...)\" exports every track separately.", "Release" },
            { "How do I master my song (make it loud and polished)?", "mastering loud loudness lufs master polish",
              "Open the Mixer and press \"Mastering\" on the Master strip. Choose a starting point, then \"Set loudness for the whole song\" (-14 LUFS is right for streaming). Use Compare to hear before and after.", "Release" },
            { "How do I prepare the song for DistroKid, Boomplay or Audiomack?", "release distributor distrokid boomplay audiomack tunecore isrc upc cover streaming sortie",
              "Export > \"Release package for distributors...\". Fill in the details (real songwriter names, ISRC if you have one), choose a square cover (3000 x 3000 is best), fix any red lines, then press \"Make the release package\". You get the master WAV, a tagged MP3, the cover, lyrics and a details sheet in one folder.", "Release" },

            // ---- Setup and problems -----------------------------------------------------
            { "How do I choose my sound card or microphone input?", "audio setup sound card interface asio input output microphone carte son",
              "Press \"Settings > Audio Setup\" at the top. Choose the device (ASIO if your interface has it), the input for your microphone and the output for your headphones or speakers.", "Setup" },
            { "There is a delay when I play or sing (latency).", "latency delay lag slow echo buffer retard",
              "Settings > Audio Setup: choose an ASIO driver if your interface has one, and a smaller buffer size (128 or 256). If the sound crackles, make the buffer bigger again. Close other programs.", "Setup" },
            { "My recordings are slightly behind the beat.", "recording late behind beat offset delay timing out of time sloppy latency correction cable loopback",
              "Every audio interface delays the sound a little, and drivers do not always report it exactly, so recordings can land a few milliseconds late. Open Engine & Devices and press \"Check recording delay...\". Connect a cable from Output 1 of your interface to Input 1, turn the speakers down, and press Start: the app measures the delay and, when you press \"Use ... correction\", moves every new recording by that much. Measure again if you change the interface, the driver or the buffer size. Without a cable you can set the correction by hand.", "Setup" },
            { "The sound crackles or stops.", "crackle glitch dropout noise cpu slow craquement",
              "Settings > Audio Setup: make the buffer size bigger (512). Plug in the laptop's charger, close other programs, and freeze heavy plugins by exporting the track if needed.", "Setup" },
            { "I hear nothing.", "no sound silent nothing hear muet rien",
              "1. Settings > Audio Setup: check the output device and press the Test Tone on the Engine & Devices page.\n2. Check that no track is muted (M) or soloed (S) by mistake, and the master fader is up.\n3. For instruments, check the sound packs are downloaded (Sounds).", "Setup" },
            { "How do I use a MIDI keyboard?", "midi keyboard controller clavier",
              "Plug it in before starting the app (or check Settings > Audio Setup > MIDI inputs). The armed track (R) plays it. The on-screen keyboard (Show keyboard) also works with the computer keys.", "Setup" },
            { "How do I use the click (metronome) and count-in?", "click metronome count in beat clic",
              "Studio: the Click button turns it on; choose the sound and volume next to it. Count-in gives 1 or 2 bars before recording starts.", "Setup" },
            { "How do I loop a part of the song?", "loop repeat cycle part boucle",
              "Press the loop button next to Record, then set \"Loop from bar\" and \"Loop length\". Playback repeats that part; recording in a loop makes takes.", "Setup" },
            { "How do I undo a mistake?", "undo redo mistake ctrl z annuler",
              "Ctrl+Z undoes, Ctrl+Y redoes (also the Undo and Redo buttons above the tracks). It works for notes, clips, chords, mixing and the band.", "Setup" },
            { "A track is silent and says \"file not found\" or \"not downloaded\"", "missing file not found sound moved deleted silent red recording not downloaded plugin not installed relink fichier manquant",
              "When a song opens, the Studio checks that every sound, plugin and recording is there (1.48). If something is missing, \"Something in this song is missing\" lists each track and what is gone. If you moved the files (to another drive or folder), press \"Find the files...\" and choose the folder they are in now: sound files and recordings are found there by name and put back. A sound pack that is not downloaded yet comes from Sounds (\"Open Sounds\"). A missing plugin must be installed on this computer. The track's line under its name is red while its sound is missing.\nThe position box also shows the computer's load (Load %). If the sound crackles while playing, a red line at the top says so: freeze heavy tracks (right-click > Freeze) or choose a bigger buffer in Settings > Audio Setup.", "Setup" },
            { "A chord on the Chord Track is too short to read", "short chord small block read name cut half bar beat tooltip ruler tags overlap accord court",
              "Since 1.49 a short chord shows its name smaller, then shortened, then on two lines (the root above, the rest below), instead of being cut off. Rest the mouse on any chord to see its full name, its number and how many beats it lasts. Zoom in (+ key) to see the chords larger. The ruler has three rows: bar numbers on top, then the tempo, time-signature and key tags and the markers, then the loop at the bottom, so nothing covers anything else.", "Chords" },
            { "Where are Audio Setup, Plugins and Updates?", "settings audio setup plugins updates menu top bar where moved parametres",
              "Since 1.50 they are in the Settings menu at the top right: Audio & MIDI Setup (speakers, microphone, interface, buffer), Plugins (VST3 instruments and effects), Engine & Devices (levels, keyboard, test tone) and Check for updates. In the Mixer each fader has a dB scale beside it (+6 at the top, 0 is the normal level, then -6, -12, -24, -48), and long track names are shown whole in smaller letters.", "Setup" },
            { "What are the keyboard shortcuts?", "shortcuts keys keyboard space raccourcis",
              "Playing: Space play / stop.  Home start of the song, End its end.  R record.  L loop on / off.  C click (metronome) on / off.\nEditing: S split at the playhead.  Ctrl+X / Ctrl+C / Ctrl+V cut, copy, paste.  Ctrl+D duplicate.  Delete remove.  Ctrl+A select every clip.  Esc let go.  Left / Right arrows move the selected clips (Shift: a bar).  Enter opens the selected clip.  M adds a marker.\nTracks: Up / Down select the track above or below.  Shift+M mute and Shift+S solo the selected track.  Shift+Up / Shift+Down taller or shorter tracks.\nView: + and - zoom in and out (or Ctrl + mouse wheel).  X opens or closes the Mixer.\nSong: Ctrl+Z undo, Ctrl+Y (or Ctrl+Shift+Z) redo, Ctrl+S save now (it also saves by itself every few seconds).  F1 this help.  Esc closes a page.", "Setup" },
            { "How do I move around the song without jumping?", "scroll move navigate touchpad jump skip wheel scrollbar defiler naviguer",
              "Two fingers on the touchpad (or the mouse wheel) over the tracks move up and down; over the bar numbers they move left and right (or hold Shift). The view glides a little at a time. Drag the grey bar at the right or bottom to go far; a click beside it moves half a screen. While the song plays, the view waits 3 seconds after you scroll before following the playhead again. Ctrl + wheel zooms. A clip or section only moves when you drag it a little, never from a light touch.", "Setup" },
            { "My playing sounds choppy: each chord stops before the next (no sustain pedal)", "choppy disconnected gaps chords stop sustain pedal legato smooth flow connect played midi keyboard",
              "Without a sustain pedal each note stops the moment your finger lifts. Right-click your recording > \"Add sustain pedal (like a pianist)\": the app writes the pedal the way a gospel pianist uses it (lifted and pressed again at each chord change, held at the end so the last chord rings out). And \"Connect the notes\" closes the small gaps between chords. Right after you record a piano part, the app offers both. In the note editor, \"Legato\" does the same for selected notes. Undo takes any of it back.", "Recording" },
            { "I played the chords myself: how do I make a band from it?", "band from my playing recorded piano midi chords palette empty find chords around me",
              "The band and the chord palette follow the Chord Track. When you play chords yourself they are only in your recording, so the app offers to find them: after you record a keyboard part, or when you press Band... with an empty Chord Track, answer \"Find the chords\". You can also right-click your recording > \"Find the chords\". Then make the band: \"Leave out what I played myself\" (ticked) keeps the band's piano out, so it plays bass, drums and the rest around your piano. A track counts as yours once it holds a real part (8 notes or more); a stray note or two does not stop the band playing there.", "Recording" },
            { "How do I hide the chord palette?", "hide chord palette close panel more room space fold",
              "Press \"Hide\" at the top of the palette, or the \"Palette\" button on the Chords row. The tracks then use the whole width. Press the Palette button again to open it; it is gold while the palette is open.\nMore room for the tracks (1.47): the click and loop settings fold away (\"Click & loop\" above the tracks shows them again; the metronome button stays beside Play), and \"Rows\" makes the tracks Small, Medium or Large (Shift+Up / Shift+Down). On a 1366x768 screen Small shows about twice as many tracks.", "Setup" },
            { "How do I duplicate a track, or give one track the sound of another?", "duplicate track copy track sound effects paste clone dupliquer piste",
              "Right-click the track's name > \"Duplicate this track (with its notes and recordings)\", or \"Duplicate this track, empty\" to play a new part with the same sound. The copy appears just below, with the same sound, effects, volume, pan and colour. To give another track this sound: right-click > \"Copy its sound and effects\", then right-click the other track > \"Paste the sound and effects of ...\". It keeps its own notes and fader. A voice track takes the effects only.", "Recording" },
            { "Which keys move clips and tracks?", "keys keyboard shortcuts arrow nudge move clip home end cut escape raccourcis",
              "Left and right arrows move the selected clips one grid step (Shift: one bar). Up and down arrows select the track above or below. Ctrl+X cuts, Ctrl+C copies, Ctrl+V pastes at the playhead, Ctrl+D duplicates, Delete removes, Ctrl+A selects every clip, Esc lets go. Home goes to the start of the song, End to its end. S splits at the playhead, M adds a marker, Space plays or stops, Ctrl+Z undoes.", "Setup" },
            { "How do I make a track softer in the verse and louder in the chorus?", "volume section softer louder silent verse chorus level dynamics automation niveau",
              "Right-click the section label (for example Verse 1) > \"Levels in this section...\". Each track has a slider: left is softer (far left is silent), right is louder, the middle mark is normal. Or right-click a track's name > \"Levels per section...\" to set that one track in every section. The change follows the section when you move or copy it, fades in and out smoothly, and the track's fader in the Mixer still sets its level for the whole song. A small tag on the track shows where a section changes it.", "Mixing" },
            { "How do I make the band play softer, fuller or stop in one section?", "band soft full stop rest section strength dynamics verse chorus",
              "Right-click the section label > \"The band in this section\" > Automatic (as its name says), Soft, Full, or Stops (the band rests, for a part you sing alone). Then press Make the band again. The same choice is at the top of \"Levels in this section...\".", "Recording" },
            { "How do I select several clips at once?", "select several clips many multiple group move delete copy box ctrl click shift",
              "Ctrl+click (or Shift+click) each clip to add it or take it out; Shift+drag over empty space draws a box that selects the clips it touches; Ctrl+A selects every clip. Then drag one of them and they all move together, Delete removes them, Ctrl+C copies them and Ctrl+V pastes them at the playhead (each on its own track), Ctrl+D duplicates them straight after.", "Recording" },
            { "How do I copy a verse (or any bars) to another place?", "copy paste section verse chorus bars duplicate move chords range select copier coller",
              "Right-click the section label (for example Verse 1) > \"Copy this section to the end of the song\" or \"Copy this section after...\" > the section it should follow. Its chords, the band, notes, recordings and volume moves come too. For any bars: drag across the bar numbers (or across an empty part of the tracks) to select them, or click a section label; then Ctrl+C copies, Ctrl+V pastes at the playhead (the rest moves later), Ctrl+D duplicates, Delete empties them. Right-click inside the selection for everything: paste over, delete the bars, copy to the end, chords only. Esc lets go.", "Recording" },
            { "How do I copy only the chords of a section?", "copy chords only paste chords section accords",
              "Right-click the section label > \"Copy the chords only\". Then right-click the other section's label > \"Paste the copied chords here\": its chords are replaced. You can also paste them at any bar: right-click the bar numbers > \"Paste the copied chords at bar N\".", "Recording" },
            { "The app closed by itself or froze: what do I do?", "crash closed froze freeze stopped error report problem bug plante bloque",
              "Open the app again: your song was saved every few seconds and is offered back. If it closed because of an error, the welcome message has \"Show the problem report\": press it, then \"Copy the report\" and send it (WhatsApp or email) to whoever helps you with the app. After a freeze, or any time, use Help > \"Report a problem...\" the same way. The report says what you were doing and where the program failed; your songs are not in it.", "Setup" },
            { "How do I import or export a MIDI file?", "midi file mid import export notes another studio musician score notation smf",
              "Import: \"+ Track\" > \"Import a MIDI file (.mid)...\" (or drag the .mid onto the tracks). Each part becomes a track with a sound chosen for it (change any sound in the list); the file's tempo, tempo changes, time signature, key and markers can come too. Export: Export page > \"MIDI file...\": every instrument track and the band, with the chords as a track if you like, tempo changes, time signatures, key and section names. A single clip: right-click it > \"Save this clip as a MIDI file\".", "Recording" },
            { "How do I change the tempo or time signature part-way through?", "tempo change speed up slow down ritardando gradually time signature 3/4 2/4 6/8 bar mesure changement",
              "Right-click the bar numbers at the bar where it should change > \"Change the tempo from bar N...\" or \"Change the time signature from bar N...\". A tempo can change at once or gradually over 1, 2, 4 or 8 bars (to slow down at the end). A time signature can last until the next change, or just 1, 2 or 4 bars and then go back (a 2/4 bar). The changes show as blue and violet tags on the ruler: click one to change or remove it. Chords, sections, the band and MIDI keep their bars; recordings stretch or stay, as you chose for the song.", "Recording" },
            { "How do I group tracks in a folder?", "folder group tracks fold collapse many tracks small screen choir band dossier",
              "\"+ Track\" > \"Folder (group tracks)...\" or right-click a track > Folder > \"Put it in a new folder...\". Tick the tracks (for example Alto, Tenor, Soprano) and name it (Choir). Click the folder line to shut or open it: shut, it shows where its tracks play in one thin line. Its M and S mute or solo them all. Right-click the folder line: rename, colour, move, \"Send its tracks to a new bus\" (one volume and effects for all), or remove it (the tracks stay).", "Mixing" },
            { "How do I update the app?", "update new version upgrade mise a jour",
              "Press \"Updates\" at the top. When a new version is on GitHub you are asked to install it. Your songs are kept.", "Setup" },
            { "Where are my files saved?", "files saved folder documents backup where sauvegarde dossier",
              "Documents/Gospel Production Studio: Songs (each song in its own folder, with its recordings and its Versions), Exports and Releases. The app keeps versions of each song on this laptop; to be safe if the laptop itself is lost or broken, also copy that folder to a USB key or Google Drive now and then.", "Setup" },
            { "How do I go back to an earlier version of my song?", "version versions backup undo go back restore earlier yesterday mistake deleted lost old copy history",
              "In the Studio, press \"Versions\" beside the song title. The app keeps a copy when you open the song, every 10 minutes while you work, and when you close it; \"Save a version now...\" keeps one with your own name (e.g. \"Before the choir\"). Choose one and press \"Go back to this version\": the song as it is now is kept as a version first, so you can always come back. Named versions are kept until you delete them; the automatic ones are thinned out after a month.", "Songs" },
            { "The power went off (or the app crashed). Is my song lost?", "power cut crash closed suddenly lost song recover recovery battery died blackout nepa",
              "No. The song is saved every few seconds, so at most the last few seconds are missing. When you start the app again it says it did not close properly and offers to open the song. If you were recording, the recording is rescued onto a new track called \"Rescued recording\" at the place where you started. If the song file was being saved at that very moment, it is repaired from the copy being written or from the newest version.", "Songs" },
        };
        return t;
    }

    namespace
    {
        juce::StringArray words (const juce::String& text)
        {
            static const juce::StringArray stop { "how", "do", "i", "a", "an", "the", "to", "my", "is", "it", "in", "on", "of", "and", "or", "can",
                                                  "what", "where", "why", "for", "with", "me", "you", "comment", "je", "le", "la", "les", "un",
                                                  "une", "de", "du", "des", "mon", "ma", "mes", "est", "et", "pour", "faire", "make", "get" };
            juce::StringArray out;
            auto clean = text.toLowerCase().replaceCharacters ("?!.,;:()'\"/-", "            ");
            for (auto w : juce::StringArray::fromTokens (clean, " ", ""))
            {
                w = w.trim();
                if (w.length() < 2 || stop.contains (w)) continue;
                out.add (w);
            }
            return out;
        }

        bool matches (const juce::String& word, const juce::StringArray& candidates)
        {
            for (auto& c : candidates)
                if (c == word || (word.length() >= 4 && c.startsWith (word)) || (c.length() >= 4 && word.startsWith (c)))
                    return true;
            return false;
        }
    }

    std::vector<int> search (const juce::String& question, int maxResults)
    {
        const auto& list = topics();
        std::vector<int> result;
        const auto q = words (question);
        if (q.isEmpty())
        {
            for (int i = 0; i < (int) list.size(); ++i) result.push_back (i);
            return result;
        }
        std::vector<std::pair<float, int>> scored;
        for (int i = 0; i < (int) list.size(); ++i)
        {
            const auto& t = list[(size_t) i];
            const auto title = words (t.question), keys = words (t.keywords), body = words (t.answer);
            float s = 0.0f;
            for (auto& w : q)
            {
                if (matches (w, title)) s += 3.0f;
                if (matches (w, keys))  s += 2.0f;
                if (matches (w, body))  s += 0.5f;
            }
            if (s > 0.0f) scored.push_back ({ s, i });
        }
        std::stable_sort (scored.begin(), scored.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        for (auto& [s, i] : scored)
        {
            if ((int) result.size() >= maxResults) break;
            result.push_back (i);
        }
        return result;
    }

    //==========================================================================
    namespace
    {
        class HelpComponent final : public juce::Component, private juce::ListBoxModel
        {
        public:
            HelpComponent()
            {
                using namespace StudioColours;
                prompt.setText ("Ask a question in your own words (English or French), for example \"how do I record my voice\" or \"accords\".",
                                juce::dontSendNotification);
                prompt.setColour (juce::Label::textColourId, textDim);
                prompt.setFont (studioFont (13.0f));
                addAndMakeVisible (prompt);

                reportButton.setButtonText ("Report a problem...");
                reportButton.setTooltip ("Makes a report of what you did and of this computer, to copy and send to whoever helps you with the app");
                reportButton.onClick = [] { CrashReport::reportAProblem(); };
                addAndMakeVisible (reportButton);

                box.setTextToShowWhenEmpty ("Type your question here...", textDim);
                box.setFont (studioFont (15.0f));
                box.onTextChange = [this] { update(); };
                box.onReturnKey = [this] { if (! shown.empty()) list.selectRow (0); };
                addAndMakeVisible (box);

                list.setModel (this);
                list.setRowHeight (30);
                list.setColour (juce::ListBox::backgroundColourId, card);
                addAndMakeVisible (list);

                answer.setMultiLine (true);
                answer.setReadOnly (true);
                answer.setScrollbarsShown (true);
                answer.setFont (studioFont (15.0f));
                answer.setColour (juce::TextEditor::backgroundColourId, card);
                addAndMakeVisible (answer);

                update();
            }

            void visibilityChanged() override
            {
                if (isShowing()) box.grabKeyboardFocus();
            }

            void update()
            {
                shown = search (box.getText());
                list.updateContent();
                list.repaint();
                if (! shown.empty()) list.selectRow (0);
                else answer.setText ("No answer found. Try other words: for example \"record\", \"chords\", \"band\", \"export\", \"mixer\".", false);
            }

            int getNumRows() override   { return (int) shown.size(); }

            void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
            {
                using namespace StudioColours;
                if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
                const auto& t = topics()[(size_t) shown[(size_t) row]];
                if (selected) { g.setColour (gold.withAlpha (0.18f)); g.fillRect (0, 0, w, h); }
                g.setColour (textDim);
                g.setFont (studioFont (11.0f));
                g.drawText (t.area.toUpperCase(), 8, 0, 70, h, juce::Justification::centredLeft);
                g.setColour (selected ? gold : text);
                g.setFont (studioFont (13.5f, selected));
                g.drawText (t.question, 80, 0, w - 86, h, juce::Justification::centredLeft, true);
            }

            void selectedRowsChanged (int row) override
            {
                if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
                const auto& t = topics()[(size_t) shown[(size_t) row]];
                answer.setText (t.question + "\n\n" + t.answer, false);
            }

            void paint (juce::Graphics& g) override   { g.fillAll (StudioColours::background); }

            void resized() override
            {
                auto r = getLocalBounds();
                {
                    auto top = r.removeFromTop (24);
                    reportButton.setBounds (top.removeFromRight (170));
                    prompt.setBounds (top);
                }
                box.setBounds (r.removeFromTop (36));
                r.removeFromTop (10);
                list.setBounds (r.removeFromLeft (juce::jmax (320, r.getWidth() * 45 / 100)));
                r.removeFromLeft (12);
                answer.setBounds (r);
            }

        private:
            juce::Label prompt;
            juce::TextButton reportButton;
            juce::TextEditor box, answer;
            juce::ListBox list;
            std::vector<int> shown;
        };
    }

    std::unique_ptr<juce::Component> createComponent()
    {
        return std::make_unique<HelpComponent>();
    }
}
