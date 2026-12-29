// What Racket and Prowl hear. Ear turns audio into one small description per bar,
// Song remembers those bars, and Shape is what can be worked out from them: sections,
// loudness, key, chords and a guess at the style. No JUCE in here.
#pragma once

#include <string>

#include "dsp.h"

namespace ldsp
{
constexpr int kBars = 512, kSlots = 32;   // bars remembered; sixteenths in the longest bar
constexpr int kStyles = 26, kGuessed = 10;   // it guesses among the first ten; the rest are only ever picked by hand
enum Style { pop, rock, postRock, rnb, boomBap, trap, house, breaks, funk, slowBurn, neoSoul, drill, jersey, garage, drumAndBass, techno, disco, synthwave, reggaeton, afrobeats, reggae, punk, metal, psychedelic, bossa, swingTime };

struct BarHeard
{
    float level = -100, low = -100, mid = -100, high = -100;   // dB
    float hit[kSlots] {}, lowHit[kSlots] {};                   // how hard something starts on each sixteenth, 0 to 1
    float chroma[2][12] {}, bass[2][12] {};                    // notes in each half of the bar, loudest = 1
    float heard = 0;                                           // how much of the bar was listened to
};

struct Chord
{
    int root = -1, quality = 0;   // root -1: nothing to go on
    bool operator== (const Chord&) const = default;
};
enum Quality { major, minor, dominant7, major7, minor7, diminished };
inline const std::vector<int>& chordNotes (int quality)
{
    static const std::vector<int> q[] { { 0, 4, 7 }, { 0, 3, 7 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 3, 6 } };
    return q[quality];
}

inline const char* noteName (int pc)
{
    static const char* const names[] { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return names[(pc % 12 + 12) % 12];
}
inline std::string chordName (Chord c)
{
    static const char* const ends[] { "", "m", "7", "maj7", "m7", "dim" };
    return c.root < 0 ? std::string() : std::string (noteName (c.root)) + ends[c.quality];
}

struct Key { int root = 0; bool minor = false; float sure = 0; };

inline bool inKey (int note, Key k)
{
    static constexpr int maj = 0b101010110101, min = 0b010110101101;   // bit n: n semitones above the root
    return (((k.minor ? min : maj) >> (((note - k.root) % 12 + 12) % 12)) & 1) != 0;
}

inline Key findKey (const float (&notes)[12])
{
    // Krumhansl and Kessler's listener ratings of how well each note fits a key.
    static constexpr float fit[2][12] { { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f },
                                        { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f } };
    float mean = 0, best = -2, second = -2;
    for (float n : notes) mean += n / 12.0f;
    Key key;
    for (int m = 0; m < 2; ++m)
        for (int r = 0; r < 12; ++r)
        {
            float fm = 0, xy = 0, xx = 0, yy = 0;
            for (float f : fit[m]) fm += f / 12.0f;
            for (int i = 0; i < 12; ++i)
            {
                const float x = notes[(r + i) % 12] - mean, y = fit[m][i] - fm;
                xy += x * y; xx += x * x; yy += y * y;
            }
            const float c = xx > 1.0e-9f ? xy / std::sqrt (xx * yy) : 0.0f;
            if (c > best) { second = best; best = c; key.root = r; key.minor = m == 1; }
            else second = std::max (second, c);
        }
    key.sure = clamp01 (best) * clamp01 (0.4f + 6.0f * (best - second));
    return key;
}

inline Chord findChord (const float* chroma, const float* bass, const Key* key)
{
    float total = 0, low = 0;
    for (int i = 0; i < 12; ++i) { total += chroma[i]; low = std::max (low, bass[i]); }
    if (total < 0.05f && low < 0.05f) return {};
    Chord best;
    float top = -9;
    for (int q = 0; q < 6; ++q)
        for (int r = 0; r < 12; ++r)
        {
            const auto& notes = chordNotes (q);
            float in = 0, missing = 1;
            for (int n : notes)
            {
                const float c = chroma[(r + n) % 12] / (total + 1.0e-6f);
                in += c;
                missing = std::min (missing, c);
            }
            float s = in + 0.8f * std::min (missing, 0.1f) + 0.22f * bass[r] / (low + 1.0e-6f) - (notes.size() > 3 ? 0.10f : 0.0f) - (q == diminished ? 0.05f : 0.0f);
            if (key != nullptr)
                for (int n : notes)
                    if (! inKey (r + n, *key)) s -= 0.045f * key->sure;
            if (s > top) { top = s; best = { r, q }; }
        }
    return best;
}

//==============================================================================
class Ear
{
public:
    void prepare (double rate)
    {
        sr = rate;
        hop = std::max (1, (int) (0.005 * sr));
        every = std::max (1, (int) std::lround (sr / 6000.0));
        lowRate = sr / every;
        fft.prepare (kWindow, false);
        frame.resize (kWindow);
        spectrum.resize (kWindow);
        for (int i = 0; i < kWindow; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (kTau * (float) i / kWindow);
        clear();
    }

    void clear()
    {
        for (auto& f : split) f.reset();
        for (auto& f : anti) f.reset();
        for (int b = 0; b < 3; ++b) sum[b] = fast[b] = slow[b] = peak[b] = 0;
        ring.fill (0);
        std::fill_n (live, 12, 0.0f);
        std::fill_n (liveBass, 12, 0.0f);
        count = phase = w = fresh = 0;
        total = 0;
        level = -100;
        forget();
        left = {};
    }

    // The song position jumped. A bar that was as good as over still counts, or loops would never learn their last bar.
    void forget()
    {
        for (auto& b : work)
        {
            if (b.index >= 0 && b.sent < 2 && b.bar.heard >= 0.75f && b.index >= left.index) left = b;
            b = {};
        }
        sinceJump = 0;
        current = -1000;
    }

    // at: position in bars. inc: bars per sample.
    void feed (const float* l, const float* r, int n, double at, double inc, int slots)
    {
        if (std::fabs (at - expected) > 0.004 + 64 * inc) forget();
        const float g1 = Svf::coef (150, sr), g2 = Svf::coef (3000, sr), ga = Svf::coef (1500, sr);
        for (int i = 0; i < n; ++i)
        {
            const float x = isBad (l[i]) || isBad (r[i]) ? 0.0f : 0.5f * (l[i] + r[i]);
            split[0].tick (x, g1, 1.414f);
            split[1].tick (x, g2, 1.414f);
            const float m = x - split[0].lp - split[1].hp;
            sum[0] += split[0].lp * split[0].lp;
            sum[1] += m * m;
            sum[2] += split[1].hp * split[1].hp;
            total += x * x;

            anti[0].tick (x, ga, 1.848f);
            anti[1].tick (anti[0].lp, ga, 0.765f);
            if (++phase >= every)
            {
                phase = 0;
                w = (w + 1) & (kWindow - 1);
                ring[(size_t) w] = anti[1].lp;
                if (++fresh >= 256) { fresh = 0; spectrumAt (at + i * inc, inc); }
            }
            if (++count >= hop) hopAt (at + i * inc, inc, slots);
        }
        expected = at + n * inc;
        sinceJump += n;
    }

    // Bars come out as soon as they end, then once more when their last notes have been analysed.
    bool take (int& index, BarHeard& bar)
    {
        if (left.index >= 0)
        {
            index = left.index;
            bar = finish (left);
            left = {};
            return true;
        }
        for (auto& b : work)
        {
            const bool early = b.sent == 0 && b.index < current, late = b.sent == 1 && expected > b.index + 1 + b.lag;
            if (b.index < 0 || ! (early || late)) continue;
            ++b.sent;
            if (b.bar.heard < 0.75f) continue;
            index = b.index;
            bar = finish (b);
            return true;
        }
        return false;
    }

    // The bar still going on, for planning the one after it just in time.
    bool peek (int index, BarHeard& bar) const
    {
        for (auto& b : work)
            if (b.index == index && b.bar.heard >= 0.75f) { bar = finish (b); return true; }
        return false;
    }

    float level = -100;              // right now, dB
    float live[12] {}, liveBass[12] {};   // notes of the last third of a second
    int64_t sinceJump = 0;
    double delay() const { return 0.5 * kWindow / lowRate; }   // seconds the notes run behind

private:
    static constexpr int kWindow = 2048;
    struct Work { int index = -1000, hops = 0, sent = 0; double lag = 0; float all = 0, band[3] {}; BarHeard bar; };

    static float db (float e) { return 10.0f * std::log10 (e + 1.0e-10f); }

    static BarHeard finish (const Work& b)
    {
        BarHeard bar = b.bar;
        const float inv = 1.0f / (float) std::max (1, b.hops);
        bar.level = db (b.all * inv); bar.low = db (b.band[0] * inv); bar.mid = db (b.band[1] * inv); bar.high = db (b.band[2] * inv);
        for (auto* set : { &bar.chroma, &bar.bass })
        {
            // Halves share a scale, so a half where nothing sounds stays empty.
            float most = 1.0e-9f;
            for (auto& half : *set) for (float v : half) most = std::max (most, v);
            for (auto& half : *set) for (float& v : half) v = bar.level < -70 ? 0.0f : v / most;
        }
        return bar;
    }

    Work& barAt (int index)
    {
        Work* oldest = &work[0];
        for (auto& b : work)
        {
            if (b.index == index) return b;
            if (b.index < oldest->index) oldest = &b;
        }
        *oldest = {};
        oldest->index = index;
        return *oldest;
    }

    void hopAt (double at, double inc, int slots)
    {
        const int index = (int) std::floor (at);
        auto& here = barAt (index);
        current = index;
        here.lag = delay() * sr * inc * 1.1;
        ++here.hops;
        here.bar.heard = (float) (here.hops * hop * inc);

        static constexpr float quick[3] { 0.018f, 0.007f, 0.004f };
        const float dt = (float) hop / (float) sr;
        float strongest = 0, low = 0;
        for (int b = 0; b < 3; ++b)
        {
            const float e = sum[b] / (float) count;
            here.band[b] += e;
            fast[b] += (1.0f - std::exp (-dt / quick[b])) * (e - fast[b]);
            peak[b] = std::max (fast[b], peak[b] * std::exp (-dt / 8.0f));
            const float eps = 0.003f * peak[b] + 1.0e-8f;
            const float rise = std::log ((fast[b] + eps) / (slow[b] + eps));
            slow[b] += (1.0f - std::exp (-dt / 0.07f)) * (fast[b] - slow[b]);
            const float hit = clamp01 ((rise - 0.35f) / 2.0f) * std::sqrt (std::sqrt (fast[b] / (peak[b] + 1.0e-9f)));
            if (b == 0) low = hit;
            strongest = std::max (strongest, hit * (b == 2 ? 0.8f : 1.0f));
        }
        here.all += total / (float) count;
        level = db (lerp (fromDb (2 * level), total / (float) count, 0.15f));
        sum[0] = sum[1] = sum[2] = total = 0;
        count = 0;

        // An onset belongs to the nearest sixteenth, which may be the first one of the next bar.
        const double t = (at - 0.012 * sr * inc - index) * slots + 0.5;
        int slot = (int) std::floor (t);
        if (slot < 0) return;
        auto& target = slot >= slots ? barAt (index + 1) : here;
        slot %= slots;
        if (slot < kSlots)
        {
            target.bar.hit[slot] = std::max (target.bar.hit[slot], strongest);
            target.bar.lowHit[slot] = std::max (target.bar.lowHit[slot], low);
        }
    }

    void spectrumAt (double at, double inc)
    {
        for (int i = 0; i < kWindow; ++i) frame[(size_t) i] = window[(size_t) i] * ring[(size_t) ((w + 1 + i) & (kWindow - 1))];
        fft.forward (frame.get(), spectrum.get());
        auto power = [&] (int k) { return spectrum[(size_t) (2 * k)] * spectrum[(size_t) (2 * k)] + spectrum[(size_t) (2 * k + 1)] * spectrum[(size_t) (2 * k + 1)]; };
        const float bin = (float) lowRate / kWindow;
        const int top = std::min (kWindow / 2 - 2, (int) (1600.0f / bin));
        float loudest = 0;
        for (int k = 8; k < top; ++k) loudest = std::max (loudest, power (k));
        std::fill_n (live, 12, 0.0f);
        std::fill_n (liveBass, 12, 0.0f);
        if (loudest > 1.0e-4f)
            for (int k = std::max (3, (int) (32.0f / bin)); k < top; ++k)
            {
                const float p = power (k), a = power (k - 1), b = power (k + 1);
                if (p < a || p < b || p < loudest * 1.0e-4f) continue;
                const float la = std::log (a + 1.0e-12f), lp = std::log (p + 1.0e-12f), lb = std::log (b + 1.0e-12f);
                const float hz = ((float) k + 0.5f * (la - lb) / (la - 2 * lp + lb - 1.0e-9f)) * bin;
                const float note = 69.0f + 12.0f * std::log2 (hz / 440.0f), whole = std::round (note);
                const float fits = 1.0f - 1.6f * std::fabs (note - whole);
                if (fits <= 0) continue;
                const float amp = std::sqrt (std::sqrt (p));
                const int pc = ((int) whole % 12 + 12) % 12;
                if (hz > 90) live[pc] += fits * amp / (1.0f + hz / 500.0f);
                if (hz < 210) liveBass[pc] += fits * std::sqrt (p) / (1.0f + hz / 80.0f);
            }

        // The window is centred on the past; credit the bar that was playing then.
        const double back = delay() * sr;
        if (sinceJump < (int64_t) back) return;
        const double then = at - back * inc;
        auto& b = barAt ((int) std::floor (then));
        const int half = then - std::floor (then) >= 0.5 ? 1 : 0;
        for (int i = 0; i < 12; ++i) { b.bar.chroma[half][i] += live[i]; b.bar.bass[half][i] += liveBass[i]; }
    }

    double sr = 48000, lowRate = 6000, expected = -1.0e9;
    int hop = 240, every = 8, count = 0, phase = 0, w = 0, fresh = 0, current = -1000;
    Svf split[2], anti[2];
    float sum[3] {}, fast[3] {}, slow[3] {}, peak[3] {}, total = 0;
    std::array<float, kWindow> ring {}, window {};
    Aligned frame, spectrum;
    Fft fft;
    Work work[4], left;
};

//==============================================================================
struct Song
{
    std::array<BarHeard, kBars> bars;
    std::array<bool, kBars> seen {};
    int slots = 16, beat = 4;   // sixteenths in a bar, and between beats
    uint32_t version = 1;

    bool has (int b) const { return b >= 0 && b < kBars && seen[(size_t) b]; }
    int first() const { for (int b = 0; b < kBars; ++b) if (seen[(size_t) b]) return b; return 0; }
    int end() const   { for (int b = kBars; --b >= 0;) if (seen[(size_t) b]) return b + 1; return 0; }
    void put (int b, const BarHeard& bar) { if (b < 0 || b >= kBars) return; bars[(size_t) b] = bar; seen[(size_t) b] = true; ++version; }
    void clear() { seen.fill (false); ++version; }

    std::vector<uint8_t> pack() const
    {
        std::vector<uint8_t> d { 1, (uint8_t) slots, (uint8_t) beat };
        auto unit = [&] (float v) { d.push_back ((uint8_t) (255.0f * clamp01 (v) + 0.5f)); };
        for (int b = 0; b < kBars; ++b)
        {
            if (! seen[(size_t) b]) continue;
            const auto& x = bars[(size_t) b];
            d.push_back ((uint8_t) (b & 255));
            d.push_back ((uint8_t) (b >> 8));
            for (float v : { x.level, x.low, x.mid, x.high }) unit ((v + 100.0f) / 110.0f);
            for (int s = 0; s < slots; ++s) { unit (x.hit[s]); unit (x.lowHit[s]); }
            for (int h = 0; h < 2; ++h) for (int k = 0; k < 12; ++k) { unit (x.chroma[h][k]); unit (x.bass[h][k]); }
        }
        return d;
    }

    bool unpack (const uint8_t* d, size_t size)
    {
        if (size < 3 || d[0] != 1 || d[1] < 1 || d[1] > kSlots || d[2] < 1 || d[2] > kSlots) return false;
        clear();
        slots = d[1]; beat = d[2];
        const size_t each = (size_t) (2 + 4 + 2 * slots + 48);
        for (size_t at = 3; at + each <= size; at += each)
        {
            const uint8_t* p = d + at;
            const int b = p[0] | (p[1] << 8);
            if (b >= kBars) continue;
            p += 2;
            auto unit = [&] { return (float) *p++ / 255.0f; };
            BarHeard x;
            x.heard = 1;
            for (float* v : { &x.level, &x.low, &x.mid, &x.high }) *v = unit() * 110.0f - 100.0f;
            for (int s = 0; s < slots; ++s) { x.hit[s] = unit(); x.lowHit[s] = unit(); }
            for (int h = 0; h < 2; ++h) for (int k = 0; k < 12; ++k) { x.chroma[h][k] = unit(); x.bass[h][k] = unit(); }
            put (b, x);
        }
        return true;
    }
};

//==============================================================================
struct Section { int start = 0, end = 0, letter = 0; float energy = 0; };

struct Shape
{
    std::vector<Section> sections;
    std::array<float, kBars> energy {};
    std::array<int16_t, kBars> section {};
    std::array<std::array<Chord, 2>, kBars> chords {};
    Key key;
    int style = pop, bars = 0;
    float loudest = -22;

    static constexpr int kFeatures = 17;
    using Feature = std::array<float, kFeatures>;

    void reserve() { sections.reserve (kBars); features.resize (kBars); novelty.resize (kBars + 1); means.reserve (kBars); }

    static Feature featureOf (const BarHeard& b, int slots)
    {
        Feature f {};
        float hits = 0, most = 1.0e-6f;
        for (int s = 0; s < slots; ++s) hits += b.hit[s] > 0.25f ? 1.0f : 0.0f;
        f[0] = std::max (-60.0f, b.level) / 5.0f;
        f[1] = std::max (-60.0f, b.low) / 9.0f;
        f[2] = std::max (-60.0f, b.mid) / 9.0f;
        f[3] = std::max (-70.0f, b.high) / 9.0f;
        f[4] = 1.6f * hits / (float) slots;
        for (int k = 0; k < 12; ++k) { f[(size_t) (5 + k)] = b.chroma[0][k] + b.chroma[1][k]; most = std::max (most, f[(size_t) (5 + k)]); }
        for (int k = 0; k < 12; ++k) f[(size_t) (5 + k)] *= 0.45f / most;
        return f;
    }

    static float apart (const Feature& a, const Feature& b)
    {
        float d = 0;
        for (int i = 0; i < kFeatures; ++i) d += (a[(size_t) i] - b[(size_t) i]) * (a[(size_t) i] - b[(size_t) i]);
        return std::sqrt (d);
    }

    void work (const Song& song, double bpm)
    {
        bars = song.end();
        sections.clear();
        means.clear();
        loudest = -22;
        float notes[12] {};
        for (int b = 0; b < bars; ++b)
        {
            if (! song.has (b)) continue;
            const auto& x = song.bars[(size_t) b];
            loudest = std::max (loudest, x.level);
            features[(size_t) b] = featureOf (x, song.slots);
            for (int h = 0; h < 2; ++h) for (int k = 0; k < 12; ++k) notes[k] += x.chroma[h][k] + 0.5f * x.bass[h][k];
        }
        key = findKey (notes);

        for (int b = 0; b < bars; ++b)
        {
            energy[(size_t) b] = 0;
            chords[(size_t) b] = {};
            if (! song.has (b)) continue;
            const auto& x = song.bars[(size_t) b];
            energy[(size_t) b] = energyOf (x, song.slots);
            if (x.level > -65)
                for (int h = 0; h < 2; ++h) chords[(size_t) b][(size_t) h] = findChord (x.chroma[h], x.bass[h], &key);
            // One half with nothing new in it keeps the other half's chord.
            auto& c = chords[(size_t) b];
            if (c[1].root < 0) c[1] = c[0];
            if (c[0].root < 0) c[0] = c[1];
        }

        findSections (song);
        style = guessStyle (song, bpm);
    }

    float energyOf (const BarHeard& x, int slots) const
    {
        float hits = 0;
        for (int s = 0; s < slots; ++s) hits += x.hit[s] > 0.25f ? 1.0f : 0.0f;
        if (x.level < loudest - 40) return 0;
        const float loud = clamp01 (1.0f + (x.level - loudest + 1.0f) / 18.0f), bright = clamp01 (1.0f + (x.high - x.level + 14.0f) / 24.0f);
        return clamp01 (0.78f * loud + 0.12f * bright + 0.10f * clamp01 (2.0f * hits / (float) slots));
    }

private:
    std::vector<Feature> features;
    std::vector<float> novelty;
    struct Mean { Feature f; };
    std::vector<Mean> means;

    Feature mean (const Song& song, int from, int to) const
    {
        Feature m {};
        int n = 0;
        for (int b = std::max (0, from); b < std::min (bars, to); ++b)
            if (song.has (b)) { ++n; for (int i = 0; i < kFeatures; ++i) m[(size_t) i] += features[(size_t) b][(size_t) i]; }
        for (auto& v : m) v /= (float) std::max (1, n);
        return m;
    }

    void findSections (const Song& song)
    {
        float average = 0;
        int counted = 0;
        for (int b = 0; b <= bars; ++b) novelty[(size_t) b] = 0;
        for (int b = 1; b < bars; ++b)
            if (song.has (b) && song.has (b - 1))
            {
                const float wide = apart (mean (song, b - 4, b), mean (song, b, b + 4)), tight = apart (features[(size_t) (b - 1)], features[(size_t) b]);
                novelty[(size_t) b] = 0.65f * wide + 0.35f * tight;
                average += novelty[(size_t) b];
                ++counted;
            }
        average /= (float) std::max (1, counted);
        const float bar = std::max (0.62f, 1.35f * average);

        int start = song.first();
        auto close = [&] (int end)
        {
            Section s;
            s.start = start; s.end = end;
            float sum = 0;
            int n = 0;
            for (int b = start; b < end; ++b) if (song.has (b)) { sum += energy[(size_t) b]; ++n; }
            s.energy = sum / (float) std::max (1, n);
            const auto m = mean (song, start, end);
            s.letter = -1;
            float nearest = 0.62f;
            int letters = 0;
            for (size_t i = 0; i < sections.size(); ++i)
            {
                letters = std::max (letters, sections[i].letter + 1);
                if (const float d = apart (means[i].f, m); d < nearest) { nearest = d; s.letter = sections[i].letter; }
            }
            if (s.letter < 0) s.letter = letters;
            sections.push_back (s);
            means.push_back ({ m });
            start = end;
        };
        for (int b = start + 1; b < bars; ++b)
        {
            if (! song.has (b)) continue;
            if (! song.has (b - 1)) { close (b); continue; }   // a gap in what was heard
            const float n = novelty[(size_t) b], bonus = (b - start) % 8 == 0 ? 1.25f : (b - start) % 4 == 0 ? 1.12f : (b - start) % 2 == 0 ? 0.9f : 0.75f;
            bool top = b - start >= 2 && n * bonus > bar;
            for (int d = 1; d <= 3 && top; ++d) top = n >= novelty[(size_t) std::max (0, b - d)] && (b + d >= bars || n > novelty[(size_t) (b + d)]);
            if (top) close (b);
        }
        if (bars > start) close (bars);
        for (size_t i = 0; i < sections.size(); ++i)
            for (int b = sections[i].start; b < sections[i].end; ++b) section[(size_t) b] = (int16_t) i;
    }

    // A guess from tempo and texture. The window shows it, and the Style menu overrules it.
    int guessStyle (const Song& song, double bpm) const
    {
        float n = 0, busy = 0, low = 0, high = 0, four = 0, off = 0, loud = 0, quietest = 0;
        for (int b = 0; b < bars; ++b)
        {
            if (! song.has (b) || energy[(size_t) b] <= 0) continue;
            const auto& x = song.bars[(size_t) b];
            ++n;
            low += x.low - x.level;
            high += x.high - x.level;
            loud += x.level - loudest;
            quietest = std::min (quietest, x.level - loudest);
            float on = 0, between = 0;
            for (int s = 0; s < song.slots; ++s)
            {
                busy += x.hit[s] > 0.25f ? 1.0f / (float) song.slots : 0.0f;
                (s % song.beat == 0 ? on : between) += x.lowHit[s] > 0.3f ? 1.0f : 0.0f;
                off += s % 2 == 1 && x.hit[s] > 0.25f ? 1.0f / (float) song.slots : 0.0f;
            }
            four += on >= (float) (song.slots / song.beat) - 0.5f && between < 1.5f ? 1.0f : 0.0f;
        }
        if (n < 1) return bpm < 80 ? rnb : bpm > 150 ? breaks : pop;
        busy /= n; low /= n; high /= n; four /= n; off /= n;
        auto near = [] (double x, double centre, double width) { const double d = (x - centre) / width; return (float) std::exp (-0.5 * d * d); };
        auto up = [] (float x, float from, float to) { return clamp01 ((x - from) / (to - from)); };
        const float t = (float) bpm, deep = up (low, -12, -3), bright = up (high, -30, -12), busyness = up (busy, 0.1f, 0.6f), wide = up (-quietest, 6, 20);
        float score[kGuessed];
        score[pop]      = 0.55f + 0.35f * near (t, 112, 16);
        score[rock]     = 0.75f * near (t, 128, 26) * (0.35f + 0.65f * bright) * (0.5f + 0.5f * busyness) + 0.15f * (1 - deep);
        score[postRock] = (0.35f + 0.45f * wide) * (1.15f - 0.8f * busyness) * std::max (near (t, 132, 22), near (t, 74, 12)) + 0.12f;
        score[rnb]      = std::max (near (t, 68, 11), 0.8f * near (t, 92, 9)) * (0.75f + 0.25f * (1 - bright)) * 0.98f;
        score[boomBap]  = near (t, 89, 6) * (0.45f + 0.30f * deep + 0.25f * up (off, 0.02f, 0.15f));
        score[trap]     = near (t, 144, 9) * (0.5f + 0.35f * deep + 0.25f * (1 - bright));
        score[house]    = near (t, 124, 5) * (0.55f + 0.5f * four + 0.1f * deep);
        score[breaks]   = near (t, 171, 9) * 0.95f;
        score[funk]     = near (t, 106, 9) * (0.25f + 1.6f * up (off, 0.05f, 0.3f)) * 0.8f;
        score[slowBurn] = near (t, 50, 11) * 0.95f + 0.25f * (1 - busyness) * near (t, 62, 12);
        return (int) (std::max_element (score, score + kGuessed) - score);
    }
};

//==============================================================================
// Everything a player gets to know about the bar it is about to play.
struct Moment
{
    int bar = 0, slots = 16, beat = 4;
    bool known = false;       // heard before; otherwise what follows is a prediction
    bool rest = false;        // nothing to play along to
    bool alone = false;       // no song at all: the player makes up a simple form
    BarHeard music;
    float energy = 0.5f, nextEnergy = -1;   // -1: no idea what comes next
    int letter = 0, inSection = 0, toEnd = -1;   // toEnd: bars left in the section counting this one, -1 unknown
    bool newSection = false;
    int style = pop;
    Key key;
    Chord chords[2], next;
};

// What will bar b be, going by the bars before it? Returns the bar it should resemble, or -1.
inline int expectedBar (const Song& song, int b)
{
    if (song.has (b)) return b;
    if (! song.has (b - 1)) return -1;
    // Look for any earlier moment that led up to its next bar the way the last few bars led up to this one.
    float best = 0.55f;
    int lag = 0;
    for (int p = 1; p < b; ++p)
    {
        float same = 0, weight = 1, tested = 0;
        for (int j = b - 1; j >= std::max (0, b - 8) && song.has (j) && song.has (j - p); --j, weight *= 0.72f)
        {
            const auto &x = song.bars[(size_t) j], &y = song.bars[(size_t) (j - p)];
            float xy = 0, xx = 1.0e-6f, yy = 1.0e-6f;
            for (int h = 0; h < 2; ++h)
                for (int k = 0; k < 12; ++k)
                {
                    const float u = x.chroma[h][k] + x.bass[h][k], v = y.chroma[h][k] + y.bass[h][k];
                    xy += u * v; xx += u * u; yy += v * v;
                }
            same += weight * (xy / std::sqrt (xx * yy) - 0.015f * std::min (12.0f, std::fabs (x.level - y.level)));
            tested += weight;
        }
        const float score = same / (tested + 0.12f) + (p == 4 || p == 8 ? 0.02f : 0.0f);
        if (score > best + 0.004f) { best = score; lag = p; }
    }
    return lag > 0 ? b - lag : song.has (b - 4) ? b - 4 : b - 1;   // with nothing to go on, bet on four-bar loops
}

inline Moment momentAt (const Song& song, const Shape& shape, int b)
{
    Moment m;
    m.bar = b;
    m.slots = song.slots;
    m.beat = song.beat;
    m.style = shape.style;
    m.key = shape.key;
    m.known = song.has (b);
    const int like = expectedBar (song, b);
    if (like < 0) { m.rest = true; return m; }
    m.music = song.bars[(size_t) like];
    for (int h = 0; h < 2; ++h) m.chords[h] = shape.chords[(size_t) like][(size_t) h];
    const int after = m.known && song.has (b + 1) ? b + 1 : m.known ? expectedBar (song, b + 1) : like + 1;
    m.next = shape.chords[(size_t) (after >= 0 && song.has (after) ? after : like)][0];

    const int from = m.known ? b : b - 1;   // the bar whose section this is
    const auto& s = shape.sections[(size_t) shape.section[(size_t) from]];
    m.letter = s.letter;
    m.inSection = b - s.start;
    m.newSection = m.known && b == s.start;
    // Live, the last bar says more than the section it belongs to.
    m.energy = m.known ? lerp (s.energy, shape.energy[(size_t) b], 0.35f) : shape.energy[(size_t) (b - 1)];
    m.rest = shape.energy[(size_t) from] <= 0.02f;
    if (m.known)
        if (const auto next = (size_t) shape.section[(size_t) from] + 1; next < shape.sections.size() && shape.sections[next].start == s.end)
        {
            m.toEnd = s.end - b;
            m.nextEnergy = shape.sections[next].energy;
        }
    return m;
}
} // namespace ldsp
