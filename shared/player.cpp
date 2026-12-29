#include "player.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace ldsp
{
const juce::StringArray& styleNames()
{
    static const juce::StringArray names { "Pop", "Rock", "Post-Rock", "R&B", "Boom Bap", "Trap", "House", "Breaks", "Funk", "Slow Burn",
                                           "Neo Soul", "Drill", "Jersey Club", "UK Garage", "Drum & Bass", "Techno", "Disco", "Synthwave",
                                           "Reggaeton", "Afrobeats", "Reggae", "Punk", "Metal", "Psychedelic", "Bossa Nova", "Swing" };
    return names;
}

juce::StringArray keyChoices()
{
    juce::StringArray keys { "Key: Listen" };
    for (int m = 0; m < 2; ++m) for (int r = 0; r < 12; ++r) keys.add (juce::String (noteName (r)) + (m == 0 ? " major" : " minor"));
    return keys;
}

std::vector<Param> playerParams()
{
    juce::StringArray styles { "Style: Listen" };
    styles.addArray (styleNames());
    return { offPanel (noDice (choice ("style", "Style", styles, 0, "Listen guesses from the tempo and the sound, among the first ten. Pick one if it guesses wrong, or for any of the others."))),
             offPanel (knob ("take", "Take", 1, 64, 1, Unit::whole, "Another go at the same part. The same number always plays the same thing.")),
             offPanel (sticky (toggle ("jam", "Jam", false, "Plays along while the project is stopped. Your first note is beat one, at the project's tempo."))),
             offPanel (sticky (toggle ("auto", "Auto", true, "Plays by itself. Switch it off once you've dragged its part into the project, so it only plays the notes it is sent."))) };
}

static void meterOf (double barLength, int beatUnit, int& slots, int& beat)
{
    slots = std::clamp ((int) std::lround (barLength * 4), 1, kSlots);
    beat = beatUnit == 8 && slots % 6 == 0 ? 6 : 4;
}

//==============================================================================
struct Player::Scan : juce::Thread
{
    Scan (Player& p, juce::File f, double tempoNow, double length, int unit) : Thread ("LibreDSP listen"), player (p), file (std::move (f)), bpm (tempoNow), barLength (length), beatUnit (unit) {}
    ~Scan() override { stopThread (10000); }

    void run() override
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->sampleRate < 8000) return;
        auto result = std::make_unique<Song>();
        meterOf (barLength, beatUnit, result->slots, result->beat);
        auto listener = std::make_unique<Ear>();
        listener->prepare (reader->sampleRate);
        const double inc = bpm / 60.0 / reader->sampleRate / barLength;
        juce::AudioBuffer<float> buffer (2, 4096);
        int index;
        BarHeard bar;
        for (juce::int64 pos = 0; pos < reader->lengthInSamples && (double) pos * inc < kBars; pos += 4096)
        {
            if (threadShouldExit()) return;
            const int n = (int) std::min<juce::int64> (4096, reader->lengthInSamples - pos);
            reader->read (&buffer, 0, n, pos, true, true);
            listener->feed (buffer.getReadPointer (0), buffer.getReadPointer (1), n, (double) pos * inc, inc, result->slots);
            while (listener->take (index, bar)) result->put (index, bar);
        }
        listener->forget();
        while (listener->take (index, bar)) result->put (index, bar);
        if (result->end() == 0) return;

        player.lock();
        auto& song = player.known->song;
        const auto version = song.version;
        song = *result;
        song.version = version + 1;
        player.known->shape.work (song, bpm);
        player.unlock();
    }

    Player& player;
    juce::File file;
    double bpm, barLength;
    int beatUnit;
};

Player::Player (Info i, int firstShared) : Plugin (std::move (i)), shared (firstShared), known (std::make_unique<Memory>()), jam (std::make_unique<Memory>())
{
    latch.clear();
    for (auto* m : { known.get(), jam.get() }) m->shape.reserve();
    for (auto* s : { &playing, &soon }) s->hits.reserve (1024);
    shown.reserve (1024);
}

void Player::prepareListening() { ears.prepare (sr); }

void Player::resetListening()
{
    ears.clear();
    for (auto* s : { &playing, &soon }) { s->hits.clear(); s->bar = -1000; s->next = 0; }
    expected = -1.0e9;
    quiet = 0;
    wasRunning = false;
    jamming = false;
    heldStyle = -1;
}

void Player::follow (int n)
{
    bpmNow.store (transport.bpm, std::memory_order_relaxed);
    float peak = 0;
    for (int i = 0; i < n; ++i) peak = std::max (peak, std::max (std::fabs (keyL[i]), std::fabs (keyR[i])));

    int slots, beat;
    meterOf (transport.barLength, transport.beatUnit, slots, beat);

    if (peak > 1.0e-4f && ! heardAny.exchange (true) && alone.load())
    {
        // There is a song after all. Stop making things up and listen.
        stopPlaying (0);
        for (auto* s : { &playing, &soon }) s->next = s->hits.size();
    }

    const bool jamOn = val (shared + 2) > 0.5f;
    bool jams = jamming.load (std::memory_order_relaxed);
    if (jams && (transport.playing || ! jamOn)) jams = false;
    if (! jams && jamOn && ! transport.playing && peak > 0.006f && tryLock())
    {
        jam->song.clear();
        jam->song.slots = slots;
        jam->song.beat = beat;
        jamPpq = 0;
        jams = true;
        unlock();
    }
    const bool running = transport.playing || jams;
    if (running != wasRunning || jams != wasJam)
    {
        stopPlaying (0);
        playing.bar = soon.bar = -1000;
        soon.next = 0;
        expected = -1.0e9;
        quiet = 0;
        heldStyle = -1;
        ears.forget();
    }
    wasRunning = running;
    wasJam = jams;
    jamming.store (jams, std::memory_order_relaxed);
    if (! running) { where.store (-1); resting.store (true); alone.store (false); return; }

    auto& memory = jams ? *jam : *known;
    const double length = transport.barLength;
    const double ppq = jams ? jamPpq : transport.ppq - (transport.bar - length * std::round (transport.bar / length));
    const double at = ppq / length, inc = transport.bpm / 60.0 / sr / length;
    jamPpq += n * transport.bpm / 60.0 / sr;

    // A loop came round, or someone moved the playhead.
    int already[4], alreadyCount = 0;
    if (std::fabs (at - expected) > 0.004 + 64 * inc)
    {
        // The downbeat may have been played a hair early already. Don't play it twice.
        for (size_t i = 0; i < soon.next && alreadyCount < 4; ++i) already[alreadyCount++] = soon.hits[i].what;
        stopPlaying (0);
        playing.bar = soon.bar = -1000;
    }
    expected = at + n * inc;

    ears.feed (keyL, keyR, n, at, inc, slots);
    quiet = ears.level < std::max (-62.0f, memory.shape.loudest - 45.0f) ? quiet + n : 0;
    if (jams && quiet * inc > 2.0) { jamming.store (false); return; }

    // Remember what was heard.
    if (tryLock())
    {
        auto& song = memory.song;
        if (song.slots != slots || song.beat != beat)
        {
            // A different time signature. One odd bar is not worth forgetting a song over.
            wrongMeter += n;
            if (song.end() == 0 || wrongMeter * inc > 2.5) { song.clear(); song.slots = slots; song.beat = beat; memory.shape.work (song, transport.bpm); wrongMeter = 0; }
        }
        else
            wrongMeter = 0;
        int index;
        BarHeard bar;
        bool learned = false;
        while (ears.take (index, bar))
            if (song.slots == slots) { learnBar (song, index, bar); learned = true; }
        if (learned) memory.shape.work (song, transport.bpm);
        unlock();
    }

    const int bar = (int) std::floor (at);
    const double into = at - bar;
    if (playing.bar != bar)
    {
        if (soon.bar == bar) std::swap (playing, soon);
        else planBar (bar, into * slots, memory);
        for (int k = 0; k < alreadyCount; ++k)
            for (size_t i = playing.next; i < playing.hits.size() && playing.hits[i].at < 0.3f; ++i)
                if (playing.hits[i].what == already[k]) playing.hits[i].velocity = 0;
        soon.bar = -1000;
        soon.next = 0;
    }
    if (into > 1.0 - 0.6 / slots && soon.bar != bar + 1) planBar (bar + 1, -1, memory);

    if (playing.bar == bar && shownBar != bar && tryLock())
    {
        shown = playing.hits;
        shownBar = bar;
        unlock();
    }

    // Silence means stop, unless it knows this part of the song by heart and simply isn't being fed.
    const bool hushed = (double) quiet * inc > 0.75 && ! playing.moment.known && ! playing.moment.alone, plays = automatic();
    for (auto* s : { &playing, &soon })
    {
        if (s->bar < bar) continue;
        const double from = (at - s->bar) * slots, step = inc * slots, to = from + n * step;
        for (; s->next < s->hits.size() && s->hits[s->next].at < to; ++s->next)
            if (const auto& h = s->hits[s->next]; ! hushed && plays && h.velocity > 0)
                play (h, std::clamp ((int) ((h.at - from) / step), 0, n - 1), s->moment, 1.0 / step);
    }
    where.store (at, std::memory_order_relaxed);
    resting.store (hushed || playing.moment.rest, std::memory_order_relaxed);
}

void Player::learnBar (Song& song, int index, const BarHeard& bar) const
{
    // A bar of silence usually means nothing is connected. It mustn't wipe out music it knew.
    if (bar.level < -65 && (! heardAny.load() || (song.has (index) && song.bars[(size_t) index].level >= -65))) return;
    song.put (index, bar);
}

// Something to play when there is no song: eight-bar parts that rise and fall.
Moment Player::aloneAt (int bar, const Song& song) const
{
    struct Part { int letter; float energy; };
    static constexpr Part parts[8] { { 0, .50f }, { 0, .58f }, { 1, .86f }, { 0, .55f }, { 1, .88f }, { 2, .30f }, { 1, .92f }, { 1, .95f } };
    const int part = ((bar >> 3) % 8 + 8) % 8;
    const double bpm = bpmNow.load();
    Moment m;
    m.bar = bar;
    m.slots = song.slots;
    m.beat = song.beat;
    m.alone = true;
    m.energy = parts[part].energy;
    m.nextEnergy = parts[(part + 1) % 8].energy;
    m.letter = parts[part].letter;
    m.inSection = bar & 7;
    m.toEnd = 8 - m.inSection;
    m.newSection = m.inSection == 0 && bar > 0;
    m.style = bpm < 80 ? rnb : bpm > 155 ? breaks : bpm > 136 ? trap : pop;
    return m;
}

void Player::planBar (int bar, double from, Memory& memory)
{
    if (! tryLock()) return;   // the window is reading; try again in a moment
    auto& slot = from < 0 ? soon : playing;
    auto& song = memory.song;
    slot.hits.clear();
    slot.next = 0;
    slot.bar = bar;
    slot.moment = {};
    slot.moment.bar = bar;
    slot.moment.rest = true;
    if (bar >= 0 && bar < kBars)
    {
        BarHeard ending;
        if (! song.has (bar) && ears.peek (bar - 1, ending))
        {
            learnBar (song, bar - 1, ending);
            memory.shape.work (song, transport.bpm);
        }
        const bool lead = ! heardAny.load() && song.end() == 0;
        alone.store (lead, std::memory_order_relaxed);
        slot.moment = lead ? aloneAt (bar, song) : momentAt (song, memory.shape, bar);
        // Styles change at a section, not in the middle of a thought.
        if (lead) heldStyle = slot.moment.style;
        else if (heldStyle < 0 || slot.moment.newSection || bar % 8 == 0) heldStyle = memory.shape.style;
        slot.moment.style = style (heldStyle);
        styleNow.store (slot.moment.style, std::memory_order_relaxed);
        if (! slot.moment.rest) plan (slot.moment, slot.hits);
        std::sort (slot.hits.begin(), slot.hits.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    }
    unlock();
    while (from > 0 && slot.next < slot.hits.size() && slot.hits[slot.next].at < from - 0.3) ++slot.next;
}

//==============================================================================
bool Player::refresh (View& view, uint32_t& version)
{
    lock();
    const auto& m = jamming.load() ? *jam : *known;
    const uint32_t v = m.song.version * 2 + (jamming.load() ? 1 : 0);
    const bool changed = v != version;
    if (changed) { view.song = m.song; view.shape = m.shape; version = v; }
    unlock();
    return changed;
}

void Player::forgetSong()
{
    lock();
    for (auto* m : { known.get(), jam.get() }) { m->song.clear(); m->shape.work (m->song, bpmNow.load()); }
    unlock();
    heardAny = false;
}

void Player::learn (const juce::File& file)
{
    scan = std::make_unique<Scan> (*this, file, bpmNow.load(), transport.barLength, transport.beatUnit);
    scan->startThread();
}

std::vector<Hit> Player::hitsFor (int bar, Moment& m)
{
    std::vector<Hit> hits;
    lock();
    const auto& memory = jamming.load() ? *jam : *known;
    if (memory.song.end() == 0)
    {
        m = aloneAt (bar, memory.song);
        m.style = style (m.style);
        m.rest = ! canLead();
    }
    else
    {
        m = momentAt (memory.song, memory.shape, bar);
        m.style = style (memory.shape.style);
    }
    unlock();
    if (! m.rest) plan (m, hits);
    std::sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return hits;
}

std::vector<Hit> Player::hitsNow (int& bar)
{
    lock();
    auto hits = shown;
    bar = shownBar;
    unlock();
    return hits;
}

juce::File Player::writeMidi (int from, int to)
{
    struct Note { double on, off; int key; float velocity; };
    std::vector<Note> notes;
    int slots = 16, beat = 4;
    for (int b = from; b < to; ++b)
    {
        Moment m;
        const auto hits = hitsFor (b, m);
        slots = m.slots;
        beat = m.beat;
        for (auto& h : hits)
            if (h.velocity > 0)
            {
                const double on = std::max (0.0, ((b - from) * (double) m.slots + h.at) * 240.0);
                notes.push_back ({ on, on + std::max (10.0, h.length * 240.0), midiNote (h, m), h.velocity });
            }
    }
    if (notes.empty()) return {};
    std::sort (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.on < b.on; });
    juce::MidiMessageSequence track;
    track.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60.0e6 / bpmNow.load())));
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (beat == 6 || slots % 4 != 0 ? slots / 2 : slots / 4, beat == 6 || slots % 4 != 0 ? 8 : 4));
    for (size_t i = 0; i < notes.size(); ++i)
    {
        double off = notes[i].off;
        for (size_t j = i + 1; j < notes.size() && notes[j].on < off; ++j)
            if (notes[j].key == notes[i].key) { off = std::max (notes[i].on + 1, notes[j].on - 1); break; }
        track.addEvent (juce::MidiMessage::noteOn (midiChannel(), notes[i].key, clamp01 (notes[i].velocity)), std::floor (notes[i].on));
        track.addEvent (juce::MidiMessage::noteOff (midiChannel(), notes[i].key), std::floor (off));
    }
    track.addEvent (juce::MidiMessage::endOfTrack(), (double) (to - from) * slots * 240.0);
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (960);
    midi.addTrack (track);
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("LibreDSP")
                    .getChildFile (info.name + " bars " + juce::String (from + 1) + "-" + juce::String (to) + ".mid");
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    if (auto stream = file.createOutputStream())
        midi.writeTo (*stream, 0);
    return file;
}

void Player::saveExtra (juce::ValueTree& tree)
{
    lock();
    const auto packed = known->song.end() > 0 ? known->song.pack() : std::vector<uint8_t>();
    unlock();
    juce::MemoryOutputStream squeezed;
    if (! packed.empty())
    {
        juce::GZIPCompressorOutputStream zip (squeezed);
        zip.write (packed.data(), packed.size());
    }
    tree.setProperty ("song", squeezed.getMemoryBlock().toBase64Encoding(), nullptr);
    tree.setProperty ("songTempo", bpmNow.load(), nullptr);
}

void Player::loadExtra (const juce::ValueTree& tree)
{
    juce::MemoryBlock squeezed, packed;
    if (squeezed.fromBase64Encoding (tree.getProperty ("song", "").toString()) && squeezed.getSize() > 0)
    {
        juce::MemoryInputStream in (squeezed, false);
        juce::GZIPDecompressorInputStream zip (in);
        zip.readIntoMemoryBlock (packed);
    }
    bpmNow = std::clamp ((double) tree.getProperty ("songTempo", 120.0), 1.0, 999.0);
    lock();
    if (packed.getSize() == 0 || ! known->song.unpack ((const uint8_t*) packed.getData(), packed.getSize())) known->song.clear();
    known->shape.work (known->song, bpmNow.load());
    unlock();
}

//==============================================================================
static juce::String hintFor (Plugin& p, const juce::String& id)
{
    for (auto& spec : p.info.params) if (spec.id == id) return spec.hint;
    return {};
}

Picker::Picker (Plugin& p, const juce::String& id)
{
    getProperties().set ("hint", hintFor (p, id));
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.param (id))) box.addItemList (c->choices, 1);
    box.setTitle (p.param (id)->getName (32));
    box.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (box);
    link = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, id, box);
}

Switch::Switch (Plugin& p, const juce::String& id, const juce::String& text)
{
    getProperties().set ("hint", hintFor (p, id));
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    addAndMakeVisible (button);
    link = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.state, id, button);
}

Handle::Handle (Theme t, juce::String label, juce::String hint, std::function<juce::File()> m) : theme (t), text (std::move (label)), make (std::move (m))
{
    getProperties().set ("hint", hint);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void Handle::paint (juce::Graphics& g)
{
    g.setColour (theme.ink.withAlpha (isMouseOver() ? 0.20f : 0.12f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
    g.setColour (theme.ink.withAlpha (0.5f));
    for (int i = 0; i < 6; ++i) g.fillEllipse (9.0f + 5.0f * (float) (i % 2), (float) getHeight() * 0.5f - 6.0f + 5.0f * (float) (i / 2), 2.0f, 2.0f);
    g.setColour (theme.ink);
    g.setFont (sans (15.0f));
    g.drawText (text, getLocalBounds().withTrimmedLeft (24).withTrimmedRight (6), juce::Justification::centredLeft);
}

void Handle::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5) return;
    dragging = true;
    if (const auto file = make(); file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

//==============================================================================
PlayerCanvas::PlayerCanvas (Player& p, const juce::String& soundParam, const juce::StringArray& extraParams, std::vector<int> extraWidths)
    : Canvas (p), player (p), style (p, "style"), sound (p, soundParam), take (p, "take"), jam (p, "jam", "Jam"), automatic (p, "auto", "Auto"),
      dragSection (p.info.theme, "Drag section", "Drag this section into your project as MIDI. While stopped, click a bar to choose the section.", [this]
      {
          const int bar = picked >= 0 ? picked : std::max (0, (int) std::floor (player.where.load()));
          if (view.song.end() == 0) return player.canLead() ? player.writeMidi (bar & ~7, (bar & ~7) + 8) : juce::File();
          if (! view.song.has (bar)) return juce::File();
          const auto& s = view.shape.sections[(size_t) view.shape.section[(size_t) bar]];
          return player.writeMidi (s.start, s.end);
      }),
      dragSong (p.info.theme, "Drag whole song", "Drag the part for every bar it knows into your project as MIDI. It starts at bar one.", [this]
      {
          return view.song.end() > 0 ? player.writeMidi (0, view.song.end()) : player.canLead() ? player.writeMidi (0, 64) : juce::File();
      })
{
    widths = std::move (extraWidths);
    for (auto& id : extraParams)
    {
        extras.push_back (std::make_unique<Picker> (p, id));
        addAndMakeVisible (*extras.back());
    }
    forget.setButtonText ("Forget");
    forget.getProperties().set ("hint", "Forgets the song, for when you've rewritten it. Playing over a bar also replaces what it knew about that bar.");
    forget.onClick = [this] { picked = -1; player.forgetSong(); };
    for (auto* c : std::initializer_list<juce::Component*> { &style, &sound, &take, &jam, &automatic, &dragSection, &dragSong, &forget }) addAndMakeVisible (*c);
    getProperties().set ("hint", "The song so far. It learns as you play, or drop in a bounce that starts on bar one.");
}

void PlayerCanvas::resized()
{
    auto top = getLocalBounds().reduced (22, 0).withTrimmedTop (12).removeFromTop (26);
    style.setBounds (top.removeFromLeft (138)); top.removeFromLeft (8);
    sound.setBounds (top.removeFromLeft (150)); top.removeFromLeft (8);
    take.setBounds (top.removeFromLeft (110));  top.removeFromLeft (8);
    jam.setBounds (top.removeFromLeft (52));    top.removeFromLeft (8);
    automatic.setBounds (top.removeFromLeft (56));
    auto bottom = getLocalBounds().reduced (22, 0).removeFromBottom (32).removeFromTop (24);
    dragSection.setBounds (bottom.removeFromLeft (118)); bottom.removeFromLeft (8);
    dragSong.setBounds (bottom.removeFromLeft (128));
    forget.setBounds (bottom.removeFromRight (68));
    for (size_t i = 0; i < extras.size(); ++i) { bottom.removeFromLeft (8); extras[i]->setBounds (bottom.removeFromLeft (i < widths.size() ? widths[i] : 136)); }
}

void PlayerCanvas::tick()
{
    player.refresh (view, version);
    if (player.where.load() >= 0 || picked >= view.song.end()) picked = -1;
    repaint();
}

void PlayerCanvas::mouseDown (const juce::MouseEvent& e)
{
    const int count = std::max (16, view.song.end());
    if (songArea().contains (e.getPosition()))
        if (const int bar = (e.x - songArea().getX()) * count / songArea().getWidth(); view.song.has (bar)) picked = bar;
}

bool PlayerCanvas::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && files[0].containsChar ('.') && juce::String (".wav.aif.aiff.flac.ogg.mp3.m4a").contains (files[0].fromLastOccurrenceOf (".", true, false).toLowerCase());
}

void PlayerCanvas::filesDropped (const juce::StringArray& files, int, int)
{
    dropping = false;
    player.learn (juce::File (files[0]));
}

void PlayerCanvas::paint (juce::Graphics& g)
{
    const auto& t = plugin.info.theme;
    g.fillAll (t.ground.interpolatedWith (t.ink, 0.07f));
    const double where = player.where.load();
    const bool playing = where >= 0;

    juce::String about;
    if (player.isLearning()) about = "Listening to your bounce";
    else if (view.song.end() > 0)
    {
        about << noteName (view.shape.key.root) << (view.shape.key.minor ? " minor" : " major") << ",  " << styleNames()[player.style (playing ? player.styleNow.load() : view.shape.style)];
        if (playing) about << (player.resting.load() ? ",  resting" : player.jamming.load() ? ",  jamming" : "");
    }
    else if (playing) about = player.alone.load() ? (player.canLead() ? "No song yet, so making it up" : "Nothing to follow yet") : "Listening for a bar";
    if (! player.automatic()) about = "Playing only the notes it is sent";
    g.setColour (t.ink);
    g.setFont (sans (15.0f));
    g.drawText (about, getLocalBounds().reduced (22, 0).withTrimmedTop (12).removeFromTop (26).withTrimmedLeft (546), juce::Justification::centredRight);

    auto part = getLocalBounds().reduced (22, 0).withTrimmedTop (50).withTrimmedBottom (112).toFloat();
    Moment m;
    std::vector<Hit> hits;
    int bar = picked >= 0 ? picked : 0;
    if (playing)
    {
        player.hitsFor ((int) std::floor (where), m);   // for the bar's surroundings
        hits = player.hitsNow (bar);
        if (bar != (int) std::floor (where)) hits.clear();
    }
    else if (view.song.end() > 0)
        hits = player.hitsFor (picked >= 0 ? picked : view.song.first(), m);
    else
        hits = player.hitsFor (0, m);
    paintPart (g, part, hits, m, playing ? (where - std::floor (where)) * m.slots : -1);
    paintSong (g, songArea().toFloat());
}

void PlayerCanvas::paintSong (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto& t = plugin.info.theme;
    const int end = view.song.end();
    auto labels = area.removeFromTop (18);
    g.setColour (t.ink.withAlpha (dropping ? 0.22f : 0.08f));
    g.fillRect (area);
    g.setFont (sans (15.0f));
    if (end == 0 || dropping)
    {
        g.setColour (t.ink.withAlpha (0.8f));
        g.drawText (dropping ? "Let go to hear the whole song" : "Set the sidechain to your song and press play, or drop a bounce of the whole song here", area, juce::Justification::centred);
        return;
    }
    const float each = area.getWidth() / (float) std::max (16, end);
    for (auto& s : view.shape.sections)
    {
        const auto shade = t.accent.interpolatedWith (t.ink, 0.22f * (float) (s.letter % 5));
        g.setColour (shade);
        for (int b = s.start; b < s.end; ++b)
            if (view.song.has (b))
            {
                const float h = 3 + (area.getHeight() - 4) * view.shape.energy[(size_t) b];
                g.fillRect (area.getX() + each * (float) b, area.getBottom() - h, std::max (1.0f, each - (each > 4 ? 1.0f : 0.0f)), h);
            }
        g.setColour (t.ink);
        if (each * (float) (s.end - s.start) > 9)
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + s.letter % 26)), juce::Rectangle<float> (area.getX() + each * (float) s.start, labels.getY(), 20, 17), juce::Justification::centredLeft);
        g.fillRect (area.getX() + each * (float) s.start, labels.getBottom() - 1, 1.0f, area.getHeight() + 1);
    }
    const double where = player.where.load();
    if (where >= 0 || picked >= 0)
    {
        g.setColour (t.ink);
        g.fillRect (area.getX() + each * (float) (where >= 0 ? where : picked + 0.5), labels.getY() + 2, 2.0f, area.getHeight() + 16);
    }
}
} // namespace ldsp
