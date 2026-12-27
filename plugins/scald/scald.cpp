// Scald: three-band distortion that runs from gentle warmth to folding and feedback.
#include "editor.h"

namespace
{
using namespace ldsp;

enum { drive, character, bias, react, feedback, pitch, low, mid, high, tone, match, split1, split2, mixIndex };

Info makeInfo()
{
    Info i;
    i.name = "Scald";
    i.theme = { juce::Colour (0xff34140f), juce::Colour (0xfff8e7d2), juce::Colour (0xffffae33) };
    i.tailSeconds = 1.0;
    i.canvasHeight = 250;
    i.params = {
        knob ("drive", "Drive", 0, 1, 0.35f, Unit::percent, "How hard everything is pushed."),
        knob ("character", "Character", 0, 1, 0.1f, Unit::percent, "Soft at the left, hard clipping in the middle, wave folding at the right."),
        knob ("bias", "Bias", 0, 1, 0.2f, Unit::percent, "Leans the wave to one side for even harmonics, like a tube."),
        knob ("react", "React", -1, 1, 0, Unit::percent, "Right: loud notes distort more. Left: quiet tails distort more."),
        knob ("feedback", "Feedback", 0, 1, 0, Unit::percent, "Feeds the output back in. Thickens first, then takes over."),
        knob ("pitch", "Pitch", 30, 2000, 110, Unit::hz, "The note the feedback settles on.", 200),
        knob ("low", "Low", 0, 1, 0.5f, Unit::percent, "Share of the drive the lows get. Zero leaves them clean."),
        knob ("mid", "Mid", 0, 1, 1, Unit::percent, "Share of the drive the mids get."),
        knob ("high", "High", 0, 1, 0.7f, Unit::percent, "Share of the drive the highs get."),
        knob ("tone", "Tone", -1, 1, 0, Unit::percent, "Tilts the result darker or brighter."),
        toggle ("match", "Match", true, "Holds the level steady while you turn up the drive, so you judge the sound and not the volume."),
        offPanel (noDice (knob ("split1", "Low split", 40, 1000, 180, Unit::hz, "Border between lows and mids.", 200))),
        offPanel (noDice (knob ("split2", "High split", 1000, 12000, 3200, Unit::hz, "Border between mids and highs.", 3500))),
    };
    i.presets = {
        { "Warm Bus", { { "drive", .3f }, { "character", 0 }, { "low", .4f }, { "mid", .8f }, { "high", .5f }, { "mix", .7f } }, "Everyday" },
        { "Vocal Edge", { { "drive", .45f }, { "character", .12f }, { "bias", .45f }, { "low", 0 }, { "mid", 1 }, { "high", .55f }, { "tone", .15f }, { "mix", .55f } }, "Vocals" },
        { "808 Growl", { { "drive", .55f }, { "character", .2f }, { "bias", .35f }, { "low", .35f }, { "mid", 1 }, { "high", .8f }, { "split1", 90 }, { "tone", -.1f } }, "Bass" },
        { "Drum Smash", { { "drive", .7f }, { "character", .45f }, { "bias", .1f }, { "react", -.35f }, { "low", .5f }, { "mid", 1 }, { "high", .6f }, { "mix", .55f } }, "Drums" },
        { "Broken Speaker", { { "drive", .7f }, { "character", .5f }, { "bias", .9f }, { "low", 0 }, { "mid", 1 }, { "high", .2f }, { "tone", -.4f } }, "Strange" },
        { "Fold Synth", { { "drive", .42f }, { "character", .9f }, { "bias", .25f }, { "react", .4f }, { "low", .2f }, { "mid", 1 }, { "high", .3f } }, "Instruments" },
        { "Dying Notes Crackle", { { "drive", .68f }, { "character", .8f }, { "react", -1 }, { "low", .3f }, { "mid", 1 }, { "high", 1 } }, "Strange" },
        { "Tuned Feedback", { { "drive", .55f }, { "character", .25f }, { "feedback", .62f }, { "pitch", 110 }, { "low", .6f }, { "mid", 1 }, { "high", .4f }, { "tone", -.15f } }, "Strange" },
        { "Furnace", { { "drive", .95f }, { "character", .85f }, { "bias", .5f }, { "react", .5f }, { "feedback", .85f }, { "pitch", 55 }, { "low", 1 }, { "mid", 1 }, { "high", 1 }, { "tone", -.3f } }, "Strange" },
        { "Peak Shaver", { { "drive", .34f }, { "character", .5f }, { "bias", 0 }, { "low", 1 }, { "mid", 1 }, { "high", .9f } }, "Everyday" },
        { "Air Exciter", { { "drive", .5f }, { "character", .1f }, { "bias", .3f }, { "low", 0 }, { "mid", .1f }, { "high", 1 }, { "split2", 5000 }, { "tone", .12f }, { "mix", .6f } }, "Everyday" },
        { "Trashed Room Mic", { { "drive", 1 }, { "character", .62f }, { "bias", .2f }, { "react", -.9f }, { "low", 0 }, { "mid", 1 }, { "high", .35f }, { "tone", -.15f }, { "mix", .42f } }, "Drums" },
        { "Snare Crack", { { "drive", .6f }, { "character", .5f }, { "react", .5f }, { "low", 0 }, { "mid", .85f }, { "high", 1 }, { "tone", .25f }, { "mix", .65f } }, "Drums" },
        { "Kick Knock", { { "drive", .5f }, { "character", .3f }, { "bias", .35f }, { "low", .9f }, { "mid", .6f }, { "high", .15f }, { "split1", 130 }, { "tone", -.05f }, { "mix", .8f } }, "Drums" },
        { "Sub On Small Speakers", { { "drive", .5f }, { "character", .05f }, { "bias", .8f }, { "low", 1 }, { "mid", .5f }, { "high", 0 }, { "split1", 140 }, { "tone", .1f }, { "mix", .75f } }, "Bass" },
        { "Reese Grit", { { "drive", .68f }, { "character", .6f }, { "bias", .2f }, { "react", .3f }, { "low", .12f }, { "mid", 1 }, { "high", .75f }, { "split1", 110 } }, "Bass" },
        { "Octave Fuzz Bass", { { "drive", .8f }, { "character", .5f }, { "bias", 1 }, { "low", .6f }, { "mid", 1 }, { "high", .4f }, { "split1", 80 }, { "tone", -.2f }, { "mix", .85f } }, "Bass" },
        { "Tape Vocal", { { "drive", .48f }, { "character", .05f }, { "bias", .55f }, { "low", .5f }, { "mid", .7f }, { "high", 1 }, { "split2", 2600 }, { "tone", -.28f }, { "mix", .9f } }, "Vocals" },
        { "Scream Layer", { { "drive", .9f }, { "character", .4f }, { "bias", .25f }, { "low", .1f }, { "mid", 1 }, { "high", .8f }, { "tone", .2f }, { "mix", .45f } }, "Vocals" },
        { "Amp In A Room", { { "drive", .72f }, { "character", .25f }, { "bias", .4f }, { "low", .4f }, { "mid", 1 }, { "high", .35f }, { "tone", -.25f }, { "feedback", .15f }, { "pitch", 180 } }, "Instruments" },
        { "Dusty Keys", { { "drive", .5f }, { "character", .5f }, { "bias", .6f }, { "react", -.35f }, { "low", .4f }, { "mid", 1 }, { "high", .6f }, { "tone", -.5f }, { "mix", .9f } }, "Instruments" },
        { "Glass Bells", { { "drive", .55f }, { "character", 1 }, { "bias", .1f }, { "react", .6f }, { "low", 0 }, { "mid", 1 }, { "high", 0 }, { "split2", 2400 }, { "tone", .1f }, { "mix", .8f } }, "Instruments" },
        { "Power Chord Drone", { { "drive", .62f }, { "character", .3f }, { "feedback", .78f }, { "pitch", 82.4f }, { "low", .7f }, { "mid", 1 }, { "high", .5f }, { "tone", -.1f } }, "Strange" },
        { "Singing Wire", { { "drive", .5f }, { "character", .15f }, { "feedback", .9f }, { "pitch", 440 }, { "low", 0 }, { "mid", 1 }, { "high", .3f }, { "tone", -.2f }, { "mix", .6f } }, "Strange" },
        { "Choking Radio", { { "drive", .75f }, { "character", .6f }, { "bias", 1 }, { "react", -.8f }, { "feedback", .35f }, { "pitch", 900 }, { "low", 0 }, { "mid", 1 }, { "high", .5f }, { "tone", .2f } }, "Strange" },
    };
    return i;
}

// Doubling and halving the sample rate with two chains of allpasses. No latency worth reporting.
struct Halfband
{
    static constexpr float a[4] { 0.07711507983241622f, 0.4820706250610472f, 0.7968204713315797f, 0.9412514277740471f };
    static constexpr float b[4] { 0.2659685265210946f, 0.6651041532634957f, 0.8841015085506159f, 0.9820054141886075f };
    float xa[4] {}, ya[4] {}, xb[4] {}, yb[4] {};

    static float chain (float v, const float* c, float* x1, float* y1)
    {
        for (int i = 0; i < 4; ++i)
        {
            const float y = x1[i] + c[i] * (v - y1[i]);
            x1[i] = v; y1[i] = y;
            v = y;
        }
        return v;
    }
    void up (float x, float& first, float& second) { first = chain (x, a, xa, ya); second = chain (x, b, xb, yb); }
    float down (float first, float second)         { return 0.5f * (chain (second, a, xa, ya) + chain (first, b, xb, yb)); }
};

inline V4 fastSin (V4 x)
{
    x = x - V4::set (kTau) * nearest (x * V4::set (1.0f / kTau));
    const V4 y = x * (V4::set (1.27323954f) - V4::set (0.405284735f) * abs (x));
    return y * (V4::set (0.775f) + V4::set (0.225f) * abs (y));
}

// Soft, clipped and folded versions of the same wave, each antialiased by
// averaging the curve between one sample and the next.
struct Shaper
{
    V4 x1 = V4::set (0.0f), s1 = V4::set (1.0f), area1 = V4::set (0.0f);

    static V4 clip (V4 x) { return max (V4::set (-1.0f), min (V4::set (1.0f), x)); }

    V4 tick (V4 x, float kind)
    {
        const V4 one = V4::set (1.0f), half = V4::set (0.5f);
        const V4 s = sqrt (one + x * x), d = x - x1, m = half * (x + x1), size = abs (x);
        const V4 area = pick (size < one, half * x * x, size - half);

        // Between two samples on the same straight piece the average is just the middle.
        const V4 moved = abs (clip (x) - clip (x1)), crossed = one < max (size, abs (x1));
        const V4 useArea = pick (crossed, V4::set (1.0e-4f) < moved, one < one);
        const V4 clipped = pick (useArea, (area - area1) / pick (useArea, d, one), clip (m));

        V4 out;
        if (kind < 0.5f)
        {
            const V4 soft = (x + x1) / (s + s1);
            out = soft + V4::set (kind * 2.0f) * (clipped - soft);
        }
        else
        {
            const V4 h = V4::set (0.3f) * d, wide = V4::set (1.0e-2f) < abs (h);
            const V4 folded = fastSin (V4::set (0.6f) * m) * pick (wide, fastSin (h) / pick (wide, h, one), one);
            out = clipped + V4::set (kind * 2.0f - 1.0f) * (folded - clipped);
        }
        x1 = x; s1 = s; area1 = area;
        return out;
    }

    // Where a constant input settles, so the offset from Bias can be taken straight out.
    static float still (float x, float kind)
    {
        Shaper s;
        float y[4];
        s.tick (V4::set (x), kind);
        s.tick (V4::set (x), kind).store (y);
        return y[0];
    }
};

class Scald : public Plugin
{
public:
    Scald() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    std::atomic<float> heat[3] {}, push[3] { 1.0f, 1.0f, 1.0f };   // for the picture

    static float curve (float x, float gain, float kind, float lean)
    {
        auto shape = [kind] (float u)
        {
            const float soft = u / std::sqrt (1 + u * u), clip = std::clamp (u, -1.0f, 1.0f);
            return kind < 0.5f ? lerp (soft, clip, kind * 2) : lerp (clip, std::sin (u * 0.6f), kind * 2 - 1);
        };
        return shape (x * gain + lean) - shape (lean);
    }

private:
    void prepareDsp() override
    {
        fast = 2.0 * sr;
        for (auto& c : channel) c.loop.prepare ((int) (fast / 28.0) + 64);
    }

    void resetDsp() override
    {
        for (auto& c : channel)
        {
            auto ring = std::move (c.loop);
            c = {};
            c.loop = std::move (ring);
            c.loop.clear();
        }
        for (auto* k : { &kind, &lean, &fb, &loopLength, &tiltLow, &tiltHigh, &g1, &g2, &matchGain, &offset, &lineUp }) k->reset();
        for (auto& b : bandGain) b.reset();
        for (auto& b : bandWet) b.reset();
        for (auto& b : bandTrim) b.reset();
        for (auto& s : split) s = {};
        turn = {};
        blending = 0;
        for (auto& s : shape) s = {};
        env.reset();
        inPower = outPower = 0;
        alive = 0;
    }

    void render (float* l, float* r, int n) override
    {
        float e = 0;
        const float up = Follower::coef (3, sr), down = Follower::coef (120, sr), forget = Follower::coef (2500, sr);
        for (int i = 0; i < n; ++i)
            e = env.tick (std::max (std::fabs (l[i]), std::fabs (r[i])), up, down, forget);

        const float swing = val (react);
        const float extra = swing >= 0 ? swing * (e - 0.35f) : swing * (e - 0.65f);
        const float base = val (drive);
        const int fastN = 2 * n;
        for (int b = 0; b < 3; ++b)
        {
            const float share = val (low + b);
            const float amount = std::clamp (base + 0.7f * extra * std::min (1.0f, base * 5.0f), 0.0f, 1.25f) * share;
            bandGain[b].set (fromDb (42.0f * amount), ctl, fastN);
            bandTrim[b].set (fromDb (-21.0f * amount), ctl, fastN);
            bandWet[b].set (std::min (1.0f, amount * 10.0f), ctl, fastN);
            push[b].store (fromDb (42.0f * amount), std::memory_order_relaxed);
        }
        kind.set (val (character), ctl, fastN);
        lean.set (0.8f * val (bias), ctl, fastN);
        offset.set (Shaper::still (0.8f * val (bias), val (character)), ctl, fastN);

        // Feedback lives as long as something is playing, then fades over about a second.
        float peak = 0;
        for (int i = 0; i < n; ++i) peak = std::max (peak, std::max (std::fabs (l[i]), std::fabs (r[i])));
        alive = peak > 0.002f ? 1.0f : alive * std::exp (-(float) n / (0.35f * (float) sr));
        fb.set (1.15f * val (feedback) * alive, ctl, fastN);
        loopLength.set ((float) fast / val (pitch), ctl, fastN);
        g1.set (Svf::coef (val (split1), fast), ctl, fastN);
        g2.set (Svf::coef (val (split2), fast), ctl, fastN);
        tiltLow.set (fromDb (-9.0f * val (tone)), ctl, n);
        tiltHigh.set (fromDb (9.0f * val (tone)), ctl, n);

        const float slow = 1.0f - std::exp (-(float) n / (0.25f * (float) sr)), quick = 1.0f - std::exp (-(float) n / (0.05f * (float) sr));
        const float tiltCoef = OnePole::coef (900, sr), dcCoef = OnePole::coef (8, sr), loopHp = OnePole::coef (40, fast), loopLp = OnePole::coef (6000, fast);
        constexpr float k = 1.41421356f;
        float in2 = 0, out2 = 0;
        V4 loudest01 = V4::set (0.0f), loudest2 = loudest01;

        // Splitting into bands turns the phase, and blending that with the untouched original
        // would carve a hole at each split. So Mix gets an original that went through the same turns.
        if (val (mixIndex) < 1.0f) blending = (int) (0.2 * sr);
        const bool blend = blending > 0;
        blending = std::max (0, blending - n);
        lineUp.set (std::min (1.0f, 20.0f * val (mixIndex)), ctl, n);
        float* beside[2] { mixL, mixR };

        const bool looping = val (feedback) > 0 || fb.v > 1.0e-4f;
        float* io[2] { l, r };

        for (int i = 0; i < n; ++i)
        {
            float two[2][2], still[2][2] {};
            for (int c = 0; c < 2; ++c)
            {
                in2 += io[c][i] * io[c][i];
                channel[c].up.up (io[c][i], two[c][0], two[c][1]);
            }
            for (int half = 0; half < 2; ++half)
            {
                const float a1 = g1.next(), a2 = g2.next(), kd = kind.next(), f = fb.next(), len = loopLength.next();
                const V4 ln = V4::set (lean.next()), rest = V4::set (offset.next());
                float gain[3], trim[3], wet[3];
                for (int b = 0; b < 3; ++b) { gain[b] = bandGain[b].next(); trim[b] = bandTrim[b].next(); wet[b] = bandWet[b].next(); }

                const float plain[2] { two[0][half], two[1][half] };
                float x[2] { plain[0], plain[1] };
                if (f > 1.0e-4f)
                    for (int c = 0; c < 2; ++c)
                    {
                        auto& ch = channel[c];
                        const float back = ch.loopLp.lp (ch.loopHp.hp (ch.loop.read (len), loopHp), loopLp);
                        x[c] += f * back / std::sqrt (1.0f + back * back);
                    }

                // 24 dB/oct splits that add back up flat; the lows pass through the
                // second split's phase shift so the bands stay aligned.
                // Lanes hold two pairs of left and right.
                const V4 first = V4::set (x[0], x[1], plain[0], plain[1]);
                split[0].tick (first, a1, k);
                if (blend)
                {
                    const V4 once = first - V4::set (2.0f * k) * split[0].bp;
                    turn.tick (once, a2, k);
                    float t[4];
                    (once - V4::set (2.0f * k) * turn.bp).store (t);
                    still[0][half] = t[2];
                    still[1][half] = t[3];
                }
                split[1].tick (lowLow (split[0].lp, split[0].hp), a1, k);
                const V4 lowAndRest = lowHigh (split[1].lp, split[1].hp);
                split[2].tick (lowAndRest, a2, k);
                const V4 lows = lowAndRest - V4::set (2.0f * k) * split[2].bp;
                split[3].tick (highHigh (split[2].lp, split[2].hp), a2, k);
                const V4 lowMid = lowLow (lows, split[3].lp), highs = highHigh (split[3].hp, split[3].hp);

                const V4 g01 = V4::set (gain[0], gain[0], gain[1], gain[1]), t01 = V4::set (trim[0], trim[0], trim[1], trim[1]), w01 = V4::set (wet[0], wet[0], wet[1], wet[1]);
                const V4 y01 = lowMid + w01 * ((shape[0].tick (lowMid * g01 + ln, kd) - rest) * t01 - lowMid);
                const V4 y2 = highs + V4::set (wet[2]) * ((shape[1].tick (highs * V4::set (gain[2]) + ln, kd) - rest) * V4::set (trim[2]) - highs);
                loudest01 = max (loudest01, abs (y01));
                loudest2 = max (loudest2, abs (y2));

                float y[4];
                (y01 + highHigh (y01, y01) + y2).store (y);
                for (int c = 0; c < 2; ++c)
                {
                    if (looping) channel[c].loop.push (y[c]);
                    two[c][half] = y[c];
                }
            }
            const float tl = tiltLow.next(), th = tiltHigh.next(), line = lineUp.next();
            for (int c = 0; c < 2; ++c)
            {
                auto& ch = channel[c];
                float y = ch.dc.hp (ch.down.down (two[c][0], two[c][1]), dcCoef);
                const float lows = ch.tilt.lp (y, tiltCoef);
                y = lows * tl + (y - lows) * th;
                out2 += y * y;
                io[c][i] = y;
                if (blend) beside[c][i] = lerp (beside[c][i], ch.stillDown.down (still[c][0], still[c][1]), line);
            }
        }

        // Follow loudness slowly, and hold still through silence.
        in2 /= (float) (2 * n); out2 /= (float) (2 * n);
        if (inPower == 0) { inPower = in2; outPower = out2; }
        if (in2 > 1.0e-7f)
        {
            // A sudden jump, like feedback taking hold, is caught quickly.
            inPower += slow * (in2 - inPower);
            outPower += (out2 > 6.0f * outPower && out2 > 2.0f * in2 ? quick : slow) * (out2 - outPower);
        }
        const float wanted = val (match) > 0.5f && outPower > 1.0e-9f ? std::clamp (std::sqrt (inPower / outPower), 0.06f, 4.0f) : 1.0f;
        matchGain.set (wanted, ctl, n);
        for (int i = 0; i < n; ++i)
        {
            const float g = matchGain.next();
            l[i] *= g;
            r[i] *= g;
        }
        float hot[4], top[4];
        loudest01.store (hot);
        loudest2.store (top);
        hot[0] = std::max (hot[0], hot[1]);
        hot[1] = std::max (hot[2], hot[3]);
        hot[2] = std::max (top[0], top[1]);
        for (int b = 0; b < 3; ++b)
            heat[b].store (std::max (hot[b], heat[b].load() * 0.985f), std::memory_order_relaxed);
    }

    struct Channel
    {
        Halfband up, down, stillDown;
        OnePole tilt, dc, loopHp, loopLp;
        Ring loop;
    } channel[2];
    Ctl kind, lean, fb, loopLength, tiltLow, tiltHigh, g1, g2, matchGain, offset, lineUp, bandGain[3], bandTrim[3], bandWet[3];
    Svf4 split[4], turn;
    int blending = 0;
    Shaper shape[2];
    RelativeEnv env;
    double fast = 96000;
    float inPower = 0, outPower = 0, alive = 0;
};

//==============================================================================
struct ScaldCanvas : Canvas
{
    explicit ScaldCanvas (Scald& k) : Canvas (k), scald (k) {}

    float xFor (float hz) const { return (float) getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    float hzFor (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const float h = (float) getHeight(), edge[4] { 0, xFor (scald.val (split1)), xFor (scald.val (split2)), (float) getWidth() };
        const char* names[] { "Low", "Mid", "High" };
        for (int b = 0; b < 3; ++b)
        {
            const juce::Rectangle<float> r (edge[b], 0, edge[b + 1] - edge[b], h);
            const float glow = clamp01 (scald.heat[b].load() * 1.6f) * clamp01 (toDb (scald.push[b].load()) / 24.0f);
            g.setColour (t.ground.interpolatedWith (juce::Colour (0xffc23a12), 0.15f + 0.75f * glow));
            g.fillRect (r);

            // What this band does to a wave: input left to right, output bottom to top.
            const float side = std::min (r.getWidth() - 36, h - 74);
            if (side > 30)
            {
                const auto box = juce::Rectangle<float> (side, side).withCentre ({ r.getCentreX(), h * 0.5f + 8 });
                g.setColour (t.ink.withAlpha (0.2f));
                g.drawLine (box.getX(), box.getCentreY(), box.getRight(), box.getCentreY());
                g.drawLine (box.getCentreX(), box.getY(), box.getCentreX(), box.getBottom());
                juce::Path p;
                float top = 0.2f;
                float ys[121];
                for (int i = 0; i <= 120; ++i)
                {
                    ys[i] = Scald::curve ((float) i / 60.0f - 1.0f, scald.push[b].load(), scald.val (character), 0.8f * scald.val (bias));
                    top = std::max (top, std::fabs (ys[i]));
                }
                for (int i = 0; i <= 120; ++i)
                {
                    const juce::Point<float> pt (box.getX() + side * (float) i / 120.0f, box.getCentreY() - 0.5f * side * ys[i] / top);
                    i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
                }
                g.setColour (t.ink);
                g.strokePath (p, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
            }
            g.setFont (sans (15.0f));
            g.setColour (t.ink);
            g.drawText (names[b], r.withHeight (28).reduced (12, 0), juce::Justification::centredLeft);
        }
        for (int s = 0; s < 2; ++s)
        {
            g.setColour (over == s ? t.accent : t.ink.withAlpha (0.6f));
            g.fillRect (edge[s + 1] - 1, 0.0f, 2.0f, h);
            if (over == s)
                g.drawText (plugin.param (s == 0 ? "split1" : "split2")->getCurrentValueAsText(), juce::Rectangle<float> (edge[s + 1] + 8, h - 28, 80, 24), juce::Justification::centredLeft);
        }
    }

    int near (float x) const
    {
        const float a = std::fabs (x - xFor (scald.val (split1))), b = std::fabs (x - xFor (scald.val (split2)));
        return std::min (a, b) > 10 ? -1 : a < b ? 0 : 1;
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        over = near ((float) e.x);
        setMouseCursor (over < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
        getProperties().set ("hint", over < 0 ? "Each curve shows what that band does to a wave. Drag a border to move it." : over == 0 ? "Border between lows and mids." : "Border between mids and highs.");
    }
    void mouseExit (const juce::MouseEvent&) override   { if (! isMouseButtonDown()) over = -1; }
    void mouseDown (const juce::MouseEvent& e) override { over = near ((float) e.x); }
    void mouseDrag (const juce::MouseEvent& e) override { if (over >= 0) plugin.setParam (over == 0 ? "split1" : "split2", hzFor ((float) e.x)); }

    Scald& scald;
    int over = -1;
};

std::unique_ptr<Canvas> Scald::createCanvas() { return std::make_unique<ScaldCanvas> (*this); }
} // namespace

LDSP_EXPORT (Scald)
