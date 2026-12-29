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
                    right += c.root == real.root && (c.quality == minor || c.quality == minor7) == (real.quality == minor) ? 1 : 0;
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
        set (*p, { { "strum", 0 }, { "colour", 0.3f }, { "strange", 0 } });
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
