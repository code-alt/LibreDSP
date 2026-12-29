// Lilt: harmonies made from the voice you sing, played by notes or following a key.
//
// Tracker finds the pitch and marks every cycle of the voice. Each harmony singer cuts
// two-cycle grains around those marks and lays them down again at its own pitch, so the
// vowel stays where it was. Far below the original pitch such grains stop touching each
// other and turn to buzz, so there they give way to pulses shaped like the vowel itself.
#include "player.h"

namespace
{
using namespace ldsp;

enum { crowd, throat, natural, human, follow, glide, consonants, glitch, spread, playBy, keyChoice, part1, part2, part3, part4, hold, low };
constexpr int kParts = 12, kSingers = 6;
const int kSteps[] { 0, -14, -9, -7, -5, -4, -3, -2, 0, 2, 3, 4, 5, 7, 9, 14 };   // scale steps for each choice; the first means off

Info makeInfo()
{
    Info i;
    i.name = "Lilt";
    i.theme = { juce::Colour (0xfff3c9d5), juce::Colour (0xff2c1230), juce::Colour (0xff7a2bd6) };
    i.mixLaw = MixLaw::balance;
    i.defaultMix = 0.45f;
    i.tailSeconds = 1;
    i.notesIn = true;
    i.canvasHeight = 300;
    const juce::StringArray steps { "Off", "2 octaves down", "Octave + 3rd down", "Octave down", "6th down", "5th down", "4th down", "3rd down", "Unison", "3rd up", "4th up", "5th up", "6th up", "Octave up", "Octave + 3rd up", "2 octaves up" };
    auto part = [&] (const char* id, const char* name, int def) { return offPanel (noDice (choice (id, name, steps, def, "One harmony, counted in notes of the key. Used when Lilt follows the key."))); };
    i.params = {
        knob ("crowd", "Crowd", 1, kSingers, 1, Unit::whole, "Singers on every note. One is a harmony, six is a choir."),
        knob ("throat", "Throat", -12, 12, 0, Unit::none, "Smaller or larger singers, in semitones, without changing the notes."),
        knob ("natural", "Natural", 0, 1, 0.35f, Unit::percent, "Gives low notes bigger throats and high notes smaller ones, the way different people would sound."),
        knob ("human", "Human", 0, 1, 0.3f, Unit::percent, "Drift in tuning and timing. More of it separates the singers."),
        knob ("follow", "Follow", 0, 1, 0.7f, Unit::percent, "How much of your vibrato and scoops the harmonies copy. At zero they hold dead straight."),
        knob ("glide", "Glide", 0, 600, 25, Unit::ms, "Time to slide from one note to the next.", 90),
        knob ("consonants", "Consonants", 0, 1, 0.5f, Unit::percent, "How loudly the harmonies say their t's and s's."),
        knob ("glitch", "Glitch", 0, 1, 0, Unit::percent, "Singers get stuck, skip back, jump an octave or change size, in time with the project."),
        knob ("spread", "Spread", 0, 1, 0.6f, Unit::percent, "How wide the harmonies stand."),
        offPanel (noDice (choice ("playby", "Harmony", { "Follow the key", "Play the notes" }, 0, "Follow a key by itself, or play the harmonies from a keyboard or MIDI clip."))),
        offPanel (noDice (choice ("key", "Key", keyChoices(), 0, "Listen works out the key from what you sing. Pick one if you know it."))),
        part ("part1", "Part 1", 9), part ("part2", "Part 2", 11), part ("part3", "Part 3", 0), part ("part4", "Part 4", 0),
        offPanel (toggle ("hold", "Hold", false, "When playing the notes, your last vowel keeps ringing for as long as you hold the keys.")),
        offPanel (sticky (toggle ("low", "Low Latency", false, "Half the delay, for singing live. Loses you below about D3."))),
    };
    i.presets = {
        { "Two Above", {}, "Everyday" },
        { "Third Above", { { "part2", 0 }, { "mix", .4f } }, "Everyday" },
        { "Third Below", { { "part1", 7 }, { "part2", 0 }, { "mix", .4f } }, "Everyday" },
        { "Wide Double", { { "part1", 8 }, { "part2", 0 }, { "crowd", 2 }, { "human", .75f }, { "spread", 1 }, { "mix", .4f } }, "Everyday" },
        { "Octave Under", { { "part1", 3 }, { "part2", 0 }, { "natural", .5f }, { "spread", 0 }, { "mix", .35f } }, "Everyday" },
        { "Play The Chords", { { "playby", 1 }, { "human", .25f }, { "follow", .4f } }, "Vocals" },
        { "R&B Stack", { { "part1", 9 }, { "part2", 11 }, { "part3", 7 }, { "crowd", 2 }, { "human", .5f }, { "follow", .85f }, { "spread", .8f } }, "Vocals" },
        { "Four Part", { { "part1", 9 }, { "part2", 11 }, { "part3", 3 }, { "part4", 6 }, { "natural", .55f }, { "human", .35f } }, "Vocals" },
        { "Gospel Choir", { { "part1", 9 }, { "part2", 11 }, { "part3", 3 }, { "part4", 13 }, { "crowd", 5 }, { "human", .7f }, { "natural", .7f }, { "spread", 1 } }, "Vocals" },
        { "Choir On Keys", { { "playby", 1 }, { "crowd", 6 }, { "human", .75f }, { "natural", .7f }, { "follow", .3f }, { "spread", 1 }, { "glide", 60 }, { "hold", 1 } }, "Vocals" },
        { "Falsetto Halo", { { "part1", 13 }, { "part2", 14 }, { "part3", 11 }, { "throat", -1.5f }, { "crowd", 3 }, { "human", .6f }, { "consonants", .15f }, { "spread", 1 }, { "mix", .35f } }, "Vocals" },
        { "Voice As A Pad", { { "playby", 1 }, { "hold", 1 }, { "crowd", 4 }, { "human", .6f }, { "follow", 0 }, { "glide", 180 }, { "consonants", 0 }, { "mix", 1 }, { "spread", 1 } }, "Instruments" },
        { "Prismatic", { { "playby", 1 }, { "follow", 0 }, { "human", 0 }, { "glide", 0 }, { "natural", 0 }, { "mix", .75f }, { "spread", .5f } }, "Instruments" },
        { "Sung Bass", { { "part1", 1 }, { "part2", 3 }, { "natural", .8f }, { "human", .1f }, { "follow", .3f }, { "spread", 0 }, { "mix", .55f } }, "Instruments" },
        { "Demon Behind You", { { "part1", 3 }, { "part2", 1 }, { "throat", 6 }, { "crowd", 2 }, { "human", .4f }, { "mix", .5f } }, "Strange" },
        { "Doll Choir", { { "part1", 13 }, { "part2", 14 }, { "part3", 9 }, { "throat", -8 }, { "crowd", 3 }, { "human", .3f }, { "spread", 1 } }, "Strange" },
        { "Skipping Angels", { { "part1", 9 }, { "part2", 13 }, { "part3", 11 }, { "crowd", 2 }, { "glitch", .55f }, { "spread", 1 } }, "Strange" },
        { "Shattered", { { "part1", 9 }, { "part2", 6 }, { "part3", 13 }, { "part4", 3 }, { "crowd", 3 }, { "glitch", 1 }, { "human", .6f }, { "natural", .8f }, { "spread", 1 }, { "mix", .6f } }, "Strange" },
        { "Seasick Twins", { { "part1", 8 }, { "part2", 8 }, { "human", 1 }, { "crowd", 3 }, { "glide", 600 }, { "follow", 1 }, { "throat", 2 }, { "spread", 1 } }, "Strange" },
    };
    return i;
}

struct Mark { double at = -1.0e12; float period = 1; int run = 0; };

//==============================================================================
class Tracker
{
public:
    static constexpr int kMarks = 1024;

    void prepare (double rate, float lowest)
    {
        sr = rate;
        every = std::max (1, (int) (sr / 16000.0));
        const double slow = sr / every;
        longest = (int) std::ceil (slow / lowest);
        shortest = std::max (3, (int) (slow / 1250.0));
        span = 2 * longest + 2;
        hop = std::max (1, (int) (0.004 * slow));
        input.assign (std::bit_ceil ((unsigned) (sr * 1.6)), 0.0f);
        mask = (int64_t) input.size() - 1;
        small.assign (std::bit_ceil ((unsigned) (span + 8)), 0.0f);
        frame.assign ((size_t) span, 0.0f);
        diff.assign ((size_t) longest + 2, 1.0f);
        piece.assign ((size_t) (6.0 * sr / lowest) + 64, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (input.begin(), input.end(), 0.0f);
        std::fill (small.begin(), small.end(), 0.0f);
        for (auto& f : anti) f.reset();
        now = 0; count = 0; slowAt = 0; untilHop = hop; phase = 0;
        voiced = false; period = 0; peak = 0; note = -1; misses = 0; run = 0; runStart = 0;
        for (auto& m : marks) m = {};
    }

    int delay() const { return (span / 2 + hop) * every + 24; }   // how far behind the newest sample marks can be trusted

    float at (int64_t i) const { return input[(size_t) (i & mask)]; }
    float read (double pos) const
    {
        const auto i = (int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i), ym = at (i - 1), y0 = at (i), y1 = at (i + 1), y2 = at (i + 2);
        const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }

    void push (float x)
    {
        input[(size_t) (now & mask)] = x;
        ++now;
        const float g = tuning;
        anti[0].tick (x, g, 1.848f);
        anti[1].tick (anti[0].lp, g, 0.765f);
        if (++phase < every) return;
        phase = 0;
        small[(size_t) (slowAt++ & (int64_t) (small.size() - 1))] = anti[1].lp;
        if (--untilHop <= 0) { untilHop = hop; analyse(); }
    }
    void tune() { tuning = Svf::coef (3200, sr); }

    // The mark closest to a moment, or null where nothing was sung.
    const Mark* near (double when) const
    {
        int64_t lo = std::max<int64_t> (0, count - kMarks + 1), hi = count - 1;
        if (hi < lo) return nullptr;
        while (lo < hi)
        {
            const int64_t mid = (lo + hi + 1) / 2;
            if (mark (mid).at <= when) lo = mid; else hi = mid - 1;
        }
        const Mark* m = &mark (lo);
        if (lo + 1 < count && std::fabs (mark (lo + 1).at - when) < std::fabs (m->at - when)) m = &mark (lo + 1);
        return std::fabs (m->at - when) <= 0.8 * m->period ? m : nullptr;
    }
    const Mark& mark (int64_t i) const { return marks[(size_t) (i & (kMarks - 1))]; }

    int64_t now = 0, count = 0;   // samples and marks so far
    bool voiced = false;
    float note = -1, level = 0;   // pitch of the latest frame as a MIDI number
    int64_t runStart = 0;

private:
    float small_ (int64_t i) const { return small[(size_t) (i & (int64_t) (small.size() - 1))]; }

    void analyse()
    {
        if (slowAt < span) return;
        float mean = 0, energy = 0;
        for (int i = 0; i < span; ++i) mean += frame[(size_t) i] = small_ (slowAt - span + i);
        mean /= (float) span;
        for (auto& v : frame) { v -= mean; energy += v * v; }
        level = std::sqrt (energy / (float) span);
        peak = std::max (level, peak * 0.9985f);

        float found = 0, rough = 1;
        if (level > 0.0006f && level > 0.012f * peak) found = findPeriod (rough);
        const bool good = found > 0 && rough < (voiced ? 0.42f : 0.22f);
        const double centre = (double) now - every * (span * 0.5) - 2;
        if (! good)
        {
            if (voiced && ++misses > 2) { voiced = false; note = -1; }
            return;
        }
        misses = 0;
        const float full = found * (float) every;
        const bool jumped = voiced && std::fabs (std::log2 (full / period)) > 0.22f;
        if (jumped && ++jumps < 2) return;   // one odd frame is not a leap
        jumps = 0;
        const bool fresh = ! voiced || jumped;
        voiced = true;
        period = full;
        note = 69.0f + 12.0f * std::log2 ((float) sr / full / 440.0f);
        if (fresh) begin (centre);
        extend (centre + 0.5 * hop * every);
    }

    float findPeriod (float& rough)
    {
        // The YIN measure: how different the voice is from itself one period later. Both windows stay centred on the frame.
        const int width = longest;
        float sum = 0;
        for (int lag = 1; lag <= longest; ++lag)
        {
            const float *a = frame.data() + (span - width - lag) / 2, *b = a + lag;
            float d = 0;
            for (int i = 0; i < width; ++i) { const float e = a[i] - b[i]; d += e * e; }
            sum += d;
            diff[(size_t) lag] = sum > 0 ? d * (float) lag / sum : 1.0f;
        }
        diff[(size_t) longest + 1] = 1;
        float deepest = 1;
        for (int lag = shortest; lag <= longest; ++lag) deepest = std::min (deepest, diff[(size_t) lag]);
        const float enough = std::max (0.06f, deepest * 1.4f + 0.02f);
        const float before = period / (float) every;
        int best = 0;
        for (int lag = shortest; lag <= longest; ++lag)
        {
            const float d = diff[(size_t) lag];
            if (d > enough || d > diff[(size_t) (lag - 1)] || d > diff[(size_t) (lag + 1)]) continue;
            // The first deep dip is the period, unless carrying on at the old pitch explains it nearly as well.
            if (best == 0) best = lag;
            if (voiced && std::fabs ((float) lag - before) < 0.06f * before && d < diff[(size_t) best] * 1.15f + 0.03f) { best = lag; break; }
        }
        if (best == 0) { rough = 1; return 0; }
        rough = diff[(size_t) best];
        const float a = diff[(size_t) (best - 1)], b = diff[(size_t) best], c = diff[(size_t) (best + 1)], bend = a - 2 * b + c;
        return (float) best + (bend > 1.0e-9f ? std::clamp (0.5f * (a - c) / bend, -0.5f, 0.5f) : 0.0f);
    }

    void put (double at, float length) { marks[(size_t) (count & (kMarks - 1))] = { at, length, run }; ++count; }

    void begin (double centre)
    {
        ++run;
        // Start on the loudest point of a cycle, then work backwards so the attack isn't missed.
        double top = centre;
        float most = -1;
        for (auto i = (int64_t) (centre - period * 0.5); i < (int64_t) (centre + period * 0.5); ++i)
            if (std::fabs (at (i)) > most) { most = std::fabs (at (i)); top = (double) i; }
        double back[64];
        int n = 0;
        const double limit = std::max ({ centre - span * 0.45 * every, 0.0, count > 0 ? mark (count - 1).at + 0.6 * period : 0.0 });
        for (double p = top; n < 64;)
        {
            float alike;
            p = match (p, -period, alike);
            if (p < limit || alike < 0.6f) break;
            back[n++] = p;
        }
        runStart = (int64_t) (n > 0 ? back[n - 1] : top);
        while (--n >= 0) put (back[n], period);
        put (top, period);
    }

    void extend (double until)
    {
        for (int guard = 0; guard < 64; ++guard)
        {
            const double last = mark (count - 1).at;
            if (last + period > until) return;
            float alike;
            put (match (last, period, alike), period);
        }
    }

    // Where the cycle around `from` comes round again, one step away.
    double match (double from, float step, float& alike)
    {
        const float length = std::fabs (step);
        const int half = (int) (length * 0.5f), reach = std::max (2, (int) (length * 0.12f)), stride = length > 160 ? 2 : 1;
        const auto a = (int64_t) std::llround (from), b = (int64_t) std::llround (from + step);
        const int size = 2 * half + 1, wide = size + 2 * reach + 2;
        float* other = piece.data();
        float* mine = other + wide;
        for (int i = 0; i < wide; ++i) other[i] = at (b - half - reach - 1 + i);
        for (int i = 0; i < size; ++i) mine[i] = at (a - half + i);
        float score[3] { -2, -2, -2 }, best = -2, before = -2;
        int where = 0;
        bool wantNext = false;
        for (int d = 0; d < 2 * reach + 3; ++d)
        {
            float xy = 0, xx = 1.0e-9f, yy = 1.0e-9f;
            const float* o = other + d;
            const int room = std::min (size, wide - d);
            for (int i = 0; i < room; i += stride) { xy += mine[i] * o[i]; xx += mine[i] * mine[i]; yy += o[i] * o[i]; }
            const float s = xy / std::sqrt (xx * yy);
            if (wantNext) { score[2] = s; wantNext = false; }
            if (s > best) { best = s; where = d; score[0] = before; score[1] = s; wantNext = true; }
            before = s;
        }
        alike = best;
        const float bend = score[0] - 2 * score[1] + score[2];
        const float part = score[0] > -2 && score[2] > -2 && bend < -1.0e-9f ? std::clamp (0.5f * (score[0] - score[2]) / bend, -0.5f, 0.5f) : 0.0f;
        return (double) (b - reach - 1 + where) + part + (from - (double) a);
    }

    double sr = 48000;
    int every = 3, longest = 213, shortest = 13, span = 428, hop = 64, phase = 0, untilHop = 0, misses = 0, jumps = 0, run = 0;
    int64_t mask = 0, slowAt = 0;
    float period = 0, peak = 0, tuning = 0.2f;
    std::vector<float> input, small, frame, diff, piece;
    Svf anti[2];
    std::array<Mark, kMarks> marks;
};

//==============================================================================
// The vowel as a single pulse: the smooth outline of its spectrum, given the shortest
// ring that has that outline. Pulses can be any distance apart without buzzing.
class Vowel
{
public:
    void prepare (double rate)
    {
        size = 2048;
        while (size < rate * 0.042) size *= 2;
        fft.prepare (size, false);
        for (auto* a : { &time, &bins, &pulse, &outline }) a->resize ((size_t) size);
        ready = false;
    }
    void reset() { ready = false; }

    template <typename Read>
    void shape (Read read, float period)
    {
        const float reach = 1.5f * period;
        float grain = 0;
        time.clear();
        for (int i = -(int) reach; i <= (int) reach; ++i)
        {
            const float x = read (i), w = 0.5f + 0.5f * std::cos (kPi * (float) i / reach);
            time[(size_t) ((i + size) & (size - 1))] = x * w;
            if (std::fabs ((float) i) < period) { const float g = x * (0.5f + 0.5f * std::cos (kPi * (float) i / period)); grain += g * g; }
        }
        if (grain < 1.0e-9f) return;
        fft.forward (time.get(), bins.get());
        float most = 0;
        for (int k = 1; k < size / 2; ++k) most = std::max (most, bins[(size_t) (2 * k)] * bins[(size_t) (2 * k)] + bins[(size_t) (2 * k + 1)] * bins[(size_t) (2 * k + 1)]);
        auto level = [&] (float power) { return 0.34657359f * fastLog2 (power + most * 1.0e-8f + 1.0e-20f); };
        const float dc = level (bins[0] * bins[0]), top = level (bins[1] * bins[1]);
        for (int k = 1; k < size / 2; ++k)
        {
            const float p = bins[(size_t) (2 * k)] * bins[(size_t) (2 * k)] + bins[(size_t) (2 * k + 1)] * bins[(size_t) (2 * k + 1)];
            bins[(size_t) (2 * k)] = level (p);
            bins[(size_t) (2 * k + 1)] = 0;
        }
        bins[0] = dc; bins[1] = top;
        fft.inverse (bins.get(), time.get());
        const float inv = 1.0f / (float) size, cut = 0.48f * period;
        time[0] *= inv;
        for (int i = 1; i < size; ++i) time[(size_t) i] = (float) i < cut ? time[(size_t) i] * inv * 2.0f * (0.5f + 0.5f * std::cos (kPi * std::max (0.0f, ((float) i / cut - 0.5f) * 2))) : 0.0f;
        // Let the outline settle over a few looks, or a wavering voice makes neighbouring pulses disagree.
        for (int i = 0; i < size / 2; ++i) outline[(size_t) i] = time[(size_t) i] = ready ? lerp (outline[(size_t) i], time[(size_t) i], 0.22f) : time[(size_t) i];
        fft.forward (time.get(), bins.get());
        bins[0] = std::exp (bins[0]); bins[1] = std::exp (bins[1]);
        for (int k = 1; k < size / 2; ++k)
        {
            float s, c;
            const float e = fastExp (bins[(size_t) (2 * k)]);
            fastSinCos (bins[(size_t) (2 * k + 1)], s, c);
            bins[(size_t) (2 * k)] = e * c;
            bins[(size_t) (2 * k + 1)] = e * s;
        }
        fft.inverse (bins.get(), pulse.get());
        float energy = 1.0e-20f;
        for (int i = 0; i < size / 2; ++i) energy += pulse[(size_t) i] * pulse[(size_t) i];
        const float scale = std::sqrt (grain / energy);
        for (int i = 0; i < size; ++i) pulse[(size_t) i] *= scale;
        ready = true;
    }

    float at (float t) const
    {
        const int i = (int) t;
        if (i < 0 || i >= size / 2 - 1) return 0;
        const float f = t - (float) i;
        return pulse[(size_t) i] + f * (pulse[(size_t) i + 1] - pulse[(size_t) i]);
    }
    int length() const { return size / 2; }
    bool ready = false;

private:
    int size = 2048;
    Fft fft;
    Aligned time, bins, pulse, outline;
};

//==============================================================================
class Lilt : public Plugin
{
public:
    Lilt() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    // For the picture.
    std::atomic<float> sung { -1 }, singing[kParts];
    std::atomic<int> keyRoot { 0 };
    std::atomic<bool> keyMinor { false }, keyFound { false };

private:
    struct Singer
    {
        double next = 0;            // centre of the next grain
        float drift = 0, driftTo = 0, late = 0, size = 0, gain = 1, left = 0.7f, right = 0.7f;
        double driftUntil = 0, stuckUntil = 0, stuckAt = -1, skip = 0;
        float leap = 0, squeeze = 0;
        int heldAt = 0;
    };
    struct Part
    {
        bool on = false, down = false, pedalled = false;
        int key = -1;               // the note that started it, or the part number when following the key
        float target = 60, pitch = 60, velocity = 1, env = 0, wanted = 0;
        int64_t started = 0;
        Singer singer[kSingers];
    };
    struct Event { int64_t due; int kind, note; float value; };   // kinds: 0 off, 1 on, 2 pedal, 3 bend, 4 all off

    float lowest() const { return val (low) > 0.5f ? 140.0f : 74.0f; }

    int wantedLatency() const override
    {
        const int longest = (int) std::ceil (sr / lowest()), every = std::max (1, (int) (sr / 16000.0));
        return 2 * longest + every * (2 + std::max (1, (int) (0.004 * sr / every))) + 3 * kChunk + 32;
    }

    void prepareDsp() override
    {
        maxLatency = (int) (2.0 * sr / 74.0 + 0.02 * sr) + 4 * kChunk;
        vowel.prepare (sr);
        for (auto& o : out) o.assign (std::bit_ceil ((unsigned) (0.2 * sr)), 0.0f);
        outMask = (int64_t) out[0].size() - 1;
        held.assign ((size_t) (0.3 * sr), 0.0f);
        for (auto& s : singing) s = -1;
        std::fill_n (heard, 12, 0.0f);
        key = {};
        trackerLow = -1;
        eventCount = 0;
        for (auto& p : parts) p = {};
    }

    void resetDsp() override
    {
        if (trackerLow != lowest()) { trackerLow = lowest(); tracker.prepare (sr, trackerLow); }
        tracker.reset();
        tracker.tune();
        vowel.reset();
        for (auto& o : out) std::fill (o.begin(), o.end(), 0.0f);
        for (auto& p : parts)
        {
            p.env = 0;
            for (auto& s : p.singer) s = {};
        }
        // Keys that are still down stay down, but nothing waits for a clock that has just restarted.
        for (int i = 0; i < eventCount; ++i) events[i].due = 0;
        for (auto& c : { &hiss, &wide }) c->reset();
        for (auto& f : thin) f = {};
        unvoiced = 0; centre = -1; slow = -1; wobble = 0; heldCount = 0; silentFor = 0; lastVowel = -1.0e9; wasVoiced = false; goodAt = -1;
        rng.s = 0x9e3779b9u;
    }

    void noteEvent (const juce::MidiMessage& m, int offset) override
    {
        Event e { tracker.now + offset, -1, 0, 0 };
        if (m.isNoteOn()) { e.kind = 1; e.note = m.getNoteNumber(); e.value = m.getFloatVelocity(); }
        else if (m.isNoteOff()) { e.kind = 0; e.note = m.getNoteNumber(); }
        else if (m.isSustainPedalOn() || m.isSustainPedalOff()) { e.kind = 2; e.value = m.isSustainPedalOn() ? 1.0f : 0.0f; }
        else if (m.isPitchWheel()) { e.kind = 3; e.value = (float) (m.getPitchWheelValue() - 8192) / 4096.0f; }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) e.kind = 4;
        if (e.kind < 0) return;
        if (eventCount == 256) apply (events[0]);
        if (eventCount == 256) { std::move (events + 1, events + 256, events); --eventCount; }
        events[eventCount++] = e;
    }

    void apply (const Event& e)
    {
        const bool byNotes = val (playBy) > 0.5f;
        if (e.kind == 1)
        {
            if (! byNotes) return;
            Part* free = nullptr;
            for (auto& p : parts) if (p.on && p.key == e.note) free = &p;
            for (auto& p : parts) if (free == nullptr && ! p.on && p.env < 1.0e-4f) free = &p;
            if (free == nullptr)
            {
                free = &parts[0];
                for (auto& p : parts) if ((! p.down && free->down) || (p.down == free->down && p.started < free->started)) free = &p;
            }
            // With glide, a new note starts from the nearest one that is sounding.
            float from = (float) e.note;
            if (val (glide) > 40)
            {
                float nearest = 1000;
                for (auto& p : parts) if (&p != free && p.env > 0.01f && std::fabs (p.pitch - (float) e.note) < nearest) { nearest = std::fabs (p.pitch - (float) e.note); from = p.pitch; }
            }
            start (*free, e.note, (float) e.note, from, 0.35f + 0.65f * e.value);
        }
        else if (e.kind == 0)
        {
            for (auto& p : parts) if (p.on && p.down && p.key == e.note) { p.down = false; if (pedal && byNotes) p.pedalled = true; else p.on = false; }
        }
        else if (e.kind == 2)
        {
            pedal = e.value > 0.5f;
            if (! pedal) for (auto& p : parts) if (p.pedalled) { p.pedalled = false; p.on = false; }
        }
        else if (e.kind == 3) bend = e.value;
        else for (auto& p : parts) p.on = p.down = p.pedalled = false;
    }

    void start (Part& p, int id, float target, float from, float velocity)
    {
        const bool silent = p.env < 1.0e-4f;
        p.on = p.down = true;
        p.pedalled = false;
        p.key = id;
        p.target = target;
        p.velocity = velocity;
        p.started = tracker.now;
        if (silent)
        {
            p.pitch = from;
            for (int i = 0; i < kSingers; ++i)
            {
                auto& s = p.singer[i];
                s = {};
                s.next = (double) (tracker.now - latencyNow()) + rng.uni() * 40;
                s.size = rng.bi();
                s.late = i == 0 && val (crowd) < 1.5f ? 0.3f * rng.uni() : rng.uni();
                s.gain = i == 0 ? 1.0f : 0.7f + 0.3f * rng.uni();
                s.drift = rng.bi();
            }
        }
    }

    // What the singer means: the note being aimed at, apart from the wobble around it.
    void understand (int n)
    {
        const float note = tracker.voiced ? tracker.note : -1;
        sung.store (note, std::memory_order_relaxed);
        if (note < 0) { wobble *= 0.9f; return; }
        const float dt = (float) n / (float) sr;
        if (slow < 0 || std::fabs (note - slow) > 2.5f) slow = note;
        slow += (1.0f - std::exp (-dt / 0.13f)) * (note - slow);
        wobble += (1.0f - std::exp (-dt / 0.006f)) * (std::clamp (note - slow, -1.0f, 1.0f) - wobble);

        const int pc = ((int) std::lround (note) % 12 + 12) % 12;
        for (auto& h : heard) h *= std::exp (-dt / 40.0f);
        if (std::fabs (note - slow) < 0.5f) heard[pc] += dt;
        if ((keyClock += n) > (int) (0.25 * sr))
        {
            keyClock = 0;
            float total = 0;
            for (float h : heard) total += h;
            const int choice = (int) val (keyChoice) - 1;
            if (choice >= 0) key = { choice % 12, choice >= 12, 1 };
            else if (const auto k = findKey (heard); total > 1.0f && (k.sure > key.sure * 0.9f || (k.root == key.root && k.minor == key.minor))) key = k;
            keyRoot = key.root; keyMinor = key.minor; keyFound = key.sure > 0;
        }

        // The nearest note of the key, held on to until the voice has clearly left it.
        if (centre < 0 || std::fabs (note - centre) > 0.72f)
        {
            float best = 99;
            const int whole = (int) std::lround (note);
            for (int k = whole - 2; k <= whole + 2; ++k)
                if (inKey (k, key) && std::fabs (note - (float) k) < best) { best = std::fabs (note - (float) k); centre = (float) k; }
        }
    }

    float stepFrom (float from, int steps) const
    {
        int k = (int) from;
        for (int left = std::abs (steps); left > 0;) { k += steps > 0 ? 1 : -1; if (inKey (k, key)) --left; }
        return (float) k;
    }

    void render (float* l, float* r, int n) override
    {
        for (int i = 0; i < n; ++i) tracker.push (0.5f * (l[i] + r[i]));
        const int late = latencyNow();
        const int64_t t1 = tracker.now - late, t0 = t1 - n;
        while (eventCount > 0 && events[0].due <= t1)
        {
            const auto e = events[0];
            std::move (events + 1, events + eventCount, events);
            --eventCount;
            apply (e);
        }
        understand (n);
        keepVowel();

        const bool byNotes = val (playBy) > 0.5f;
        if (byNotes != wasByNotes) { for (auto& p : parts) p.on = p.down = p.pedalled = false; wasByNotes = byNotes; }
        if (! byNotes)
            for (int k = 0; k < 4; ++k)
            {
                const int c = (int) val (part1 + k);
                auto& p = parts[k];
                if (c == 0 || centre < 0) { p.on = p.down = false; continue; }
                const float goal = std::clamp (c == 8 ? centre : stepFrom (centre, kSteps[c]), 12.0f, 108.0f);
                if (! p.on) start (p, k, goal, goal, 1);
                p.target = goal;
            }

        const float dt = (float) n / (float) sr, glideMs = val (glide);
        const int singers = (int) val (crowd);
        int count = 0;
        for (auto& p : parts) count += p.on ? 1 : 0;
        const float share = 0.95f / std::sqrt ((float) std::max (1, count) * (0.35f + 0.65f * (float) singers));

        wide.set (val (spread), ctl, n);
        bool needVowel = false;
        float voices = 0;
        int index = 0, audible = 0;
        for (auto& p : parts) audible += p.env > 1.0e-4f || p.on ? 1 : 0;
        for (int k = 0; k < kParts; ++k)
        {
            auto& p = parts[k];
            p.wanted = p.on ? p.velocity * share : 0;
            if (! p.on && p.env < 1.0e-4f) { p.env = 0; singing[k].store (-1, std::memory_order_relaxed); continue; }
            p.env += (1.0f - std::exp (-dt / (p.on ? 0.012f : 0.09f))) * (p.wanted - p.env);
            p.pitch += (glideMs < 1 ? 1.0f : 1.0f - std::exp (-dt * 2500.0f / glideMs)) * (p.target - p.pitch);
            voices = std::max (voices, p.env);
            const float pitch = p.pitch + (byNotes ? bend : 0) + val (follow) * wobble;
            singing[k].store (tracker.voiced || (byNotes && val (hold) > 0.5f) ? pitch : -1.0f, std::memory_order_relaxed);
            const float place = audible <= 1 ? 0.0f : 2.0f * (float) index / (float) (audible - 1) - 1.0f;
            ++index;
            for (int s = 0; s < singers; ++s) needVowel |= sing (p, p.singer[s], s, singers, pitch, place, t0, t1);
        }
        if (needVowel) shapeVowel ((double) t1);

        // Consonants have no pitch to change. Every singer says the same one, thinned out.
        hiss.set (voices * val (consonants) * 1.7f, ctl, n);
        const float thinner = OnePole::coef (1300, sr), quick = 1.0f - std::exp (-1.0f / (0.0025f * (float) sr));
        const auto apart = (int64_t) (0.011 * sr * val (spread));
        for (int i = 0; i < n; ++i)
        {
            const int64_t t = t0 + i;
            if ((t & 15) == 0) speaking = tracker.near ((double) t) == nullptr ? 1.0f : 0.0f;
            unvoiced += quick * (speaking - unvoiced);
            const float h = hiss.next() * unvoiced;
            const auto slot = (size_t) (t & outMask);
            l[i] = out[0][slot] + h * thin[0].hp (tracker.at (t), thinner);
            r[i] = out[1][slot] + h * thin[1].hp (tracker.at (t - apart), thinner);
            out[0][slot] = out[1][slot] = 0;
            // Only drums and accidents get this loud.
            for (float* x : { l + i, r + i })
                if (const float over = std::fabs (*x) - 0.7f; over > 0) *x = std::copysign (0.7f + 0.6f * over / (0.6f + over), *x);
        }
    }

    // Lays down every grain of one singer that begins before t1. Says whether it wants the vowel pulse.
    bool sing (Part& p, Singer& s, int number, int singers, float pitch, float place, int64_t t0, int64_t t1)
    {
        const float loose = val (human), odd = val (glitch);
        const bool byNotes = val (playBy) > 0.5f, holding = byNotes && val (hold) > 0.5f && p.on;
        bool wants = false;
        if (s.next < (double) t0 - 0.05 * sr) s.next = (double) t0;
        for (int guard = 0; guard < 64; ++guard)
        {
            const double c = s.next;
            if (c >= s.driftUntil) { s.driftUntil = c + sr * (0.12 + 0.3 * rng.uni()); s.driftTo = rng.bi(); }
            const float ease = 1.0f - std::exp (-0.006f / 0.11f);
            s.drift += ease * (s.driftTo - s.drift);

            if (odd > 0 && c >= s.stuckUntil)
            {
                // Decide again every sixteenth or so.
                const double sixteenth = sr * 15.0 / transport.bpm;
                s.stuckUntil = c + sixteenth * (rng.uni() < 0.5f ? 1.0 : rng.uni() < 0.5f ? 0.5 : 2.0);
                s.stuckAt = -1; s.skip = 0; s.leap = 0; s.squeeze = 0;
                if (rng.uni() < 0.15f + 0.6f * odd)
                {
                    const float what = rng.uni();
                    if (what < 0.35f) s.stuckAt = c;
                    else if (what < 0.6f) s.skip = sixteenth * (1 + (int) (rng.uni() * 2.99f));
                    else if (what < 0.8f) s.leap = rng.uni() < 0.6f ? 12.0f : -12.0f;
                    else s.squeeze = rng.bi() * 9;
                }
            }
            else if (odd <= 0) { s.stuckAt = -1; s.skip = 0; s.leap = 0; s.squeeze = 0; }

            const float cents = loose * (singers > 1 ? 24.0f : 9.0f) * s.drift + (singers > 1 ? loose * 9.0f * s.size : 0.0f);
            const float outPeriod = (float) sr / (440.0f * std::exp2 ((std::clamp (pitch + s.leap, 4.0f, 118.0f) - 69.0f) / 12.0f + cents / 1200.0f));

            // Where in the past to listen: a little late if human, stuck or skipped if broken.
            const double lateBy = loose * s.late * (singers > 1 ? 0.034 : 0.012) * sr + s.skip;
            double source = (s.stuckAt >= 0 ? s.stuckAt : c) - lateBy;
            if (c - source > sr * 1.2) source = c;
            const Mark* m = tracker.near (source);
            const bool fromHeld = m == nullptr && holding && heldCount > 2 && silentFor > (int64_t) (0.05 * sr);
            const float inPeriod = m != nullptr ? m->period : fromHeld ? heldMarks[0].period : 0.0f;
            if (inPeriod <= 0)
            {
                if (c > (double) t1) return wants;
                s.next = c + std::max (32.0f, std::min (outPeriod, (float) (0.004 * sr)));
                continue;
            }

            const float shift = 12.0f * std::log2 (inPeriod / outPeriod);
            const float size = -val (throat) + val (natural) * 0.22f * std::clamp (shift, -24.0f, 24.0f) + s.squeeze + (singers > 1 ? loose * 1.3f * s.size : 0.0f);
            const float speed = std::exp2 (std::clamp (size, -14.0f, 14.0f) / 12.0f), half = inPeriod / speed;
            if (c - half >= (double) t1) return wants;

            const float gapped = smoothstep (clamp01 ((outPeriod / half - 1.15f) / 0.7f));
            wants |= gapped > 0;
            const float body = vowel.ready ? gapped : 0.0f;
            const float gain = p.env * s.gain * std::pow (std::min (2.2f, outPeriod / half), 0.75f);
            const float where = std::clamp ((singers > 1 ? 0.55f * place + 0.65f * (2.0f * (float) number / (float) (singers - 1) - 1.0f) * (0.6f + 0.4f * s.size) : place) * wide.v, -1.0f, 1.0f);
            const float angle = (where + 1) * 0.25f * kPi, left = 1.2f * gain * std::cos (angle), right = 1.2f * gain * std::sin (angle);

            if (body < 1)
            {
                if (fromHeld)
                {
                    s.heldAt = std::clamp (s.heldAt + (int) std::floor (rng.uni() * 3.0f) - 1 + (s.heldAt == 0 ? 1 : s.heldAt >= heldCount - 1 ? -1 : 0), 0, heldCount - 1);
                    const double from = heldMarks[s.heldAt].at;
                    grain ([&] (double d) { return heldRead (from + d); }, c, half, speed, left * (1 - body), right * (1 - body), t0);
                }
                else
                {
                    const double from = m->at;
                    grain ([&] (double d) { return tracker.read (from + d); }, c, half, speed, left * (1 - body), right * (1 - body), t0);
                }
            }
            if (body > 0)
            {
                const auto first = std::max (t0, (int64_t) std::ceil (c));
                const int count = std::min ({ (int) ((float) vowel.length() / speed), (int) (outPeriod * 2.5f), (int) outMask - 4 * kChunk });
                const float gl = left * body * std::sqrt (speed), gr = right * body * std::sqrt (speed);
                for (int i = 0; i < count; ++i)
                {
                    const float t = (float) ((double) (first + i) - c), end = 1.0f - t / (float) count;
                    const float x = vowel.at (t * speed) * std::min (1.0f, 3.0f * std::max (0.0f, end));
                    const auto slot = (size_t) ((first + i) & outMask);
                    out[0][slot] += gl * x;
                    out[1][slot] += gr * x;
                }
            }
            s.next = c + outPeriod;
        }
        return wants;
    }

    template <typename Read>
    void grain (Read read, double centreAt, float half, float speed, float left, float right, int64_t t0)
    {
        const auto first = std::max (t0, (int64_t) std::ceil (centreAt - half)), last = (int64_t) std::floor (centreAt + half);
        // cos² by rotation: cheaper than calling cos for every sample.
        const float step = kPi / half;
        float c = std::cos (step * (float) ((double) first - centreAt)), s = std::sin (step * (float) ((double) first - centreAt));
        const float cs = std::cos (step), sn = std::sin (step);
        for (auto t = first; t <= last; ++t)
        {
            const float x = read (((double) t - centreAt) * speed) * (0.5f + 0.5f * c);
            const auto slot = (size_t) (t & outMask);
            out[0][slot] += left * x;
            out[1][slot] += right * x;
            const float next = c * cs - s * sn;
            s = s * cs + c * sn;
            c = next;
        }
    }

    float heldRead (double pos) const
    {
        const int i = (int) pos;
        if (i < 1 || i + 2 >= heldSize) return 0;
        const float f = (float) (pos - i), ym = held[(size_t) i - 1], y0 = held[(size_t) i], y1 = held[(size_t) i + 1], y2 = held[(size_t) i + 2];
        return (((0.5f * (y2 - ym) + 1.5f * (y0 - y1)) * f + (ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2)) * f + 0.5f * (y1 - ym)) * f + y0;
    }

    // Remembers the steadiest recent stretch of vowel, for Hold.
    void keepVowel()
    {
        const bool v = tracker.voiced;
        const double edge = (double) (tracker.now - tracker.delay());
        if (v)
        {
            silentFor = 0;
            loudest = std::max (tracker.level, loudest * 0.9995f);
            if (tracker.level > 0.5f * loudest && edge - (double) tracker.runStart > 0.07 * sr) goodAt = edge;
        }
        else
            silentFor += kChunk;
        if (wasVoiced && ! v && goodAt > 0)
        {
            int count = 0;
            const double begin = std::max (goodAt - 0.18 * sr, (double) tracker.runStart);
            double origin = 0;
            for (int64_t i = std::max<int64_t> (0, tracker.count - Tracker::kMarks + 1); i < tracker.count && count < 256; ++i)
            {
                const auto& m = tracker.mark (i);
                if (m.at < begin || m.at > goodAt) continue;
                if (count == 0) origin = std::floor (m.at - 1.2 * m.period);
                if (m.at - origin + 1.2 * m.period + 4 > (double) held.size()) break;
                heldMarks[count++] = { m.at - origin, m.period, 0 };
            }
            if (count > 2)
            {
                heldCount = count;
                heldSize = (int) std::min ((double) held.size(), heldMarks[count - 1].at + 1.2 * heldMarks[count - 1].period);
                for (int i = 0; i < heldSize; ++i) held[(size_t) i] = tracker.at ((int64_t) origin + i);
            }
            goodAt = -1;
            loudest = 0;
        }
        wasVoiced = v;
    }

    void shapeVowel (double when)
    {
        if (when - lastVowel < 0.007 * sr) return;
        if (const auto* m = tracker.near (when))
        {
            if (when - lastVowel > 0.06 * sr) vowel.reset();
            const auto from = (int64_t) std::llround (m->at);
            if (from + (int64_t) (1.5f * m->period) + 1 < tracker.now)
            {
                vowel.shape ([&] (int i) { return tracker.at (from + i); }, m->period);
                lastVowel = when;
            }
        }
    }

    Tracker tracker;
    Vowel vowel;
    float trackerLow = -1;
    Part parts[kParts];
    std::vector<float> out[2], held;
    int64_t outMask = 0, silentFor = 0;
    Mark heldMarks[256];
    int heldCount = 0, heldSize = 0, keyClock = 0, eventCount = 0;
    Event events[256] {};
    double lastVowel = -1.0e9, goodAt = -1;
    float heard[12] {}, centre = -1, slow = -1, wobble = 0, bend = 0, unvoiced = 0, speaking = 0, loudest = 0;
    bool pedal = false, wasByNotes = false, wasVoiced = false;
    Key key;
    Ctl hiss, wide;
    OnePole thin[2];
    Rng rng;
};

//==============================================================================
struct LiltCanvas : Canvas
{
    explicit LiltCanvas (Lilt& l) : Canvas (l), lilt (l), playBy (l, "playby"), key (l, "key"), hold (l, "hold", "Hold"), low (l, "low", "Low Latency")
    {
        for (int i = 0; i < 4; ++i) { part[i] = std::make_unique<Picker> (l, "part" + juce::String (i + 1)); addAndMakeVisible (*part[i]); }
        for (auto* c : std::initializer_list<juce::Component*> { &playBy, &key, &hold, &low }) addAndMakeVisible (*c);
        for (auto& line : trail) line.fill (-1);
        getProperties().set ("hint", "You are the thick line, the harmonies are the thin ones.");
    }

    void resized() override
    {
        auto top = getLocalBounds().reduced (22, 0).withTrimmedTop (12).removeFromTop (26);
        playBy.setBounds (top.removeFromLeft (150)); top.removeFromLeft (8);
        key.setBounds (top.removeFromLeft (120));    top.removeFromLeft (8);
        low.setBounds (top.removeFromRight (104));   top.removeFromRight (8);
        hold.setBounds (top.removeFromRight (60));
        auto bottom = getLocalBounds().reduced (22, 0).withTrimmedBottom (8).removeFromBottom (26);
        for (auto& p : part) { p->setBounds (bottom.removeFromLeft (164)); bottom.removeFromLeft (8); }
    }

    void tick() override
    {
        head = (head + 1) % kLong;
        trail[0][(size_t) head] = lilt.sung.load();
        for (int k = 0; k < kParts; ++k) trail[(size_t) k + 1][(size_t) head] = lilt.sung.load() > 0 || lilt.val (hold_) > 0.5f ? lilt.singing[k].load() : -1.0f;
        const bool byNotes = lilt.val (playBy_) > 0.5f;
        for (auto& p : part) { p->setAlpha (byNotes ? 0.35f : 1.0f); p->setEnabled (! byNotes); }
        hold.setAlpha (byNotes ? 1.0f : 0.35f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        g.fillAll (t.ground.interpolatedWith (juce::Colours::white, 0.35f));
        auto area = getLocalBounds().toFloat().withTrimmedTop (50).withTrimmedBottom (44);

        float lowNote = 55, highNote = 76;
        for (auto& line : trail) for (float v : line) if (v > 0) { lowNote = std::min (lowNote, v - 2); highNote = std::max (highNote, v + 2); }
        shownLow += 0.12f * (lowNote - shownLow);
        shownHigh += 0.12f * (highNote - shownHigh);
        const float row = area.getHeight() / (shownHigh - shownLow);
        auto y = [&] (float note) { return area.getBottom() - (note - shownLow) * row; };

        const bool minor = lilt.keyMinor.load();
        const Key k { lilt.keyRoot.load(), minor, 1 };
        const bool known = lilt.keyFound.load() || lilt.val (key_) > 0.5f;
        g.setFont (sans (14.0f));
        for (int n = (int) shownLow; n <= (int) shownHigh + 1; ++n)
        {
            if (! known || ! inKey (n, k)) continue;
            const bool root = (n - k.root) % 12 == 0;
            g.setColour (t.ink.withAlpha (root ? 0.13f : 0.05f));
            g.fillRect (juce::Rectangle<float> (0, y ((float) n + 0.5f), area.getWidth(), row - 0.5f).getIntersection (area));
            if (root && y ((float) n) > area.getY() + 8)
            {
                g.setColour (t.ink.withAlpha (0.75f));
                g.drawText (noteName (n), juce::Rectangle<float> (22, y ((float) n) - 9, 40, 18), juce::Justification::centredLeft);
            }
        }

        g.saveState();
        g.reduceClipRegion (area.toNearestInt());
        for (int line = kParts; line >= 0; --line)
        {
            juce::Path p;
            float last = -1;
            for (int i = 0; i < kLong; ++i)
            {
                const float v = trail[(size_t) line][(size_t) ((head + 1 + i) % kLong)], x = area.getWidth() * (float) i / (kLong - 1);
                if (v > 0) { if (last > 0 && std::fabs (v - last) < 7) p.lineTo (x, y (v)); else p.startNewSubPath (x, y (v)); }
                last = v;
            }
            g.setColour (line == 0 ? t.ink : t.accent);
            g.strokePath (p, juce::PathStrokeType (line == 0 ? 5.0f : 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.restoreState();

        g.setColour (t.ink);
        g.setFont (sans (15.0f));
        if (lilt.val (key_) < 0.5f)
            g.drawText (lilt.keyFound.load() ? "Sounds like " + juce::String (noteName (k.root)) + (minor ? " minor" : " major") : juce::String ("Sing and it finds the key"), getLocalBounds().withTrimmedTop (12).removeFromTop (26).withTrimmedLeft (312), juce::Justification::centredLeft);
    }

    static constexpr int kLong = 150;
    enum { playBy_ = ::playBy, key_ = keyChoice, hold_ = ::hold };
    Lilt& lilt;
    Picker playBy, key;
    Switch hold, low;
    std::unique_ptr<Picker> part[4];
    std::array<std::array<float, kLong>, kParts + 1> trail;
    int head = 0;
    float shownLow = 55, shownHigh = 76;
};

std::unique_ptr<Canvas> Lilt::createCanvas() { return std::make_unique<LiltCanvas> (*this); }
} // namespace

LDSP_EXPORT (Lilt)
