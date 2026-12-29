// Test material with known answers: a song whose sections, chords and rhythm are
// written down here, and a voice whose pitch is.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "listen.h"

namespace labsong
{
using namespace ldsp;

struct Part { char name; int bars; float loud; const Chord* chords; const char* rhythm; bool bright; };
inline const Chord verseChords[4] { { 9, Quality::minor }, { 5, Quality::major }, { 0, Quality::major }, { 7, Quality::major } };     // Am F C G
inline const Chord chorusChords[4] { { 5, Quality::major }, { 7, Quality::major }, { 9, Quality::minor }, { 4, Quality::minor } };    // F G Am Em
inline const std::vector<Part>& form()
{
    static const std::vector<Part> f { { 'i', 4, 0.10f, verseChords, "x---------------", false }, { 'v', 8, 0.22f, verseChords, "x-------x-------", false },
                                       { 'c', 8, 0.75f, chorusChords, "x-----x---x-----", true }, { 'v', 8, 0.22f, verseChords, "x-------x-------", false },
                                       { 'c', 8, 0.75f, chorusChords, "x-----x---x-----", true }, { 'o', 4, 0.10f, verseChords, "x---------------", false } };
    return f;
}
inline int songBars() { int n = 0; for (auto& p : form()) n += p.bars; return n; }
inline const Part& partAt (int bar, int& inPart)
{
    for (auto& p : form()) { if (bar < p.bars) { inPart = bar; return p; } bar -= p.bars; }
    inPart = 0;
    return form().back();
}
inline Chord chordAt (int bar) { int in; const auto& p = partAt (bar, in); return p.chords[in % 4]; }

inline juce::AudioBuffer<float> makeSong (double sr, double bpm)
{
    const double barSeconds = 240.0 / bpm;
    juce::AudioBuffer<float> a (2, (int) (sr * barSeconds * songBars()));
    Rng rng;
    double phase[3][2] {}, low = 0;
    OnePole f1, f2;
    float tick = 0;
    for (int i = 0; i < a.getNumSamples(); ++i)
    {
        const double at = i / sr / barSeconds;
        const int bar = std::min (songBars() - 1, (int) at);
        int in;
        const auto& p = partAt (bar, in);
        const auto c = p.chords[in % 4];
        const double slots = (at - bar) * 16;
        double since = 99;
        for (int s = 0; s <= (int) slots; ++s) if (p.rhythm[s] == 'x') since = (slots - s) * barSeconds / 16;
        float x = 0;
        const auto& notes = chordNotes (c.quality);
        for (int k = 0; k < 3; ++k)
            for (int d = 0; d < 2; ++d)
            {
                const int pc = (c.root + notes[(size_t) k]) % 12, note = 48 + pc + (k > 0 && pc < c.root ? 12 : 0);
                phase[k][d] = std::fmod (phase[k][d] + 440.0 * std::exp2 ((note - 69) / 12.0) * (d == 0 ? 0.998 : 1.002) / sr, 1.0);
                x += (float) (2 * phase[k][d] - 1);
            }
        const float cut = OnePole::coef (p.bright ? 3500.0f : 1100.0f, sr);
        x = f2.lp (f1.lp (x, cut), cut) * 0.16f * (p.bright ? 0.5f + 0.5f * (float) std::exp (-since * 5) : 1.0f) * (float) std::min (1.0, (at - bar) * barSeconds * 200 + 0.2);
        low = std::fmod (low + 440.0 * std::exp2 ((28 + (c.root + 8) % 12 - 69) / 12.0) / sr, 1.0);
        if (p.name != 'i' && p.name != 'o') x += 0.5f * (float) (std::sin (6.28318530718 * low) * std::exp (-since * 4) * std::min (1.0, since * 150));
        if (p.bright) { if (i % (int) (sr * barSeconds / 8) == 0) tick = 1; tick *= 0.9985f; x += 0.12f * tick * rng.bi(); }
        a.setSample (0, i, x * p.loud);
        a.setSample (1, i, x * p.loud);
    }
    return a;
}

// Pulses through a mouth. Notes are MIDI numbers, one per `each` seconds; 0 is an s, -1 is silence.
inline juce::AudioBuffer<float> makeVoice (double sr, const std::vector<float>& notes, double each, float vibrato = 0.25f)
{
    juce::AudioBuffer<float> a (2, (int) (sr * each * (double) notes.size()));
    Rng rng;
    Svf mouth[4], breath;
    double phase = 0;
    float glide = notes[0] > 0 ? notes[0] : 57, env = 0, tilt = 0;
    static constexpr float hz[4] { 700, 1150, 2700, 3500 }, level[4] { 1, 0.6f, 0.3f, 0.16f }, k[4] { 0.12f, 0.09f, 0.06f, 0.06f };
    for (int i = 0; i < a.getNumSamples(); ++i)
    {
        const double t = i / sr;
        const float note = notes[(size_t) std::min ((double) notes.size() - 1, t / each)];
        if (note > 0) glide += 0.0006f * (note - glide);
        env += (note > 0 ? 0.0012f : 0.004f) * ((note > 0 ? 1.0f : 0.0f) - env);
        const double f = 440.0 * std::exp2 ((glide + vibrato * std::sin (6.28318530718 * 5.4 * t) - 69) / 12.0);
        phase += f / sr;
        float pulse = 0;
        if (phase >= 1) { phase -= 1; pulse = (float) std::sqrt (sr / f) * 0.6f; }
        tilt += 0.35f * (pulse + 0.02f * rng.bi() - tilt);
        float x = 0;
        for (int m = 0; m < 4; ++m) { mouth[m].tick (tilt, Svf::coef (hz[m], sr), k[m]); x += level[m] * mouth[m].bp * k[m] * 4; }
        x *= env * 0.32f;
        if (note == 0) { breath.tick (rng.bi(), Svf::coef (6500, sr), 0.6f); x += 0.10f * breath.bp; }
        a.setSample (0, i, x);
        a.setSample (1, i, x);
    }
    return a;
}

// Pitch as a MIDI number and how exactly it repeats, 0 to 1, around one moment.
inline std::pair<float, float> pitchAt (const juce::AudioBuffer<float>& a, double sr, double seconds, float expected)
{
    const int start = (int) (seconds * sr), period = (int) (sr / (440.0 * std::exp2 ((expected - 69) / 12.0))), width = std::max (2048, 3 * period);
    if (start + width + 2 * period > a.getNumSamples()) return { 0.0f, 0.0f };
    const float* x = a.getReadPointer (0) + start;
    float best = -1;
    const int from = (int) (period * 0.89), to = (int) (period * 1.12) + 3;
    int lag = from + 1;
    std::vector<float> all ((size_t) to + 1, -1.0f);
    for (int d = from; d < to; ++d)
    {
        float xy = 0, xx = 1.0e-9f, yy = 1.0e-9f;
        for (int i = 0; i < width; ++i) { xy += x[i] * x[i + d]; xx += x[i] * x[i]; yy += x[i + d] * x[i + d]; }
        all[(size_t) d] = xy / std::sqrt (xx * yy);
        if (d > from && all[(size_t) d] > best) { best = all[(size_t) d]; lag = d; }
    }
    const float u = all[(size_t) lag - 1], w = all[(size_t) lag + 1], bend = u - 2 * best + w;
    const float part = u > -1 && w > -1 && bend < -1.0e-9f ? 0.5f * (u - w) / bend : 0.0f;
    return { (float) (69 + 12 * std::log2 (sr / (lag + part) / 440.0)), best };
}
} // namespace labsong
