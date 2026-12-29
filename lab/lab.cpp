// lab: checks, speed measurements, renders and screenshots, without opening a DAW.
//
//   lab test                         every plugin, every check
//   lab bench                        cost of every plugin and preset
//   lab shots <folder> [plugin] [n]  a picture of every window, or of one with its nth preset
//   lab render <folder> [plugin] [wet] [audio files]   every preset over built-in drums, chords and bass, or your own files
//   lab host <file.vst3> [names]     load a finished VST3 and time it, or list its settings in order
#include <chrono>
#include <iostream>
#include <map>

#include <juce_audio_utils/juce_audio_utils.h>

#include "player.h"
#include "song.h"

using namespace ldsp;
using Audio = juce::AudioBuffer<float>;

namespace
{
struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); p.setTimeInSeconds (ppq * 60.0 / bpm);
        p.setTimeInSamples ((juce::int64) (ppq * 60.0 / bpm * 48000.0));
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
};

// Test material: a drum loop, a detuned chord and a bass line, all at 120 bpm.
Audio drums (double sr, double seconds)
{
    Audio a (2, (int) (sr * seconds));
    a.clear();
    Rng rng;
    for (int i = 0; i < a.getNumSamples(); ++i)
    {
        const double t = i / sr, beat = std::fmod (t, 0.5), hat = std::fmod (t, 0.25), snare = std::fmod (t + 0.5, 1.0);
        const float n = rng.bi();
        float x = 0.8f * (float) (std::exp (-beat * 9) * std::sin (2 * juce::MathConstants<double>::pi * (48 * beat + 7 * (1 - std::exp (-beat * 40)))));
        x += 0.15f * n * (float) std::exp (-hat * 60);
        if (t >= 0.5) x += (float) (std::exp (-snare * 18) * (0.35 * n + 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 190 * snare)));
        a.setSample (0, i, x * 0.8f);
        a.setSample (1, i, x * 0.8f);
    }
    return a;
}

Audio chords (double sr, double seconds)
{
    Audio a (2, (int) (sr * seconds));
    const float notes[2][4] { { 220.0f, 261.63f, 329.63f, 392.0f }, { 174.61f, 220.0f, 261.63f, 329.63f } };
    for (int c = 0; c < 2; ++c)
    {
        double phase[4][2] {};
        OnePole f1, f2;
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const double t = i / sr;
            float x = 0;
            for (int k = 0; k < 4; ++k)
                for (int d = 0; d < 2; ++d)
                {
                    const double hz = notes[(int) (t / 2) & 1][k] * (1.0 + (d == 0 ? -0.002 : 0.002) * (c == 0 ? 1 : 1.4));
                    phase[k][d] = std::fmod (phase[k][d] + hz / sr, 1.0);
                    x += (float) (2 * phase[k][d] - 1);
                }
            const float env = (float) std::min (1.0, std::fmod (t, 2.0) * 60) * (float) std::min (1.0, (2.0 - std::fmod (t, 2.0)) * 60);
            const float a1 = OnePole::coef (2600, sr);
            a.setSample (c, i, 0.09f * env * f2.lp (f1.lp (x, a1), a1));
        }
    }
    return a;
}

Audio bass (double sr, double seconds)
{
    Audio a (2, (int) (sr * seconds));
    const float notes[4] { 55, 55, 65.41f, 49 };
    double phase = 0;
    for (int i = 0; i < a.getNumSamples(); ++i)
    {
        const double t = i / sr, in = std::fmod (t, 0.5);
        phase += notes[(int) (t * 2) & 3] / sr;
        const float x = 0.6f * (float) (std::sin (2 * juce::MathConstants<double>::pi * phase) + 0.2 * std::sin (4 * juce::MathConstants<double>::pi * phase)) * (float) (std::min (1.0, in * 200) * std::exp (-in * 2) * std::min (1.0, (0.5 - in) * 200));
        a.setSample (0, i, x);
        a.setSample (1, i, x);
    }
    return a;
}

float peakOf (const Audio& a) { return a.getMagnitude (0, a.getNumSamples()); }
float rmsOf (const Audio& a, int start = 0, int count = -1)
{
    if (count < 0) count = a.getNumSamples() - start;
    float s = 0;
    for (int c = 0; c < a.getNumChannels(); ++c) s += juce::square (a.getRMSLevel (c, start, count));
    return std::sqrt (s / (float) a.getNumChannels());
}
bool clean (const Audio& a)
{
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (isBad (a.getSample (c, i))) return false;
    return true;
}

void start (juce::AudioProcessor& p, Head& head, double sr, int block)
{
    p.setPlayHead (&head);
    // A listening instrument hears whatever run() is given, through its sidechain.
    if (auto* q = dynamic_cast<Plugin*> (&p); q != nullptr && q->info.instrument) q->enableAllBuses();
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

struct Note { int at; juce::MidiMessage message; };   // at: samples from the start

// Runs audio through in place. Returns seconds spent, and the slowest single block.
double run (juce::AudioProcessor& p, Head& head, Audio& a, int block, double* worst = nullptr, const Audio* key = nullptr, const std::vector<Note>* in = nullptr, std::vector<Note>* out = nullptr)
{
    juce::MidiBuffer midi;
    size_t nextNote = 0;
    const double sr = p.getSampleRate();
    const int channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    Audio work (channels, block);
    double spent = 0;
    for (int pos = 0; pos < a.getNumSamples(); pos += block)
    {
        const int n = std::min (block, a.getNumSamples() - pos);
        work.setSize (channels, n, false, false, true);
        work.clear();
        for (int c = 0; c < std::min (channels, a.getNumChannels()); ++c) work.copyFrom (c, 0, a, c, pos, n);
        if (key != nullptr)
            for (int c = 0; c < 2 && 2 + c < channels; ++c) work.copyFrom (2 + c, 0, *key, c, pos, n);
        midi.clear();
        if (in != nullptr)
            for (; nextNote < in->size() && (*in)[nextNote].at < pos + n; ++nextNote) midi.addEvent ((*in)[nextNote].message, std::max (0, (*in)[nextNote].at - pos));
        const auto t0 = std::chrono::steady_clock::now();
        p.processBlock (work, midi);
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        spent += took;
        if (worst != nullptr) *worst = std::max (*worst, took);
        if (out != nullptr) for (const auto e : midi) out->push_back ({ pos + e.samplePosition, e.getMessage() });
        for (int c = 0; c < std::min (channels, a.getNumChannels()); ++c) a.copyFrom (c, pos, work, c, 0, n);
        head.ppq += n * head.bpm / (60.0 * sr);
    }
    return spent;
}

// Four chords, two seconds each, or one finger playing their roots.
std::vector<Note> fingers (double sr, double seconds, bool whole)
{
    static constexpr int chord[4][3] { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
    std::vector<Note> notes;
    for (int b = 0; b * 2.0 < seconds - 0.1; ++b)
        for (int k = 0; k < (whole ? 3 : 1); ++k)
        {
            const int key = chord[b % 4][k] + (whole ? 0 : 0);
            notes.push_back ({ (int) (b * 2.0 * sr), juce::MidiMessage::noteOn (1, key, 0.8f) });
            notes.push_back ({ (int) ((b * 2.0 + 1.9) * sr), juce::MidiMessage::noteOff (1, key) });
        }
    std::stable_sort (notes.begin(), notes.end(), [] (auto& x, auto& y) { return x.at < y.at; });
    return notes;
}

// Every note that starts has to end, once, and never before it began.
bool balanced (const std::vector<Note>& notes)
{
    std::map<int, int> open;
    for (auto& n : notes)
        if (n.message.isNoteOnOrOff() && (open[n.message.getChannel() * 128 + n.message.getNoteNumber()] += n.message.isNoteOn() ? 1 : -1) < 0) return false;
    for (auto& [k, count] : open) if (count != 0) return false;
    return true;
}

void save (const Audio& a, double sr, const juce::File& file)
{
    file.deleteFile();
    file.getParentDirectory().createDirectory();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (a.getNumChannels()).withBitsPerSample (24)))
        writer->writeFromAudioSampleBuffer (a, 0, a.getNumSamples());
}

//==============================================================================
int failures = 0;
void check (bool ok, const juce::String& what)
{
    if (! ok) ++failures;
    if (! ok) std::cout << "    FAIL  " << what << std::endl;
}

void testPlugin (Registry::Make make)
{
    const auto name = make()->getName();
    std::cout << name << std::endl;

    // Mix at zero must return the input exactly, late by the latency the host is told about.
    const bool instrument = make()->info.instrument;
    if (! instrument)
    {
    const bool hasLow = make()->param ("low") != nullptr && name == "Suede";
    for (int low = 0; low <= (hasLow ? 1 : 0); ++low)
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int block : { 1, 37, 512, 4096 })
        {
            if (block == 1 && sr > 48000) continue;
            auto p = make();
            Head head;
            p->setParam ("mix", 0);
            if (hasLow) p->setParam ("low", (float) low);
            start (*p, head, sr, block);
            if (low == 1) check (p->getLatencySamples() == 0, "low latency still reports " + juce::String (p->getLatencySamples()) + " samples");
            auto a = drums (sr, 0.6);
            const auto original = a;
            run (*p, head, a, block);
            float error = 0;
            const int late = p->getLatencySamples();
            for (int i = late; i < a.getNumSamples(); ++i)
                error = std::max (error, std::fabs (a.getSample (0, i) - original.getSample (0, i - late)));
            check (error < 1.0e-5f, "mix 0 is not a clean pass-through at " + juce::String (sr) + " / " + juce::String (block) + ", error " + juce::String (error, 6));
        }

    // Bypass is the same promise.
    {
        auto p = make();
        Head head;
        p->setParam ("bypass", 1);
        start (*p, head, 48000, 256);
        auto a = drums (48000, 1);
        const auto original = a;
        run (*p, head, a, 256);
        const int late = p->getLatencySamples();
        float error = 0;
        for (int i = late; i < a.getNumSamples(); ++i) error = std::max (error, std::fabs (a.getSample (1, i) - original.getSample (1, i - late)));
        check (error < 1.0e-5f, "bypass changes the sound, error " + juce::String (error, 6));
    }

    }

    // Presets: finite, not silent, not dangerously loud, and quiet again afterwards.
    const int presets = (int) make()->info.presets.size();
    const bool listens = dynamic_cast<Player*> (make().get()) != nullptr;
    for (int i = 0; instrument && ! listens && i < presets; ++i)
    {
        auto p = make();
        Head head;
        p->applyPreset (i);
        start (*p, head, 48000, 256);
        const auto notes = fingers (48000, 8, false);
        std::vector<Note> sent;
        Audio a (2, 48000 * 40);
        a.clear();
        run (*p, head, a, 256, nullptr, nullptr, &notes, &sent);
        const auto label = p->info.presets[(size_t) i].name;
        check (std::any_of (std::begin (kGroups), std::end (kGroups), [&] (auto* g) { return p->info.presets[(size_t) i].group == g; }), label + " is in the preset menu");
        const float loud = toDb (rmsOf (a, 0, 48000 * 8)), peak = toDb (peakOf (a));
        check (clean (a), label + " produced bad samples");
        check (loud > -34 && loud < -10, label + " plays at " + juce::String (loud, 1) + " dB");
        check (peak < 0, label + " peaks at " + juce::String (peak, 1) + " dB");
        check (rmsOf (a, 48000 * 38) < 1.0e-4f, label + " never stops ringing");
        check (! sent.empty() && balanced (sent), label + " leaves notes hanging");
        check (p->isAsleep(), label + " does not go to sleep");
        std::cout << "    " << label.paddedRight (' ', 26) << juce::String (loud, 1).paddedLeft (' ', 6) << " dB, peak " << juce::String (peak, 1).paddedLeft (' ', 5) << " dB, " << (int) sent.size() / 2 << " notes" << std::endl;
    }
    for (int i = 0; (! instrument || listens) && i < presets; ++i)
    {
        auto p = make();
        Head head;
        p->applyPreset (i);
        start (*p, head, 48000, 256);
        auto a = drums (48000, 6);
        a.addFrom (0, 0, chords (48000, 6), 0, 0, a.getNumSamples(), 0.6f);
        a.addFrom (1, 0, chords (48000, 6), 1, 0, a.getNumSamples(), 0.6f);
        const float before = rmsOf (a);
        std::vector<Note> sent;
        const auto notes = fingers (48000, 6, true);
        run (*p, head, a, 256, nullptr, nullptr, p->acceptsMidi() && ! listens ? &notes : nullptr, &sent);
        const float change = toDb (rmsOf (a) / before), peak = toDb (peakOf (a));
        const auto label = p->info.presets[(size_t) i].name;
        check (std::any_of (std::begin (kGroups), std::end (kGroups), [&] (auto* g) { return p->info.presets[(size_t) i].group == g; }), label + " is in the preset menu");
        check (clean (a), label + " produced bad samples");
        check (change > -14 && change < 8, label + " changes level by " + juce::String (change, 1) + " dB");
        check (peak < (listens ? 0 : 12), label + " peaks at " + juce::String (peak, 1) + " dB");

        Audio quiet (2, 48000 * 40);
        quiet.clear();
        std::vector<Note> after;
        run (*p, head, quiet, 256, nullptr, nullptr, nullptr, &after);
        for (auto& n : after) sent.push_back (n);
        head.playing = false;
        Audio last (2, 4800);
        last.clear();
        run (*p, head, last, 256, nullptr, nullptr, nullptr, &sent);
        check (balanced (sent), label + " leaves notes hanging");
        check (! p->producesMidi() || ! sent.empty(), label + " sends no notes");
        const bool settles = rmsOf (quiet, 48000 * 38) < 1.0e-4f;
        check (settles, label + " still sounds 38 s after the music stops: " + juce::String (toDb (rmsOf (quiet, 48000 * 38)), 1) + " dB");
        std::cout << "    " << label.paddedRight (' ', 26) << juce::String (change, 1).paddedLeft (' ', 6) << " dB vs input, peak " << juce::String (peak, 1).paddedLeft (' ', 5)
                  << " dB" << (p->isAsleep() ? ", sleeps when idle" : "") << std::endl;
    }

    // Anything goes: random settings, changing mid-block, loud input, odd block sizes, tempo jumps.
    {
        auto p = make();
        Head head;
        start (*p, head, 48000, 2048);
        juce::Random random (42);
        float loudest = 0;
        bool ok = true;
        for (int round = 0; round < 400; ++round)
        {
            for (auto* q : p->getParameters())
                if (random.nextFloat() < 0.35f && q != p->getBypassParameter())
                    q->setValueNotifyingHost (random.nextInt (6) == 0 ? (float) random.nextInt (2) : random.nextFloat());
            p->setParam ("out", 0);
            head.bpm = random.nextInt (8) == 0 ? 20 + random.nextInt (400) : head.bpm;
            if (random.nextInt (10) == 0) head.ppq = random.nextInt (1000) - 100;
            head.playing = random.nextInt (6) != 0;
            std::vector<Note> notes;
            for (int k = random.nextInt (4); --k >= 0;) notes.push_back ({ 0, random.nextBool() ? juce::MidiMessage::noteOn (1, random.nextInt (128), random.nextFloat()) : juce::MidiMessage::noteOff (1, random.nextInt (128)) });
            Audio a (2, 1 + random.nextInt (2048));
            const int kind = random.nextInt (4);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < a.getNumSamples(); ++i)
                    a.setSample (c, i, kind == 0 ? 0.0f : kind == 1 ? random.nextFloat() * 2 - 1 : kind == 2 ? ((i / 50) & 1 ? 1.0f : -1.0f) : std::sin ((float) i * 0.05f));
            run (*p, head, a, a.getNumSamples(), nullptr, nullptr, p->acceptsMidi() ? &notes : nullptr);
            ok &= clean (a);
            loudest = std::max (loudest, peakOf (a));
        }
        check (ok, "random settings produced bad samples");
        check (loudest < fromDb (30), "random settings reached " + juce::String (toDb (loudest), 1) + " dB");
        std::cout << "    random settings, loudest peak " << juce::String (toDb (loudest), 1) << " dB" << std::endl;
    }

    // Survive garbage from upstream.
    {
        auto p = make();
        Head head;
        start (*p, head, 48000, 256);
        auto a = drums (48000, 1);
        a.setSample (0, 5000, std::numeric_limits<float>::quiet_NaN());
        a.setSample (1, 6000, std::numeric_limits<float>::infinity());
        run (*p, head, a, 256);
        check (clean (a), "NaN at the input gets through");
    }

    // Saving and reloading gives back every setting.
    {
        auto p = make(), q = make();
        p->dice();
        p->setParam ("out", -3);
        juce::MemoryBlock saved;
        p->getStateInformation (saved);
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        bool same = true;
        for (int i = 0; i < p->getParameters().size(); ++i)
            same &= std::fabs (p->getParameters()[i]->getValue() - q->getParameters()[i]->getValue()) < 1.0e-4f;
        check (same, "settings are lost on reload");

        const auto diced = p->state.copyState();
        p->applyPreset (1);
        p->undo();
        bool undone = true;
        for (auto child : diced)
            undone &= std::fabs ((float) child["value"] - p->state.getRawParameterValue (child["id"].toString())->load()) < 0.01f * std::max (1.0f, std::fabs ((float) child["value"]));
        check (undone, "undo does not bring the settings back");
    }

    // Mono tracks, and mono into stereo.
    for (int outs : { 1, 2 })
    {
        if (instrument) break;
        auto p = make();
        juce::AudioProcessor::BusesLayout layout = p->getBusesLayout();
        layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        layout.outputBuses.getReference (0) = outs == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
        check (p->setBusesLayout (layout), "refuses mono in, " + juce::String (outs) + " out");
        Head head;
        start (*p, head, 48000, 256);
        auto a = drums (48000, 1);
        run (*p, head, a, 256);
        check (clean (a) && peakOf (a) > 0.01f, "mono in, " + juce::String (outs) + " out fails");
    }
}

//==============================================================================
// The specific promise each plugin makes.
Audio tone (double hz, double seconds, float level = 0.25f)
{
    Audio a (2, (int) (48000 * seconds));
    for (int i = 0; i < a.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c) a.setSample (c, i, level * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / 48000.0));
    return a;
}

// Level of one frequency over the second half of a recording, in dB.
float levelAt (const Audio& a, double hz)
{
    double re = 0, im = 0, weight = 0;
    const int start = a.getNumSamples() / 2, n = a.getNumSamples() - start;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / n), p = 2 * juce::MathConstants<double>::pi * hz * i / 48000.0;
        re += w * a.getSample (0, start + i) * std::cos (p);
        im += w * a.getSample (0, start + i) * std::sin (p);
        weight += w;
    }
    return toDb ((float) (2 * std::sqrt (re * re + im * im) / weight));
}

Audio through (const juce::String& name, Audio a, std::vector<Setting> settings)
{
    for (auto make : Registry::all())
        if (auto p = make(); p->getName() == name)
        {
            Head head;
            p->setParam ("mix", 1);
            for (auto& s : settings) p->setParam (s.id, s.value);
            start (*p, head, 48000, 256);
            run (*p, head, a, 256);
        }
    return a;
}

void testPromises()
{
    std::cout << "Promises" << std::endl;
    auto report = [] (bool ok, const juce::String& what) { if (ok) std::cout << "    " << what << std::endl; check (ok, what); };
    auto flatness = [] (const juce::String& name, std::vector<Setting> settings)
    {
        float worst = 0;
        for (double hz : { 50.0, 120.0, 400.0, 500.0, 1500.0, 3200.0, 8000.0 })
            worst = std::max (worst, std::fabs (levelAt (through (name, tone (hz, 3), settings), hz) - levelAt (tone (hz, 3), hz)));
        return worst;
    };

    {
        float logError = 0, expError = 0, turnError = 0;
        for (int i = 0; i < 200000; ++i)
        {
            const float u = (float) i / 200000.0f, x = std::pow (10.0f, -11.0f + 14.0f * u), y = -20.0f + 30.0f * u, z = -40.0f + 80.0f * u;
            float s, c;
            fastSinCos (z, s, c);
            logError = std::max (logError, std::fabs (fastLog2 (x) - std::log2 (x)));
            expError = std::max (expError, std::fabs (fastExp (y) / std::exp (y) - 1.0f));
            turnError = std::max (turnError, std::max (std::fabs (s - std::sin (z)), std::fabs (c - std::cos (z))));
        }
        report (logError < 1.0e-4f && expError < 1.0e-4f && turnError < 1.0e-4f, "Fast maths: log2 within " + juce::String (logError, 6) + ", exp within " + juce::String (100 * expError, 4) + "%, sine and cosine within " + juce::String (turnError, 6));
    }
    float off = flatness ("Zinc", { { "amount", 64 }, { "frequency", 500 }, { "pinch", 1.5f } });
    report (off < 0.3f, "Zinc: 64 stages change no frequency by more than " + juce::String (off, 2) + " dB");
    off = flatness ("Scald", { { "drive", 0 }, { "match", 0 }, { "bias", 0 } });
    report (off < 0.3f, "Scald: with no drive the three bands add back up within " + juce::String (off, 2) + " dB");
    off = flatness ("Lurch", { { "a_volume", 0 }, { "b_filter", 0 }, { "cutoff", 20000 }, { "resonance", 0 } });
    std::cout << "    Lurch: wide open with nothing connected, worst change " << juce::String (off, 2) << " dB up to 8 kHz" << std::endl;

    {
        const auto a = through ("Scald", tone (7000, 2, 0.5f), { { "drive", 0.6f }, { "character", 0.5f }, { "bias", 0 }, { "high", 1 }, { "match", 0 } });
        float harmonics = 0;
        for (double hz : { 7000.0, 14000.0, 21000.0 }) harmonics += juce::square (fromDb (levelAt (a, hz))) * 0.5f;
        const float all = juce::square (a.getRMSLevel (0, a.getNumSamples() / 2, a.getNumSamples() / 2));
        const float alias = 10 * std::log10 (std::max (1.0e-9f, all - harmonics) / all);
        report (alias < -30, "Scald: hard clipping a 7 kHz tone leaves aliasing " + juce::String (alias, 1) + " dB down");
    }
    {
        auto dry = tone (440, 3);
        const auto drumLoop = drums (48000, 3);
        for (int c = 0; c < 2; ++c) dry.addFrom (c, 0, drumLoop, c, 0, dry.getNumSamples());
        const auto wet = through ("Flurry", dry, { { "time", 7 }, { "feedback", 0 }, { "spray", 0 }, { "pitch", 0 }, { "spread", 0 }, { "density", 4 }, { "size", 120 } });
        float error = 0, signal = 0;
        for (int i = 48000; i < dry.getNumSamples(); ++i)
        {
            error += juce::square (wet.getSample (0, i) - dry.getSample (0, i - 18000));
            signal += juce::square (dry.getSample (0, i - 18000));
        }
        const float null = 10 * std::log10 (error / signal + 1.0e-12f);
        report (null < -40, "Flurry: a clean echo matches the original to " + juce::String (null, 1) + " dB, on the beat to the sample");
    }
    {
        Rng rng;
        Audio a (2, 48000 * 4);
        OnePole lp;
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const float x = 0.5f * lp.lp (rng.bi(), 0.12f) + 0.10f * (float) std::sin (2 * juce::MathConstants<double>::pi * 3000.0 * i / 48000.0);
            a.setSample (0, i, x);
            a.setSample (1, i, x);
        }
        auto band = [] (const Audio& x) { Svf f[3]; float e = 0; const float g = Svf::coef (800, 48000); for (int i = 0; i < x.getNumSamples(); ++i) { float s = x.getSample (0, i); for (auto& one : f) { one.tick (s, g, 0.7f); s = one.bp; } if (i > 96000) e += s * s; } return 10 * std::log10 (e); };   // three passes, so the whistle itself stays out
        const auto smooth = through ("Suede", a, { { "amount", 1 }, { "sharpness", 0.7f }, { "threshold", 3 } });
        const auto ringing = through ("Suede", a, { { "amount", -1 }, { "sharpness", 0.7f }, { "threshold", 3 } });
        const float whistle = levelAt (smooth, 3000) - levelAt (a, 3000), rest = band (smooth) - band (a), up = levelAt (ringing, 3000) - levelAt (a, 3000) - (band (ringing) - band (a));
        report (whistle < -8 && std::fabs (rest) < 1.5f, "Suede: takes a 3 kHz whistle down " + juce::String (-whistle, 1) + " dB and moves the band around 800 Hz by " + juce::String (rest, 1) + " dB");
        report (up > 10, "Suede: turned the other way the same whistle gains " + juce::String (up, 1) + " dB on that band");

        // The same promises without the latency.
        const auto quick = through ("Suede", a, { { "amount", 1 }, { "sharpness", 0.7f }, { "threshold", 3 }, { "low", 1 } });
        const auto quickRing = through ("Suede", a, { { "amount", -1 }, { "sharpness", 0.7f }, { "threshold", 3 }, { "low", 1 } });
        const float whistle2 = levelAt (quick, 3000) - levelAt (a, 3000), rest2 = band (quick) - band (a), up2 = levelAt (quickRing, 3000) - levelAt (a, 3000) - (band (quickRing) - band (a));
        report (whistle2 < -8 && std::fabs (rest2) < 1.5f, "Suede, low latency: the same whistle goes down " + juce::String (-whistle2, 1) + " dB and the 800 Hz band moves by " + juce::String (rest2, 1) + " dB");
        report (up2 > 10, "Suede, low latency: turned the other way it gains " + juce::String (up2, 1) + " dB");

        // Nothing to do means nothing done, and nothing late.
        const auto idle = through ("Suede", a, { { "amount", 0 }, { "low", 1 } });
        float error = 0;
        for (int i = 0; i < a.getNumSamples(); ++i) error = std::max (error, std::fabs (idle.getSample (0, i) - a.getSample (0, i)));
        report (error < 1.0e-4f, "Suede, low latency: at rest it returns the input sample for sample, worst error " + juce::String (toDb (error), 0) + " dB");

        // How long a sudden whistle gets away with it, compared with where it comes out.
        for (float low : { 0.0f, 1.0f })
        {
            Audio b (2, 48000 * 2);
            Rng noise;
            OnePole soft;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float x = 0.5f * soft.lp (noise.bi(), 0.12f) + (i >= 48000 ? 0.10f * (float) std::sin (2 * juce::MathConstants<double>::pi * 3000.0 * i / 48000.0) : 0.0f);
                b.setSample (0, i, x);
                b.setSample (1, i, x);
            }
            const auto c = through ("Suede", b, { { "amount", 1 }, { "sharpness", 0.7f }, { "threshold", 3 }, { "low", low } });
            const int from = 48000 + (low > 0.5f ? 0 : 2048);
            Svf f;
            float e = 0, top = 0, out = -1;
            for (int i = from - 4800; i < from + 24000; ++i)
            {
                f.tick (c.getSample (0, i), Svf::coef (3000, 48000), 0.1f);
                e += 0.004f * (f.bp * f.bp - e);
                if (i > from) top = std::max (top, e);
                if (i > from + 200 && e > 0.5f * top) out = (float) (i - from) / 48.0f;
            }
            std::cout << "    Suede" << (low > 0.5f ? ", low latency" : "") << ": a sudden whistle is half gone after " << juce::String (out, 0) << " ms" << std::endl;
        }

        // Switching while playing must not click.
        for (auto make : Registry::all())
            if (auto p = make(); p->getName() == "Suede")
            {
                Head head;
                p->setParam ("amount", 0);
                start (*p, head, 48000, 256);
                auto s = tone (200, 2);
                float jump = 0;
                for (int part = 0; part < 4; ++part)
                {
                    Audio piece (2, 24000);
                    for (int c = 0; c < 2; ++c) piece.copyFrom (c, 0, s, c, part * 24000, 24000);
                    p->setParam ("low", (float) (part & 1));
                    run (*p, head, piece, 256);
                    for (int c = 0; c < 2; ++c) s.copyFrom (c, part * 24000, piece, c, 0, 24000);
                }
                for (int i = 4802; i < s.getNumSamples(); ++i)
                    jump = std::max (jump, std::fabs (s.getSample (0, i) - 2 * s.getSample (0, i - 1) + s.getSample (0, i - 2)));
                p->setParam ("low", 1);
                p->applyPreset (2);
                p->dice();
                p->undo();
                p->undo();
                report (p->param ("low")->getValue() > 0.5f, "Suede: presets, dice and undo leave the latency switch alone");
                report (jump < 0.002f, "Suede: switching latency mid-song leaves no click, sharpest corner " + juce::String (toDb (jump), 0) + " dB");
            }
    }
    {
        // Lurch's repeats, half speed and fast gates. Every step is spelled out so the defaults stay out of it.
        const std::vector<Setting> open { { "a_volume", 0 }, { "b_filter", 0 }, { "cutoff", 20000 }, { "resonance", 0 }, { "a_glide", 0 } };
        auto lurch = [&] (const Audio& a, std::vector<Setting> more, std::vector<float> steps)
        {
            auto s = open;
            s.insert (s.end(), more.begin(), more.end());
            s.push_back ({ "a_steps", (float) steps.size() });
            for (int i = 0; i < (int) steps.size(); ++i) s.push_back ({ "a" + juce::String (i + 1), steps[(size_t) i] });
            return through ("Lurch", a, s);
        };
        // In dB, how far b strays from a copy of a that is so many samples older, between two times.
        auto differs = [] (const Audio& b, const Audio& a, int older, int from, int to)
        {
            float error = 0, signal = 1.0e-9f;
            for (int i = from; i < to; ++i) { error += juce::square (b.getSample (0, i) - a.getSample (0, i - older)); signal += juce::square (a.getSample (0, i - older)); }
            return 10 * std::log10 (error / signal + 1.0e-12f);
        };
        Audio noise (2, 48000 * 4);
        Rng rng;
        for (int i = 0; i < noise.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) noise.setSample (c, i, 0.3f * rng.bi());
        const auto plain = lurch (noise, {}, { 0, 0, 0, 0 });

        // One live sixteenth, then three that repeat it. A sixteenth at 120 bpm is 6000 samples.
        const auto repeats = lurch (noise, { { "a_rate", 6 }, { "a_stutter", 1 } }, { 0, 0.47f, 0.47f, 0.47f });
        float worst = -200, live = -200;
        for (int beat = 1; beat < 8; ++beat)
        {
            live = std::max (live, differs (repeats, plain, 0, beat * 24000, beat * 24000 + 5700));
            for (int k = 1; k < 4; ++k) worst = std::max (worst, differs (repeats, plain, k * 6000, beat * 24000 + k * 6000, beat * 24000 + (k + 1) * 6000 - 300));
        }
        report (worst < -50 && live < -50, "Lurch: stutter repeats a sixteenth on the grid, " + juce::String (worst, 0) + " dB from the original, and leaves live steps alone to " + juce::String (live, 0) + " dB");

        const auto tiny = lurch (noise, { { "a_rate", 6 }, { "a_stutter", 1 } }, { 0, 0.94f, 0.94f, 0.94f });
        report (differs (tiny, plain, 6000 + 1500, 24000 + 6000 + 1500, 24000 + 6000 + 2700) < -50, "Lurch: the tallest steps repeat a 1/64 slice");

        // The same backwards, on noise with no top end, because the filter shifts the top by a sample.
        auto dull = noise;
        for (int c = 0; c < 2; ++c)
        {
            float y1 = 0, y2 = 0;
            for (int i = 0; i < dull.getNumSamples(); ++i) { y1 += 0.05f * (dull.getSample (c, i) - y1); y2 += 0.05f * (y1 - y2); dull.setSample (c, i, 4 * y2); }
        }
        const auto backwards = lurch (dull, { { "a_rate", 6 }, { "a_stutter", -1 } }, { 0, 0.47f, 0.47f, 0.47f });
        float error = 0, signal = 0;
        for (int i = 400; i < 5400; ++i)   // slices begin 192 samples, 4 ms, before the beat
        {
            error += juce::square (backwards.getSample (0, 24000 + 6000 - 192 + i) - dull.getSample (0, 24000 - 192 + 5999 - i));
            signal += juce::square (dull.getSample (0, 24000 - 192 + 5999 - i));
        }
        report (10 * std::log10 (error / signal) < -15, "Lurch: dragged down, it repeats backwards, " + juce::String (10 * std::log10 (error / signal), 0) + " dB from a mirrored slice");

        const auto half = lurch (tone (1000, 8), { { "a_rate", 1 }, { "a_tape", 1 } }, { 0.5f, 0.5f, 0.5f, 0.5f });
        report (levelAt (half, 500) > levelAt (half, 1000) + 30, "Lurch: half speed plays 1000 Hz at 500 Hz, " + juce::String (levelAt (half, 500) - levelAt (half, 1000), 0) + " dB above what is left at 1000");

        const auto gate = lurch (tone (4000, 2), { { "a_rate", 12 }, { "a_volume", 1 } }, { 1, 0 });
        float loud = 0, shut = 0;
        for (int i = 48000; i < 94500; ++i) (i % 1500 >= 400 && i % 1500 < 700 ? loud : i % 1500 >= 1150 && i % 1500 < 1450 ? shut : live) += juce::square (gate.getSample (0, i));
        report (loud > 100 * shut, "Lurch: a 1/128 gate really opens and shuts, " + juce::String (10 * std::log10 (loud / (shut + 1.0e-9f)), 0) + " dB apart");

        // No clicks: a steady low tone chopped every which way must not grow sharp corners.
        auto corner = [] (const Audio& a) { float j = 0; for (int i = 48000; i < a.getNumSamples(); ++i) j = std::max (j, std::fabs (a.getSample (0, i) - 2 * a.getSample (0, i - 1) + a.getSample (0, i - 2))); return j; };
        const auto low = tone (110, 8);
        const std::vector<float> chops { 0, 0.71f, 0.94f, 0.35f, 0, 0.59f, 0.82f }, slows { 0, 0.5f, 1, 0, 0.8f };
        for (auto [what, id, rate, by, steps] : { std::tuple ("repeating", "a_stutter", 6, 1.0f, chops), std::tuple ("repeating backwards", "a_stutter", 6, -1.0f, chops),
                                                  std::tuple ("stopping the tape on", "a_tape", 4, 1.0f, slows), std::tuple ("reversing the tape on", "a_tape", 4, -0.9f, slows) })
        {
            const float sharp = corner (lurch (low, { { "a_rate", (float) rate }, { id, by } }, steps));
            report (sharp < 0.01f, juce::String ("Lurch: ") + what + " a bass note leaves no clicks, sharpest corner " + juce::String (toDb (sharp), 0) + " dB");
        }

        // A project saved before there were 32 steps, Stutter and Tape has to come back sounding the same.
        for (auto make : Registry::all())
            if (auto p = make(), q = make(); p->getName() == "Lurch")
            {
                q->applyPreset (27);   // leave something behind that loading must clear
                p->applyPreset (9);
                auto tree = p->state.copyState();
                for (int i = tree.getNumChildren(); --i >= 0;)
                {
                    const auto id = tree.getChild (i)["id"].toString();
                    if (id.endsWith ("_stutter") || id.endsWith ("_tape") || ((id.startsWith ("a") || id.startsWith ("b")) && id.substring (1).getIntValue() > 16)) tree.removeChild (i, nullptr);
                }
                juce::MemoryBlock saved;
                if (auto xml = tree.createXml()) juce::AudioProcessor::copyXmlToBinary (*xml, saved);
                q->setStateInformation (saved.getData(), (int) saved.getSize());
                auto a = drums (48000, 4), b = a;
                Head one, two;
                start (*p, one, 48000, 256);
                start (*q, two, 48000, 256);
                run (*p, one, a, 256);
                run (*q, two, b, 256);
                report (differs (a, b, 0, 0, a.getNumSamples()) < -100, "Lurch: a project from before this version loads and sounds the same");
            }
    }
    // With a sidechain connected, the kick should push the chords down and let them back up.
    for (auto [name, index, low] : { std::tuple ("Lurch", 7, 0), std::tuple ("Suede", 4, 0), std::tuple ("Suede", 4, 1) })
        for (auto make : Registry::all())
            if (auto p = make(); p->getName() == name)
            {
                Head head;
                p->enableAllBuses();
                p->applyPreset (index);
                if (low == 1) p->setParam ("low", 1);
                start (*p, head, 48000, 256);
                auto a = chords (48000, 6);
                const auto before = a;
                Audio key (2, a.getNumSamples());
                key.clear();
                const auto hits = chords (48000, 6);
                for (int i = 0; i < key.getNumSamples(); ++i)
                    if (i % 24000 < 6000)
                        for (int c = 0; c < 2; ++c) key.setSample (c, i, hits.getSample (c, i));
                run (*p, head, a, 256, nullptr, &key);
                const int late = p->getLatencySamples();
                float during = 0, between = 0;
                for (int beat = 4; beat < 11; ++beat)
                {
                    during += toDb (rmsOf (a, beat * 24000 + late + 2000, 4000) / rmsOf (before, beat * 24000 + 2000, 4000)) / 7;
                    between += toDb (rmsOf (a, beat * 24000 + late + 18000, 4000) / rmsOf (before, beat * 24000 + 18000, 4000)) / 7;
                }
                report (during < between - 3 && between > -3, juce::String (name) + (low == 1 ? ", low latency" : "") + ": \"" + p->info.presets[(size_t) index].name + "\" ducks by " + juce::String (during, 1) + " dB under the sidechain and sits at " + juce::String (between, 1) + " dB between hits");
            }
    {
        // Blending dry and distorted sound must not carve holes where the bands meet.
        float worst = 0;
        for (float mix : { 0.25f, 0.5f, 0.75f })
            for (double hz : { 60.0, 120.0, 180.0, 260.0, 900.0, 2400.0, 3200.0, 4200.0, 8000.0 })
                worst = std::max (worst, std::fabs (levelAt (through ("Scald", tone (hz, 2), { { "drive", 0 }, { "match", 0 }, { "bias", 0 }, { "mix", mix } }), hz) - levelAt (tone (hz, 2), hz)));
        report (worst < 0.5f, "Scald: half dry, half wet changes no frequency by more than " + juce::String (worst, 2) + " dB");
    }
    for (float cents : { 5.0f, 20.0f, 60.0f })
    {
        // Mix the tone down to zero hertz; how fast what is left turns is the detune.
        const auto a = through ("Throng", tone (1000, 12), { { "voices", 1 }, { "detune", cents }, { "startle", 0 }, { "orbit", 0 }, { "keeplow", 20 } });
        OnePole i1, i2, q1, q2;
        float last = 0, most = 0;
        const float c = OnePole::coef (60, 48000);
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const double p = 2 * juce::MathConstants<double>::pi * 1000.0 * i / 48000.0;
            const float re = i2.lp (i1.lp (a.getSample (0, i) * (float) std::cos (p), c), c), im = q2.lp (q1.lp (a.getSample (0, i) * (float) std::sin (p), c), c);
            if (i % 480 == 0)
            {
                const float angle = std::atan2 (im, re);
                float turn = angle - last;
                turn -= kTau * std::round (turn / kTau);
                if (i > 48000 && re * re + im * im > 1.0e-6f) most = std::max (most, std::fabs (1200.0f * std::log2 (1.0f + turn * 100.0f / kTau / 1000.0f)));
                last = angle;
            }
        }
        report (most > 0.5f * cents && most < 2.0f * cents, "Throng: Detune at " + juce::String (cents, 0) + " drifts up to " + juce::String (most, 1) + " cents");
    }
}

//==============================================================================
#include "players.h"

//==============================================================================
double cost (juce::AudioProcessor& p, int block, double* worst = nullptr)
{
    Head head;
    start (p, head, 48000, block);
    auto warm = chords (48000, 1);
    run (p, head, warm, block);
    auto a = drums (48000, 10);
    const auto pad = chords (48000, 10);
    for (int c = 0; c < 2; ++c) a.addFrom (c, 0, pad, c, 0, a.getNumSamples(), 0.6f);
    return 100.0 * run (p, head, a, block, worst) / 10.0;
}

void bench()
{
    std::cout << "Share of one CPU core, 48 kHz stereo, 128-sample blocks. 'Peak' is the slowest block against its deadline." << std::endl;
    for (auto make : Registry::all())
    {
        const int presets = (int) make()->info.presets.size();
        for (int i = 0; i < presets; ++i)
        {
            auto p = make();
            p->applyPreset (i);
            double worst = 0;
            const double c = cost (*p, 128, &worst);
            std::cout << p->getName().paddedRight (' ', 9) << p->info.presets[(size_t) i].name.paddedRight (' ', 26) << juce::String (c, 2).paddedLeft (' ', 6) << "%   peak "
                      << juce::String (100.0 * worst * 48000.0 / 128.0, 1).paddedLeft (' ', 5) << "%" << std::endl;
        }
        if (make()->getName() == "Suede")
            for (double sr : { 48000.0, 96000.0 })
            {
                auto p = make();
                Head head;
                p->setParam ("low", 1);
                start (*p, head, sr, 128);
                auto a = drums (sr, 10);
                const auto pad = chords (sr, 10);
                for (int c = 0; c < 2; ++c) a.addFrom (c, 0, pad, c, 0, a.getNumSamples(), 0.6f);
                double worst = 0;
                const double c = 10.0 * run (*p, head, a, 128, &worst);
                std::cout << p->getName().paddedRight (' ', 9) << ("(low latency, " + juce::String (sr / 1000, 0) + " kHz)").paddedRight (' ', 26) << juce::String (c, 2).paddedLeft (' ', 6) << "%   peak "
                          << juce::String (100.0 * worst * sr / 128.0, 1).paddedLeft (' ', 5) << "%" << std::endl;
            }
        auto p = make();
        Head head;
        start (*p, head, 48000, 128);
        Audio quiet (2, 48000 * 20);
        quiet.clear();
        run (*p, head, quiet, 128);
        quiet.clear();
        std::cout << p->getName().paddedRight (' ', 9) << juce::String ("(silence)").paddedRight (' ', 26) << juce::String (100.0 * run (*p, head, quiet, 128) / 20.0, 2).paddedLeft (' ', 6) << "%" << std::endl;
    }
}

void shots (const juce::File& folder, const juce::String& only, int preset)
{
    folder.createDirectory();
    for (auto make : Registry::all())
    {
        auto p = make();
        if (only.isNotEmpty() && ! p->getName().equalsIgnoreCase (only)) continue;
        if (preset > 0) p->applyPreset (preset - 1);
        Head head;
        start (*p, head, 48000, 256);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
        editor->setVisible (true);
        auto a = drums (48000, 1.55);
        const auto pad = chords (48000, 1.55);
        for (int c = 0; c < 2; ++c) a.addFrom (c, 0, pad, c, 0, a.getNumSamples(), 1.0f);
        std::vector<Note> notes;
        if (dynamic_cast<Player*> (p.get()) != nullptr)
        {
            a = labsong::makeSong (48000, 120);
            run (*p, head, a, 480);
            head.ppq = 48.02;
            Audio more (2, (int) (96000 * 2.4));
            for (int c = 0; c < 2; ++c) more.copyFrom (c, 0, a, c, 12 * 96000, more.getNumSamples());
            a = more;
        }
        if (p->getName() == "Lilt") a = labsong::makeVoice (48000, { 60, 62, 64, 67, 65, 64, 62, 64 }, 0.55);
        if (p->getName() == "Swoon") notes = { { 100, juce::MidiMessage::noteOn (1, 37, 0.8f) }, { 200, juce::MidiMessage::noteOn (1, 44, 0.8f) }, { 300, juce::MidiMessage::noteOn (1, 62, 0.8f) } };
        // Pictures that scroll need to be looked at while it plays.
        for (int pos = 0; pos < a.getNumSamples(); pos += 1600)
        {
            Audio piece (2, std::min (1600, a.getNumSamples() - pos));
            for (int c = 0; c < 2; ++c) piece.copyFrom (c, 0, a, c, pos, piece.getNumSamples());
            run (*p, head, piece, 256, nullptr, nullptr, pos == 0 ? &notes : nullptr);
            for (auto* child : editor->getChildComponent (0)->getChildren()) if (auto* canvas = dynamic_cast<Canvas*> (child)) canvas->tick();
        }
        // Smoothed pictures need a few frames to arrive.
        juce::Image image;
        for (int i = 0; i < 20; ++i) image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const auto file = folder.getChildFile (p->getName().toLowerCase() + (preset > 0 ? " " + juce::String (preset) : juce::String()) + ".png");
        file.deleteFile();
        if (auto stream = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (image, *stream);
        std::cout << file.getFullPathName() << std::endl;

        if (p->getName() == "Racket")
            for (auto* child : editor->getChildComponent (0)->getChildren())
                if (auto* canvas = dynamic_cast<Canvas*> (child))
                    for (float y : { 100.0f, 250.0f })
                    {
                        // The prompt that sets which notes a row of drums sends.
                        const juce::Point<float> at (40, y);
                        const auto now = juce::Time::getCurrentTime();
                        canvas->mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, canvas, canvas, now, at, now, 1, false));
                        canvas->tick();
                        image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
                        const auto promptFile = folder.getChildFile ("racket notes " + juce::String ((int) y) + ".png");
                        promptFile.deleteFile();
                        if (auto stream = promptFile.createOutputStream()) juce::PNGImageFormat().writeImageToStream (image, *stream);
                    }

        // And of the preset menu, which is a window of its own.
        for (auto* child : editor->getChildComponent (0)->getChildren())
            if (auto* box = dynamic_cast<juce::ComboBox*> (child); box != nullptr && box->getTitle() == "Preset")
            {
                box->showPopup();
                for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                    if (auto* menu = juce::Desktop::getInstance().getComponent (i); menu != editor.get() && menu->getHeight() > 100)
                    {
                        const auto menuFile = folder.getChildFile (p->getName().toLowerCase() + " menu.png");
                        menuFile.deleteFile();
                        if (auto stream = menuFile.createOutputStream())
                            juce::PNGImageFormat().writeImageToStream (menu->createComponentSnapshot (menu->getLocalBounds()), *stream);
                    }
                juce::PopupMenu::dismissAllActiveMenus();
                break;
            }
    }
}

// The first eight seconds of a file, looped if it is shorter, at 48 kHz and a sensible level.
Audio load (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    Audio a (2, 48000 * 8);
    a.clear();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { std::cout << "cannot read " << file.getFullPathName() << std::endl; return a; }
    const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 8));
    Audio raw (2, length + 8);
    raw.clear();
    reader->read (&raw, 0, length, 0, true, true);
    const double step = reader->sampleRate / 48000.0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const double at = std::fmod (i * step, (double) length);
            const int k = (int) at;
            a.setSample (c, i, lerp (raw.getSample (c, k), raw.getSample (c, k + 1), (float) (at - k)));
        }
    a.applyGain (0.7f / std::max (0.01f, peakOf (a)));
    return a;
}

void render (const juce::File& folder, const juce::String& only, const juce::StringArray& files, bool wet)
{
    struct Source { juce::String name; Audio audio; };
    std::vector<Source> sources;
    for (auto& f : files)
    {
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (f);
        sources.push_back ({ file.getFileNameWithoutExtension(), load (file) });
    }
    if (sources.empty()) sources = { { "drums", drums (48000, 8) }, { "chords", chords (48000, 8) }, { "bass", bass (48000, 8) } };
    for (auto& s : sources) save (s.audio, 48000, folder.getChildFile ("dry " + s.name + ".wav"));
    for (auto make : Registry::all())
        if (only.isEmpty() || make()->getName().equalsIgnoreCase (only))
        for (int i = 0; i < (int) make()->info.presets.size(); ++i)
            for (auto& s : sources)
            {
                auto p = make();
                const bool listens = dynamic_cast<Player*> (p.get()) != nullptr;
                if (p->info.instrument && ! listens && &s != &sources.front()) continue;
                Head head;
                p->applyPreset (i);
                if (wet) p->setParam ("mix", 1);
                start (*p, head, 48000, 256);
                auto a = s.audio;
                if (p->info.instrument && ! listens) a.clear();
                const auto notes = fingers (48000, 8, ! p->info.instrument);
                run (*p, head, a, 256, nullptr, nullptr, p->acceptsMidi() && dynamic_cast<Player*> (p.get()) == nullptr ? &notes : nullptr);
                save (a, 48000, folder.getChildFile (p->getName()).getChildFile (juce::String (i + 1) + " " + p->info.presets[(size_t) i].name + " - " + s.name + ".wav"));
            }
}

int host (const juce::File& file, bool names)
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, file.getFullPathName());
    if (found.isEmpty()) { std::cout << "nothing usable in " << file.getFullPathName() << std::endl; return 1; }
    for (auto* d : found)
    {
        juce::String error;
        auto p = format.createInstanceFromDescription (*d, 48000, 128, error);
        if (p == nullptr) { std::cout << d->name << ": " << error << std::endl; return 1; }
        if (names) { for (auto* q : p->getParameters()) std::cout << q->getName (100) << std::endl; continue; }
        p->enableAllBuses();
        double worst = 0;
        const double c = cost (*p, 128, &worst);
        std::cout << d->manufacturerName << " " << d->name << " " << d->version << ": " << juce::String (c, 2) << "% of a core, peak block " << juce::String (100.0 * worst * 48000.0 / 128.0, 1)
                  << "%, latency " << p->getLatencySamples() << " samples, " << p->getParameters().size() << " parameters"
                  << (d->isInstrument ? ", instrument" : "") << (p->acceptsMidi() ? ", notes in" : "") << (p->producesMidi() ? ", notes out" : "") << std::endl;
        if (p->producesMidi())
        {
            // The notes have to make it through the finished plugin, not only through our own code.
            // A fresh copy, because the one above was cut off in the middle of a note.
            p->releaseResources();
            p = format.createInstanceFromDescription (*d, 48000, 128, error);
            if (p == nullptr) return 1;
            p->enableAllBuses();
            Head head;
            start (*p, head, 48000, 128);
            auto a = chords (48000, 16);
            const auto notes = fingers (48000, 16, false);
            std::vector<Note> sent;
            run (*p, head, a, 128, nullptr, nullptr, d->name == "Swoon" ? &notes : nullptr, &sent);
            head.playing = false;
            Audio last (2, 48000);
            last.clear();
            run (*p, head, last, 128, nullptr, nullptr, nullptr, &sent);
            int count = 0;
            std::map<int, int> open;
            for (auto& n : sent)
                if (n.message.isNoteOnOrOff())
                    if (int& o = open[n.message.getNoteNumber()]; (o += n.message.isNoteOn() ? 1 : -1) < 0 || o > 1) { std::cout << "  note " << n.message.getNoteNumber() << " at " << n.at << " leaves " << o << " open" << std::endl; }
            for (auto& n : sent) count += n.message.isNoteOn();
            std::cout << "  sent " << count << " notes in 16 s" << (balanced (sent) ? ", all of them ended" : ", some never ended") << std::endl;
            if (count == 0 || ! balanced (sent)) return 1;
        }
        p->releaseResources();
    }
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    auto path = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (args[i]); };

    if (args[0] == "test")
    {
        for (auto make : Registry::all())
            if (args.size() < 2 || make()->getName().equalsIgnoreCase (args[1])) testPlugin (make);
        if (args.size() < 2) testPromises();
        if (args.size() < 2 || args[1] == "listening") testListening();
        if (args.size() < 2 || args[1] == "voices") testVoices();
        if (args.size() < 2 || args[1] == "instruments") testInstruments();
        if (args.size() < 2 || args[1] == "hands") testHands();
        std::cout << (failures == 0 ? "All checks passed." : juce::String (failures) + " checks failed.") << std::endl;
        return failures == 0 ? 0 : 1;
    }
    if (args[0] == "bench")                      { bench(); return 0; }
    if (args[0] == "shots" && args.size() > 1)   { shots (path (1), args.size() > 2 ? args[2] : juce::String(), args.size() > 3 ? args[3].getIntValue() : 0); return 0; }
    if (args[0] == "render" && args.size() > 1)
    {
        // A plugin name may come before the files.
        juce::StringArray files (args);
        files.removeRange (0, 2);
        const bool wet = files.contains ("wet");
        files.removeString ("wet");
        juce::String only;
        for (auto make : Registry::all())
            if (files.size() > 0 && make()->getName().equalsIgnoreCase (files[0])) { only = files[0]; files.remove (0); }
        render (path (1), only, files, wet);
        return 0;
    }
    if (args[0] == "host" && args.size() > 1)    return host (path (1), args.contains ("names"));
    std::cout << "lab test [plugin] | bench | shots <folder> [plugin] [preset] | render <folder> [plugin] [audio files] | host <file.vst3>" << std::endl;
    return 1;
}
