#include "Backing.h"
#include "TempoMap.h"
#include "Harmony.h"
#include "Grooves.h"
#include "Mixing.h"
#include "StudioEngine.h"
#include "SamplerPlugin.h"
#include "OrganPlugin.h"
#include "RhodesPlugin.h"
#include "PadPlugin.h"
#include "SynthPlugin.h"
#include "BassPlugin.h"
#include "KeyChanges.h"
#include "SfzFiles.h"
#include "MelodyTools.h"
#include "GuitarPlugin.h"
#include "StudioLookAndFeel.h"
#include "Instruments.h"

namespace Backing
{
    namespace
    {
        const juce::Identifier bandId ("gpsBand"), sigId ("gpsBandSig"), playerId ("gpsBandPlayer");

        // A fingerprint of the notes and place of a band clip: changes when you edit it
        juce::String signatureOf (const te::Clip& c)
        {
            juce::String sig;
            sig << juce::String (c.getPosition().getStart().inSeconds(), 3) << "|" << juce::String (c.getPosition().getLength().inSeconds(), 3);
            if (auto* mc = dynamic_cast<const te::MidiClip*> (&c))
                for (auto* n : const_cast<te::MidiClip*> (mc)->getSequence().getNotes())
                    sig << ";" << n->getNoteNumber() << "," << juce::roundToInt (n->getStartBeat().inBeats() * 1000.0)
                        << "," << juce::roundToInt (n->getLengthBeats().inBeats() * 1000.0) << "," << n->getVelocity() << (n->isMute() ? "m" : "");
            return juce::String::toHexString (sig.hashCode64());
        }

        const int majorScale[] = { 0, 2, 4, 5, 7, 9, 11 };
        const int minorScale[] = { 0, 2, 3, 5, 7, 8, 10 };

        int pcOf (int note)   { return ((note % 12) + 12) % 12; }

        // The note with pitch class 'pc' nearest to 'near', inside [lo, hi]
        int nearestWithPc (int pc, int nearNote, int lo, int hi)
        {
            int best = -1;
            for (int n = lo; n <= hi; ++n)
                if (pcOf (n) == pc && (best < 0 || std::abs (n - nearNote) < std::abs (best - nearNote)))
                    best = n;
            return best < 0 ? lo + pcOf (pc - lo) : best;
        }

        // 'steps' scale notes below 'note' (diatonic walk), keeping a chromatic note's colour
        int scaleStep (int note, int steps, const Theory::Key& key)
        {
            const int* scale = key.minor ? minorScale : majorScale;
            const int pc = pcOf (note - key.tonic);
            int i = 0;
            for (int k = 0; k < 7; ++k) if (scale[k] <= pc) i = k;
            const int chromatic = pc - scale[i];
            int idx = i + steps, octave = 0;
            while (idx < 0)  { idx += 7; --octave; }
            while (idx >= 7) { idx -= 7; ++octave; }
            return note - pc + 12 * octave + scale[idx] + chromatic;
        }

        std::vector<int> upperPcs (const Theory::Chord& c, const Theory::Key& key)
        {
            auto u = c;
            u.bass = -1;
            return Theory::chordPitchClasses (u, key);
        }

        // Guitar shape: from the root in E3..D#4, chord notes stacked upwards (4-5 strings)
        std::vector<int> guitarShape (const Theory::Chord& c, const Theory::Key& key)
        {
            const auto pcs = upperPcs (c, key);
            const int rootPc = (key.tonic + c.root) % 12;
            int n = 52 + pcOf (rootPc - 52);
            std::vector<int> shape { n };
            // Third, fifth, then the colour notes, each at least 3 semitones above the last
            for (int guard = 0; guard < 24 && shape.size() < 5; ++guard)
            {
                ++n;
                if (n > 79) break;
                if (std::find (pcs.begin(), pcs.end(), pcOf (n)) != pcs.end() && n - shape.back() >= 3)
                    shape.push_back (n);
            }
            return shape;
        }

        // 1.46: the strings a worship guitarist picks over a chord (A3..B4): the chord's notes, its 9th on the
        //       home chord, and the key's open strings (home note and fifth: E and B in E) left ringing over every
        //       chord, unless they rub against it
        std::vector<int> worshipPicking (const Theory::Chord& c, const Theory::Key& key)
        {
            const auto pcs = upperPcs (c, key);
            const int rootPc = (key.tonic + c.root) % 12;
            auto has = [&] (int iv) { return std::find (pcs.begin(), pcs.end(), (rootPc + iv) % 12) != pcs.end(); };
            const bool minor = has (3) && ! has (4), major = has (4), fifth = has (7);
            std::vector<int> set (pcs.begin(), pcs.end());
            auto addIf = [&] (int pc)
            {
                const int iv = pcOf (pc - rootPc);
                if (iv == 1 || iv == 6) return;                     // a b9 or b5 rubs
                if (iv == 8 && fifth) return;                       // a b6 against the fifth
                if (minor && iv == 4) return;
                if (major && iv == 3) return;
                if (std::find (set.begin(), set.end(), pcOf (pc)) == set.end()) set.push_back (pcOf (pc));
            };
            addIf (key.tonic);
            addIf (key.tonic + 7);
            if (c.root == 0) addIf (rootPc + 2);                    // the home chord's add9
            int third = -1;
            for (int iv : { 4, 3 }) if (has (iv)) { third = (rootPc + iv) % 12; break; }

            std::vector<int> picked;
            for (int n = 57; n <= 71 && picked.size() < 4; ++n)
                if (std::find (set.begin(), set.end(), pcOf (n)) != set.end() && (picked.empty() || n - picked.back() >= 2))
                    picked.push_back (n);
            // The chord must be heard: its third (when it has one) is among the strings
            if (third >= 0 && std::none_of (picked.begin(), picked.end(), [&] (int n) { return pcOf (n) == third; }))
            {
                int best = -1, bestD = 99;
                for (int n = 57; n <= 71; ++n)
                    if (pcOf (n) == third)
                        for (size_t i = 1; i < picked.size(); ++i)
                            if (std::abs (picked[i] - n) < bestD) { bestD = std::abs (picked[i] - n); best = (int) i; }
                if (best > 0)
                    for (int n = 57; n <= 71; ++n)
                        if (pcOf (n) == third && std::abs (picked[(size_t) best] - n) == bestD) { picked[(size_t) best] = n; break; }
                std::sort (picked.begin(), picked.end());
            }
            if (picked.empty()) picked.push_back (60 + pcOf (rootPc - 60));
            return picked;
        }

        // A few drum notes
        constexpr int kick = 36, snare = 38, crash = 49, hiTom = 50, midTom = 47, lowTom = 45, floorTom = 43;
    }

    std::vector<int> pickingStrings (const Theory::Chord& c, const Theory::Key& key) { return worshipPicking (c, key); }

    const juce::Identifier bandTrackId ("gpsBandTrackFor");      // 1.46: a track the band made for this player

    juce::String playerName (int p)
    {
        static const char* names[] = { "Bass", "Piano", "Organ", "Guitar", "Drums" };
        return names[juce::jlimit (0, numPlayers - 1, p)];
    }

    //==========================================================================
    //  The styles
    //==========================================================================
    const std::vector<Style>& styles()
    {
        static const std::vector<Style> s {
            { "Praise (mid tempo)", "Bright 16ths: pushing bass, piano stabs, organ bed, guitar chicks. 95-120 BPM",
              4, 4, 4, "Praise (mid tempo)", 0, {
                { "R=======R===5===", "R=-rR-5-R=-r5=A-" },
                { "C===========c===", "C==-T-c-C==-T-c=" },
                { "P===============", "P===============" },
                { "D===============", "m-U-m-U-m-U-mUU-" } } },
            { "Worship ballad", "Slow and open: long bass notes, flowing piano, warm organ, picked guitar. 60-80 BPM",
              4, 4, 4, "Gospel ballad", 1, {
                { "R===============", "R=======5===R===" },
                { "C=======c=======", "C=====c=c===c===" },
                { "P===============", "P===============" },
                { "D===============", "a-a-a-a-a-a-a-a-" } } },
            { "Gospel shout (fast)", "Fast church shout: driving octave bass, off-beat piano, guitar chicks. 130-160 BPM",
              4, 4, 4, "Gospel shout (fast)", 0, {
                { "R===R===R===5===", "R-RrO-R-R-5rO-A-" },
                { "C===c===C===c===", "C-T-c-T-C-T-c-T-" },
                { "P=======P=======", "P=======P=======" },
                { "--m---m---m---m-", "-m-m-m-m-m-m-m-m" } } },
            { "Praise shuffle", "Swinging triplet feel, like a Sunday morning praise break. 90-120 BPM",
              4, 4, 3, "Praise shuffle", 0, {
                { "R=====5=====", "R=rO=rR=r5=A" },
                { "C=====c=====", "C=-c=TC=-c=T" },
                { "P===========", "P===========" },
                { "D===========", "---D-U---D-U" } } },
            { "Makossa praise", "Cameroonian makossa: busy syncopated bass, picked guitar lines, light piano. 105-125 BPM",
              4, 4, 4, "Makossa (classic)", 0, {
                { "R==-R==-5==-R==-", "R-rR-5O-r-R-5-O-" },
                { "C===============", "--c---c---c---c-" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aaa-aaa-aaa-aa" } } },
            { "Highlife praise", "West African highlife: melodic bass, ringing guitar patterns, off-beat piano. 100-125 BPM",
              4, 4, 4, "Highlife (Ghana classic)", 0, {
                { "R===5===R===5===", "R-5-O-5-R-3-5-A-" },
                { "C=======c=======", "-c-c-c-c-c-c-c-c" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aa-aa-a-aa-aa-" } } },
            { "Afro-worship", "Modern African worship: steady pulse, warm keys, guitar picking. 70-100 BPM",
              4, 4, 4, "Afro-worship", 0, {
                { "R=======R===5===", "R==-R-5-R==-5-A-" },
                { "C=======c=======", "C===c=-cC===c=-c" },
                { "P===============", "P===============" },
                { "a---a---a---a---", "a-a-a-a-a-a-a-a-" } } },
            { "Hymn (traditional)", "Church hymn: block chords on the beat, organ, walking bass. Any tempo",
              4, 4, 4, "Hymn (soft)", 1, {
                { "R=======5=======", "R===R===5===R===" },
                { "C=======C=======", "C===C===C===C===" },
                { "P===============", "P===============" },
                { "D===============", "D===U===D===U===" } } },
            { "6/8 worship", "Rolling 6/8: two big pulses per bar, piano eighths, guitar strums. 50-75 BPM (dotted quarter)",
              6, 8, 2, "6/8 worship (driving)", 1, {
                { "R=====5=====", "R==rR=5==r5=" },
                { "C=====C=====", "C=c=c=C=c=c=" },
                { "P===========", "P===========" },
                { "D=====D=====", "D=U=U=D=U=U=" } } },
            { "12/8 slow gospel", "Old-school slow 12/8: triplet piano, deep bass, organ. 50-70 BPM",
              12, 8, 1, "12/8 slow gospel", 1, {
                { "R=====5=====", "R==R=5R==5=A" },
                { "C=====C=====", "C=cc=cC=cc=c" },
                { "P===========", "P===========" },
                { "D=====D=====", "a=aa=aa=aa=a" } } },
            // ---- The African and Cameroonian pack (Step 21) ---------------------------
            { "Bikutsi praise", "Beti bikutsi from the Centre region: fast 6/8, hammering bass, rapid guitar picking, bottle and shaker. 130-160 BPM (eighths)",
              6, 8, 2, "Bikutsi (6/8, fast)", 0, {
                { "R=====R=====", "R-RR-5R-RR-A" },
                { "C=====C=====", "C-c-c-C-c-c-" },
                { "P===========", "P===========" },
                { "a-a-a-a-a-a-", "a-aa-aa-aa-a" } } },
            { "Assiko praise", "Bassa assiko: quick and bright, bass on every beat, guitar picking, the bottle on 16ths. 120-140 BPM",
              4, 4, 4, "Assiko (Bassa, bottle)", 0, {
                { "R===R===5===R===", "R-R-5-R-R-R-5-A-" },
                { "C=======C=======", "-c-c-c-c-c-c-c-c" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aaa-aaa-aaa-aa" } } },
            { "Bend skin praise", "Bamileke bend skin: mid-fast, bouncy bass, guitar chicks on the off-beat, tambourine. 110-130 BPM",
              4, 4, 4, "Bend skin", 0, {
                { "R=======R===5===", "R--rR-5-R--rO-A-" },
                { "C=======c=======", "--c---c---c---c-" },
                { "P===============", "P===============" },
                { "D=======D=======", "-m-m-m-m-m-m-m-m" } } },
            { "Mangambeu praise", "Bangangte mangambeu: rolling shakers and bell, syncopated bass, ringing guitar. 100-120 BPM",
              4, 4, 4, "Mangambeu (Bamileke)", 0, {
                { "R=======R===5===", "R-rR-5--R-rO-5A-" },
                { "C=======c=======", "-c--c-c--c--c-c-" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aa-a-aa-aa-a-a" } } },
            { "Njang worship (12/8)", "North-West Cameroon njang: the 12/8 bell, djembe and shakers, deep bass, rolling piano. 50-70 BPM",
              12, 8, 1, "Njang (North-West, 12/8)", 1, {
                { "R=====5=====", "R==R=5R==5=A" },
                { "C=====C=====", "C=cc=cC=cc=c" },
                { "P===========", "P===========" },
                { "D=====D=====", "a=aa=aa=aa=a" } } },
            { "Nigerian praise (Igbo)", "Igbo praise: the ogene bell, congas, steady bass and highlife guitar. 120-140 BPM",
              4, 4, 4, "Nigerian praise (Igbo, ogene)", 0, {
                { "R===5===R===5===", "R-5-R-5-R-5-O-A-" },
                { "C=======c=======", "-c-c-c-c-c-c-c-c" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aa-aa-a-aa-aa-" } } },
            { "Yoruba praise (talking drum)", "Yoruba praise with talking drum and shekere, warm bass, organ. 100-120 BPM",
              4, 4, 4, "Yoruba praise (talking drum)", 0, {
                { "R=======R===5===", "R=-rR-5-R=-r5=A-" },
                { "C=======c=======", "C==-c-c-C==-c-c-" },
                { "P===============", "P===============" },
                { "a---a---a---a---", "a-a-a-a-a-a-a-a-" } } },
            { "Afrobeat praise", "Afrobeat groove: tight bass riff, chicken-scratch guitar, cowbell and shaker. 100-115 BPM",
              4, 4, 4, "Afrobeat", 0, {
                { "R=====5=R=====5=", "R--R--5-R-O--5A-" },
                { "C=======c=======", "-T--T--T-T--T--T" },
                { "P===============", "P===============" },
                { "-m-m-m-m-m-m-m-m", "m-mm-mm-m-mm-mm-" } } },
            { "Soukous praise", "Congolese soukous / ndombolo: fast, busy sebene guitar, driving bass. 125-145 BPM",
              4, 4, 4, "Soukous / Ndombolo", 0, {
                { "R===R===5===R===", "R-R-O-R-R-5-O-A-" },
                { "C=======c=======", "C-c-c-c-C-c-c-c-" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "aaaaaaaaaaaaaaaa" } } },
            { "Congolese rumba worship", "Slow rumba: clave, congas, sweet picked guitar, gentle bass. 85-105 BPM",
              4, 4, 4, "Rumba congolaise", 0, {
                { "R=====5=R=======", "R==5==R=-R=5=-A-" },
                { "C=====c=C=====c=", "C==c==C=-c=c=-c-" },
                { "P===============", "P===============" },
                { "a---a---a---a---", "a-a-aa-aa-a-aa-a" } } },
            { "African 12/8 worship", "Slow African worship in 12/8 with the bell and djembe, deep bass, soft guitar. 50-70 BPM",
              12, 8, 1, "African 12/8 worship (bell)", 1, {
                { "R=====5=====", "R==R=5R==5=A" },
                { "C=====C=====", "C=cc=cC=cc=c" },
                { "P===========", "P===========" },
                { "D=====D=====", "D=====a=aa=a" } } },
            // ---- More band styles (1.38) ---------------------------------------------
            { "Modern worship (driving 8ths)", "Today's worship anthem: steady 8th bass, ride and floor tom, big strums. 120-140 BPM",
              4, 4, 4, "Modern worship (driving 8ths)", 0, {
                { "R===R===R===R===", "R-R-R-R-R-R-R-A-" },
                { "C===============", "C===c===C===c===" },
                { "P===============", "P===============" },
                { "D=======D=======", "D-D-D-DUD-D-D-DU" } } },
            { "Worship build (toms)", "Slow worship that grows: floor-tom pulse, quarter-note piano, picked guitar. 65-80 BPM",
              4, 4, 4, "Worship build (toms)", 0, {
                { "R===============", "R=======R===5===" },
                { "c===============", "C===c===C===c===" },
                { "P===============", "P===============" },
                { "a---a---a---a---", "a-a-a-a-a-a-a-a-" } } },
            { "Neo-soul gospel", "Laid-back contemporary gospel: lazy 16ths, ghost notes, rich piano, guitar fills. 70-90 BPM",
              4, 4, 4, "Neo-soul gospel", 0, {
                { "R=====5=R=====A=", "R==-r-5=R=-rO=A-" },
                { "C=====c=====c===", "C==-T-c=-cC=-T-c" },
                { "P===============", "P===============" },
                { "----a-------a---", "-m--a-m--a--m-a-" } } },
            { "Gospel funk (fast praise)", "Choir-praise funk: tight syncopated bass, organ stabs, 16th guitar. 100-120 BPM",
              4, 4, 4, "Gospel funk", 0, {
                { "R==-R-5-R==-5-A-", "R-rR-rO-R-rR5-OA" },
                { "C=====c=C=====c=", "C-T-c-TcC-T-c-Tc" },
                { "P=======s===s===", "P===s-s-P===s-s-" },
                { "-m-m-m-m-m-m-m-m", "m-mUm-mUm-mUm-mU" } } },
            { "Reggae praise (one drop)", "Reggae gospel: the drop on beat 3, off-beat piano and guitar skank, organ bubble. 70-90 BPM",
              4, 4, 4, "Reggae one drop", 0, {
                { "R=====5=R=======", "R==-r-5=-R=-5=A-" },
                { "--c---c---c---c-", "--C---C---C---C-" },
                { "--s---s---s---s-", "-s-s-s-s-s-s-s-s" },
                { "--m---m---m---m-", "--m---m---m---m-" } } },
            { "Gospel two-step (quartet)", "Old quartet two-step: swinging triplets, walking bass, off-beat piano. 90-120 BPM",
              4, 4, 3, "Gospel two-step", 0, {
                { "R=====5=====", "R==3==5==A==" },
                { "C=====c=====", "C=-c=-C=-c=-" },
                { "P===========", "P===========" },
                { "D=====D=====", "---D-U---D-U" } } },
            { "South African praise", "Joyful South African praise: bouncing bass, off-beat hats, shaker, choir-style piano. 110-130 BPM",
              4, 4, 4, "South African praise", 0, {
                { "R===R===5===R===", "R-R-5-R-O-R-5-A-" },
                { "C===c===C===c===", "C-c-C-c-C-c-C-c-" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "a-aaa-aaa-aaa-aa" } } },
            { "Amapiano worship", "Amapiano feel: steady kick, log-drum bass line, shaker, jazzy piano. 108-115 BPM",
              4, 4, 4, "Amapiano (log drum)", 0, {
                { "R=======R=======", "R==R==R===R=R===" },
                { "C=======c=======", "C==c==C===c=C===" },
                { "P===============", "P===============" },
                { "a-------a-------", "a---a---a---a---" } } },
            { "Zouk praise", "Caribbean zouk, loved in Cameroon: rolling bass, the tibwa rhythm, sweet guitar. 85-100 BPM",
              4, 4, 4, "Zouk", 0, {
                { "R==R==5=R==R==A=", "R==R==5=R==R==A=" },
                { "C=======c=======", "C==c==c=C==c==c=" },
                { "P===============", "P===============" },
                { "a-a-a-a-a-a-a-a-", "aa-aa-a-aa-aa-a-" } } },
            // ---- 3/4 (1.38): hymns like Amazing Grace ---------------------------------
            { "Gospel waltz (3/4)", "Gentle 3/4: bass on one, piano on two and three, picked guitar. 70-110 BPM",
              3, 4, 4, "Gospel waltz (3/4)", 1, {
                { "R===========", "R=======5===" },
                { "C===========", "B===c===c===" },
                { "P===========", "P===========" },
                { "a===a===a===", "a-a-a-a-a-a-" } } },
            { "3/4 hymn", "Church hymn in 3: block chords on each beat, organ, soft brushes. Any tempo",
              3, 4, 4, "3/4 hymn (soft)", 1, {
                { "R===========", "R===R===5===" },
                { "C===========", "C===C===C===" },
                { "P===========", "P===========" },
                { "D===========", "D===U===U===" } } },
            { "3/4 worship (driving)", "A big worship song in 3: driving bass, strummed guitar, full piano. 120-150 BPM",
              3, 4, 4, "3/4 worship (driving)", 0, {
                { "R===R===R===", "R-R-R-5-R-A-" },
                { "C===c===c===", "C-c-C-c-C-c-" },
                { "P===========", "P===========" },
                { "D===D===D===", "D-DUD-DUD-DU" } } },
        };
        return s;
    }

    bool fits (const Style& s, int numerator, int denominator)
    {
        return s.numerator == numerator && s.denominator == denominator;
    }

    bool tempoRange (const Style& s, double& low, double& high)
    {
        const juce::String feel (s.feel);
        const auto at = feel.indexOfIgnoreCase ("BPM");
        if (at < 0) return false;
        auto before = feel.substring (0, at).trim();
        const auto dash = before.lastIndexOfChar ('-');
        if (dash < 0) return false;
        auto lowText = before.substring (0, dash);
        lowText = lowText.substring (lowText.lastIndexOfAnyOf (" ,.:") + 1);
        const auto highText = before.substring (dash + 1).trim();
        if (! lowText.containsOnly ("0123456789") || ! highText.containsOnly ("0123456789") || lowText.isEmpty() || highText.isEmpty()) return false;
        low = lowText.getDoubleValue();
        high = highText.getDoubleValue();
        return low > 0.0 && high >= low;
    }

    int suggestedStyle (int numerator, int denominator, double bpm)
    {
        int firstFit = -1;
        for (int i = 0; i < (int) styles().size(); ++i)
        {
            const auto& st = styles()[(size_t) i];
            if (! fits (st, numerator, denominator)) continue;
            if (firstFit < 0) firstFit = i;
            double lo = 0.0, hi = 0.0;
            if (tempoRange (st, lo, hi) && bpm >= lo && bpm <= hi) return i;
        }
        return firstFit;
    }

    bool isFullSection (const juce::String& name)
    {
        const auto n = name.toLowerCase();
        for (auto* light : { "intro", "verse", "outro", "interlude", "tag" })
            if (n.contains (light)) return false;
        return true;           // chorus, pre-chorus, bridge, vamp, and anything else
    }

    //==========================================================================
    //  Arranging
    //==========================================================================
    // 1.46: styles where the sound flows (worship, ballads, hymns, slow African worship): notes ring into the next
    bool styleConnects (const Style& style)
    {
        const juce::String n (style.name);
        if (n.containsIgnoreCase ("reggae") || n.containsIgnoreCase ("funk") || n.containsIgnoreCase ("shout")) return false;
        for (auto* w : { "worship", "ballad", "hymn", "waltz", "rumba", "6/8", "12/8", "neo-soul" })
            if (n.containsIgnoreCase (w)) return true;
        return false;
    }

    // 1.46: the sound connects. Notes are only ever made longer, never shorter:
    //  - in flowing styles each note rings until the player's next note (no gap, no sudden cut), up to a bar;
    //  - in every style, the last chord and a chord before a gap fade on for up to 2 beats instead of stopping dead;
    //  - short notes by design (guitar chicks, stabs: under 0.15 beat) stay short; the drums are left alone.
    void connectSound (std::vector<Part>& parts, const std::vector<ChordTrack::Event>& events, const Style& style)
    {
        if (events.empty()) return;
        const bool flows = styleConnects (style);
        auto chordEndAt = [&] (double beat) -> std::pair<double, double>      // (this chord's end, the next chord's start or -1)
        {
            for (size_t i = 0; i < events.size(); ++i)
            {
                const double s0 = events[i].start, e0 = s0 + events[i].length;
                if (beat >= s0 - 1.0e-6 && beat < e0 - 1.0e-6)
                    return { e0, i + 1 < events.size() ? events[i + 1].start : -1.0 };
            }
            return { beat, -1.0 };
        };
        for (auto& pt : parts)
        {
            if (pt.player == drums || pt.notes.empty()) continue;
            std::vector<double> onsets;
            for (auto& n : pt.notes) onsets.push_back (n.start);
            std::sort (onsets.begin(), onsets.end());
            for (auto& n : pt.notes)
            {
                if (n.length < 0.15) continue;
                const double end = n.start + n.length;
                const auto it = std::upper_bound (onsets.begin(), onsets.end(), n.start + 0.03);
                const double nextOnset = it != onsets.end() ? *it : -1.0;
                double newEnd = end;
                if (flows && nextOnset > 0.0)
                    newEnd = juce::jmax (newEnd, juce::jmin (nextOnset - 0.02, n.start + 4.0));
                // nothing follows soon: the chord fades on into the gap (or after the last chord)
                const auto [chordEnd, nextChord] = chordEndAt (n.start);
                const bool gapAfter = nextChord < 0.0 || nextChord > chordEnd + 0.25;
                if (gapAfter && end >= chordEnd - 0.6 && (nextOnset < 0.0 || nextOnset > chordEnd + 0.25))
                {
                    const double room = nextChord < 0.0 ? 2.0 : juce::jmin (2.0, nextChord - chordEnd - 0.02);
                    double fade = chordEnd + room;
                    if (nextOnset > 0.0) fade = juce::jmin (fade, nextOnset - 0.02);
                    newEnd = juce::jmax (newEnd, fade);
                }
                n.length = newEnd - n.start;
            }
        }
    }

    std::vector<Part> arrange (const std::vector<ChordTrack::Event>& events, const std::vector<SectionSpan>& sections,
                               const Theory::Key& key, double bpb, const Settings& settings)
    {
        std::vector<Part> parts;
        if (events.empty() || bpb <= 0.0)
            return parts;
        const auto& style = styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, settings.style)];
        const int spb = style.stepsPerBeat;
        const double stepLen = 1.0 / spb;
        const int stepsPerBar = juce::roundToInt (bpb * spb);
        const double eighth = style.denominator == 8 ? 1.0 : 0.5;       // push window: one eighth note
        const double first = events.front().start;
        const double end = events.back().start + events.back().length;
        const bool hasEnding = settings.ending && events.size() > 1;
        const double patternEnd = hasEnding ? events.back().start : end;
        constexpr double eps = 1.0e-6;

        auto chordIndexAt = [&] (double beat)
        {
            int idx = 0;
            for (int i = 0; i < (int) events.size(); ++i)
                if (events[(size_t) i].start <= beat + eps) idx = i;
            return idx;
        };
        auto nextChange = [&] (double beat)
        {
            for (auto& e : events)
                if (e.start > beat + eps) return e.start;
            return end;
        };
        auto isFull = [&] (double beat)
        {
            if (sections.empty()) return true;
            for (auto& s : sections)
                if (beat >= s.start - eps && beat < s.end - eps)
                {
                    if (s.band == 1) return false;           // you asked for soft here (1.29)
                    if (s.band == 2) return true;            // ...or full
                    return ! settings.followSections || isFullSection (s.name);
                }
            return true;
        };

        // Fill windows: the end of the bar before each new section
        const double fillLen = style.denominator == 8 ? bpb / 2.0 : 2.0;
        std::vector<std::pair<double, double>> fills;      // [start, end)
        if (settings.fills)
            for (auto& s : sections)
                if (s.start > first + fillLen - eps && s.start <= patternEnd + eps)
                    fills.push_back ({ s.start - fillLen, s.start });
        auto inFill = [&] (double beat)
        {
            for (auto& f : fills) if (beat >= f.first - eps && beat < f.second - eps) return true;
            return false;
        };

        // The step grid, aligned to bars
        const double gridStart = std::floor (first / bpb + eps) * bpb;
        const int totalSteps = (int) std::ceil ((patternEnd - gridStart) / stepLen - eps);

        for (int p = 0; p < numPlayers; ++p)
        {
            if (! settings.players[p]) continue;
            Part part;
            part.player = p;
            juce::Random rng (1000 + p * 77 + settings.style);
            auto human = [&] (Note n, bool timing)
            {
                const auto h = juce::jlimit (0.0f, 1.0f, settings.humanise);
                if (timing && h > 0.0f)
                    n.start = juce::jmax (first, n.start + (rng.nextFloat() * 2.0f - 1.0f) * 0.02 * h);
                n.velocity = juce::jlimit (20, 127, n.velocity + juce::roundToInt ((rng.nextFloat() * 2.0f - 1.0f) * 10.0f * h));
                return n;
            };

            if (p == drums)
            {
                const Grooves::Groove* groove = nullptr;
                for (auto& g : Grooves::all())
                    if (juce::String (g.name) == style.groove) groove = &g;
                if (groove != nullptr && patternEnd - gridStart > eps)
                {
                    te::MidiList list;
                    Grooves::writeTo (list, *groove, 0.0, patternEnd - gridStart, bpb, nullptr);
                    for (auto* mn : list.getNotes())
                    {
                        Note n;
                        n.pitch = mn->getNoteNumber();
                        n.start = gridStart + mn->getStartBeat().inBeats();
                        n.length = juce::jmax (0.05, mn->getLengthBeats().inBeats());
                        n.velocity = mn->getVelocity();
                        if (n.start < first - eps || n.start >= patternEnd - eps || inFill (n.start)) continue;
                        if (! isFull (n.start))
                        {
                            if (n.pitch == crash || n.pitch == 46 || (n.pitch >= 41 && n.pitch <= 50 && n.pitch != 42 && n.pitch != 44)) continue;
                            n.velocity = juce::roundToInt (n.velocity * 0.78f);
                        }
                        // A human drummer: hi-hats push and pull a little, the kick stays tight, the snare
                        // sits a touch behind the beat (more in slow styles)
                        {
                            const auto h = juce::jlimit (0.0f, 1.0f, settings.humanise);
                            const bool slow = juce::String (style.name).containsIgnoreCase ("ballad");
                            double shift = 0.0;
                            if (n.pitch == 42 || n.pitch == 44 || n.pitch == 46)       shift = (rng.nextFloat() * 2.0f - 1.0f) * 0.014;
                            else if (n.pitch == kick)                                    shift = (rng.nextFloat() * 2.0f - 1.0f) * 0.005;
                            else if (n.pitch == snare || n.pitch == 40 || n.pitch == 37) shift = (slow ? 0.028 : 0.014) + (rng.nextFloat() * 2.0f - 1.0f) * 0.006;
                            else                                                         shift = (rng.nextFloat() * 2.0f - 1.0f) * 0.010;
                            n.start = juce::jmax (first, n.start + shift * h);
                        }
                        part.notes.push_back (human (n, false));
                    }
                    // Fills: a run down the toms (African grooves: djembe slaps and a talking drum call),
                    // louder towards the end, then a crash on the new section
                    const bool african = Grooves::usesPercussion (*groove);
                    for (auto& f : fills)
                    {
                        if (african)
                        {
                            const double st = style.denominator == 8 ? 0.5 : 0.25;
                            const int count = (int) std::round ((f.second - f.first) / st);
                            for (int i = 0; i < count; ++i)
                            {
                                const bool late = i >= count - 2;
                                Note n { late ? (i == count - 1 ? 79 : 78) : (i % 3 == 2 ? 61 : 60), f.first + i * st, st, juce::jmin (124, 80 + i * 40 / juce::jmax (1, count)) };
                                part.notes.push_back (n);
                            }
                            part.notes.push_back ({ 87, f.first, 0.5, 110 });
                            if (f.second < patternEnd - eps)
                            {
                                part.notes.push_back ({ crash, f.second, 1.0, 112 });
                                part.notes.push_back ({ kick, f.second, 0.25, 110 });
                            }
                            continue;
                        }
                        const double step = style.denominator == 8 ? 0.5 : 0.25;
                        const int count = (int) std::round ((f.second - f.first) / step);
                        const int toms[] = { snare, snare, hiTom, hiTom, midTom, midTom, lowTom, floorTom };
                        for (int i = 0; i < count; ++i)
                        {
                            Note n;
                            n.pitch = toms[juce::jlimit (0, 7, i * 8 / juce::jmax (1, count))];
                            n.start = f.first + i * step;
                            n.length = step;
                            n.velocity = juce::jmin (124, 75 + i * 45 / juce::jmax (1, count));
                            part.notes.push_back (n);
                        }
                        part.notes.push_back ({ kick, f.first, 0.25, 100 });
                        if (f.second < patternEnd - eps)
                        {
                            part.notes.push_back ({ crash, f.second, 1.0, 112 });
                            part.notes.push_back ({ kick, f.second, 0.25, 110 });
                        }
                    }
                }
                if (hasEnding)
                {
                    part.notes.push_back ({ crash, patternEnd, 2.0, 118 });
                    part.notes.push_back ({ kick, patternEnd, 0.5, 118 });
                }
                parts.push_back (std::move (part));
                continue;
            }

            // ---- Pitched players --------------------------------------------
            int prevBass = 0, keysCentre = 0, organCentre = 60, arpIndex = 0, lastChord = -1;

            // Voice leading (1.18): each new chord takes the shape nearest the last one, so the hands move
            // by small steps; each player keeps to its own space (piano above, organ below it, guitar on top)
            std::vector<int> keysShape, organShape;
            int keysShapeFor = -1, organShapeFor = -1, guitarMean = 0, guitarShapeFor = -1;
            std::vector<int> guitarCurrent;
            bool arpLifted = true;
            // 1.46: without the piano, the guitar picks like a worship guitarist on his own: a bass note
            //       starts each chord, then the strings in the middle of the neck, each one left ringing
            //       until the chord changes, with the key's open strings sounding over every chord
            const bool soloPicking = p == guitar && ! settings.players[keys];
            int pickBass = 0, pickShapeFor = -1;
            std::vector<int> pickUpper;
            auto lead = [&] (const Theory::Chord& c, Theory::Voicing vt, const std::vector<int>& prev, int lo, int hi)
            {
                std::vector<int> best;
                double bestCost = 1.0e9;
                auto rhOf = [] (const std::vector<int>& v) { return std::vector<int> (v.begin() + 1, v.end()); };
                const int prevCentre = prev.size() > 1 ? Theory::rightHandCentre (prev) : (lo + hi) / 2;
                const auto prevRh = prev.size() > 1 ? rhOf (prev) : std::vector<int>();
                for (int t = prevCentre - 8; t <= prevCentre + 8; ++t)
                {
                    auto v = Theory::voice (c, key, vt, Theory::LeftHand::root, t);
                    const auto rh = rhOf (v);
                    if (rh.empty()) continue;
                    double centre = 0.0;
                    for (auto n : rh) centre += n;
                    centre /= (double) rh.size();
                    double cost = 0.0;
                    if (! prevRh.empty())
                    {
                        cost += 2.0 * std::abs (rh.back() - prevRh.back());          // the top voice is the melody of the chords
                        cost += std::abs (rh.front() - prevRh.front());
                        cost += std::abs (centre - (double) prevCentre);
                    }
                    if (centre < lo) cost += 3.0 * (lo - centre);
                    if (centre > hi) cost += 3.0 * (centre - hi);
                    if (cost < bestCost) { bestCost = cost; best = v; }
                }
                return best;
            };

            auto bassRoot = [&] (const Theory::Chord& c)
            {
                const int pc = (key.tonic + (c.bass >= 0 ? c.bass : c.root)) % 12;
                return nearestWithPc (pc, prevBass > 0 ? prevBass : 36, 28, 47);
            };

            auto notesFor = [&] (char sym, int chordIdx, double at, double& length, int& velocity) -> std::vector<int>
            {
                const auto& c = events[(size_t) chordIdx].chord;
                const bool accent = std::abs (std::fmod (at - gridStart, 1.0)) < eps;
                velocity = accent ? 96 : 86;
                switch (p)
                {
                    case bass:
                    {
                        const int root = bassRoot (c);
                        int n = root;
                        if (sym == '5') n = root + 7 <= 50 ? root + 7 : root - 5;
                        else if (sym == 'O') n = root + 12;
                        else if (sym == '3')
                        {
                            const auto pcs = upperPcs (c, key);
                            const int rp = pcOf (root);
                            n = std::find (pcs.begin(), pcs.end(), (rp + 4) % 12) != pcs.end() ? root + 4
                              : std::find (pcs.begin(), pcs.end(), (rp + 3) % 12) != pcs.end() ? root + 3 : root + 7;
                        }
                        else if (sym == 'A')
                        {
                            const auto nc = nextChange (at);
                            if (nc - at <= 1.0 + eps && nc < end - eps)
                            {
                                const auto& next = events[(size_t) chordIndexAt (nc)].chord;
                                const int pc = (key.tonic + (next.bass >= 0 ? next.bass : next.root)) % 12;
                                const int target = nearestWithPc (pc, root, 28, 47);
                                n = target == root ? root + 7 : (target > root ? target - 1 : target + 1);
                            }
                            else n = root + 7 <= 50 ? root + 7 : root - 5;
                        }
                        if (sym == 'r') velocity = 68;
                        if (sym != 'O' && sym != 'A' && sym != '5' && sym != '3') prevBass = n;
                        return { n };
                    }
                    case keys:
                    {
                        if (chordIdx != keysShapeFor)
                        {
                            keysShape = lead (c, Theory::Voicing::gospel, keysShape, 63, 74);
                            keysShapeFor = chordIdx;
                            keysCentre = Theory::rightHandCentre (keysShape);
                        }
                        auto v = keysShape;
                        if (sym == 'c') velocity = 70;
                        if (sym == 'T') return std::vector<int> (v.begin() + 1, v.end());
                        if (sym == 'B') return { v.front() };
                        return v;
                    }
                    case organ:
                    {
                        // A pad just under the piano's right hand: warm, out of its way
                        if (chordIdx != organShapeFor)
                        {
                            organShape = lead (c, Theory::Voicing::close, organShape, 55, 62);
                            organShapeFor = chordIdx;
                            organCentre = Theory::rightHandCentre (organShape);
                        }
                        std::vector<int> rh (organShape.begin() + 1, organShape.end());
                        velocity = 90;
                        if (sym == 's') length = juce::jmin (length, stepLen);
                        return rh;
                    }
                    default:      // guitar
                    {
                        // The same chord shape in the octave nearest the last one (no jumping around the neck)
                        if (chordIdx != guitarShapeFor)
                        {
                            auto sh = guitarShape (c, key);
                            auto meanOf = [] (const std::vector<int>& v) { int t = 0; for (auto x : v) t += x; return v.empty() ? 0 : t / (int) v.size(); };
                            if (guitarMean > 0)
                            {
                                int bestShift = 0, bestD = 1 << 20;
                                for (int shift : { -12, 0, 12 })
                                {
                                    const int lowN = sh.front() + shift, highN = sh.back() + shift;
                                    if (lowN < 52 || highN > 88) continue;
                                    const int d = std::abs (meanOf (sh) + shift - guitarMean);
                                    if (d < bestD) { bestD = d; bestShift = shift; }
                                }
                                for (auto& x : sh) x += bestShift;
                            }
                            guitarCurrent = sh;
                            guitarMean = meanOf (sh);
                            guitarShapeFor = chordIdx;
                        }
                        auto shape = guitarCurrent;
                        if (sym == 'U') { velocity = 74; return std::vector<int> (shape.end() - std::min<long> (3, (long) shape.size()), shape.end()); }
                        if (sym == 'm')
                        {
                            velocity = 62;
                            length = juce::jmin (length, 0.08);
                            return std::vector<int> (shape.end() - std::min<long> (3, (long) shape.size()), shape.end());
                        }
                        if (sym == 'a' && soloPicking)
                        {
                            if (chordIdx != pickShapeFor)
                            {
                                pickShapeFor = chordIdx;
                                pickUpper = worshipPicking (c, key);
                                const int bassPc = (key.tonic + (c.bass >= 0 ? c.bass : c.root)) % 12;
                                int best = 0, bestD = 1 << 20;
                                for (int n = 40; n <= 52; ++n)          // low E string up to E3
                                    if (pcOf (n) == bassPc)
                                    {
                                        const int d = pickBass > 0 ? std::abs (n - pickBass) : std::abs (n - 46);
                                        if (d < bestD) { bestD = d; best = n; }
                                    }
                                pickBass = best;
                            }
                            // Ring on until the chord changes (as a guitarist lets the strings sound)
                            length = juce::jmax (length, juce::jmin (nextChange (at) - at, 4.0));
                            const double chordStart = events[(size_t) chordIdx].start;
                            const int e = juce::jmax (0, juce::roundToInt ((at - chordStart) / eighth));
                            if (e % 8 == 0) { velocity = accent ? 86 : 80; return { pickBass }; }
                            static const int order[] = { 0, 1, 2, 3, 2, 1, 2 };
                            const int u = order[(e % 8 - 1 + 7) % 7] % (int) std::max<size_t> (1, pickUpper.size());
                            velocity = accent ? 76 : 68;
                            return { pickUpper[(size_t) u] };
                        }
                        if (sym == 'a')
                        {
                            std::vector<int> top (shape.end() - std::min<long> (4, (long) shape.size()), shape.end());
                            int sum = 0;
                            for (auto t : top) sum += t;
                            // Picked notes sit above the piano (around the top of the treble staff); the octave is only
                            // changed when it must, so the line does not hop up and down between chords
                            const int meanTop = top.empty() ? 72 : sum / (int) top.size();
                            if (meanTop + (arpLifted ? 12 : 0) < 66) arpLifted = true;
                            else if (meanTop + (arpLifted ? 12 : 0) > 82) arpLifted = false;
                            if (arpLifted) for (auto& t : top) t += 12;
                            static const int order[] = { 0, 2, 1, 3, 2, 1 };
                            const int pick = order[arpIndex++ % 6] % (int) std::max<size_t> (1, top.size());
                            velocity = accent ? 88 : 76;
                            return { top[(size_t) pick] };
                        }
                        return shape;
                    }
                }
            };

            for (int s = 0; s < totalSteps; ++s)
            {
                const double at = gridStart + s * stepLen;
                if (at < first - eps || at >= patternEnd - eps) continue;
                const int inBar = s % stepsPerBar;
                const char* pattern = style.patterns[p][isFull (at) || soloPicking ? 1 : 0];      // 1.46: the guitar alone always picks
                const int plen = (int) std::strlen (pattern);
                const char sym = pattern[inBar % juce::jmax (1, plen)];
                if (sym == '-' || sym == '=') continue;
                if (inFill (at) && (p == bass || p == keys || p == guitar)) continue;

                // How long: over the following '=' steps (within the bar)
                int hold = 1;
                while (inBar + hold < plen && pattern[inBar + hold] == '=') ++hold;
                double length = hold * stepLen;

                // Which chord: a note struck just before a chord change and held into it takes the new chord (a push)
                int ci = chordIndexAt (at);
                const auto change = nextChange (at);
                double stop = change;
                if (change - at <= eighth + eps && at + length > change + eps && change < patternEnd - eps)
                {
                    ci = chordIndexAt (change);
                    stop = nextChange (change);
                }
                length = juce::jmin (length, stop - at, patternEnd - at);
                if (length <= eps) continue;

                int velocity = 90;
                const auto pitches = notesFor (sym, ci, at, length, velocity);
                if (! isFull (at)) velocity = juce::roundToInt (velocity * 0.85f);
                lastChord = ci;

                for (size_t k = 0; k < pitches.size(); ++k)
                {
                    Note n;
                    n.pitch = pitches[k];
                    // Strums: one string after the other (down: low to high, up: high to low)
                    const double strum = p == guitar && pitches.size() > 1 ? 0.012 * (double) (sym == 'U' ? pitches.size() - 1 - k : k) : 0.0;
                    n.start = at + strum;
                    n.length = juce::jmax (0.05, length - 0.04 - strum);
                    n.velocity = velocity;
                    part.notes.push_back (human (n, k == 0));
                    if (k > 0) part.notes.back().start = part.notes[part.notes.size() - 1 - k].start + strum;
                }
            }

            // Bass and organ always play a new chord, even when their rhythm rests there
            if (p == bass || p == organ)
                for (size_t i = 1; i < events.size(); ++i)
                {
                    const double c = events[i].start;
                    if (c >= patternEnd - eps || inFill (c - 0.01)) continue;
                    bool struck = false;
                    for (auto& n : part.notes)
                        if (n.start > c - eighth - 0.03 && n.start < c + 0.03) { struck = true; break; }
                    if (struck) continue;
                    double nextStart = juce::jmin (nextChange (c), patternEnd);
                    for (auto& n : part.notes) if (n.start > c + eps) nextStart = juce::jmin (nextStart, n.start);
                    for (auto& n : part.notes)          // what was still sounding stops here
                        if (n.start < c && n.start + n.length > c) n.length = c - n.start - 0.02;
                    double len = (p == bass ? juce::jmin (1.0, nextStart - c) : nextStart - c) - 0.04;
                    int vel = 90;
                    const auto pitches = notesFor (p == bass ? 'R' : 'P', (int) i, c, len, vel);
                    for (auto pitch : pitches)
                        part.notes.push_back ({ pitch, c, juce::jmax (0.1, len), vel });
                }

            // Fills: bass walks up to the new chord; piano plays a gospel run up to it
            for (auto& f : fills)
            {
                const auto& next = events[(size_t) chordIndexAt (f.second)].chord;
                if (p == bass)
                {
                    const int pc = (key.tonic + (next.bass >= 0 ? next.bass : next.root)) % 12;
                    const int target = nearestWithPc (pc, prevBass > 0 ? prevBass : 36, 31, 47);
                    const int count = (int) std::round ((f.second - f.first) / eighth);
                    for (int i = 0; i < count; ++i)
                    {
                        const auto stepLenF = (f.second - f.first) / count;
                        Note n { scaleStep (target, -(count - i), key), f.first + i * stepLenF, stepLenF - 0.04, 84 + i * 6 };
                        part.notes.push_back (human (n, true));
                    }
                }
                else if (p == keys)
                {
                    // Pentatonic run (major or minor) rising to the top note of the next chord
                    const auto v = Theory::voice (next, key, Theory::Voicing::gospel, Theory::LeftHand::root, keysCentre);
                    const int top = v.back();
                    const int penta[] = { 0, 2, 4, 7, 9 }, mpenta[] = { 0, 3, 5, 7, 10 };
                    std::vector<int> scale;
                    for (int n = top - 14; n < top; ++n)
                    {
                        const int rel = pcOf (n - key.tonic);
                        for (int k = 0; k < 5; ++k)
                            if ((key.minor ? mpenta[k] : penta[k]) == rel) scale.push_back (n);
                    }
                    const double step = style.denominator == 8 ? 0.5 : 0.25;
                    const int count = (int) std::round ((f.second - f.first) / step);
                    for (int i = 0; i < count && ! scale.empty(); ++i)
                    {
                        const int idx = juce::jmax (0, (int) scale.size() - count + i);
                        Note n { scale[(size_t) juce::jmin (idx, (int) scale.size() - 1)], f.first + i * step, step * 0.9, 70 + i * 30 / juce::jmax (1, count) };
                        part.notes.push_back (human (n, false));
                    }
                }
            }

            // The ending: everyone on the last chord, held
            if (hasEnding)
            {
                const auto& last = events.back();
                double len = last.length - 0.05;
                int vel = 100;
                const char sym = p == bass ? 'R' : p == keys ? 'C' : p == organ ? 'P' : 'D';
                const auto pitches = notesFor (sym, (int) events.size() - 1, last.start, len, vel);
                for (size_t k = 0; k < pitches.size(); ++k)
                    part.notes.push_back ({ pitches[k], last.start + (p == guitar ? 0.015 * (double) k : 0.0), len, 105 });
            }

            std::sort (part.notes.begin(), part.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
            parts.push_back (std::move (part));
        }

        //======================================================================
        //  A livelier band (Step 34)
        //======================================================================
        auto partFor = [&] (int player) -> Part*
        {
            for (auto& pt : parts) if (pt.player == player) return &pt;
            return nullptr;
        };
        auto sortAll = [&]
        {
            for (auto& pt : parts)
                std::sort (pt.notes.begin(), pt.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        };
        juce::Random liveRng (4321 + settings.style);
        auto human = [&] (Note n, bool timing)
        {
            const auto h = juce::jlimit (0.0f, 1.0f, settings.humanise);
            if (timing && h > 0.0f)
                n.start = juce::jmax (first, n.start + (liveRng.nextFloat() * 2.0f - 1.0f) * 0.02 * h);
            n.velocity = juce::jlimit (20, 127, n.velocity + juce::roundToInt ((liveRng.nextFloat() * 2.0f - 1.0f) * 10.0f * h));
            return n;
        };
        const double phrase = 4.0 * bpb;
        const bool africanGroove = [&]
        {
            for (auto& g : Grooves::all())
                if (juce::String (g.name) == style.groove) return Grooves::usesPercussion (g);
            return false;
        }();

        // 1. The song grows: a sparer first verse, a lifted last chorus, a build into each new section
        if (settings.growth && ! sections.empty())
        {
            const SectionSpan* firstVerse = nullptr;
            const SectionSpan* lastChorus = nullptr;
            int verses = 0, choruses = 0;
            for (auto& sct : sections)
            {
                const auto n = sct.name.toLowerCase();
                if (n.contains ("verse")) { ++verses; if (firstVerse == nullptr || sct.start < firstVerse->start) firstVerse = &sct; }
                if (n.contains ("chorus") && ! n.contains ("pre")) { ++choruses; if (lastChorus == nullptr || sct.start > lastChorus->start) lastChorus = &sct; }
            }
            auto inside = [&] (const SectionSpan* sct, double beat) { return sct != nullptr && beat >= sct->start - eps && beat < sct->end - eps; };

            if (verses >= 2)
            {
                // The first verse: just the rhythm section, a little softer (the guitar and organ come in later)
                for (auto& pt : parts)
                {
                    if (pt.player == guitar || pt.player == organ)
                        pt.notes.erase (std::remove_if (pt.notes.begin(), pt.notes.end(), [&] (const Note& n) { return inside (firstVerse, n.start) && ! inFill (n.start); }),
                                        pt.notes.end());
                    else
                        for (auto& n : pt.notes)
                            if (inside (firstVerse, n.start) && ! inFill (n.start)) n.velocity = juce::roundToInt (n.velocity * 0.9f);
                }
            }
            if (choruses >= 2)
            {
                // The last chorus lifts: louder, the piano's top note doubled an octave up, a crash every 4 bars
                for (auto& pt : parts)
                {
                    std::vector<Note> extra;
                    for (auto& n : pt.notes)
                    {
                        if (! inside (lastChorus, n.start)) continue;
                        n.velocity = juce::jmin (127, n.velocity + 8);
                        if (pt.player == keys && n.pitch >= 60)
                        {
                            bool top = true;
                            for (auto& o : pt.notes)
                                if (&o != &n && std::abs (o.start - n.start) < 0.01 && o.pitch > n.pitch) { top = false; break; }
                            int stacked = 0;
                            for (auto& o : pt.notes) if (std::abs (o.start - n.start) < 0.01) ++stacked;
                            if (top && stacked >= 3 && n.pitch + 12 <= 96)
                                extra.push_back ({ n.pitch + 12, n.start, n.length, juce::jmax (40, n.velocity - 14) });
                        }
                    }
                    pt.notes.insert (pt.notes.end(), extra.begin(), extra.end());
                    if (pt.player == drums && lastChorus != nullptr)
                        for (double b = lastChorus->start + phrase; b < juce::jmin (lastChorus->end, patternEnd) - eps; b += phrase)
                        {
                            bool has = false;
                            for (auto& n : pt.notes) if (n.pitch == crash && std::abs (n.start - b) < 0.05) has = true;
                            if (! has) { pt.notes.push_back ({ crash, b, 1.0, 104 }); pt.notes.push_back ({ kick, b, 0.25, 104 }); }
                        }
                }
            }
            // A build in the last bar before each new section: everyone a little louder towards it
            for (auto& sct : sections)
                if (sct.start > first + bpb - eps && sct.start <= patternEnd + eps)
                    for (auto& pt : parts)
                        for (auto& n : pt.notes)
                            if (n.start >= sct.start - bpb - eps && n.start < sct.start - eps)
                                n.velocity = juce::jmin (127, n.velocity + juce::roundToInt (8.0 * (n.start - (sct.start - bpb)) / bpb));
        }

        // 2. Drum variation: a crash on each new section, an open hi-hat at the end of each phrase, ghost notes
        if (settings.drumVariation)
            if (auto* dr = partFor (drums))
            {
                auto hasNear = [&] (int pitch, double at, double within)
                {
                    for (auto& n : dr->notes) if (n.pitch == pitch && std::abs (n.start - at) < within) return true;
                    return false;
                };
                for (auto& sct : sections)
                    if (sct.start > first + eps && sct.start < patternEnd - eps && ! hasNear (crash, sct.start, 0.05))
                    {
                        dr->notes.push_back ({ crash, sct.start, 1.0, 106 });
                        if (! hasNear (kick, sct.start, 0.05)) dr->notes.push_back ({ kick, sct.start, 0.25, 104 });
                    }
                if (! africanGroove)
                {
                    // Phrase ends: the last off-beat of every 4th bar opens the hi-hat
                    std::vector<double> phraseStarts { gridStart };
                    for (auto& sct : sections) phraseStarts.push_back (sct.start);
                    for (auto ps : phraseStarts)
                        for (double b = ps + phrase; b < patternEnd - eps; b += phrase)
                        {
                            const double at = b - eighth;
                            if (inFill (at) || at < first) continue;
                            bool opened = false;
                            for (auto& n : dr->notes)
                                if (n.pitch == 42 && std::abs (n.start - at) < 0.03) { n.pitch = 46; n.velocity = juce::jmax (n.velocity, 84); opened = true; }
                            if (! opened && ! hasNear (46, at, 0.03))
                                dr->notes.push_back ({ 46, at, eighth, 84 });
                        }
                    // Ghost notes on the snare in full sections (straight 4/4 styles only)
                    if (style.denominator == 4 && spb >= 4)
                        for (double bar = gridStart; bar < patternEnd - eps; bar += bpb)
                            for (double off : { 1.75, 2.25, 3.75 })
                            {
                                const double at = bar + off;
                                if (at >= patternEnd - eps || at < first || inFill (at) || ! isFull (at) || off >= bpb) continue;
                                if (liveRng.nextFloat() < 0.45f && ! hasNear (snare, at, 0.1))
                                    dr->notes.push_back ({ snare, at, 0.1, 30 + liveRng.nextInt (8) });
                            }
                }
            }

        // 3. Answering the singer: the keys, guitar or bass fill the singer's rests, taking turns
        if (settings.answer)
        {
            const auto windows = answerWindows (settings.singing, sections, first, patternEnd, bpb);
            std::vector<int> answerers;
            for (int who : { keys, guitar, keys, bass })
                if (settings.players[who] && partFor (who) != nullptr) answerers.push_back (who);
            int turn = 0;
            const int penta[] = { 0, 2, 4, 7, 9 }, mpenta[] = { 0, 3, 5, 7, 10 };
            auto pentaNotes = [&] (int lo, int hi)
            {
                std::vector<int> out;
                for (int n = lo; n <= hi; ++n)
                {
                    const int rel = pcOf (n - key.tonic);
                    for (int k = 0; k < 5; ++k) if ((key.minor ? mpenta[k] : penta[k]) == rel) out.push_back (n);
                }
                return out;
            };
            for (auto [ws, we] : windows)
            {
                if (answerers.empty()) break;
                if (ws < first || we > patternEnd + eps || inFill (ws) || inFill (we - 0.01)) continue;
                const int who = answerers[(size_t) (turn++ % (int) answerers.size())];
                auto* pt = partFor (who);
                if (pt == nullptr) continue;
                // The player makes room: what it was going to play here gives way to the answer
                pt->notes.erase (std::remove_if (pt->notes.begin(), pt->notes.end(), [&] (const Note& n) { return n.start >= ws - eps && n.start < we - eps; }),
                                 pt->notes.end());
                for (auto& n : pt->notes)
                    if (n.start < ws && n.start + n.length > ws) n.length = juce::jmax (0.05, ws - n.start - 0.02);

                const auto& here = events[(size_t) chordIndexAt (ws)].chord;
                const auto& landing = events[(size_t) chordIndexAt (juce::jmin (we, patternEnd - eps))].chord;
                const auto tones = upperPcs (landing, key);
                auto isTone = [&] (int n) { return std::find (tones.begin(), tones.end(), pcOf (n)) != tones.end(); };
                const bool upwards = (turn % 2) == 0;
                const double len = we - ws;

                if (who == keys || who == guitar)
                {
                    // The answer stays near where the player's hands already are (no sudden leap to the top
                    // of the keyboard); in a ballad it is short and unhurried
                    const bool slowStyle = juce::String (style.name).containsIgnoreCase ("ballad");
                    int handTop = 0;
                    for (auto& n : pt->notes)
                        if (n.start < ws && n.start > ws - 4.0 * bpb) handTop = juce::jmax (handTop, n.pitch);
                    if (handTop == 0) handTop = who == keys ? 72 : 76;
                    const double step = who == keys ? (style.denominator == 8 ? eighth / 2.0 : (slowStyle ? 0.5 : 0.25)) : eighth;
                    const int count = juce::jlimit (2, who == keys ? (slowStyle ? 4 : 7) : 4, (int) std::floor (len / step + eps));
                    auto scale = pentaNotes (handTop - 7, handTop + 7);
                    if (scale.size() < 3) continue;
                    // End on a note of the chord, near the middle of the range
                    int endIdx = (int) scale.size() / 2;
                    for (int i = 0; i < (int) scale.size(); ++i)
                        if (isTone (scale[(size_t) i]) && std::abs (i - (int) scale.size() / 2) < std::abs (endIdx - (int) scale.size() / 2)) endIdx = i;
                    if (! isTone (scale[(size_t) endIdx]))
                        for (int i = 0; i < (int) scale.size(); ++i) if (isTone (scale[(size_t) i])) { endIdx = i; break; }
                    for (int i = 0; i < count; ++i)
                    {
                        const int idx = juce::jlimit (0, (int) scale.size() - 1, upwards ? endIdx - (count - 1 - i) : endIdx + (count - 1 - i));
                        const bool last = i == count - 1;
                        Note n { scale[(size_t) idx], ws + i * step, last ? juce::jmin (0.9, we - (ws + i * step) - 0.02) : step * 0.85,
                                 (who == keys ? 70 : 74) + i * 16 / juce::jmax (1, count) };
                        if (n.length > 0.04) pt->notes.push_back (human (n, false));
                    }
                }
                else if (who == bass)
                {
                    // A walk from this chord's root towards the next chord
                    const int from = nearestWithPc ((key.tonic + (here.bass >= 0 ? here.bass : here.root)) % 12, 38, 31, 47);
                    const int to = nearestWithPc ((key.tonic + (landing.bass >= 0 ? landing.bass : landing.root)) % 12, from, 31, 50);
                    const double step = len >= 2.0 - eps ? 1.0 : eighth;
                    const int count = juce::jlimit (2, 4, (int) std::floor (len / step + eps));
                    const int dir = to >= from ? 1 : -1;
                    for (int i = 0; i < count; ++i)
                    {
                        Note n { scaleStep (from, dir * i, key), ws + i * step, step * 0.9, 84 + i * 4 };
                        pt->notes.push_back (human (n, true));
                    }
                }
            }
        }
        sortAll();

        //======================================================================
        //  Your control (1.6): how much each player plays, and who plays where
        //======================================================================
        bool anySimple = false, anyLevel = false;
        for (int p = 0; p < numPlayers; ++p)
        {
            anySimple = anySimple || (settings.players[p] && settings.level[p] == Settings::simple);
            anyLevel = anyLevel || (settings.players[p] && settings.level[p] != Settings::normal);
        }
        if (anySimple && (settings.fills || settings.answer || settings.growth || settings.drumVariation))
        {
            // A simple player has no runs, fills or answers: take its part from a plain band
            auto plain = settings;
            plain.justMyChords();
            plain.ending = settings.ending;
            plain.followSections = settings.followSections;
            plain.sectionPlayers.clear();
            for (int p = 0; p < numPlayers; ++p) { plain.level[p] = Settings::normal; plain.players[p] = settings.players[p] && settings.level[p] == Settings::simple; }
            auto plainSections = sections;              // the section strengths are applied once, below
            for (auto& x : plainSections) x.band = 0;
            auto plainParts = arrange (events, plainSections, key, bpb, plain);
            for (auto& pp : plainParts)
                for (auto& pt : parts)
                    if (pt.player == pp.player) pt.notes = std::move (pp.notes);
        }
        if (anyLevel)
            for (int p = 0; p < numPlayers; ++p)
                if (settings.players[p] && settings.level[p] != Settings::normal)
                    applyLevel (parts, events, key, p, settings.level[p], bpb);
        connectSound (parts, events, style);
        if (! settings.sectionPlayers.empty())
            applySections (parts, sections, settings.sectionPlayers);
        applyBandStrength (parts, sections);
        return parts;
    }

    // 1.29: soft sections a little quieter, full ones a little stronger; where the band stops, it rests
    void applyBandStrength (std::vector<Part>& parts, const std::vector<SectionSpan>& sections)
    {
        constexpr double e = 1.0e-6;
        for (auto& sct : sections)
        {
            if (sct.band == 0) continue;
            for (auto& pt : parts)
            {
                if (sct.band == 3)
                {
                    pt.notes.erase (std::remove_if (pt.notes.begin(), pt.notes.end(),
                                                    [&] (const Note& n) { return n.start >= sct.start - e && n.start < sct.end - e; }), pt.notes.end());
                    for (auto& n : pt.notes)            // a note held into the rest stops where it starts
                        if (n.start < sct.start && n.start + n.length > sct.start + e) n.length = sct.start - n.start;
                    continue;
                }
                for (auto& n : pt.notes)
                    if (n.start >= sct.start - e && n.start < sct.end - e)
                        n.velocity = juce::jlimit (20, 127, sct.band == 1 ? juce::roundToInt (n.velocity * 0.82f) : n.velocity + 8);
            }
        }
    }

    //==========================================================================
    //  Simple and busy players (1.6)
    //==========================================================================
    void applyLevel (std::vector<Part>& parts, const std::vector<ChordTrack::Event>& events, const Theory::Key& key, int player, int level, double bpb)
    {
        Part* pt = nullptr;
        for (auto& x : parts) if (x.player == player) pt = &x;
        if (pt == nullptr || events.empty() || level == Settings::normal || bpb <= 0.0)
            return;
        auto& notes = pt->notes;
        std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        const double end = events.back().start + events.back().length;
        const double lastChord = events.back().start;
        const bool compound = std::abs (bpb - 6.0) < 0.01 || std::abs (bpb - 12.0) < 0.01 || std::abs (bpb - 9.0) < 0.01;

        // Notes struck together (a chord, a strum) form one group
        struct Group { double time; std::vector<size_t> idx; };
        auto groupsOf = [&]
        {
            std::vector<Group> gs;
            for (size_t i = 0; i < notes.size(); ++i)
            {
                if (! gs.empty() && notes[i].start - gs.back().time < 0.09) gs.back().idx.push_back (i);
                else gs.push_back ({ notes[i].start, { i } });
            }
            return gs;
        };

        if (player == drums)
        {
            if (level == Settings::simple)
            {
                // Only the groove: no ghost notes, toms or open hi-hats, one crash at most per 8 bars
                std::vector<Note> kept;
                double lastCrash = -1.0e9;
                for (auto n : notes)
                {
                    const int k = n.pitch;
                    if (k == 41 || k == 43 || k == 45 || k == 47 || k == 48 || k == 50) continue;     // toms
                    if ((k == 38 || k == 40 || k == 37) && n.velocity < 50) continue;                   // ghost snares
                    if (k == 46) n.pitch = 42;                                                            // open hat -> closed
                    if (k == 49 || k == 57 || k == 52 || k == 55)
                    {
                        if (n.start - lastCrash < 8.0 * bpb - 0.01) continue;
                        lastCrash = n.start;
                    }
                    kept.push_back (n);
                }
                notes = std::move (kept);
            }
            else
            {
                // Busier hi-hat: a hat between two hats that are an eighth or a quarter apart
                std::vector<Note> hats;
                for (auto& n : notes) if (n.pitch == 42 || n.pitch == 44) hats.push_back (n);
                for (size_t i = 0; i + 1 < hats.size(); ++i)
                {
                    const double gap = hats[i + 1].start - hats[i].start;
                    if (gap > 0.45 && gap < 1.05 && hats[i].start < lastChord - 0.01)
                        notes.push_back ({ 42, hats[i].start + gap / 2.0, juce::jmin (0.2, gap / 2.0), juce::jlimit (30, 100, hats[i].velocity - 22) });
                }
                // Soft ghost notes on the snare just before each backbeat
                std::vector<Note> ghosts;
                for (auto& n : notes)
                {
                    if ((n.pitch != 38 && n.pitch != 40) || n.velocity < 60 || n.start >= lastChord - 0.01) continue;
                    const double at = n.start - (compound ? 1.0 : 0.25);
                    bool taken = false;
                    for (auto& m : notes) taken = taken || ((m.pitch == 38 || m.pitch == 40 || m.pitch == 37) && std::abs (m.start - at) < 0.1);
                    if (! taken && at > 0.0) ghosts.push_back ({ 38, at, 0.1, 34 });
                }
                notes.insert (notes.end(), ghosts.begin(), ghosts.end());
            }
        }
        else if (level == Settings::simple)
        {
            // Hold the chords: struck on each chord change and (keys, bass, guitar) on the middle of the bar
            const double half = (std::abs (bpb - 4.0) < 0.01 || compound) ? bpb / 2.0 : bpb;
            std::vector<std::pair<double, bool>> anchors;          // time, is a chord change
            for (size_t e = 0; e < events.size(); ++e)
            {
                const auto& ev = events[e];
                anchors.push_back ({ ev.start, true });
                if (player == organ || e + 1 == events.size()) continue;
                for (double t = (std::floor (ev.start / half + 1.0e-6) + 1.0) * half; t < ev.start + ev.length - 0.25; t += half)
                    anchors.push_back ({ t, false });
            }
            const auto gs = groupsOf();
            // The notes that belong to the chord at a time (with the gospel colours the players add)
            auto chordPcs = [&] (double at)
            {
                int ci = 0;
                for (size_t e = 0; e < events.size(); ++e) if (events[e].start <= at + 1.0e-6) ci = (int) e;
                auto u = events[(size_t) ci].chord;
                auto pcs = Theory::chordPitchClasses (u, key);
                for (auto v : Theory::voice (u, key, Theory::Voicing::gospel, Theory::LeftHand::root, 0)) pcs.push_back (v % 12);
                if (u.bass >= 0) pcs.push_back ((key.tonic + u.bass) % 12);
                return pcs;
            };
            std::vector<Note> out;
            for (size_t a = 0; a < anchors.size(); ++a)
            {
                const double at = anchors[a].first;
                const double next = a + 1 < anchors.size() ? anchors[a + 1].first : end;
                // What is struck on the beat; else a push just before it (a chord played early)
                const Group* best = nullptr;
                for (auto& g : gs)
                    if (g.time > at - 0.06 && g.time < at + 0.12 && (best == nullptr || std::abs (g.time - at) < std::abs (best->time - at)))
                        best = &g;
                if (best == nullptr)
                    for (auto& g : gs)
                        if (g.time > at - 0.55 && g.time <= at - 0.06 && (best == nullptr || g.time > best->time))
                            best = &g;
                if (best == nullptr)
                {
                    // Nothing struck here: let the last chord ring on instead
                    if (! out.empty() && ! anchors[a].second)
                        for (auto& n : out) if (n.start >= out.back().start - 0.001) n.length = juce::jmax (n.length, next - n.start - 0.05);
                    continue;
                }
                const auto pcs = chordPcs (at + 0.01);
                std::vector<int> pitches;
                int vel = 0;
                for (auto i : best->idx)
                {
                    vel = juce::jmax (vel, notes[i].velocity);
                    if (std::find (pcs.begin(), pcs.end(), ((notes[i].pitch % 12) + 12) % 12) != pcs.end()) pitches.push_back (notes[i].pitch);
                }
                if (pitches.empty()) continue;
                std::sort (pitches.begin(), pitches.end());
                pitches.erase (std::unique (pitches.begin(), pitches.end()), pitches.end());
                if (player == bass) pitches.resize (1);                 // one note: the lowest
                const double len = juce::jmax (0.2, next - at - 0.05);
                for (auto p : pitches)
                    out.push_back ({ p, at, len, anchors[a].second ? vel : juce::jmax (30, vel - 10) });
            }
            notes = std::move (out);
        }
        else if (player != organ)
        {
            // Busy: the bass bounces between root and octave, the piano and guitar play on every eighth
            const double sub = compound ? 1.0 : 0.5;
            std::vector<Note> out;
            if (player == bass)
            {
                for (auto& n : notes)
                {
                    if (n.length < 2.0 * sub - 0.01 || n.start >= lastChord - 0.01) { out.push_back (n); continue; }
                    const int steps = (int) std::floor (n.length / sub + 1.0e-6);
                    const int up = n.pitch + 12 <= 64 ? n.pitch + 12 : n.pitch - 12;
                    for (int i = 0; i < steps; ++i)
                        out.push_back ({ (i % 2) == 0 ? n.pitch : up, n.start + i * sub, sub * 0.8, juce::jlimit (30, 127, n.velocity - ((i % 2) ? 14 : 0)) });
                }
                // Where the bass rests for an eighth or more, an octave "pop" of the last note
                std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
                std::vector<Note> pops;
                for (size_t i = 0; i + 1 < out.size(); ++i)
                {
                    const double free = out[i + 1].start - (out[i].start + out[i].length);
                    if (free < sub - 0.01 || out[i].start >= lastChord - 0.01) continue;
                    const double at = out[i + 1].start - sub;
                    if (at < out[i].start + out[i].length - 0.01) continue;
                    const int p = out[i].pitch + 12 <= 64 ? out[i].pitch + 12 : out[i].pitch - 12;
                    pops.push_back ({ p, at, sub * 0.7, juce::jlimit (30, 127, out[i].velocity - 14) });
                }
                out.insert (out.end(), pops.begin(), pops.end());

                // A quick pickup (the octave above, a sixteenth early) into each new chord
                std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
                const double pick = compound ? 0.5 : 0.25;
                std::vector<Note> pickups;
                for (size_t e = 1; e < events.size(); ++e)
                {
                    const double at = events[e].start - pick;
                    const Note* target = nullptr;
                    for (auto& n : out) if (n.start >= events[e].start - 0.06) { target = &n; break; }
                    if (target == nullptr) continue;
                    bool taken = false;
                    for (auto& n : out) taken = taken || std::abs (n.start - at) < pick * 0.5;
                    if (taken) continue;
                    for (auto& n : out) if (n.start < at && n.start + n.length > at - 0.02) n.length = juce::jmax (0.05, at - n.start - 0.02);
                    pickups.push_back ({ target->pitch + 12 <= 64 ? target->pitch + 12 : target->pitch, at, pick * 0.8, juce::jlimit (30, 127, target->velocity - 16) });
                }
                out.insert (out.end(), pickups.begin(), pickups.end());
            }
            else
            {
                const auto gs = groupsOf();
                std::vector<bool> used (notes.size(), false);
                for (auto& g : gs)
                {
                    double len = 0.0;
                    for (auto i : g.idx) len = juce::jmax (len, notes[i].length);
                    if (len < 2.0 * sub - 0.01 || g.time >= lastChord - 0.01) continue;
                    const int steps = (int) std::floor (len / sub + 1.0e-6);
                    for (auto i : g.idx)
                    {
                        used[i] = true;
                        for (int k = 0; k < steps; ++k)
                        {
                            const auto& n = notes[i];
                            const double l = k + 1 == steps ? len - k * sub - 0.05 : sub * 0.8;
                            out.push_back ({ n.pitch, n.start + k * sub, juce::jmax (0.1, l),
                                             juce::jlimit (30, 127, k == 0 ? n.velocity : n.velocity - ((k % 2) ? 18 : 8)) });
                        }
                    }
                }
                for (size_t i = 0; i < notes.size(); ++i) if (! used[i]) out.push_back (notes[i]);
            }
            notes = std::move (out);
        }
        std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    }

    void applySections (std::vector<Part>& parts, const std::vector<SectionSpan>& sections, const std::map<juce::String, juce::String>& who)
    {
        for (auto& sct : sections)
        {
            auto it = who.find (sct.name);
            if (it == who.end()) continue;
            for (auto& pt : parts)
            {
                if (it->second.length() > pt.player && it->second[pt.player] != '0') continue;
                std::vector<Note> kept;
                for (auto n : pt.notes)
                {
                    if (n.start >= sct.start - 1.0e-6 && n.start < sct.end - 1.0e-6) continue;            // silent in this section
                    if (n.start < sct.start && n.start + n.length > sct.start) n.length = sct.start - n.start - 0.02;
                    if (n.length > 0.04) kept.push_back (n);
                }
                pt.notes = std::move (kept);
            }
        }
    }

    //==========================================================================
    //  Settings, saved with the song
    //==========================================================================
    void Settings::justMyChords()
    {
        fills = answer = growth = drumVariation = false;
    }

    juce::String Settings::toString() const
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("style", styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, style)].name);
        juce::String pl, lv;
        for (int p = 0; p < numPlayers; ++p) { pl << (players[p] ? "1" : "0"); lv << level[p]; }
        o->setProperty ("players", pl);
        o->setProperty ("levels", lv);
        juce::Array<juce::var> snd;
        for (int p = 0; p < numPlayers; ++p) snd.add (sound[p]);
        o->setProperty ("sounds", snd);
        auto* sp = new juce::DynamicObject();
        for (auto& [name, mask] : sectionPlayers) sp->setProperty (name, mask);
        o->setProperty ("sections", juce::var (sp));
        o->setProperty ("followSections", followSections);
        o->setProperty ("fills", fills);
        o->setProperty ("ending", ending);
        o->setProperty ("answer", answer);
        o->setProperty ("drumVariation", drumVariation);
        o->setProperty ("growth", growth);
        o->setProperty ("humanise", humanise);
        o->setProperty ("keepEdited", keepEdited);
        o->setProperty ("aroundMe", aroundMe);
        o->setProperty ("lead", lead);
        o->setProperty ("leadSound", leadSound);
        o->setProperty ("leadIntro", leadIntro);
        o->setProperty ("leadAnswers", leadAnswers);
        return juce::JSON::toString (juce::var (o), true);
    }

    Settings Settings::firstChoice()
    {
        Settings s;
        for (auto& p : s.players) p = false;
        s.followSections = s.fills = s.ending = s.answer = s.drumVariation = s.growth = false;
        return s;
    }

    Settings Settings::fromString (const juce::String& text)
    {
        Settings s;
        const auto v = juce::JSON::parse (text);
        if (! v.isObject()) return s;
        const auto name = v["style"].toString();
        for (size_t i = 0; i < styles().size(); ++i) if (name == styles()[i].name) s.style = (int) i;
        const auto pl = v["players"].toString(), lv = v["levels"].toString();
        for (int p = 0; p < numPlayers; ++p)
        {
            if (pl.length() > p) s.players[p] = pl[p] == '1';
            if (lv.length() > p) s.level[p] = juce::jlimit (0, 2, (int) (lv[p] - '0'));
            if (auto* arr = v["sounds"].getArray(); arr != nullptr && arr->size() > p) s.sound[p] = (*arr)[p].toString();
        }
        if (auto* sp = v["sections"].getDynamicObject())
            for (auto& prop : sp->getProperties()) s.sectionPlayers[prop.name.toString()] = prop.value.toString();
        auto flag = [&] (const char* key, bool def) { return v.hasProperty (key) ? (bool) v[key] : def; };
        s.followSections = flag ("followSections", true);
        s.fills = flag ("fills", true);
        s.ending = flag ("ending", true);
        s.answer = flag ("answer", true);
        s.drumVariation = flag ("drumVariation", true);
        s.growth = flag ("growth", true);
        s.keepEdited = flag ("keepEdited", true);
        s.aroundMe = flag ("aroundMe", true);
        s.lead = flag ("lead", false);
        s.leadSound = v["leadSound"].toString();
        s.leadIntro = flag ("leadIntro", true);
        s.leadAnswers = flag ("leadAnswers", true);
        if (v.hasProperty ("humanise")) s.humanise = (float) (double) v["humanise"];
        return s;
    }

    Settings savedSettings (te::Edit& edit)
    {
        const auto text = edit.state.getProperty ("gpsBandSettings").toString();
        if (text.isNotEmpty()) return Settings::fromString (text);
        // 1.46: a song that never had a band: nothing is ticked and the extras are off, until you choose them
        if (! edit.state.hasProperty ("gpsBandStyle"))
            return Settings::firstChoice();
        // A band made before 1.6: only its style and players were kept
        Settings s;
        const auto name = edit.state.getProperty ("gpsBandStyle").toString();
        for (size_t i = 0; i < styles().size(); ++i) if (name == styles()[i].name) s.style = (int) i;
        const auto pl = edit.state.getProperty ("gpsBandPlayers", "11111").toString();
        for (int p = 0; p < numPlayers; ++p) if (pl.length() > p) s.players[p] = pl[p] == '1';
        return s;
    }

    static juce::String soundLabel (const Instruments::Choice& c)
    {
        const juce::String pack (c.pack);
        return juce::String (c.name) + (pack.isNotEmpty() && ! SoundPacks::isInstalled (pack) ? "  (download in Sounds)" : "");
    }

    std::vector<juce::String> soundsFor (int player)
    {
        juce::StringArray groups;
        switch (player)
        {
            case bass:   groups = { "Bass" }; break;
            case keys:   groups = { "Pianos", "Simple" }; break;
            case organ:  groups = { "Organ", "Pads", "Pianos" }; break;
            case guitar: groups = { "Guitar" }; break;
            default:     groups = { "Drums" }; break;
        }
        std::vector<juce::String> ids;
        for (auto& c : Instruments::all())
            if (groups.contains (c.group)) ids.push_back (c.id);
        // The orchestra packs (1.39): held strings and brass for the organ's long chords
        if (player == organ)
            for (auto* id : { "strings", "stringsSwell", "violins", "cellos", "brass", "frenchHorn" })
                ids.push_back (id);
        // The synthesizer (1.40): a synth pad for the organ's chords (synth bass and log drum are in the Bass group)
        if (player == organ)
            ids.push_back ("synth");
        // The organ plays long, held chords: your installed strings, choir and pads fit that part too (1.23)
        if (player == organ)
            for (auto& c : SfzFiles::installedChoices())
            {
                const auto n = c.name.toLowerCase();
                if (n.contains ("pizz") || n.contains ("short") || n.contains ("stab")) continue;     // plucked or short: not for held chords
                for (auto* word : { "string", "choir", "violin", "cello", "horn", "pad", "organ" })
                    if (n.contains (word)) { ids.push_back ("sfz:" + c.file.getFullPathName()); break; }
            }
        return ids;
    }

    // A sound's name for the lists: a built-in instrument, or one of your installed SFZ instruments
    static juce::String labelFor (const juce::String& id)
    {
        if (id.startsWith ("sfz:"))
        {
            const juce::File f (id.fromFirstOccurrenceOf ("sfz:", false, false));
            for (auto& c : SfzFiles::installedChoices())
                if (c.file == f) return c.name + "  (installed)";
            return f.getFileNameWithoutExtension();
        }
        if (auto* c = Instruments::find (id)) return soundLabel (*c);
        return {};
    }

    // What a track plays now, in the same form ("sfz:<file>" for an SFZ instrument)
    static juce::String currentSoundId (te::AudioTrack& track)
    {
        const auto id = StudioEngine::getInstrumentId (track);
        if (id == "sfz")
            if (auto* sp = dynamic_cast<SamplerPlugin*> (StudioEngine::getInstrumentPlugin (track)))
                return "sfz:" + sp->getSfzFile().getFullPathName();
        return id;
    }

    // The organ setting that suits a style: soft and warm under a ballad, full only for a shout (1.23)
    static const char* organPresetFor (const Style& style)
    {
        const juce::String name (style.name);
        const auto n = name.toLowerCase();
        if (n.contains ("shout"))                                    return "Praise Break (Shout)";
        if (n.contains ("ballad") || n.contains ("worship") || n.contains ("hymn") || n.contains ("12/8") || n.contains ("waltz")) return "Soft Worship Pad";
        if (n.contains ("shuffle") || n.contains ("soul"))           return "Gospel Classic";
        return "Gospel Classic";
    }

    //==========================================================================
    //  Step 34: where the band answers the singer
    //==========================================================================
    std::vector<std::pair<double, double>> answerWindows (const std::vector<std::pair<double, double>>& singing,
                                                          const std::vector<SectionSpan>& sections, double first, double end, double bpb)
    {
        std::vector<std::pair<double, double>> out;
        constexpr double eps = 1.0e-6;
        if (! singing.empty())
        {
            // The singer's rests of a beat or more (an answer lasts at most 2 beats, right after the phrase)
            auto spans = singing;
            std::sort (spans.begin(), spans.end());
            double cursor = juce::jmax (first, spans.front().first);       // nothing before the singer starts
            for (size_t i = 0; i < spans.size(); ++i)
            {
                const auto [s, e] = spans[i];
                if (s - cursor >= 1.0 - eps && cursor >= first - eps)
                {
                    const double ws = std::ceil (cursor * 4.0 - eps) / 4.0;              // on the next 16th
                    const double we = juce::jmin (s - 0.25, ws + 2.0);
                    if (we - ws >= 0.75 - eps && we <= end + eps) out.push_back ({ ws, we });
                }
                cursor = juce::jmax (cursor, e);
            }
            return out;
        }
        // No melody: the end of every 4-bar phrase inside a section (not the section's last bar: that is the fill)
        const double len = juce::jmin (1.5, bpb / 2.0);
        auto addPhrases = [&] (double from, double to)
        {
            for (double b = from + 4.0 * bpb; b < to - eps; b += 4.0 * bpb)
                if (b - len >= first - eps && b <= end + eps) out.push_back ({ b - len, b - 0.1 });
        };
        if (sections.empty())
            addPhrases (std::floor (first / bpb + eps) * bpb, end);
        else
            for (auto& s : sections) addPhrases (s.start, juce::jmin (s.end, end));
        std::sort (out.begin(), out.end());
        return out;
    }

    std::vector<std::pair<double, double>> findSinging (te::Edit& edit)
    {
        std::vector<std::pair<double, double>> out;
        auto& ts = edit.tempoSequence;
        auto isLead = [] (const juce::String& name)
        {
            const auto n = name.toLowerCase();
            for (auto* w : { "lead", "vocal", "voice", "melody", "sing", "solo", "vox" })
                if (n.contains (w)) return true;
            return false;
        };
        for (auto* t : te::getAudioTracks (edit))
        {
            if (! isLead (t->getName()) || t->state.hasProperty ("gpsHarmonyOf") || t->state.hasProperty ("gpsStemOf"))
                continue;
            for (auto* c : t->getClips())
            {
                if (isBandClip (*c)) continue;
                if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                {
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        const auto start = mc->getStartBeat().inBeats() + n->getStartBeat().inBeats() - mc->getOffsetInBeats().inBeats();
                        out.push_back ({ start, start + n->getLengthBeats().inBeats() });
                    }
                }
                else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                {
                    const auto file = wc->getOriginalFile();
                    if (! file.existsAsFile() || wc->getPosition().getLength().inSeconds() > 900.0) continue;
                    const auto melody = Harmony::findMelody (file);
                    const auto clipStart = wc->getPosition().getStart().inSeconds();
                    const auto offset = wc->getPosition().getOffset().inSeconds();
                    const auto clipEnd = wc->getPosition().getEnd().inSeconds();
                    for (auto& n : melody.notes)
                    {
                        const auto s = clipStart + (n.start - offset), e = clipStart + (n.end - offset);
                        if (e <= clipStart || s >= clipEnd) continue;
                        out.push_back ({ ts.toBeats (te::TimePosition::fromSeconds (juce::jmax (clipStart, s))).inBeats(),
                                         ts.toBeats (te::TimePosition::fromSeconds (juce::jmin (clipEnd, e))).inBeats() });
                    }
                }
            }
        }
        std::sort (out.begin(), out.end());
        return out;
    }

    //==========================================================================
    //  The song
    //==========================================================================
    std::vector<SectionSpan> getSections (te::Edit& edit)
    {
        std::vector<SectionSpan> out;
        if (auto* arranger = edit.getArrangerTrack())
            for (auto* c : arranger->getClips())
            {
                const auto pos = c->getPosition();
                out.push_back ({ edit.tempoSequence.toBeats (pos.getStart()).inBeats(), edit.tempoSequence.toBeats (pos.getEnd()).inBeats(), c->getName(),
                                 juce::jlimit (0, 3, (int) c->state.getProperty ("gpsBand", 0)) });
            }
        std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start; });
        return out;
    }

    te::AudioTrack* findTrackFor (te::Edit& edit, int player)
    {
        // 1.46: the band's own track for this player first (made when your track already had your notes)
        for (auto* t : Mixing::getSongTracks (edit))
            if ((int) t->state.getProperty (bandTrackId, -1) == player && StudioEngine::isInstrumentTrack (*t)) return t;
        te::AudioTrack* byName = nullptr;
        for (auto* t : Mixing::getSongTracks (edit))
        {
            if (! StudioEngine::isInstrumentTrack (*t) || t->state.getProperty ("gpsBandLead", false)) continue;
            const auto id = StudioEngine::getInstrumentId (*t);
            const auto name = t->getName().toLowerCase();
            bool exact = false, named = false;
            switch (player)
            {
                case bass:   exact = id.startsWith ("bass");   named = name.contains ("bass");  break;
                case keys:   exact = name == "keys" || name.contains ("piano");
                             named = id == "grand" || id == "grandFull" || id == "upright" || id == "rhodes" || id == "studioKeys"; break;
                case organ:  exact = id == "organ";            named = name.contains ("organ"); break;
                case guitar: exact = id.startsWith ("guitar"); named = name.contains ("guitar"); break;
                case drums:  exact = id == "drums";            named = name.contains ("drum");  break;
                default: break;
            }
            if (exact) return t;
            if (named && byName == nullptr) byName = t;
        }
        return byName;
    }

    juce::String instrumentFor (int player, const Style& style)
    {
        switch (player)
        {
            // The finger pack when it is downloaded, otherwise the built-in bass (always there)
            case bass:   return SoundPacks::isInstalled ("bass-electric") ? "bassFinger" : "bassGospel";
            case keys:   return "grand";
            case organ:  return "organ";
            case guitar: return style.guitarSound == 1 ? "guitarNylon" : "guitar";
            default:     return "drums";
        }
    }

    bool isBandClip (const te::Clip& c)      { return c.state.hasProperty (bandId); }

    int remove (te::Edit& edit)
    {
        int n = 0;
        for (auto* t : te::getAudioTracks (edit))
        {
            const auto clips = t->getClips();
            for (auto* c : clips)
                if (isBandClip (*c)) { c->removeFromParent(); ++n; }
        }
        return n;
    }

    namespace
    {
        te::AudioTrack* makeOwnTrack (te::Edit& edit, const juce::String& name, juce::Colour colour, const juce::String& instrumentId)
        {
            auto after = Mixing::getSongTracks (edit).getLast();
            auto t = edit.insertNewAudioTrack (after != nullptr ? te::TrackInsertPoint (*after, false) : te::TrackInsertPoint::getEndOfTracks (edit), nullptr, true);
            if (t == nullptr) return nullptr;
            t->setName (name);
            t->setColour (colour);
            const char* type = instrumentId == "organ" ? OrganPlugin::xmlTypeName
                             : instrumentId == "rhodes" ? RhodesPlugin::xmlTypeName
                             : instrumentId == "pad" ? PadPlugin::xmlTypeName
                             : Instruments::find (instrumentId) != nullptr && Instruments::find (instrumentId)->kind == Instruments::Kind::synth ? SynthPlugin::xmlTypeName
                             : instrumentId == "bassGospel" ? BassPlugin::xmlTypeName : SamplerPlugin::xmlTypeName;
            if (auto p = edit.getPluginCache().createNewPlugin (type, {}))
            {
                if (auto* s = dynamic_cast<SamplerPlugin*> (p.get())) s->instrumentId = instrumentId;
                if (auto* sy = dynamic_cast<SynthPlugin*> (p.get())) sy->chooseInstrument (instrumentId);
                t->pluginList.insertPlugin (p, 0, nullptr);
            }
            return t.get();
        }
    }

    juce::String apply (te::Edit& edit, const Theory::Key& key, double bpb, const Settings& settings, TrackMaker makeTrack)
    {
        return apply (edit, key, bpb, settings, std::move (makeTrack), {});
    }

    bool isEditedBandClip (const te::Clip& c)
    {
        if (! isBandClip (c) || ! c.state.hasProperty (sigId)) return false;      // bands made before 1.6 have no fingerprint
        return c.state.getProperty (sigId).toString() != signatureOf (c);
    }

    int playerOfClip (const te::Clip& c)
    {
        if (! isBandClip (c) || c.state.getProperty ("gpsBandLead", false)) return -1;
        if (c.state.hasProperty (playerId)) return juce::jlimit (0, numPlayers - 1, (int) c.state.getProperty (playerId));
        if (auto* t = dynamic_cast<te::AudioTrack*> (c.getTrack()))
            for (int p = 0; p < numPlayers; ++p)
                if (findTrackFor (t->edit, p) == t) return p;
        return -1;
    }

    // With key changes the song is arranged once per key and each stretch keeps the notes of its own key.
    // Each arrangement sees every chord at its true pitch (so a walk-up into the new key lands right);
    // only its passing notes and fills use that stretch's scale.
    static std::vector<Part> arrangeInKeys (te::Edit& edit, const std::vector<ChordTrack::Event>& events, const std::vector<SectionSpan>& sections,
                                            const Theory::Key& key, double bpb, const Settings& settings, double origin = 0.0)
    {
        // 'origin': where these (shifted) beats really are in the song, for the key-change lookups (1.27)
        const auto regs = KeyChanges::regions (edit);
        if (regs.size() == 1 && regs.front().shift == 0)
            return arrange (events, sections, key, bpb, settings);

        std::vector<Part> out;
        for (const auto& r : regs)
        {
            auto local = events;
            for (auto& e : local)
            {
                const int d = KeyChanges::shiftAt (edit, e.start + origin) - r.shift;       // this chord seen from region r's key
                if (d == 0) continue;
                e.chord.root = ((e.chord.root + d) % 12 + 12) % 12;
                if (e.chord.bass >= 0) e.chord.bass = ((e.chord.bass + d) % 12 + 12) % 12;
            }
            for (auto& p : arrange (local, sections, KeyChanges::shifted (key, r.shift), bpb, settings))
            {
                auto it = std::find_if (out.begin(), out.end(), [&] (const Part& x) { return x.player == p.player; });
                if (it == out.end()) { out.push_back ({ p.player, {} }); it = out.end() - 1; }
                for (auto n : p.notes)
                    if (n.start + origin >= r.start - 1.0e-6 && n.start + origin < r.end - 1.0e-6)
                    {
                        n.length = juce::jmin (n.length, r.end - origin - n.start);
                        it->notes.push_back (n);
                    }
            }
        }
        for (auto& p : out)
            std::sort (p.notes.begin(), p.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        return out;
    }

    // 1.27: a song with time-signature changes (a 2/4 bar, a section in 3/4) is arranged once per stretch, each
    // with its own bar length, as if that stretch started the song (so its bars start where the ruler's do)
    static std::vector<Part> arrangeInSigs (te::Edit& edit, const std::vector<ChordTrack::Event>& events, const std::vector<SectionSpan>& sections,
                                            const Theory::Key& key, double bpb, const Settings& settings)
    {
        const auto sigList = TempoMap::sigs (edit);
        if (sigList.size() <= 1)
            return arrangeInKeys (edit, events, sections, key, bpb, settings);

        std::vector<Part> out;
        for (size_t i = 0; i < sigList.size(); ++i)
        {
            const double from = i == 0 ? 0.0 : sigList[i].beat;
            const double to = i + 1 < sigList.size() ? sigList[i + 1].beat : 1.0e9;
            std::vector<ChordTrack::Event> local;
            for (auto e : events)
                if (e.start < to - 1.0e-6 && e.start + e.length > from + 1.0e-6)
                {
                    const auto end = juce::jmin (to, e.start + e.length);
                    e.start = juce::jmax (from, e.start) - from;
                    e.length = end - from - e.start;
                    local.push_back (e);
                }
            if (local.empty()) continue;

            std::vector<SectionSpan> localSections;
            for (auto sct : sections)
                if (sct.start < to - 1.0e-6 && sct.end > from + 1.0e-6)
                {
                    sct.start = juce::jmax (from, sct.start) - from;
                    sct.end = juce::jmin (to, sct.end) - from;
                    localSections.push_back (sct);
                }
            auto localSettings = settings;
            localSettings.singing.clear();
            for (auto [a, b] : settings.singing)
                if (a < to && b > from)
                    localSettings.singing.push_back ({ juce::jmax (from, a) - from, juce::jmin (to, b) - from });

            for (auto& p : arrangeInKeys (edit, local, localSections, key, (double) sigList[i].num, localSettings, from))
            {
                auto it = std::find_if (out.begin(), out.end(), [&] (const Part& x) { return x.player == p.player; });
                if (it == out.end()) { out.push_back ({ p.player, {} }); it = out.end() - 1; }
                for (auto n : p.notes)
                {
                    n.start += from;
                    if (n.start >= to - 1.0e-6) continue;
                    n.length = juce::jmin (n.length, to - n.start);
                    it->notes.push_back (n);
                }
            }
        }
        for (auto& p : out)
            std::sort (p.notes.begin(), p.notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        juce::ignoreUnused (bpb);
        return out;
    }

    juce::String apply (te::Edit& edit, const Theory::Key& key, double bpb, const Settings& requested, TrackMaker makeTrack, SoundSetter setSound)
    {
        const auto events = ChordTrack::getEvents (edit);
        if (events.size() < 1)
            return "The Chord Track is empty. Add chords first (or a progression from the palette).";

        // Remaking one player keeps the band's other settings
        auto settings = requested;
        if (settings.onlyPlayer >= 0)
            settings.players[settings.onlyPlayer] = true;
        const auto& style = styles()[(size_t) juce::jlimit (0, (int) styles().size() - 1, settings.style)];

        auto withSinger = settings;
        const bool leadAnswers = settings.lead && settings.leadAnswers && settings.onlyPlayer < 0;
        if (leadAnswers) withSinger.answer = false;               // the melody player answers the singer instead
        if (withSinger.answer && withSinger.singing.empty())
            withSinger.singing = findSinging (edit);              // the band answers where the singer rests
        if (settings.onlyPlayer >= 0)
            for (int p = 0; p < numPlayers; ++p) withSinger.players[p] = p == settings.onlyPlayer;
        const auto parts = arrangeInSigs (edit, events, getSections (edit), key, bpb, withSinger);
        auto& ts = edit.tempoSequence;
        auto* um = &edit.getUndoManager();
        const double first = std::floor (events.front().start / bpb + 1.0e-6) * bpb;
        const double last = events.back().start + events.back().length;

        static const juce::uint32 colours[] = { 0xff5b8def, 0xffd4a843, 0xffc9774a, 0xff8fc96b, 0xffe07a4f };
        juce::StringArray made, created, kept, newSounds, soundKept;
        int ownClips = 0;
        juce::StringArray leftToYou;
        for (auto& part : parts)
        {
            const int p = part.player;
            auto* track = findTrackFor (edit, p);
            const auto wanted = settings.sound[p];
            // 1.46: a track you set up keeps your sound, and the band never writes over your own notes there
            bool bandOwned = track != nullptr && (int) track->state.getProperty (bandTrackId, -1) == p;
            auto userNotesOn = [&] (te::AudioTrack& t, int& notes)
            {
                bool any = false;
                notes = 0;
                for (auto* c : t.getClips())
                {
                    if (isBandClip (*c) || c->getName() == "Chords (from Chord Track)") continue;
                    const auto b0 = ts.toBeats (c->getPosition().getStart()).inBeats(), b1 = ts.toBeats (c->getPosition().getEnd()).inBeats();
                    if (b1 <= first || b0 >= last) continue;
                    any = true;
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c)) notes += mc->getSequence().getNumNotes();
                    else notes += 1000;      // a recording
                }
                return any;
            };
            auto makeFor = [&] (const juce::String& name, const juce::String& inst) -> te::AudioTrack*
            {
                auto* made = makeTrack ? makeTrack (p, name, juce::Colour (colours[p]), inst)
                                       : makeOwnTrack (edit, name, juce::Colour (colours[p]), inst);
                if (made != nullptr) made->state.setProperty (bandTrackId, p, um);
                return made;
            };
            if (track != nullptr && ! bandOwned)
            {
                int notes = 0;
                const bool yoursHere = userNotesOn (*track, notes);
                const bool leaveToYou = settings.aroundMe && settings.onlyPlayer != p && notes >= 8;
                if (yoursHere && ! leaveToYou)
                {
                    // Your notes stay as they are: the band plays this part on a track of its own, with your sound
                    const auto yourSound = StudioEngine::getInstrumentId (*track);
                    auto* own = makeFor (track->getName() + " (band)", yourSound.isNotEmpty() ? yourSound : instrumentFor (p, style));
                    if (own == nullptr) continue;
                    created.add (own->getName());
                    track = own;
                    bandOwned = true;
                }
            }
            if (track == nullptr)
            {
                const auto name = p == keys ? juce::String ("Piano") : playerName (p);
                const auto inst = wanted.isNotEmpty() && ! wanted.startsWith ("sfz:") ? wanted : instrumentFor (p, style);
                track = makeFor (name, inst);
                if (track == nullptr) continue;
                if (wanted.startsWith ("sfz:") && setSound) setSound (*track, wanted);
                created.add (track->getName());
                bandOwned = true;
            }
            else if (bandOwned && wanted.isNotEmpty() && setSound && currentSoundId (*track) != wanted)
            {
                setSound (*track, wanted);
                newSounds.add (track->getName() + ": " + labelFor (wanted).upToFirstOccurrenceOf ("  (", false, false));
            }
            else if (! bandOwned && wanted.isNotEmpty() && currentSoundId (*track) != wanted)
                soundKept.add (track->getName());

            // The organ still on its first setting ("Gospel Full", loud and gritty) gets one that suits the style
            // (only on the band's own organ track: an organ you set up keeps your registration)
            if (p == organ && bandOwned)
                if (auto* op = dynamic_cast<OrganPlugin*> (StudioEngine::getInstrumentPlugin (*track)))
                {
                    const auto& full = OrganPlugin::presets().front();
                    if (op->presetName.get() == full.name && op->getRegistration() == juce::String (full.registration))
                        for (auto& pr : OrganPlugin::presets())
                            if (juce::String (pr.name) == organPresetFor (style))
                            {
                                op->applyPreset (pr);
                                if (pr.name != full.name) newSounds.add (track->getName() + ": " + pr.name);
                            }
                }

            // A part you have edited stays yours (unless you asked for this one player again)
            const auto clips = track->getClips();
            bool edited = false;
            for (auto* c : clips) edited = edited || isEditedBandClip (*c);
            if (edited && settings.keepEdited && settings.onlyPlayer != p)
            {
                kept.add (playerName (p));
                continue;
            }

            // 1.31: you played this part yourself (a recording or notes of your own here): the band leaves it to you
            if (settings.aroundMe && settings.onlyPlayer != p)
            {
                bool yours = false;
                for (auto* c : clips)
                {
                    if (isBandClip (*c) || c->getName() == "Chords (from Chord Track)") continue;
                    const auto b0 = ts.toBeats (c->getPosition().getStart()).inBeats(), b1 = ts.toBeats (c->getPosition().getEnd()).inBeats();
                    if (b1 <= first || b0 >= last) continue;
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c)) yours = yours || mc->getSequence().getNumNotes() >= 8;   // a part, not a stray note or two
                    else yours = true;
                }
                if (yours)
                {
                    for (auto* c : clips) if (isBandClip (*c)) c->removeFromParent();
                    leftToYou.add (playerName (p));
                    continue;
                }
            }

            // Replace the band (and "Chords to notes") clips here; count the user's own clips in the way
            for (auto* c : clips)
            {
                if (isBandClip (*c) || c->getName() == "Chords (from Chord Track)")
                    c->removeFromParent();
                else
                {
                    const auto b0 = ts.toBeats (c->getPosition().getStart()).inBeats(), b1 = ts.toBeats (c->getPosition().getEnd()).inBeats();
                    if (b1 > first && b0 < last) ++ownClips;
                }
            }

            double clipEnd = last + 0.01;          // 1.46: long enough for the last chord to fade on
            for (auto& n : part.notes) clipEnd = juce::jmax (clipEnd, n.start + n.length + 0.01);
            auto clip = track->insertMIDIClip ("Band: " + juce::String (style.name),
                                               te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (first)), ts.toTime (te::BeatPosition::fromBeats (clipEnd))), nullptr);
            if (clip == nullptr) continue;
            clip->state.setProperty (bandId, style.name, um);
            clip->state.setProperty (playerId, p, um);
            auto& seq = clip->getSequence();
            for (auto& n : part.notes)
                seq.addNote (n.pitch, te::BeatPosition::fromBeats (juce::jmax (0.0, n.start - first)),
                             te::BeatDuration::fromBeats (juce::jmax (0.03, n.length)), n.velocity, 0, um);
            clip->state.setProperty (sigId, signatureOf (*clip), um);
            made.add (playerName (p) + " on " + track->getName());
        }

        // ---- The melody player (1.25) ----
        juce::String leadReport;
        if (settings.onlyPlayer < 0)
        {
            te::AudioTrack* leadTrack = nullptr;
            for (auto* t : te::getAudioTracks (edit))
                if (t->state.getProperty ("gpsBandLead", false)) leadTrack = t;
            bool keepLead = false;
            if (leadTrack != nullptr)
            {
                bool edited = false;
                for (auto* c : leadTrack->getClips()) edited = edited || isEditedBandClip (*c);
                keepLead = edited && settings.keepEdited && settings.lead;       // your edited melody part stays yours
                if (keepLead)
                    kept.add ("Melody player");
                else
                    for (auto* c : leadTrack->getClips())
                        if (isBandClip (*c)) c->removeFromParent();
            }
            if (settings.lead && ! keepLead)
            {
                const auto wanted = settings.leadSound.isNotEmpty() ? settings.leadSound : MelodyTools::bestLeadSound();
                const auto soundName = MelodyTools::nameOf (wanted);
                if (leadTrack == nullptr)
                {
                    const auto inst = wanted.startsWith ("sfz:") ? juce::String ("rhodes") : wanted;
                    leadTrack = makeTrack ? makeTrack (numPlayers, "Lead (" + soundName + ")", juce::Colour (0xff4fb3c8), inst)
                                          : makeOwnTrack (edit, "Lead (" + soundName + ")", juce::Colour (0xff4fb3c8), inst);
                    if (leadTrack != nullptr)
                    {
                        leadTrack->state.setProperty ("gpsBandLead", true, nullptr);
                        if (wanted.startsWith ("sfz:")) StudioEngine::setSfzInstrument (*leadTrack, juce::File (wanted.fromFirstOccurrenceOf ("sfz:", false, false)));
                        created.add (leadTrack->getName());
                    }
                }
                else if (currentSoundId (*leadTrack) != wanted)
                {
                    if (wanted.startsWith ("sfz:")) StudioEngine::setSfzInstrument (*leadTrack, juce::File (wanted.fromFirstOccurrenceOf ("sfz:", false, false)));
                    else if (setSound) setSound (*leadTrack, wanted);
                    leadTrack->setName ("Lead (" + soundName + ")");
                    newSounds.add (leadTrack->getName());
                }
                if (leadTrack != nullptr)
                {
                    MelodyTools::LeadOptions lo;
                    lo.intro = settings.leadIntro;
                    lo.answers = settings.leadAnswers;
                    lo.range = MelodyTools::rangeFor (soundName);
                    const juce::String styleName (style.name);
                    lo.ballad = styleName.containsIgnoreCase ("ballad") || styleName.containsIgnoreCase ("worship") || styleName.containsIgnoreCase ("hymn")
                                || styleName.containsIgnoreCase ("12/8") || style.stepsPerBeat <= 2;
                    if (styleName.containsIgnoreCase ("driving")) lo.ballad = false;     // an anthem, not a ballad (1.38)
                    int answers = 0;
                    bool fromMelody = false;
                    auto keyAt = [&edit, key] (double b) { return KeyChanges::keyAt (edit, key, b); };
                    const auto notes = MelodyTools::leadPart (events, getSections (edit), MelodyTools::findMelodyNotes (edit), findSinging (edit),
                                                              keyAt, bpb, lo, &answers, &fromMelody);
                    if (! notes.empty())
                    {
                        auto clip = leadTrack->insertMIDIClip ("Band: melody player",
                                                               te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (first)), ts.toTime (te::BeatPosition::fromBeats (last + 0.01))), nullptr);
                        if (clip != nullptr)
                        {
                            clip->state.setProperty (bandId, style.name, um);
                            clip->state.setProperty ("gpsBandLead", true, um);
                            for (auto& n : notes)
                                clip->getSequence().addNote (n.pitch, te::BeatPosition::fromBeats (juce::jmax (0.0, n.start - first)),
                                                             te::BeatDuration::fromBeats (juce::jmax (0.05, n.length)), n.velocity, 0, um);
                            clip->state.setProperty (sigId, signatureOf (*clip), um);
                        }
                    }
                    leadReport << " Melody player: " << soundName;
                    bool hasIntro = false;
                    for (auto& s : getSections (edit)) hasIntro = hasIntro || s.name.containsIgnoreCase ("intro");
                    if (settings.leadIntro)
                        leadReport << (! hasIntro ? juce::String (", no Intro section yet (add one to hear it open the song)")
                                                  : fromMelody ? juce::String (", the end of your chorus melody in the intro")
                                                               : juce::String (", its own melody line in the intro (put your melody on a track called Melody to have it play yours)"));
                    if (settings.leadAnswers) leadReport << ", " << answers << " answers between the sung lines";
                    leadReport << ".";
                }
            }
        }

        // Remember how the band was made, so one player can be remade the same way
        auto toSave = settings;
        toSave.onlyPlayer = -1;
        if (requested.onlyPlayer >= 0)
        {
            auto before = savedSettings (edit);
            before.level[requested.onlyPlayer] = settings.level[requested.onlyPlayer];
            before.sound[requested.onlyPlayer] = settings.sound[requested.onlyPlayer];
            before.players[requested.onlyPlayer] = true;
            toSave = before;
        }
        edit.state.setProperty ("gpsBandSettings", toSave.toString(), nullptr);
        edit.state.setProperty ("gpsBandStyle", styles()[(size_t) toSave.style].name, nullptr);

        if (made.isEmpty() && kept.isEmpty() && leadReport.isEmpty())
            return "Choose at least one player.";
        juce::String report;
        if (! made.isEmpty())
            report << "The band plays " << juce::String (style.name) << ": " << made.joinIntoString (", ") << ".";
        if (! created.isEmpty())
            report << " New tracks: " << created.joinIntoString (", ") << ".";
        if (! newSounds.isEmpty())
            report << " New sounds: " << newSounds.joinIntoString (", ") << ".";
        if (! soundKept.isEmpty())
            report << " Kept your sound on " << soundKept.joinIntoString (", ") << " (change it there with Change instrument).";
        if (! kept.isEmpty())
            report << " Kept the part" << (kept.size() > 1 ? "s" : "") << " you edited: " << kept.joinIntoString (", ")
                   << " (right-click it, \"Band: play it again\", to replace it).";
        if (! leftToYou.isEmpty())
            report << " Left to you (you played " << (leftToYou.size() > 1 ? "them" : "it") << "): " << leftToYou.joinIntoString (", ") << ".";
        if (ownClips > 0)
            report << " " << ownClips << " of your own clips are on those tracks at the same time: mute or delete them if they clash.";
        report << leadReport;
        return report.trim();
    }

    //==========================================================================
    //  The right-click menu of a band clip
    //==========================================================================
    void addClipMenu (juce::PopupMenu& menu, te::Clip& clip, int id)
    {
        const int p = playerOfClip (clip);
        if (p < 0) return;
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        const auto s = savedSettings (clip.edit);
        menu.addSectionHeader ("Band: " + playerName (p) + (isEditedBandClip (clip) ? "  (you edited it)" : ""));
        menu.addItem (id + 0, "Play it simpler (no runs or fills)", true, s.level[p] == Settings::simple);
        menu.addItem (id + 1, "Play it normally", true, s.level[p] == Settings::normal);
        if (p != organ)
            menu.addItem (id + 2, "Play it busier", true, s.level[p] == Settings::busy);
        juce::PopupMenu sounds;
        const auto current = track != nullptr ? currentSoundId (*track) : juce::String();
        const auto ids = soundsFor (p);
        for (size_t i = 0; i < ids.size(); ++i)
            if (const auto label = labelFor (ids[i]); label.isNotEmpty())
                sounds.addItem (id + 20 + (int) i, label, true, current == ids[i]);
        menu.addSubMenu ("Change its sound", sounds);
        menu.addItem (id + 3, "Play it again (replaces your edits to it)");
        menu.addItem (id + 4, "Remove this player");
        menu.addSeparator();
    }

    juce::String handleClipMenu (int item, int id, te::Clip& clip, const Theory::Key& key, double bpb,
                                 std::function<void (te::AudioTrack&, const juce::String&)> setSound)
    {
        const int p = playerOfClip (clip);
        auto* track = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (p < 0 || track == nullptr) return {};
        auto& edit = clip.edit;
        auto s = savedSettings (edit);
        s.onlyPlayer = p;
        s.keepEdited = false;
        const int k = item - id;
        if (k == 4)
        {
            edit.getUndoManager().beginNewTransaction ("Remove a band player");
            for (auto* c : track->getClips()) if (isBandClip (*c)) c->removeFromParent();
            auto saved = savedSettings (edit);
            saved.players[p] = false;
            edit.state.setProperty ("gpsBandSettings", saved.toString(), nullptr);
            return "The " + playerName (p).toLowerCase() + " no longer plays (Ctrl+Z brings it back).";
        }
        if (k >= 20)
        {
            const auto ids = soundsFor (p);
            if (k - 20 >= (int) ids.size() || ! setSound) return {};
            edit.getUndoManager().beginNewTransaction ("Band sound");
            setSound (*track, ids[(size_t) (k - 20)]);
            auto saved = savedSettings (edit);
            saved.sound[p] = ids[(size_t) (k - 20)];
            edit.state.setProperty ("gpsBandSettings", saved.toString(), nullptr);
            return playerName (p) + " now plays with " + labelFor (ids[(size_t) (k - 20)]).upToFirstOccurrenceOf ("  (", false, false) + ". The notes are the same.";
        }
        if (k == 0) s.level[p] = Settings::simple;
        if (k == 1) s.level[p] = Settings::normal;
        if (k == 2) s.level[p] = Settings::busy;
        edit.getUndoManager().beginNewTransaction ("Band: " + playerName (p));
        return apply (edit, key, bpb, s, {}, setSound);
    }

    //==========================================================================
    //  The panel
    //==========================================================================
    namespace
    {
        class Panel final : public juce::Component
        {
        public:
            Panel (te::Edit& e, std::function<Theory::Key()> gk, std::function<double()> gb, TrackMaker tm, std::function<void()> changed, SoundSetter ss)
                : edit (&e), editRef (e), getKey (std::move (gk)), getBpb (std::move (gb)), makeTrack (std::move (tm)), onChanged (std::move (changed)),
                  setSound (std::move (ss))
            {
                using namespace StudioColours;
                title.setText ("Backing band", juce::dontSendNotification);
                title.setFont (studioFont (17.0f, true));
                title.setColour (juce::Label::textColourId, text);
                addAndMakeVisible (title);
                for (auto* l : { &info, &feel, &summary })
                {
                    l->setColour (juce::Label::textColourId, textDim);
                    l->setFont (studioFont (12.5f));
                    l->setJustificationType (juce::Justification::topLeft);
                    addAndMakeVisible (*l);
                }

                const auto saved = savedSettings (e);
                sectionPlayers = saved.sectionPlayers;

                int num = 4, den = 4;
                if (auto* sig = e.tempoSequence.getTimeSig (0)) { num = sig->numerator; den = sig->denominator; }
                int firstFit = 0;
                for (size_t i = 0; i < styles().size(); ++i)
                {
                    const bool ok = fits (styles()[i], num, den);
                    styleBox.addItem (juce::String (styles()[i].name) + (ok ? "" : "   (for " + juce::String (styles()[i].numerator) + "/" + juce::String (styles()[i].denominator) + ")"), (int) i + 1);
                    styleBox.setItemEnabled ((int) i + 1, ok);
                    if (ok && firstFit == 0) firstFit = (int) i + 1;
                    if (ok && (int) i == saved.style && e.state.hasProperty ("gpsBandStyle")) styleBox.setSelectedId ((int) i + 1, juce::dontSendNotification);
                }
                if (styleBox.getSelectedId() == 0)
                {
                    // No style chosen yet: one written for this song's tempo (1.38)
                    const auto suggested = suggestedStyle (num, den, e.tempoSequence.getTempos()[0]->getBpm());
                    styleBox.setSelectedId (suggested >= 0 ? suggested + 1 : firstFit, juce::dontSendNotification);
                }
                styleBox.setComponentID ("band.style");
                styleBox.onChange = [this] { update(); };
                addAndMakeVisible (styleBox);

                for (int p = 0; p < numPlayers; ++p)
                {
                    auto t = std::make_unique<juce::ToggleButton> (playerName (p));
                    t->setToggleState (saved.players[p], juce::dontSendNotification);
                    t->onClick = [this] { update(); };
                    addAndMakeVisible (*t);
                    toggles.push_back (std::move (t));

                    auto lv = std::make_unique<juce::ComboBox>();
                    lv->addItem ("Simple", 1);
                    lv->addItem ("Normal", 2);
                    if (p != organ) lv->addItem ("Busy", 3);
                    lv->setSelectedId (juce::jlimit (1, p == organ ? 2 : 3, saved.level[p] + 1), juce::dontSendNotification);
                    lv->setTooltip ("Simple: holds your chords, no runs or fills. Normal: the style as it is. Busy: more notes (bass octaves, piano and guitar on every eighth, more hi-hat)");
                    lv->setComponentID ("band.level." + juce::String (p));
                    addAndMakeVisible (*lv);
                    levels.push_back (std::move (lv));

                    auto sd = std::make_unique<juce::ComboBox>();
                    sd->addItem ("Its track's sound", 1);
                    const auto ids = soundsFor (p);
                    for (size_t i = 0; i < ids.size(); ++i)
                        if (const auto label = labelFor (ids[i]); label.isNotEmpty())
                        {
                            sd->addItem (label, (int) i + 2);
                            if (saved.sound[p] == ids[i]) sd->setSelectedId ((int) i + 2, juce::dontSendNotification);
                        }
                    if (sd->getSelectedId() == 0) sd->setSelectedId (1, juce::dontSendNotification);
                    sd->setTooltip ("The instrument this player uses. The notes stay the same");
                    addAndMakeVisible (*sd);
                    sounds.push_back (std::move (sd));
                }
                sectionsToggle.setToggleState (saved.followSections, juce::dontSendNotification);
                fillsToggle.setToggleState (saved.fills, juce::dontSendNotification);
                endingToggle.setToggleState (saved.ending, juce::dontSendNotification);
                answerToggle.setToggleState (saved.answer, juce::dontSendNotification);
                drumToggle.setToggleState (saved.drumVariation, juce::dontSendNotification);
                growthToggle.setToggleState (saved.growth, juce::dontSendNotification);
                keepToggle.setToggleState (saved.keepEdited, juce::dontSendNotification);
                aroundToggle.setToggleState (saved.aroundMe, juce::dontSendNotification);
                aroundToggle.setTooltip ("If you played the piano (or any part) yourself on that track, the band does not play it too: it plays the rest around you");
                addAndMakeVisible (aroundToggle);
                for (auto* t : { &sectionsToggle, &fillsToggle, &endingToggle, &answerToggle, &drumToggle, &growthToggle, &keepToggle })
                    addAndMakeVisible (*t);

                // The melody player (1.25)
                leadToggle.setToggleState (saved.lead, juce::dontSendNotification);
                leadToggle.setTooltip ("A sax, flute or violin that plays the melody in the Intro and short answers between your sung lines");
                leadIds = MelodyTools::melodyInstruments();
                const auto bestLead = MelodyTools::bestLeadSound();
                leadSound.addItem ("Best installed: " + MelodyTools::nameOf (bestLead), 1);
                for (size_t i = 0; i < leadIds.size(); ++i)
                {
                    leadSound.addItem (leadIds[i].second, (int) i + 2);
                    if (saved.leadSound == leadIds[i].first) leadSound.setSelectedId ((int) i + 2, juce::dontSendNotification);
                }
                if (leadSound.getSelectedId() == 0) leadSound.setSelectedId (1, juce::dontSendNotification);
                leadSound.setTooltip ("The melody player's instrument. For a real sax: Change instrument > Free SFZ instruments to download > Saxophones (MTG)");
                leadIntroToggle.setToggleState (saved.leadIntro, juce::dontSendNotification);
                leadIntroToggle.setTooltip ("In the Intro: the end of your chorus melody (from a track called Melody), or its own melody line on the chords");
                leadAnswerToggle.setToggleState (saved.leadAnswers, juce::dontSendNotification);
                leadAnswerToggle.setTooltip ("Short phrases where the singer rests (the piano and guitar leave these gaps to it)");
                for (juce::Component* c : { (juce::Component*) &leadToggle, (juce::Component*) &leadSound, (juce::Component*) &leadIntroToggle, (juce::Component*) &leadAnswerToggle })
                    addAndMakeVisible (c);
                answerToggle.setTooltip ("Where the singer rests (a track named Lead, Vocal or Melody), the piano, guitar or bass plays a short answer. Without a vocal yet: at the end of each 4-bar phrase");
                drumToggle.setTooltip ("A crash on each new section, an open hi-hat at the end of each phrase, soft ghost notes on the snare in the fuller sections");
                growthToggle.setTooltip ("The first verse is sparer (no guitar or organ yet), the last chorus lifts (louder, piano an octave up, crashes), and the band builds into each new section");
                sectionsToggle.setTooltip ("Verses, intro and outro are lighter; choruses, bridges and vamps are fuller (from the Sections lane)");
                fillsToggle.setTooltip ("In the bar before each new section: bass walk-up, piano run and a drum fill, then a crash");
                endingToggle.setTooltip ("On the last chord everyone plays together and holds it");
                keepToggle.setTooltip ("A band part you have changed (notes moved, deleted, the clip split) is kept when you make the band again");

                justButton.setTooltip ("Switch off the runs, fills, answers, growth and drum variety: the band plays only your chords, in the style's rhythm");
                justButton.onClick = [this]
                {
                    for (auto* t : { &fillsToggle, &answerToggle, &drumToggle, &growthToggle })
                        t->setToggleState (false, juce::dontSendNotification);
                    summary.setText ("Runs, fills, answers, growth and drum variety are off. Press \"Make the band\". \"Full band\" brings them back.", juce::dontSendNotification);
                };
                fullButton.setTooltip ("Back to the whole band: fills, growth, drum variety and normal levels (after \"Just my chords\" or \"Simple\")");
                fullButton.onClick = [this]
                {
                    for (auto* t : { &sectionsToggle, &fillsToggle, &endingToggle, &drumToggle, &growthToggle })
                        t->setToggleState (true, juce::dontSendNotification);
                    for (auto& lv : levels)
                        if (lv->getSelectedId() == 1) lv->setSelectedId (2, juce::dontSendNotification);
                    summary.setText ("Fills, growth, drum variety and normal levels are back. Press \"Make the band\".", juce::dontSendNotification);
                };
                addAndMakeVisible (fullButton);
                whereButton.setTooltip ("Choose which players play in each section, for example only piano and bass in the first verse");
                whereButton.setComponentID ("band.where");
                whereButton.onClick = [this] { showWhere(); };
                for (auto* b : { &justButton, &whereButton }) addAndMakeVisible (*b);

                humanise.setSliderStyle (juce::Slider::LinearHorizontal);
                humanise.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 22);
                humanise.setRange (0, 100, 1);
                humanise.setValue (juce::roundToInt (saved.humanise * 100.0f), juce::dontSendNotification);
                humanise.setTextValueSuffix (" %");
                humanise.setTooltip ("0 = exactly on the grid. Higher = small timing and strength differences, like real players");
                addAndMakeVisible (humanise);

                makeButton.onClick = [this] { make(); };
                removeButton.onClick = [this]
                {
                    if (editRef.get() == nullptr) return;
                    edit->getUndoManager().beginNewTransaction ("Remove the band");
                    const auto n = remove (*edit);
                    summary.setText (n > 0 ? "The band's clips were removed (Ctrl+Z brings them back)." : "There was no band to remove.", juce::dontSendNotification);
                    if (onChanged) onChanged();
                    update();
                };
                addAndMakeVisible (makeButton);
                addAndMakeVisible (removeButton);
                setSize (620, 604);
                update();
            }

            Settings current() const
            {
                Settings s;
                s.style = juce::jmax (0, styleBox.getSelectedId() - 1);
                for (int p = 0; p < numPlayers; ++p)
                {
                    s.players[p] = toggles[(size_t) p]->getToggleState();
                    s.level[p] = juce::jlimit (0, 2, levels[(size_t) p]->getSelectedId() - 1);
                    const auto ids = soundsFor (p);
                    const int si = sounds[(size_t) p]->getSelectedId() - 2;
                    s.sound[p] = si >= 0 && si < (int) ids.size() ? ids[(size_t) si] : juce::String();
                }
                s.followSections = sectionsToggle.getToggleState();
                s.fills = fillsToggle.getToggleState();
                s.ending = endingToggle.getToggleState();
                s.answer = answerToggle.getToggleState();
                s.drumVariation = drumToggle.getToggleState();
                s.growth = growthToggle.getToggleState();
                s.keepEdited = keepToggle.getToggleState();
                s.aroundMe = aroundToggle.getToggleState();
                s.sectionPlayers = sectionPlayers;
                s.humanise = (float) humanise.getValue() / 100.0f;
                s.lead = leadToggle.getToggleState();
                const int li = leadSound.getSelectedId() - 2;
                s.leadSound = li >= 0 && li < (int) leadIds.size() ? leadIds[(size_t) li].first : juce::String();
                s.leadIntro = leadIntroToggle.getToggleState();
                s.leadAnswers = leadAnswerToggle.getToggleState();
                return s;
            }

            // Who plays where: a menu of the song's sections, each with its players
            void showWhere()
            {
                if (editRef.get() == nullptr) return;
                juce::StringArray names;
                for (auto& sec : getSections (*edit)) names.addIfNotAlreadyThere (sec.name);
                juce::PopupMenu menu;
                if (names.isEmpty())
                {
                    menu.addItem (1, "Add sections (Verse, Chorus...) in the Sections lane first", false);
                }
                else
                {
                    menu.addSectionHeader ("Who plays in each section");
                    for (int n = 0; n < names.size(); ++n)
                    {
                        juce::PopupMenu sub;
                        const auto mask = sectionPlayers.count (names[n]) ? sectionPlayers[names[n]] : juce::String ("11111");
                        for (int p = 0; p < numPlayers; ++p)
                            sub.addItem (1000 + n * 10 + p, playerName (p), true, mask.length() <= p || mask[p] != '0');
                        sub.addSeparator();
                        sub.addItem (1000 + n * 10 + 9, "Everyone");
                        juce::StringArray silent;
                        for (int p = 0; p < numPlayers; ++p) if (mask.length() > p && mask[p] == '0') silent.add (playerName (p));
                        menu.addSubMenu (names[n] + (silent.isEmpty() ? juce::String() : "   (no " + silent.joinIntoString (", ").toLowerCase() + ")"), sub);
                    }
                    menu.addSeparator();
                    menu.addItem (2, "Everyone everywhere");
                }
                juce::Component::SafePointer<Panel> safe (this);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&whereButton), [safe, names] (int r)
                {
                    if (safe == nullptr || r == 0) return;
                    if (r == 2) safe->sectionPlayers.clear();
                    else if (r >= 1000)
                    {
                        const int n = (r - 1000) / 10, p = (r - 1000) % 10;
                        if (n < names.size())
                        {
                            auto mask = safe->sectionPlayers.count (names[n]) ? safe->sectionPlayers[names[n]] : juce::String ("11111");
                            while (mask.length() < numPlayers) mask << "1";
                            if (p == 9) mask = "11111";
                            else mask = mask.substring (0, p) + (mask[p] == '0' ? "1" : "0") + mask.substring (p + 1);
                            if (mask == "11111") safe->sectionPlayers.erase (names[n]);
                            else safe->sectionPlayers[names[n]] = mask;
                        }
                        safe->showWhere();              // keep the menu open for the next change
                    }
                    safe->update();
                    safe->summary.setText ("Press \"Make the band\" to hear it.", juce::dontSendNotification);
                });
            }

            void update()
            {
                if (editRef.get() == nullptr) return;
                const auto s = current();
                feel.setText (styles()[(size_t) s.style].feel, juce::dontSendNotification);

                const auto events = ChordTrack::getEvents (*edit);
                const auto sections = getSections (*edit);
                const auto key = getKey ? getKey() : Theory::Key();
                juce::String t;
                if (events.empty())
                    t << "The Chord Track is empty: add chords first, the band plays them.";
                else
                {
                    const auto bpb = getBpb ? getBpb() : 4.0;
                    t << "Plays your " << (int) events.size() << " chords in " << Theory::noteName (key.tonic, key.flats) << (key.minor ? " minor" : " major")
                      << ", bars " << (int) (events.front().start / bpb) + 1 << " to " << (int) std::ceil ((events.back().start + events.back().length) / bpb) << ". ";
                    for (const auto& kc : KeyChanges::get (*edit))
                        t << "Key change at bar " << (int) std::floor (kc.beat / bpb + 1.0e-6) + 1 << " to "
                          << KeyChanges::keyName (KeyChanges::shifted (key, kc.shift)) << ". ";
                    if (sections.empty()) t << "No sections: add Verse/Chorus in the Sections lane to get lighter verses and fills.";
                    else
                    {
                        juce::StringArray names;
                        for (auto& sec : sections) names.add (sec.name);
                        t << "Sections: " << names.joinIntoString (", ") << ".";
                    }
                }
                info.setText (t, juce::dontSendNotification);
                whereButton.setButtonText (sectionPlayers.empty() ? "Who plays where..." : "Who plays where... (" + juce::String ((int) sectionPlayers.size()) + " changed)");

                for (int p = 0; p < numPlayers; ++p)
                {
                    auto* track = findTrackFor (*edit, p);
                    bool edited = false;
                    if (track != nullptr) for (auto* c : track->getClips()) edited = edited || isEditedBandClip (*c);
                    toggles[(size_t) p]->setButtonText (playerName (p) + (track != nullptr ? "  > " + track->getName() : juce::String ("  > new track"))
                                                        + (edited ? "  (edited)" : ""));
                    levels[(size_t) p]->setEnabled (s.players[p]);
                    sounds[(size_t) p]->setEnabled (s.players[p]);
                }
                bool anyPlayer = s.lead;
                for (int pl = 0; pl < numPlayers; ++pl) anyPlayer = anyPlayer || s.players[pl];
                makeButton.setEnabled (! events.empty() && anyPlayer);
                if (! events.empty() && ! anyPlayer) info.setText (t + "\nTick the players you want: nothing plays until you choose.", juce::dontSendNotification);
                bool any = false;
                for (auto* tr : te::getAudioTracks (*edit))
                    for (auto* c : tr->getClips()) any = any || isBandClip (*c);
                removeButton.setEnabled (any);
            }

            void make()
            {
                if (editRef.get() == nullptr) return;
                const auto s = current();
                juce::String players;
                for (int p = 0; p < numPlayers; ++p) players << (s.players[p] ? "1" : "0");
                edit->state.setProperty ("gpsBandPlayers", players, nullptr);
                edit->getUndoManager().beginNewTransaction ("Backing band");
                const auto report = apply (*edit, getKey ? getKey() : Theory::Key(), getBpb ? getBpb() : 4.0, s, makeTrack, setSound);
                summary.setText (report + "  Press Play.", juce::dontSendNotification);
                if (onChanged) onChanged();
                update();
            }

            void paint (juce::Graphics& g) override
            {
                using namespace StudioColours;
                g.fillAll (card);
                g.setColour (textDim);
                g.setFont (studioFont (12.0f));
                for (auto& [r, label] : labels)
                    g.drawText (label, r, juce::Justification::centredLeft);
            }

            void resized() override
            {
                labels.clear();
                auto r = getLocalBounds().reduced (14, 10);
                title.setBounds (r.removeFromTop (26));
                info.setBounds (r.removeFromTop (36));
                r.removeFromTop (4);
                auto row = [&] (const juce::String& label, juce::Component& c, int h = 26)
                {
                    auto line = r.removeFromTop (h);
                    labels.push_back ({ line.removeFromLeft (90), label });
                    c.setBounds (line);
                    r.removeFromTop (4);
                };
                row ("Style", styleBox);
                feel.setBounds (r.removeFromTop (32).withTrimmedLeft (90));
                {
                    auto head = r.removeFromTop (18);
                    head.removeFromLeft (90);
                    labels.push_back ({ head.removeFromLeft (220), "Player and track" });
                    labels.push_back ({ head.removeFromLeft (96), "Plays" });
                    labels.push_back ({ head, "Sound" });
                    for (int p = 0; p < numPlayers; ++p)
                    {
                        auto line = r.removeFromTop (26);
                        if (p == 0) labels.push_back ({ line.withWidth (90), "Players" });
                        line.removeFromLeft (90);
                        toggles[(size_t) p]->setBounds (line.removeFromLeft (220));
                        levels[(size_t) p]->setBounds (line.removeFromLeft (90).reduced (0, 1));
                        line.removeFromLeft (6);
                        sounds[(size_t) p]->setBounds (line.reduced (0, 1));
                        r.removeFromTop (2);
                    }
                }
                {
                    // The melody player
                    auto line = r.removeFromTop (26);
                    labels.push_back ({ line.removeFromLeft (90), "Melody" });
                    leadToggle.setBounds (line.removeFromLeft (220));
                    line.removeFromLeft (96);
                    leadSound.setBounds (line.reduced (0, 1));
                    auto line2 = r.removeFromTop (24).withTrimmedLeft (90);
                    leadIntroToggle.setBounds (line2.removeFromLeft (line2.getWidth() / 2));
                    leadAnswerToggle.setBounds (line2);
                }
                r.removeFromTop (6);
                {
                    auto line = r.removeFromTop (26);
                    justButton.setBounds (line.removeFromLeft (130));
                    line.removeFromLeft (6);
                    fullButton.setBounds (line.removeFromLeft (100));
                    line.removeFromLeft (6);
                    whereButton.setBounds (line.removeFromLeft (190));
                }
                r.removeFromTop (6);
                auto twoColumns = [&] (juce::ToggleButton& a, juce::ToggleButton* b)
                {
                    auto line = r.removeFromTop (24);
                    a.setBounds (line.removeFromLeft (line.getWidth() / 2));
                    if (b != nullptr) b->setBounds (line);
                };
                twoColumns (fillsToggle, &answerToggle);
                twoColumns (drumToggle, &growthToggle);
                twoColumns (sectionsToggle, &endingToggle);
                twoColumns (keepToggle, &aroundToggle);
                r.removeFromTop (4);
                row ("Humanise", humanise);
                auto buttons = r.removeFromBottom (30);
                makeButton.setBounds (buttons.removeFromRight (150));
                buttons.removeFromRight (8);
                removeButton.setBounds (buttons.removeFromRight (150));
                r.removeFromBottom (6);
                summary.setBounds (r);
            }

        private:
            te::Edit* edit;
            te::SafeSelectable<te::Edit> editRef;
            std::function<Theory::Key()> getKey;
            std::function<double()> getBpb;
            TrackMaker makeTrack;
            std::function<void()> onChanged;
            SoundSetter setSound;
            std::map<juce::String, juce::String> sectionPlayers;
            juce::Label title, info, feel, summary;
            juce::ComboBox styleBox;
            std::vector<std::unique_ptr<juce::ToggleButton>> toggles;
            std::vector<std::unique_ptr<juce::ComboBox>> levels, sounds;
            juce::ToggleButton sectionsToggle { "Lighter verses, fuller choruses" },
                               fillsToggle { "Fills before each new section" },
                               endingToggle { "Ending: all hit the last chord" },
                               answerToggle { "Answer the singer (short runs)" },
                               drumToggle { "Drum variety (crash, open hat, ghosts)" },
                               growthToggle { "The song grows (sparer first verse)" },
                               keepToggle { "Keep the band parts I have edited" },
                               aroundToggle { "Leave out what I played myself" },
                               leadToggle { "Melody player (sax, flute...)" },
                               leadIntroToggle { "Plays the melody in the intro" },
                               leadAnswerToggle { "Answers between the sung lines" };
            juce::ComboBox leadSound;
            std::vector<std::pair<juce::String, juce::String>> leadIds;
            juce::Slider humanise;
            juce::TextButton makeButton { "Make the band" }, removeButton { "Remove the band" },
                             justButton { "Just my chords" }, fullButton { "Full band" }, whereButton { "Who plays where..." };
            std::vector<std::pair<juce::Rectangle<int>, juce::String>> labels;
        };
    }

    std::unique_ptr<juce::Component> createPanel (te::Edit& edit, std::function<Theory::Key()> getKey, std::function<double()> getBpb,
                                                  TrackMaker makeTrack, std::function<void()> onChanged, SoundSetter setSound)
    {
        return std::make_unique<Panel> (edit, std::move (getKey), std::move (getBpb), std::move (makeTrack), std::move (onChanged), std::move (setSound));
    }
}
