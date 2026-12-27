// Flurry: a synced delay made of grains. Left alone it is a clean echo; the same
// echo can be shattered, transposed, reversed or frozen.
#include "editor.h"

namespace
{
using namespace ldsp;

enum { time, size, density, spray, pitch, scatter, reverse, feedback, spread, freeze, mixIndex };
constexpr int kMax = 48;

const juce::StringArray kTimeNames { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/4 D", "1/2", "1 bar" };
constexpr double kTimes[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0, 4.0 };
constexpr double kMaxDelay = 3.0, kMaxSpray = 1.0;

struct Scale { int count; float notes[7]; };
constexpr Scale kScales[] = {
    { 1, { 0 } },
    { 4, { 0, 0, 12, -12 } },
    { 6, { 0, 0, 7, 12, -5, -12 } },
    { 7, { 0, 0, 4, 7, 12, 16, -12 } },
    { 7, { 0, 0, 3, 7, 12, 15, -12 } },
};

Info makeInfo()
{
    Info i;
    i.name = "Flurry";
    i.theme = { juce::Colour (0xff22324f), juce::Colour (0xfff2f5f8), juce::Colour (0xfff6c453) };
    i.mixLaw = MixLaw::balance;
    i.defaultMix = 0.3f;
    i.tailSeconds = 10.0;
    i.canvasHeight = 260;
    i.params = {
        choice ("time", "Time", kTimeNames, 7, "How far behind the echo is, in time with the song."),
        knob ("size", "Size", 15, 500, 120, Unit::ms, "Length of each grain. Long is smooth, short is dust.", 100),
        knob ("density", "Density", 1, 16, 4, Unit::none, "How many grains overlap at once.", 4),
        knob ("spray", "Spray", 0, 1, 0, Unit::percent, "Lets grains land early or late. Smears the echo into a cloud."),
        knob ("pitch", "Pitch", -24, 24, 0, Unit::whole, "Transposes every grain, in semitones."),
        choice ("scatter", "Scatter", { "Off", "Octaves", "Fifths", "Major", "Minor" }, 0, "Each grain picks its own note from this set."),
        knob ("reverse", "Reverse", 0, 1, 0, Unit::percent, "Chance that a grain plays backwards."),
        knob ("feedback", "Feedback", 0, 1, 0.35f, Unit::percent, "How much of the echo echoes again. Pitch and scatter pile up each time round."),
        knob ("spread", "Spread", 0, 1, 0.4f, Unit::percent, "Throws grains to different sides."),
        noDice (toggle ("freeze", "Freeze", false, "Stops recording and keeps playing from what was already caught.")),
    };
    i.presets = {
        { "Clean Echo", {}, "Everyday" },
        { "Soft Slap", { { "time", 2 }, { "size", 80 }, { "feedback", .16f }, { "spread", .5f }, { "spray", .05f }, { "mix", .28f } }, "Vocals" },
        { "Octave Halo", { { "time", 5 }, { "size", 260 }, { "density", 6 }, { "spray", .18f }, { "pitch", 12 }, { "feedback", .5f }, { "spread", .8f }, { "mix", .28f } }, "Instruments" },
        { "Vocal Cloud", { { "time", 8 }, { "size", 300 }, { "density", 9 }, { "spray", .5f }, { "feedback", .55f }, { "spread", 1 }, { "mix", .35f } }, "Vocals" },
        { "Backwards Answer", { { "time", 8 }, { "size", 420 }, { "density", 3 }, { "reverse", 1 }, { "feedback", .3f }, { "spread", .5f }, { "mix", .38f } }, "Strange" },
        { "Minor Rain", { { "time", 5 }, { "size", 90 }, { "density", 3 }, { "spray", .35f }, { "scatter", 4 }, { "feedback", .45f }, { "spread", 1 }, { "mix", .4f } }, "Instruments" },
        { "Fifths Choir", { { "time", 9 }, { "size", 420 }, { "density", 12 }, { "spray", .6f }, { "scatter", 2 }, { "feedback", .6f }, { "spread", 1 }, { "mix", .45f }, { "out", -1 } }, "Instruments" },
        { "Sinking", { { "time", 7 }, { "size", 200 }, { "density", 5 }, { "pitch", -2 }, { "feedback", .8f }, { "spread", .5f }, { "mix", .42f } }, "Strange" },
        { "Blizzard", { { "time", 3 }, { "size", 28 }, { "density", 14 }, { "spray", 1 }, { "scatter", 1 }, { "reverse", .5f }, { "feedback", .82f }, { "spread", 1 }, { "mix", .7f }, { "out", -2.5f } }, "Strange" },
        { "Wide Dotted Echo", { { "time", 7 }, { "size", 60 }, { "density", 4 }, { "spray", .07f }, { "feedback", .48f }, { "spread", 1 }, { "mix", .32f } }, "Everyday" },
        { "Room From Nothing", { { "time", 2 }, { "size", 140 }, { "density", 14 }, { "spray", 1 }, { "feedback", .55f }, { "spread", 1 }, { "mix", .3f } }, "Everyday" },
        { "Drum Shrapnel", { { "time", 2 }, { "size", 32 }, { "density", 4 }, { "spray", .7f }, { "reverse", .35f }, { "scatter", 1 }, { "feedback", .4f }, { "spread", 1 }, { "mix", .34f } }, "Drums" },
        { "Backwards Snare", { { "time", 5 }, { "size", 260 }, { "density", 2 }, { "reverse", 1 }, { "feedback", .1f }, { "spread", .3f }, { "mix", .36f } }, "Drums" },
        { "Stuck Sixteenths", { { "time", 2 }, { "size", 105 }, { "density", 2 }, { "feedback", .7f }, { "spread", .6f }, { "mix", .38f }, { "out", -1 } }, "Drums" },
        { "Octave Under", { { "time", 2 }, { "size", 180 }, { "density", 5 }, { "pitch", -12 }, { "spray", .03f }, { "feedback", .1f }, { "spread", .15f }, { "mix", .36f } }, "Bass" },
        { "Bass Answers Itself", { { "time", 4 }, { "size", 90 }, { "density", 3 }, { "pitch", 12 }, { "feedback", .35f }, { "spread", .7f }, { "spray", .04f }, { "mix", .3f } }, "Bass" },
        { "Loose Double", { { "time", 0 }, { "size", 90 }, { "density", 7 }, { "spray", .45f }, { "feedback", 0 }, { "spread", 1 }, { "mix", .4f } }, "Vocals" },
        { "Quarter Throw", { { "time", 8 }, { "size", 200 }, { "density", 5 }, { "spray", .03f }, { "feedback", .5f }, { "spread", .3f }, { "mix", .3f } }, "Vocals" },
        { "Angels Behind", { { "time", 10 }, { "size", 420 }, { "density", 12 }, { "spray", .6f }, { "pitch", 12 }, { "scatter", 1 }, { "feedback", .6f }, { "spread", 1 }, { "mix", .32f } }, "Vocals" },
        { "Shimmer Wash", { { "time", 9 }, { "size", 460 }, { "density", 14 }, { "spray", .75f }, { "scatter", 1 }, { "pitch", 0 }, { "feedback", .78f }, { "spread", 1 }, { "mix", .44f }, { "out", -1.5f } }, "Instruments" },
        { "Climbing Fifths", { { "time", 5 }, { "size", 110 }, { "density", 4 }, { "pitch", 7 }, { "spray", .03f }, { "feedback", .62f }, { "spread", .8f }, { "mix", .34f } }, "Instruments" },
        { "Major Sprinkle", { { "time", 7 }, { "size", 150 }, { "density", 3.5f }, { "spray", .2f }, { "scatter", 3 }, { "feedback", .5f }, { "spread", 1 }, { "mix", .4f } }, "Instruments" },
        { "Broken Music Box", { { "time", 5 }, { "size", 45 }, { "density", 1.4f }, { "spray", .8f }, { "pitch", 12 }, { "scatter", 4 }, { "feedback", .6f }, { "spread", 1 }, { "mix", .52f } }, "Strange" },
        { "Swamp", { { "time", 10 }, { "size", 500 }, { "density", 12 }, { "spray", .9f }, { "pitch", -12 }, { "reverse", .4f }, { "feedback", .7f }, { "spread", 1 }, { "mix", .6f } }, "Strange" },
        { "Climbing The Walls", { { "time", 2 }, { "size", 80 }, { "density", 4 }, { "pitch", 1 }, { "feedback", .9f }, { "spread", .7f }, { "spray", .05f }, { "mix", .46f }, { "out", -2.5f } }, "Strange" },
    };
    return i;
}

class Flurry : public Plugin
{
public:
    Flurry() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    // For the picture: where each grain reads from, its pitch, loudness, length and side.
    struct Seen { std::atomic<float> behind { 0 }, semis { 0 }, level { 0 }, ms { 0 }, pan { 0 }; std::atomic<bool> backwards { false }; } seen[kMax];
    std::atomic<float> echoSeconds { 0.4f }, input { 0 };

private:
    void prepareDsp() override
    {
        const auto wanted = (unsigned) ((kMaxDelay + kMaxSpray + 2.8) * sr);
        length = (int) std::bit_ceil (wanted);
        for (auto& b : buffer) b.assign ((size_t) length, 0.0f);
        for (int i = 0; i <= kWindow; ++i)
            window[i] = 0.5f - 0.5f * std::cos (kTau * (float) i / kWindow);
        window[kWindow + 1] = 0;
    }

    void resetDsp() override
    {
        for (auto& b : buffer) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& g : grain) g.left = 0;
        for (auto& c : tail) c = {};
        level.reset(); fb.reset(); recording.reset();
        head = 0;
        untilGrain = 0;
        rng.s = 0x2545f491u;
    }

    void spawn (double base, float gsize, bool frozen)
    {
        for (int slot = 0; slot < kMax; ++slot)
        {
            Grain& g = grain[slot];
            if (g.left > 0) continue;

            const auto& scale = kScales[(int) val (scatter)];
            const float semis = val (pitch) + scale.notes[rng.next() % (uint32_t) scale.count];
            const bool back = rng.uni() < val (reverse);
            const float rate = std::exp2 (semis / 12.0f);
            const float total = std::max (32.0f, gsize * (float) sr);
            const float jitter = val (spray);

            double behind = base * sr + rng.bi() * jitter * std::min (base * 0.9, kMaxSpray) * sr;
            // A grain must not catch up with the record head, or run off the far end.
            const double needed = back ? 4.0 : frozen ? total * rate + 8.0 : total * std::max (0.0f, rate - 1.0f) + 4.0;
            behind = std::clamp (behind, needed, length - 8.0 - (back ? total * (rate + 1.0) : total));
            // Start a backwards grain at the end of the stretch it covers, so it lands on the beat.
            if (back) behind = std::max (needed, behind - total * 0.5);

            g.at = head - behind;
            g.rate = back ? -rate : rate;
            g.left = g.total = (int) total;
            const float pan = val (spread) * (rng.bi() * 0.5f + ((++side & 1) ? 0.5f : -0.5f));
            g.left_ = std::sqrt (0.5f * (1.0f - pan)) * 1.41421356f;
            g.right_ = std::sqrt (0.5f * (1.0f + pan)) * 1.41421356f;

            auto& s = seen[slot];
            s.semis = semis; s.ms = gsize * 1000.0f; s.pan = pan; s.backwards = back;
            return;
        }
    }

    void render (float* l, float* r, int n) override
    {
        const bool frozen = val (freeze) > 0.5f;
        const double base = std::min (kMaxDelay, kTimes[(int) val (time)] * 60.0 / transport.bpm);
        // Below about three overlapping grains the windows no longer cover each other evenly;
        // that flutter is what low density is for.
        const float overlap = val (density), gsize = std::min (0.001f * val (size), (float) base * 1.6f);
        const float interval = std::max (16.0f, gsize * (float) sr / overlap);
        echoSeconds.store ((float) base, std::memory_order_relaxed);

        // Grains reading the same spot add up in step; scattered ones add up like noise.
        const float together = std::exp (-(val (spray) * 14.0f + val (reverse) * 2.0f + ((int) val (scatter) > 0 ? 1.5f : 0.0f) + (val (pitch) != 0 ? 0.8f : 0.0f)));
        level.set (lerp (1.0f / std::sqrt (std::max (1.0f, 0.375f * overlap)), 2.0f / std::max (2.0f, overlap), together), ctl, n);
        fb.set (1.02f * val (feedback), ctl, n);
        recording.set (frozen ? 0.0f : 1.0f, ctl, n);
        const bool moving = ! frozen || recording.v > 0.01f;

        // Spawn before the audio so every grain in this chunk can run as one tight loop.
        untilGrain -= (float) n;
        while (untilGrain <= 0)
        {
            spawn (base, gsize, frozen);
            untilGrain += std::max (16.0f, interval * (1.0f + 0.6f * val (spray) * rng.bi()));
        }

        float wet[2][kChunk] {};
        const int mask = length - 1;
        const float* bl = buffer[0].data();
        const float* br = buffer[1].data();
        for (int k = 0; k < kMax; ++k)
        {
            Grain& g = grain[k];
            if (g.left <= 0)
            {
                seen[k].level.store (0, std::memory_order_relaxed);
                continue;
            }
            const int count = std::min (n, g.left);
            const float step = (float) kWindow / (float) g.total;
            float w = (float) (g.total - g.left) * step;
            const double start = std::floor (g.at);
            const int whole = (int) ((int64_t) start & mask);
            float frac = (float) (g.at - start);
            for (int i = 0; i < count; ++i)
            {
                const float fl = std::floor (frac), f = frac - fl;
                const int p = whole + (int) fl;
                const int wi = (int) w;
                const float env = window[wi] + (w - (float) wi) * (window[wi + 1] - window[wi]);
                const float c0 = -0.5f * f + f * f - 0.5f * f * f * f, c1 = 1.0f - 2.5f * f * f + 1.5f * f * f * f;
                const float c2 = 0.5f * f + 2.0f * f * f - 1.5f * f * f * f, c3 = -0.5f * f * f + 0.5f * f * f * f;
                const int p0 = (p - 1) & mask, p1 = p & mask, p2 = (p + 1) & mask, p3 = (p + 2) & mask;
                wet[0][i] += env * g.left_ * (c0 * bl[p0] + c1 * bl[p1] + c2 * bl[p2] + c3 * bl[p3]);
                wet[1][i] += env * g.right_ * (c0 * br[p0] + c1 * br[p1] + c2 * br[p2] + c3 * br[p3]);
                frac += g.rate;
                w += step;
            }
            g.at += (double) g.rate * count;
            g.left -= count;
            seen[k].behind.store ((float) ((head - g.at) / sr), std::memory_order_relaxed);
            seen[k].level.store (window[std::clamp ((int) w, 0, kWindow)], std::memory_order_relaxed);
        }

        const float hp = OnePole::coef (70, sr), lp = OnePole::coef (9000, sr);
        float loud = 0;
        for (int i = 0; i < n; ++i)
        {
            const float g = level.next(), f = fb.next(), rec = recording.next();
            const float in[2] { l[i], r[i] };
            loud = std::max (loud, std::max (std::fabs (in[0]), std::fabs (in[1])));
            float* io[2] { l + i, r + i };
            const size_t p = (size_t) ((int64_t) head & mask);
            for (int c = 0; c < 2; ++c)
            {
                const float y = wet[c][i] * g;
                *io[c] = y;
                float back = tail[c].lp.lp (tail[c].hp.hp (y, hp), lp);
                back = back / std::sqrt (1.0f + 0.25f * back * back);   // keeps runaway feedback in bounds
                if (moving)
                    buffer[(size_t) c][p] = lerp (buffer[(size_t) c][p], in[c] + f * back, rec);
            }
            if (moving) head += 1.0;
        }
        input.store (std::max (loud, input.load() * 0.97f), std::memory_order_relaxed);
    }

    static constexpr int kWindow = 1024;
    float window[kWindow + 2] {};
    struct Grain { double at = 0; float rate = 1, left_ = 1, right_ = 1; int left = 0, total = 1; } grain[kMax];
    struct Tail { OnePole hp, lp; } tail[2];
    std::vector<float> buffer[2];
    Ctl level, fb, recording;
    Rng rng;
    double head = 0;
    float untilGrain = 0;
    int length = 0;
    uint32_t side = 0;
};

//==============================================================================
struct FlurryCanvas : Canvas
{
    explicit FlurryCanvas (Flurry& f) : Canvas (f), flurry (f)
    {
        getProperties().set ("hint", "Each flake is a grain. Now is at the right, the past is to the left, high notes are higher up.");
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const float w = (float) getWidth(), h = (float) getHeight(), ground = h - 26;
        const float span = std::max (0.25f, flurry.echoSeconds.load() * 2.0f);
        auto x = [&] (float behind) { return w - 40 - (w - 80) * behind / span; };

        g.setColour (juce::Colour (0xff1a2740));
        g.fillAll();
        g.setColour (t.ink.withAlpha (0.25f));
        g.fillRect (0.0f, ground, w, 1.0f);
        g.setFont (sans (14.0f));
        for (float at : { 0.0f, flurry.echoSeconds.load() })
        {
            g.setColour (t.ink.withAlpha (0.25f));
            g.fillRect (x (at), 14.0f, 1.0f, ground - 14);
            g.setColour (t.ink.withAlpha (0.8f));
            g.drawText (at == 0 ? juce::String ("Now") : plugin.param ("time")->getCurrentValueAsText(), juce::Rectangle<float> (x (at) - 40, ground + 3, 80, 20), juce::Justification::centred);
        }
        const float in = clamp01 (flurry.input.load());
        g.setColour (t.accent);
        g.fillEllipse (juce::Rectangle<float> (6 + 26 * in, 6 + 26 * in).withCentre ({ x (0), ground * 0.5f }));

        for (int k = 0; k < kMax; ++k)
        {
            const auto& s = flurry.seen[k];
            const float level = s.level.load();
            if (level < 0.01f) continue;
            const float px = x (s.behind.load()), scatterY = std::sin ((float) k * 12.9898f) * 26.0f;
            const float py = ground * 0.5f - s.semis.load() / 26.0f * ground * 0.42f + scatterY + s.pan.load() * 22.0f;
            const float r = std::clamp (3.0f + s.ms.load() * 0.035f, 3.5f, 18.0f);
            g.setColour ((s.backwards.load() ? t.accent : t.ink).withAlpha (0.12f + 0.75f * level));
            // Six arms, like the real thing.
            const float turn = s.behind.load() * 2.0f + (float) k;
            for (int a = 0; a < 3; ++a)
            {
                const float ang = turn + (float) a * kPi / 3.0f, dx = std::cos (ang) * r, dy = std::sin (ang) * r;
                g.drawLine (px - dx, py - dy, px + dx, py + dy, std::max (1.2f, r * 0.14f));
            }
        }
    }
    Flurry& flurry;
};

std::unique_ptr<Canvas> Flurry::createCanvas() { return std::make_unique<FlurryCanvas> (*this); }
} // namespace

LDSP_EXPORT (Flurry)
