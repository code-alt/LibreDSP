// What Racket, Prowl, Lilt and Swoon promise, checked against material with known answers.
// Included by lab.cpp, whose helpers it uses.
#pragma once

std::unique_ptr<Plugin> makeOne (const juce::String& name)
{
    for (auto make : Registry::all()) if (auto p = make(); p->getName() == name) return p;
    return {};
}

std::vector<Note> starts (const std::vector<Note>& notes)
{
    std::vector<Note> on;
    for (auto& n : notes) if (n.message.isNoteOn()) on.push_back (n);
    return on;
}

void say (bool ok, const juce::String& what) { if (ok) std::cout << "    " << what << std::endl; check (ok, what); }

Audio silence (int length) { Audio a (2, length); a.clear(); return a; }

void testListening()
{
    std::cout << "Listening" << std::endl;
    constexpr double bpm = 120, sr = 48000;
    constexpr int barLength = 96000;
    const int bars = labsong::songBars();
    const auto song = labsong::makeSong (sr, bpm);

    for (juce::String name : { "Racket", "Prowl" })
    {
        auto p = makeOne (name);
        auto* player = dynamic_cast<Player*> (p.get());
        Head head;
        p->setParam ("mix", 1);
        p->setParam ("loose", 0);
        start (*p, head, sr, 480);
        auto a = song;
        std::vector<Note> live;
        run (*p, head, a, 480, nullptr, nullptr, nullptr, &live);
        const auto liveOn = starts (live);
        const double entry = liveOn.empty() ? 0 : (double) liveOn[0].at / barLength;
        say (entry > 0.9 && entry < 2.1, name + ": listens for a bar, then comes in at bar " + juce::String (entry + 1, 2));

        Player::View view, other;
        uint32_t version = 0, fresh = 0;
        player->refresh (view, version);
        if (name == "Racket")
        {
            juce::String form;
            std::vector<int> wanted, got;
            int at = 0;
            for (auto& part : labsong::form()) { wanted.push_back (at); at += part.bars; }
            for (auto& s : view.shape.sections) { got.push_back (s.start); form << juce::String::charToString ((juce::juce_wchar) ('A' + s.letter)) << s.start + 1 << " (" << juce::String (s.energy, 2) << ") "; }
            say (got == wanted, "Hears where sections start: " + form.trim());
            const auto& s = view.shape.sections;
            say (s.size() == 6 && s[1].letter == s[3].letter && s[2].letter == s[4].letter && s[1].letter != s[2].letter && s[2].energy > s[1].energy + 0.2f, "Knows the verses match, the choruses match, and the chorus is bigger");
            const auto k = view.shape.key;
            say ((k.root == 9 && k.minor) || (k.root == 0 && ! k.minor), "Finds the key: " + juce::String (noteName (k.root)) + (k.minor ? " minor" : " major"));
            int right = 0;
            for (int b = 0; b < bars; ++b)
                for (auto& c : view.shape.chords[(size_t) b])
                {
                    const auto real = labsong::chordAt (b);
                    right += c.root == real.root && (c.quality == Quality::minor || c.quality == minor7) == (real.quality == Quality::minor) ? 1 : 0;
                }
            say (right >= bars * 2 * 9 / 10, "Names " + juce::String (right) + " of " + juce::String (bars * 2) + " chords correctly");
        }

        // From the top again, knowing the song. Twice, with different block sizes: it has to play the same thing.
        std::vector<Note> second, third;
        for (int pass = 0; pass < 2; ++pass)
        {
            head.playing = false;
            auto gap = silence (4800);
            run (*p, head, gap, 480);
            head.playing = true;
            head.ppq = 0;
            a = song;
            run (*p, head, a, pass == 0 ? 480 : 96, nullptr, nullptr, nullptr, pass == 0 ? &second : &third);
        }
        const auto known = starts (second), again = starts (third);
        say (! known.empty() && known[0].at < 2000, name + ": plays from the first beat once it knows the song");
        int same = 0;
        for (size_t i = 0; i < std::min (known.size(), again.size()); ++i) same += known[i].message.getNoteNumber() == again[i].message.getNoteNumber() && std::abs (known[i].at - again[i].at) < 40 ? 1 : 0;
        say (same > (int) known.size() * 95 / 100 && known.size() < again.size() * 1.05 + 1, name + ": plays the same thing every time, " + juce::String (same) + " of " + juce::String ((int) known.size()) + " notes");

        auto count = [&] (int from, int to, auto want) { int n = 0; for (auto& e : known) if (e.at >= from * barLength - 2000 && e.at < to * barLength - 2000 && want (e)) ++n; return n; };
        auto any = [] (const Note&) { return true; };
        const float verse = (float) count (4, 11, any) / 7, chorus = (float) count (12, 19, any) / 7;
        say (chorus > verse * 1.05f, name + ": " + juce::String (verse, 1) + " notes a bar in the verse, " + juce::String (chorus, 1) + " in the chorus");
        if (name == "Racket")
        {
            int marked = 0;
            for (int b : { 12, 28 }) marked += count (b, b + 1, [&] (const Note& e) { return e.message.getNoteNumber() == 49 && std::abs (e.at - b * barLength) < 3000; });
            say (marked == 2, "Racket: crashes into both choruses");
            auto loose = [] (const Note& e) { const int n = e.message.getNoteNumber(); return n == 38 || n == 41 || n == 45 || n == 47 || n == 50; };
            const int filled = count (11, 12, loose), plain = count (9, 10, loose);
            say (filled > plain, "Racket: fills into the chorus, " + juce::String (filled) + " snare and tom hits against " + juce::String (plain) + " in an ordinary bar");
            p->setParam ("lockin", 1);
            p->setParam ("spice", 0);
            Moment m;
            int found = 0;
            for (auto& h : player->hitsFor (14, m)) if (h.what == 36 && (std::fabs (h.at - 6) < 0.3f || std::fabs (h.at - 10) < 0.3f)) ++found;
            say (found == 2, "Racket: locked in, the kick plays the song's own rhythm");
        }
        else
            for (bool first : { true, false })
            {
                int roots = 0, total = 0;
                for (int b = 2; b < bars - 1; ++b)
                    for (auto& e : first ? liveOn : known)
                        if (std::abs (e.at - b * barLength) < 3000) { ++total; const bool good = e.message.getNoteNumber() % 12 == labsong::chordAt (b).root; roots += good ? 1 : 0; break; }
                say (total > bars * 2 / 3 && roots >= total * (first ? 7 : 9) / 10, juce::String ("Prowl: ") + (first ? "hearing it for the first time" : "knowing the song") + ", " + juce::String (roots) + " of " + juce::String (total) + " downbeats are the right root");
            }

        juce::MemoryBlock saved;
        p->getStateInformation (saved);
        auto q = makeOne (name);
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        dynamic_cast<Player*> (q.get())->refresh (other, fresh);
        player->refresh (view, version);
        say (other.song.end() == bars && other.shape.sections.size() == view.shape.sections.size(), name + ": the song is saved with the project, in " + juce::String ((int) saved.getSize() / 1024) + " kB");

        const auto file = player->writeMidi (0, bars);
        juce::MidiFile midi;
        juce::FileInputStream in (file);
        say (in.openedOk() && midi.readFrom (in) && midi.getNumTracks() == 1 && midi.getTrack (0)->getNumEvents() > 100, name + ": hands over " + file.getFileName());

        // A bounce dropped on the window teaches it the same thing.
        const auto bounce = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("LibreDSP lab bounce.wav");
        save (song, sr, bounce);
        auto w = makeOne (name);
        head.playing = false;
        start (*w, head, sr, 480);
        auto gap = silence (480);
        run (*w, head, gap, 480);
        dynamic_cast<Player*> (w.get())->learn (bounce);
        w->settle();
        fresh = 0;
        dynamic_cast<Player*> (w.get())->refresh (other, fresh);
        say (other.song.end() == bars && other.shape.sections.size() == 6, name + ": learns " + juce::String (other.song.end()) + " bars from a dropped file");
        bounce.deleteFile();

        // Round a four-bar loop: no gaps, no doubled downbeats.
        head.playing = true;
        std::vector<Note> looped;
        for (int round = 0; round < 3; ++round)
        {
            head.ppq = 48;
            Audio loop (2, barLength * 4);
            for (int c = 0; c < 2; ++c) loop.copyFrom (c, 0, song, c, 12 * barLength, barLength * 4);
            std::vector<Note> sent;
            run (*p, head, loop, 500, nullptr, nullptr, nullptr, &sent);
            for (auto& n : sent) looped.push_back ({ n.at + round * barLength * 4, n.message });
        }
        const auto round = starts (looped);
        int doubled = 0, downbeats = 0;
        for (size_t i = 0; i < round.size(); ++i)
        {
            if (std::abs (round[i].at - barLength * 4) < 2500 && (name == "Prowl" || round[i].message.getNoteNumber() == 36)) ++downbeats;
            for (size_t j = i + 1; j < round.size() && round[j].at - round[i].at < 700; ++j) doubled += round[i].message.getNoteNumber() == round[j].message.getNoteNumber() ? 1 : 0;
        }
        say (doubled == 0 && downbeats == 1, name + ": loops without a gap or a double hit (" + juce::String (downbeats) + " downbeat, " + juce::String (doubled) + " doubled)");

        // Jam: no transport at all.
        auto j = makeOne (name);
        Head still;
        still.playing = false;
        j->setParam ("jam", 1);
        start (*j, still, sr, 256);
        auto jam = silence (barLength * 10);
        for (int c = 0; c < 2; ++c) jam.copyFrom (c, 20000, song, c, 12 * barLength, barLength * 6);
        std::vector<Note> jammed;
        run (*j, still, jam, 256, nullptr, nullptr, nullptr, &jammed);
        const auto on = starts (jammed);
        say (! on.empty() && on.front().at < 20000 + barLength * 1.2 && on.back().at < 20000 + barLength * 7.2 && on.back().at > 20000 + barLength * 5, name + ": jams along with the project stopped, and stops when you do");
    }

    // A kick sent to Prowl gets an answer.
    auto p = makeOne ("Prowl");
    Head head;
    p->setParam ("notes", 1);
    p->setParam ("lockin", 1);
    start (*p, head, sr, 256);
    auto a = song;
    std::vector<Note> kicks, sent;
    for (int b = 13; b < 18; ++b) for (int s : { 0, 3, 7, 11 }) kicks.push_back ({ b * barLength + s * 6000, juce::MidiMessage::noteOn (10, 36, 0.9f) });
    run (*p, head, a, 256, nullptr, nullptr, &kicks, &sent);
    int answered = 0;
    for (auto& k : kicks) for (auto& n : sent) if (n.message.isNoteOn() && std::abs (n.at - k.at) < 700) { ++answered; break; }
    say (answered == (int) kicks.size(), "Prowl: plays along with " + juce::String (answered) + " of " + juce::String ((int) kicks.size()) + " kicks sent to it");
}

void set (Plugin& p, const std::vector<Setting>& settings) { for (auto& s : settings) p.setParam (s.id, s.value); }

void testVoices()
{
    std::cout << "Voices" << std::endl;
    for (int low : { 0, 1 })
        for (float sung : { 57.0f, 69.0f })
        {
            float worst = 0, roughest = 1;
            int worstNote = 0, roughNote = 0;
            for (int note : { 36, 40, 43, 48, 55, 60, 64, 69, 76, 81 })
            {
                auto p = makeOne ("Lilt");
                Head head;
                set (*p, { { "mix", 1 }, { "playby", 1 }, { "human", 0 }, { "follow", 0 }, { "spread", 0 }, { "glide", 0 }, { "low", (float) low } });
                start (*p, head, 48000, 128);
                auto a = labsong::makeVoice (48000, { sung, sung, sung, sung }, 0.5);
                const std::vector<Note> keys { { 4800, juce::MidiMessage::noteOn (1, note, 1.0f) } };
                run (*p, head, a, 128, nullptr, nullptr, &keys);
                for (double t : { 0.7, 1.1, 1.5 })
                {
                    const auto [pitch, clean] = labsong::pitchAt (a, 48000, t, (float) note);
                    if (const float off = 100 * std::fabs (pitch - (float) note); off > worst) { worst = off; worstNote = note; }
                    if (clean < roughest) { roughest = clean; roughNote = note; }
                }
            }
            say (worst < 12 && roughest > 0.93f, "Lilt" + juce::String (low ? ", low latency" : "") + ": singing note " + juce::String (sung, 0) + ", harmonies from C2 to A5 are within " + juce::String (worst, 1) + " cents (note " + juce::String (worstNote)
                     + "); the roughest repeats to " + juce::String (100 * roughest, 1) + "% (note " + juce::String (roughNote) + ")");
        }
    {
        // Sings a scale by itself; thirds have to stay in the key.
        auto p = makeOne ("Lilt");
        Head head;
        set (*p, { { "mix", 1 }, { "key", 1 }, { "part2", 0 }, { "human", 0 }, { "follow", 0 }, { "spread", 0 }, { "glide", 0 } });
        start (*p, head, 48000, 256);
        const float third[8] { 64, 65, 67, 69, 71, 72, 74, 76 };
        auto a = labsong::makeVoice (48000, { 60, 62, 64, 65, 67, 69, 71, 72 }, 0.5);
        run (*p, head, a, 256);
        int right = 0;
        for (int i = 0; i < 8; ++i) right += std::fabs (labsong::pitchAt (a, 48000, i * 0.5 + 0.3, third[i]).first - third[i]) < 0.2f ? 1 : 0;
        say (right == 8, "Lilt: follows a C major scale in thirds, " + juce::String (right) + " of 8 notes right");
    }
    {
        // The harmony has to start when the voice does, and an s has to get through.
        auto p = makeOne ("Lilt");
        Head head;
        set (*p, { { "mix", 1 }, { "playby", 1 }, { "human", 0 }, { "spread", 0 }, { "consonants", 1 } });
        start (*p, head, 48000, 256);
        const auto dry = labsong::makeVoice (48000, { -1, 57, 0, 57, -1, -1 }, 0.4);
        auto a = dry;
        const std::vector<Note> keys { { 0, juce::MidiMessage::noteOn (1, 64, 1.0f) } };
        run (*p, head, a, 256, nullptr, nullptr, &keys);
        const int late = p->getLatencySamples();
        auto first = [] (const Audio& x) { const float top = peakOf (x) * 0.1f; for (int i = 0; i < x.getNumSamples(); ++i) if (std::fabs (x.getSample (0, i)) > top) return i; return -1; };
        const double lag = 1000.0 * (first (a) - late - first (dry)) / 48000;
        say (std::fabs (lag) < 25, "Lilt: harmonies start " + juce::String (lag, 1) + " ms after the voice, with " + juce::String (1000.0 * late / 48000, 0) + " ms reported");
        say (rmsOf (a, 43200 + late, 9600) > 0.1f * rmsOf (dry, 43200, 9600), "Lilt: consonants get through");
        say (rmsOf (a, 100800, 9600) < 1.0e-4f, "Lilt: goes quiet when you do");
        p->setParam ("hold", 1);
        a = dry;
        start (*p, head, 48000, 256);
        run (*p, head, a, 256, nullptr, nullptr, &keys);
        say (rmsOf (a, 100800, 9600) > 0.25f * rmsOf (a, 28800, 9600), "Lilt: Hold keeps the vowel ringing");
    }
    {
        auto p = makeOne ("Swoon");
        Head head;
        set (*p, { { "strum", 0 }, { "colour", 0.3f }, { "strange", 0 }, { "keys", 0 } });
        start (*p, head, 48000, 256);
        // Chords all over C major: only its notes may come out, and the hands should hardly move.
        static constexpr int walk[14] { 60, 65, 67, 57, 62, 67, 60, 64, 69, 65, 62, 71, 64, 60 };
        std::vector<Note> keys, sent;
        for (int i = 0; i < 14; ++i)
        {
            keys.push_back ({ i * 24000, juce::MidiMessage::noteOn (1, walk[i], 0.8f) });
            keys.push_back ({ i * 24000 + 20000, juce::MidiMessage::noteOff (1, walk[i]) });
        }
        auto a = silence (48000 * 8);
        run (*p, head, a, 256, nullptr, nullptr, &keys, &sent);
        int wrong = 0;
        float moved = 0;
        std::vector<int> last;
        for (int i = 0; i < 14; ++i)
        {
            std::vector<int> chord;
            for (auto& n : sent)
                if (n.message.isNoteOn() && std::abs (n.at - i * 24000) < 400)
                {
                    wrong += inKey (n.message.getNoteNumber(), { 0, false, 1 }) ? 0 : 1;
                    if (n.message.getNoteNumber() > 47) chord.push_back (n.message.getNoteNumber());
                }
            std::sort (chord.begin(), chord.end());
            if (! chord.empty() && ! last.empty()) moved += std::fabs ((float) chord.back() - (float) last.back()) / 13;
            wrong += chord.size() < 3 ? 1 : 0;
            last = chord;
        }
        say (wrong == 0 && balanced (sent), "Swoon: fourteen chords in C major without a wrong note");
        say (moved < 4, "Swoon: the top note moves " + juce::String (moved, 1) + " semitones between chords on average");
    }
}

// Swoon's held keys and inversions, Racket's note map, and what the styles, scales and lines promise.
void testHands()
{
    std::cout << "Hands" << std::endl;
    constexpr int barLength = 96000;
    auto on = [] (int at, int note, float v = 0.8f) { return Note { at, juce::MidiMessage::noteOn (1, note, v) }; };
    auto off = [] (int at, int note) { return Note { at, juce::MidiMessage::noteOff (1, note) }; };
    auto play = [] (Plugin& p, Head& head, int length, const std::vector<Note>& keys) { std::vector<Note> sent; auto a = silence (length); run (p, head, a, 256, nullptr, nullptr, &keys, &sent); return sent; };
    // Plays, then stops the project, so notes still sounding get their ending.
    auto finish = [&] (Plugin& p, Head& head, int length) { auto sent = play (p, head, length, {}); head.playing = false; for (auto n : play (p, head, 9600, {})) { n.at += length; sent.push_back (n); } return sent; };
    auto numbers = [] (const std::vector<Note>& notes) { std::vector<int> v; for (auto& n : starts (notes)) v.push_back (n.message.getNoteNumber()); std::sort (v.begin(), v.end()); return v; };
    const std::vector<Setting> bare { { "strum", 0 }, { "strange", 0 }, { "bass", 0 }, { "open", 0 }, { "smooth", 0 } };
    {
        enum { maj = 24, min, sus2, sus4, dim, aug, six, seven, maj7, nine, eleven };
        struct Case { std::vector<int> held; int key; std::vector<int> want; };
        const Case cases[] { { {}, 60, { 60, 64, 67 } }, { {}, 62, { 62, 65, 69 } }, { {}, 71, { 71, 74, 77 } }, { { min }, 60, { 60, 63, 67 } }, { { maj }, 62, { 62, 66, 69 } }, { { sus4 }, 60, { 60, 65, 67 } }, { { sus2 }, 60, { 60, 62, 67 } }, { { sus2, seven }, 60, { 60, 62, 67, 70 } },
                             { { dim, seven }, 60, { 60, 63, 66, 69 } }, { { aug }, 60, { 60, 64, 68 } }, { { seven }, 60, { 60, 64, 67, 70 } }, { { maj7 }, 60, { 60, 64, 67, 71 } }, { { min, maj7 }, 60, { 60, 63, 67, 71 } },
                             { { nine }, 60, { 60, 64, 67, 71, 74 } }, { { nine }, 67, { 67, 71, 74, 77, 81 } }, { { nine }, 64, { 64, 67, 71, 74, 78 } }, { { min, nine }, 60, { 60, 63, 67, 70, 74 } }, { { six, nine }, 60, { 60, 64, 67, 69, 74 } },
                             { { maj7 }, 62, { 62, 66, 69, 73 } }, { { maj7 }, 71, { 71, 75, 78, 82 } }, { { min, maj7 }, 62, { 62, 65, 69, 73 } }, { { seven }, 62, { 62, 65, 69, 72 } }, { { sus4, seven }, 67, { 67, 72, 74, 77 } }, { { eleven }, 67, { 67, 74, 77, 81, 84 } }, { { eleven }, 62, { 62, 65, 72, 76, 79 } }, { { min, eleven }, 60, { 60, 63, 70, 74, 77 } }, { { six, seven }, 60, { 60, 64, 67, 70, 81 } } };
        int right = 0, all = 0;
        for (auto& c : cases)
        {
            auto p = makeOne ("Swoon");
            Head head;
            set (*p, bare);
            p->setParam ("colour", 1);   // must make no difference to held keys
            start (*p, head, 48000, 256);
            std::vector<Note> keys;
            for (int k : c.held) keys.push_back (on (100, k));
            keys.push_back (on (3000, c.key));
            const auto got = numbers (play (*p, head, 12000, keys));
            ++all;
            right += got == c.want ? 1 : 0;
            if (got != c.want) { std::cout << "    key " << c.key << " with"; for (int k : c.held) std::cout << " " << k; std::cout << " gave"; for (int k : got) std::cout << " " << k; std::cout << std::endl; }
        }
        say (right == all, "Swoon: " + juce::String (right) + " of " + juce::String (all) + " chords built by holding keys are exactly right");
    }
    {
        auto p = makeOne ("Swoon");
        Head head;
        set (*p, bare);
        start (*p, head, 48000, 256);
        const auto sent = play (*p, head, 96000, { on (1000, 60), on (20000, 25), on (30000, 31), off (40000, 25), off (41000, 31), off (60000, 60), on (70000, 60), off (80000, 60) });
        std::vector<int> order;
        for (auto& n : starts (sent)) order.push_back (n.message.getNoteNumber());
        const std::vector<int> want { 60, 64, 67, 63, 70, 60, 64, 67 };
        say (order == want && balanced (sent), "Swoon: a key held late changes only the notes that differ, and letting go of it leaves the chord alone");
        for (int mode : { 0, 1, 2, 3 })
        {
            auto r = makeOne ("Swoon");
            set (*r, bare);
            r->setParam ("keys", (float) mode);
            r->setParam ("colour", 0);
            Head third;
            start (*r, third, 48000, 256);
            const int below = 12 + 12 * std::max (1, mode) - 1;
            const auto quiet = play (*r, third, 24000, { on (1000, 21), on (2000, below - 1), on (3000, below), off (6000, 21), off (7000, below - 1), off (8000, below) });
            const auto held = numbers (play (*r, third, 24000, { on (1000, below), on (3000, 72), off (9000, below), off (12000, 72) }));
            say (quiet.empty() && held == std::vector<int> { 72, 76, 79 }, "Swoon: Keys setting " + juce::String (mode) + ", notes from " + juce::String (below) + " down do nothing");
        }
        auto q = makeOne ("Swoon");
        set (*q, bare);
        q->setParam ("keys", 0);
        q->setParam ("colour", 0);
        Head other;
        start (*q, other, 48000, 256);
        say (numbers (play (*q, other, 12000, { on (1000, 26) })) == std::vector<int> { 26, 29, 33 }, "Swoon: with Auto Chords the lowest keys are ordinary keys");
    }
    for (float turning : { 0.0f, 0.5f, 1.0f })
        for (float open : { 0.0f, 0.3f, 0.7f })
        {
            auto p = makeOne ("Swoon");
            Head head;
            set (*p, bare);
            set (*p, { { "smooth", turning }, { "open", open } });
            start (*p, head, 48000, 256);
            static constexpr int walk[10] { 60, 65, 67, 72, 84, 60, 62, 86, 59, 60 };
            float most = 0, leap = 0;
            int stands = 0;
            std::vector<Note> keys;
            for (int i = 0; i < 10; ++i) { keys.push_back (on (i * 12000, walk[i])); keys.push_back (off (i * 12000 + 9000, walk[i])); }
            const auto sent = play (*p, head, 125000, keys);
            for (int i = 0; i < 10; ++i)
            {
                float mean = 0;
                int count = 0, lowest = 127;
                for (auto& n : starts (sent)) if (std::abs (n.at - i * 12000) < 400) { mean += (float) n.message.getNoteNumber(); lowest = std::min (lowest, n.message.getNoteNumber()); ++count; }
                const float off2 = std::fabs (mean / (float) std::max (1, count) - (float) walk[i] - 3.5f - (open > 0.2f ? 4.0f : 0.0f));
                most = std::max (most, off2);
                if (i > 0 && std::abs (walk[i] - walk[i - 1]) > 7) leap = std::max (leap, off2);
                stands += lowest == walk[i] ? 1 : 0;
            }
            say (balanced (sent) && leap < 4.6f && most < 7.5f && (turning > 0 || stands == 10), "Swoon: Inversions at " + juce::String ((int) (100 * turning)) + "%, Open at " + juce::String ((int) (100 * open)) + "%: " + juce::String (stands) + " of 10 chords stand on their root, big jumps land within " + juce::String (leap, 1) + " semitones");
        }
    {
        // C F G Am C, close together: the more inversions, the less the hands travel.
        static constexpr int walk[5] { 60, 65, 67, 69, 60 };
        float travel[3] {};
        for (int t = 0; t < 3; ++t)
        {
            auto p = makeOne ("Swoon");
            Head head;
            set (*p, bare);
            p->setParam ("smooth", 0.5f * (float) t);
            start (*p, head, 48000, 256);
            std::vector<Note> keys;
            for (int i = 0; i < 5; ++i) { keys.push_back (on (i * 12000, walk[i])); keys.push_back (off (i * 12000 + 9000, walk[i])); }
            const auto got = starts (play (*p, head, 60000, keys));
            float before = 0;
            for (int i = 0; i < 5; ++i)
            {
                float mean = 0;
                for (auto& n : got) if (std::abs (n.at - i * 12000) < 400) mean += (float) n.message.getNoteNumber() / 3;
                if (i > 0) travel[t] += std::fabs (mean - before) / 4;
                before = mean;
            }
        }
        say (travel[0] > travel[1] + 1 && travel[1] >= travel[2] - 0.01f && travel[2] < 2.5f, "Swoon: C F G Am C moves " + juce::String (travel[0], 1) + ", " + juce::String (travel[1], 1) + " and " + juce::String (travel[2], 1) + " semitones a chord with Inversions at 0, 50 and 100%");
    }
    {
        auto p = makeOne ("Racket");
        Head head;
        p->setParam ("note36", 60);
        p->setParam ("note42", 61);
        start (*p, head, 48000, 256);
        const auto sent = finish (*p, head, barLength * 8);
        const auto notes = numbers (sent);
        auto has = [&] (int n) { return std::find (notes.begin(), notes.end(), n) != notes.end(); };
        const auto file = dynamic_cast<Player*> (p.get())->writeMidi (0, 4);
        juce::MidiFile midi;
        if (auto in = file.createInputStream()) midi.readFrom (*in);
        bool inFile = false, oldInFile = false;
        if (midi.getNumTracks() > 0) for (auto* e : *midi.getTrack (0)) if (e->message.isNoteOn()) { inFile |= e->message.getNoteNumber() == 60; oldInFile |= e->message.getNoteNumber() == 36; }
        say (has (60) && has (61) && ! has (36) && ! has (42) && balanced (sent) && inFile && ! oldInFile, "Racket: drums send the notes you gave them, live and dragged");
        auto q = makeOne ("Racket");
        Head other;
        set (*q, { { "auto", 0 }, { "note36", 60 } });
        start (*q, other, 48000, 256);
        std::vector<Note> back;
        auto a = silence (24000);
        const std::vector<Note> keys { on (1000, 60) };
        run (*q, other, a, 256, nullptr, nullptr, &keys, &back);
        say (numbers (back) == std::vector<int> { 60 } && rmsOf (a, 1000, 6000) > 0.02f, "Racket: and plays the same drum when that note comes back in");
    }
    for (juce::String name : { "Racket", "Prowl" })
    {
        std::vector<std::vector<int>> seen;
        int same = 0, empty = 0, broken = 0;
        for (int s = 0; s < kStyles; ++s)
        {
            auto p = makeOne (name);
            Head head;
            set (*p, { { "style", (float) (s + 1) }, { "loose", 0 }, { "key", 1 } });
            start (*p, head, 48000, 256);
            const auto sent = finish (*p, head, barLength * 12);
            std::vector<int> part;
            for (auto& n : starts (sent)) part.push_back (n.at / 3000 * 128 + n.message.getNoteNumber());
            empty += part.size() < 12 ? 1 : 0;
            broken += balanced (sent) ? 0 : 1;
            same += std::find (seen.begin(), seen.end(), part) != seen.end() ? 1 : 0;
            seen.push_back (part);
        }
        say (same == 0 && empty == 0 && broken == 0, name + ": all " + juce::String (kStyles) + " styles play, and no two play the same thing" + (same + empty + broken > 0 ? " (" + juce::String (same) + " same, " + juce::String (empty) + " empty, " + juce::String (broken) + " stuck)" : juce::String()));
    }
    {
        // Am F C G as notes. With Roots all the way up, nothing but roots, whatever the style or line.
        static constexpr int roots[4] { 9, 5, 0, 7 }, third[4] { 3, 4, 4, 4 };
        std::vector<Note> keys;
        for (int b = 0; b < 8; ++b) for (int k : { 0, third[b % 4], 7 }) { keys.push_back (on (b * barLength, 48 + roots[b % 4] + k)); keys.push_back (off (b * barLength + 90000, 48 + roots[b % 4] + k)); }
        std::stable_sort (keys.begin(), keys.end(), [] (auto& x, auto& y) { return x.at < y.at; });
        int stray = 0, total = 0;
        std::vector<int> others;
        for (int s = 0; s < kStyles + 4; ++s)
        {
            auto p = makeOne ("Prowl");
            Head head;
            set (*p, { { "style", (float) (s % kStyles + 1) }, { "loose", 0 }, { "glide", 0 }, { "roots", 1 }, { "line", s < kStyles ? 0.0f : (float) (s - kStyles + 1) } });
            start (*p, head, 48000, 256);
            for (auto& n : starts (play (*p, head, barLength * 8, keys))) { ++total; stray += n.message.getNoteNumber() % 12 != roots[n.at / barLength % 4] ? 1 : 0; }
        }
        say (stray == 0 && total > 500, "Prowl: Roots at 100% plays nothing but roots in every style and line, " + juce::String (total) + " notes");
        // Every scale, on a key of its own with no chords: nothing outside it.
        static const std::vector<int> scales[11] { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 },
                                                   { 0, 1, 3, 5, 6, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 } };
        int outside = 0, heard = 0;
        for (int s = 0; s < 11; ++s)
            for (int line : { 0, 1, 2, 3, 5 })
            {
                auto p = makeOne ("Prowl");
                Head head;
                set (*p, { { "style", 1 }, { "key", 3 }, { "scale", (float) (s + 1) }, { "line", (float) line }, { "roots", line == 0 ? 0.62f : 0.3f }, { "busy", 0.8f } });
                start (*p, head, 48000, 256);
                for (auto& n : starts (play (*p, head, barLength * 8, {}))) { ++heard; if (std::find (scales[s].begin(), scales[s].end(), (n.message.getNoteNumber() - 2 + 120) % 12) == scales[s].end()) { ++outside; if (outside < 6) std::cout << "    scale " << s + 1 << " line " << line << " played " << (n.message.getNoteNumber() - 2) % 12 << std::endl; } }
            }
        say (outside == 0 && heard > 500, "Prowl: stays inside every scale you pick, " + juce::String (heard) + " notes");
        // Pedal holds one note under moving chords, walking puts one on every beat.
        for (int line : { 4, 5 })
        {
            auto p = makeOne ("Prowl");
            Head head;
            set (*p, { { "style", (float) (swingTime + 1) }, { "loose", 0 }, { "glide", 0 }, { "roots", 0.6f }, { "busy", 0.5f }, { "key", 1 }, { "line", (float) line } });
            start (*p, head, 48000, 256);
            const auto got = starts (play (*p, head, barLength * 8, keys));
            int fine = 0;
            for (auto& n : got) fine += line == 5 ? n.message.getNoteNumber() % 12 == 0 : n.at % 24000 < 700 || n.at % 24000 > 23300;
            say (fine == (int) got.size() && got.size() > 10 && (line == 5 || got.size() == 32), juce::String ("Prowl: ") + (line == 4 ? "Walking puts a note on every beat, " : "Pedal stays put while the chords move, ") + juce::String (fine) + " of " + juce::String ((int) got.size()));
        }
    }
}

// Prowl, Racket and Swoon as instruments: with no audio at all, from the keys, and in tune.
void testInstruments()
{
    std::cout << "Instruments" << std::endl;
    constexpr int barLength = 96000;
    auto on = [] (int at, int note, float v = 0.8f, int channel = 1) { return Note { at, juce::MidiMessage::noteOn (channel, note, v) }; };
    auto off = [] (int at, int note, int channel = 1) { return Note { at, juce::MidiMessage::noteOff (channel, note) }; };
    auto play = [] (Plugin& p, Head& head, int length, const std::vector<Note>& keys, std::vector<Note>& sent, int block = 256) { auto a = silence (length); run (p, head, a, block, nullptr, nullptr, &keys, &sent); return a; };

    {
        auto p = makeOne ("Racket");
        Head head;
        start (*p, head, 48000, 256);
        std::vector<Note> sent;
        const auto a = play (*p, head, barLength * 16, {}, sent);
        const auto hits = starts (sent);
        say (! hits.empty() && hits[0].at < 2000 && hits.size() > 100 && rmsOf (a) > 0.02f, "Racket: with nothing to hear it plays a beat of its own, " + juce::String ((int) hits.size()) + " hits in 16 bars");

        // Then a song turns up.
        const auto song = labsong::makeSong (48000, 120);
        Audio more (2, barLength * 6);
        for (int c = 0; c < 2; ++c) more.copyFrom (c, 0, song, c, 12 * barLength, more.getNumSamples());
        std::vector<Note> after;
        run (*p, head, more, 256, nullptr, nullptr, nullptr, &after);
        const auto joined = starts (after);
        say (! joined.empty() && joined.back().at > barLength * 5 && std::none_of (joined.begin(), joined.end(), [] (auto& n) { return n.at > 3000 && n.at < barLength - 5000; }), "Racket: when a song turns up it stops to listen for a bar, then joins in");
    }
    for (juce::String name : { "Racket", "Prowl" })
    {
        // A dropped bounce and nothing connected.
        const auto song = labsong::makeSong (48000, 120);
        const auto bounce = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("LibreDSP lab bounce.wav");
        save (song, 48000, bounce);
        auto p = makeOne (name);
        auto* player = dynamic_cast<Player*> (p.get());
        Head head;
        head.playing = false;
        start (*p, head, 48000, 256);
        std::vector<Note> sent, again;
        play (*p, head, 512, {}, sent);
        player->learn (bounce);
        p->settle();
        bounce.deleteFile();
        head.playing = true;
        head.ppq = 0;
        play (*p, head, barLength * labsong::songBars(), {}, sent);
        head.ppq = 0;
        play (*p, head, barLength * labsong::songBars(), {}, again);
        const auto first = starts (sent), second = starts (again);
        Player::View view;
        uint32_t version = 0;
        player->refresh (view, version);
        say (first.size() > 60 && std::abs ((int) first.size() - (int) second.size()) < 4 && view.shape.sections.size() == 6, name + ": plays a dropped bounce with nothing connected, and silence doesn't make it forget (" + juce::String ((int) first.size()) + " notes, then " + juce::String ((int) second.size()) + ")");
    }
    {
        auto p = makeOne ("Prowl");
        Head head;
        p->setParam ("loose", 0);
        start (*p, head, 48000, 256);
        std::vector<Note> sent;
        play (*p, head, barLength * 2, {}, sent);
        say (starts (sent).empty(), "Prowl: with no song, no chords and no key it waits");
        // Em C G D, one bar each, as short stabs.
        static constexpr int roots[4] { 4, 0, 7, 2 }, third[4] { 3, 4, 4, 4 };
        std::vector<Note> keys;
        for (int b = 0; b < 8; ++b) for (int k : { 0, third[b % 4], 7 }) { keys.push_back (on (b * barLength, 48 + roots[b % 4] + k)); keys.push_back (off (b * barLength + (b < 4 ? 90000 : 12000), 48 + roots[b % 4] + k)); }
        std::stable_sort (keys.begin(), keys.end(), [] (auto& x, auto& y) { return x.at < y.at; });
        sent.clear();
        const auto a = play (*p, head, barLength * 8, keys, sent);
        int right = 0;
        for (int b = 0; b < 8; ++b) for (auto& n : starts (sent)) if (n.at >= b * barLength - 10 && n.at < b * barLength + 3000) { const bool good = n.message.getNoteNumber() % 12 == roots[b % 4]; right += good ? 1 : 0; if (! good) std::cout << "    bar " << b << " got " << n.message.getNoteNumber() << " at " << n.at - b * barLength << std::endl; break; }
        say (right == 8 && rmsOf (a) > 0.02f, "Prowl: follows chords sent as notes with no audio at all, " + juce::String (right) + " of 8 roots right");
        head.playing = false;
        play (*p, head, 48000, {}, sent);
        say (balanced (sent), "Prowl: every note it started has ended");
    }
    {
        // Auto off, or stopped: just an instrument.
        for (bool running : { false, true })
        {
            auto p = makeOne ("Prowl");
            Head head;
            head.playing = running;
            set (*p, { { "auto", running ? 0.0f : 1.0f }, { "glide", 0 } });
            start (*p, head, 48000, 256);
            std::vector<Note> sent;
            const std::vector<Note> keys { on (1000, 33), off (25000, 33), on (26000, 40), on (40000, 45), off (50000, 45), off (60000, 40) };
            const auto a = play (*p, head, 96000, keys, sent);
            const auto got = starts (sent);
            say (got.size() == 4 && got[0].message.getNoteNumber() == 33 && std::abs (got[0].at - 1000) < 2 && got[2].message.getNoteNumber() == 45 && got[3].message.getNoteNumber() == 40 && balanced (sent) && rmsOf (a, 2000, 20000) > 0.02f && rmsOf (a, 84000, 12000) < 0.002f,
                 juce::String ("Prowl: plays like any bass ") + (running ? "with Auto off" : "while the project is stopped"));
        }
        auto p = makeOne ("Racket");
        Head head;
        p->setParam ("auto", 0);
        start (*p, head, 48000, 256);
        std::vector<Note> sent;
        const std::vector<Note> keys { on (1000, 36), off (2000, 36), on (25000, 40), off (26000, 40), on (49000, 46), on (55000, 42), off (56000, 42), off (57000, 46) };
        const auto a = play (*p, head, 96000, keys, sent);
        const auto got = starts (sent);
        say (got.size() == 4 && balanced (sent) && got[1].message.getNoteNumber() == 38 && rmsOf (a, 1000, 4000) > 0.03f && rmsOf (a, 25000, 4000) > 0.03f && rmsOf (a, 60000, 3000) < 0.3f * rmsOf (a, 50000, 3000), "Racket: with Auto off it only plays what it is sent, and a closed hat stops an open one");
    }

    // Every built-in sound, at several notes and both ends of the velocity range.
    for (juce::String name : { "Prowl", "Swoon" })
    {
        const auto sounds = dynamic_cast<juce::AudioParameterChoice*> (makeOne (name)->param ("sound"))->choices;
        for (int k = 0; k < sounds.size() - 1; ++k)
        {
            float worst = 0, quietest = 0, loudest = -100, gap = 100, latest = 0;
            int worstNote = 0;
            for (int note : name == "Prowl" ? std::vector<int> { 28, 31, 35, 38, 43, 50 } : std::vector<int> { 48, 53, 60, 65, 72, 77 })
            {
                float level[2];
                for (int hard : { 0, 1 })
                {
                    auto p = makeOne (name);
                    Head head;
                    head.playing = false;
                    set (*p, { { "sound", (float) k }, { "auto", 0 }, { "glide", 0 }, { "bite", .5f }, { "wobble", 0 }, { "space", 0 }, { "soft", 0 }, { "strum", 0 }, { "bass", 0 } });
                    start (*p, head, 48000, 128);
                    std::vector<Note> sent;
                    Audio a;
                    if (name == "Prowl") a = play (*p, head, 72000, { on (0, note, hard ? 1.0f : 0.25f) }, sent);
                    else
                    {
                        a = play (*p, head, 72000, { on (0, note, hard ? 1.0f : 0.25f) }, sent);
                    }
                    level[hard] = toDb (rmsOf (a, 1000, 24000));
                    if (name == "Swoon" && hard == 1 && juce::SystemStats::getEnvironmentVariable ("LAB_DUMP", {}).isNotEmpty())
                    {
                        juce::String played;
                        for (auto& n : starts (sent)) played << "-" << n.message.getNoteNumber();
                        save (a, 48000, juce::File::getCurrentWorkingDirectory().getChildFile ("build/dump/" + juce::String (k) + played + ".wav"));
                    }
                    if (name == "Prowl" && juce::SystemStats::getEnvironmentVariable ("LAB_DUMP", {}).isNotEmpty())
                        save (a, 48000, juce::File::getCurrentWorkingDirectory().getChildFile ("build/dump/prowl/" + juce::String (k) + "-" + juce::String (note) + "-" + juce::String (hard) + ".wav"));
                    int begins = 0;
                    const float top = peakOf (a) * 0.15f;
                    while (begins < a.getNumSamples() && std::fabs (a.getSample (0, begins)) < top) ++begins;
                    if (hard == 1 && ! (name == "Swoon" && (k == 6 || k == 8))) latest = std::max (latest, (float) begins / 48.0f);
                    if (name == "Prowl")
                    {
                        const auto [pitch, cleanness] = labsong::pitchAt (a, 48000, 0.35, (float) (k == 7 ? note - 12 : note));   // the analog one has an octave below in it
                        if (const float o = 100 * std::fabs (pitch - (float) (k == 7 ? note - 12 : note)); o > worst) { worst = o; worstNote = note; }
                    }
                    else
                    {
                        juce::AudioBuffer<float> settled (2, a.getNumSamples() - 3840);   // a bow or a hammer has no pitch yet
                        for (int c = 0; c < 2; ++c) settled.copyFrom (c, 0, a, c, 3840, settled.getNumSamples());
                        for (auto& n : starts (sent))
                        {
                            // Where the energy near each note of the chord really is.
                            const double hz = 440.0 * std::exp2 ((n.message.getNoteNumber() - 69) / 12.0);
                            float best = -200, bestAt = 0;
                            // High notes need a shorter look, or their peak is so narrow it slips between the steps below.
                            const juce::AudioBuffer<float> look (settled.getArrayOfWritePointers(), 2, n.message.getNoteNumber() > 72 ? 15360 : settled.getNumSamples());
                            for (int h = 1; h <= 3; ++h)
                            {
                                bool alone = true;
                                for (auto& o : starts (sent))
                                    for (int j = 1; j <= 8; ++j)
                                        alone &= o.message.getNoteNumber() == n.message.getNoteNumber() || std::fabs (12 * std::log2 (h * hz / (j * 440.0 * std::exp2 ((o.message.getNoteNumber() - 69) / 12.0)))) > 1.2;
                                if (! alone) continue;
                                float most = -200, mostAt = 0;
                                for (int c = -45; c <= 45; c += 3)
                                    if (const float v = levelAt (look, h * hz * std::exp2 (c / 1200.0)); v > most) { most = v; mostAt = (float) c; }
                                if (most > best + 3) { best = most; bestAt = mostAt; }
                            }
                            if (std::fabs (bestAt) > worst) { worst = std::fabs (bestAt); worstNote = n.message.getNoteNumber(); }
                            if (hard == 0) break;
                        }
                    }
                }
                quietest = std::min (quietest, level[1]);
                loudest = std::max (loudest, level[1]);
                gap = std::min (gap, level[1] - level[0]);
            }
            const bool tuned = worst < (name == "Prowl" ? (k == 8 ? 25 : 16) : k == 2 || k == 6 || k == 8 ? 24 : 16);
            say (tuned && quietest > -34 && loudest < -8 && gap > 1.5f && latest < 25, name + ", " + sounds[k].fromLastOccurrenceOf (": ", false, false) + ": within " + juce::String (worst, 0) + " cents (note " + juce::String (worstNote) + "), " + juce::String (quietest, 0) + " to " + juce::String (loudest, 0) + " dB, "
                     + juce::String (gap, 0) + " dB from soft to hard, speaks within " + juce::String (latest, 0) + " ms");
        }
    }
    {
        const auto kits = dynamic_cast<juce::AudioParameterChoice*> (makeOne ("Racket")->param ("kit"))->choices;
        for (int k = 0; k < kits.size() - 1; ++k)
        {
            auto p = makeOne ("Racket");
            Head head;
            head.playing = false;
            set (*p, { { "kit", (float) k }, { "punch", 0 }, { "room", 0 } });
            start (*p, head, 48000, 128);
            juce::String levels;
            bool ok = true;
            for (int note : { 36, 38, 39, 42, 46, 50, 41, 51, 49, 54 })
            {
                std::vector<Note> sent;
                const auto a = play (*p, head, 72000 * 3, { on (0, note, 1.0f), off (4000, note) }, sent, 128);
                const float peak = toDb (peakOf (a));
                ok &= peak > (note == 42 || note == 54 ? -22 : -18) && peak < 0;
                levels << note << ":" << juce::String (peak, 0) << " ";
            }
            say (ok, "Racket, " + kits[k].fromLastOccurrenceOf (": ", false, false) + ", peaks in dB: " + levels.trim());
        }
    }

    // Changing the sound while it plays brings in the new one without a restart.
    {
        auto p = makeOne ("Prowl");
        Head head;
        head.playing = false;
        start (*p, head, 48000, 256);
        std::vector<Note> sent;
        play (*p, head, 24000, { on (0, 33), off (12000, 33) }, sent);
        p->setParam ("sound", 3);
        bool sounded = false;
        for (int i = 0; i < 40 && ! sounded; ++i) { juce::Thread::sleep (50); sounded = rmsOf (play (*p, head, 12000, { on (0, 33), off (9000, 33) }, sent)) > 0.01f; }
        say (sounded, "Sounds load in the background while it plays");
    }

    // The arp.
    auto arp = [&] (std::vector<Setting> settings, const std::vector<Note>& keys, int length, bool running, std::vector<Note>& sent)
    {
        auto p = makeOne ("Swoon");
        Head head;
        head.playing = running;
        set (*p, { { "colour", 0 }, { "strange", 0 }, { "bass", 0 }, { "rate", 7 }, { "open", 0 } });
        set (*p, settings);
        start (*p, head, 48000, 300);
        play (*p, head, length, keys, sent, 300);
        return p;
    };
    auto notesOf = [] (const std::vector<Note>& sent) { std::vector<int> v; for (auto& n : starts (sent)) v.push_back (n.message.getNoteNumber()); return v; };
    auto onGrid = [] (const std::vector<Note>& sent, double each) { double worst = 0; for (auto& n : starts (sent)) worst = std::max (worst, std::fabs (n.at - std::round (n.at / each) * each)); return worst; };
    {
        std::vector<Note> sent;
        const std::vector<Note> keys { on (0, 60), off (47000, 60), on (48000, 65), off (95000, 65) };
        arp ({ { "motion", 4 }, { "octaves", 1 } }, keys, 120000, true, sent);
        const auto v = notesOf (sent);
        // Up and down over six notes takes ten steps, and no note comes twice running.
        bool good = v.size() == 16 && balanced (sent) && onGrid (sent, 6000) < 3;
        for (size_t i = 1; i < v.size(); ++i) good &= v[i] != v[i - 1];
        for (size_t i = 1; i < 6 && good; ++i) good &= v[i] > v[i - 1];
        good = good && v[5] - v[0] >= 12 && v[6] == v[4] && v[7] == v[3];
        say (good, "Swoon: up and down over two octaves, sixteen steps on the grid through a chord change");
        for (auto& [motion, what] : { std::pair (2, "Up"), std::pair (3, "Down"), std::pair (5, "Outside in"), std::pair (6, "Thumb"), std::pair (7, "Wander"), std::pair (8, "Pulse"), std::pair (9, "Off-beats") })
        {
            sent.clear();
            arp ({ { "motion", (float) motion }, { "gate", 1.5f }, { "swing", 0.5f }, { "octaves", 2 } }, keys, 120000, true, sent);
            const auto w = notesOf (sent);
            bool repeats = false;
            for (size_t i = 1; i < w.size(); ++i) repeats |= motion < 8 && w[i] == w[i - 1];
            say (balanced (sent) && ! repeats && (int) w.size() >= (motion < 8 ? 15 : 45), juce::String ("Swoon: ") + what + " with long notes and swing, " + juce::String ((int) w.size()) + " notes, every one of them ends");
        }
        sent.clear();
        arp ({ { "motion", 2 }, { "swing", 1 } }, { on (0, 60) }, 48000, true, sent);
        const auto swung = starts (sent);
        say (swung.size() >= 4 && std::abs (swung[1].at - swung[0].at - 8160) < 4 && std::abs (swung[2].at - swung[0].at - 12000) < 4, "Swoon: swing moves the off steps and leaves the others alone");
        sent.clear();
        arp ({ { "motion", 2 }, { "bass", 1 } }, { on (0, 60), off (40000, 60) }, 60000, true, sent);
        const auto withBass = starts (sent);
        int low = 0;
        for (auto& n : withBass) low += n.message.getNoteNumber() < 48 ? 1 : 0;
        say (low == 1 && balanced (sent), "Swoon: the bass rings once under an arp instead of joining in");
        sent.clear();
        arp ({ { "motion", 2 }, { "latch", 1 } }, { on (0, 60), off (3000, 60), on (48000, 67), off (50000, 67) }, 96000, false, sent);
        const auto latched = starts (sent);
        int late = 0, wrong = 0;
        for (auto& n : latched) { late += n.at > 60000 ? 1 : 0; const int pc = n.message.getNoteNumber() % 12; wrong += n.at > 48100 && pc != 7 && pc != 11 && pc != 2 ? 1 : 0; }
        say (late >= 5 && wrong == 0, "Swoon: Latch keeps going after you let go, and the next chord takes over");
    }

    // What each handle hands over.
    {
        auto read = [] (const juce::File& f) { std::vector<std::pair<double, int>> v; juce::MidiFile m; juce::FileInputStream in (f); if (in.openedOk() && m.readFrom (in)) for (auto* e : *m.getTrack (0)) if (e->message.isNoteOn()) v.push_back ({ e->message.getTimeStamp() / 960.0, e->message.getNoteNumber() }); return v; };
        for (bool running : { false, true })
        {
            auto p = makeOne ("Swoon");
            Head head;
            head.playing = running;
            head.ppq = 16;
            set (*p, { { "colour", 0 }, { "strum", 0 }, { "bass", 0 } });
            start (*p, head, 48000, 256);
            // Two chords, five seconds of nothing, then three more. The last is still held.
            const std::vector<Note> keys { on (24000, 60), off (40000, 60), on (48000, 65), off (70000, 65), on (312000, 67), off (330000, 67), on (336000, 69), off (380000, 69), on (384000, 60) };
            std::vector<Note> sent;
            play (*p, head, 420000, keys, sent);
            const auto last = read (p->played (true)), all = read (p->played (false));
            const double lead = running ? 1.0 : 0.0;   // 13 beats after a bar line at 16 is one beat into a bar
            say (last.size() == 9 && all.size() == 15 && std::fabs (last[0].first - lead) < 0.02 && std::fabs (last[3].first - lead - 1.0) < 0.02 && std::fabs (last[6].first - lead - 3.0) < 0.02,
                 juce::String ("Swoon: drags out the last phrase alone (") + juce::String ((int) last.size() / 3) + " chords) or everything (" + juce::String ((int) all.size() / 3) + " chords), " + (running ? "in its place in the bar" : "from its first note"));
        }
        auto p = makeOne ("Swoon");
        say (! p->played (true).existsAsFile(), "Swoon: nothing played, nothing to drag");
    }
}
