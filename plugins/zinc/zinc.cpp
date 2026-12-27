// Zinc: a long chain of allpass filters. Every frequency keeps its level but arrives
// at a different time, so clicks turn into zaps and kicks get longer without getting
// louder. Feeding the chain back into itself gives springs, pipes and lasers.
#include "editor.h"

namespace
{
using namespace ldsp;

enum { amount, frequency, pinch, chase, stereo, ring, gap };
constexpr int kStages = 64;

Info makeInfo()
{
    Info i;
    i.name = "Zinc";
    i.theme = { juce::Colour (0xffcbd0d2), juce::Colour (0xff14191c), juce::Colour (0xff0f5fc2) };
    i.tailSeconds = 4.0;
    i.canvasHeight = 250;
    i.params = {
        knob ("amount", "Amount", 0, kStages, 18, Unit::whole, "How far frequencies are pulled apart in time. A few tighten and lengthen, many zap."),
        knob ("frequency", "Frequency", 30, 12000, 140, Unit::hz, "The frequency held back the longest.", 500),
        knob ("pinch", "Pinch", 0.3f, 8, 0.9f, Unit::none, "Narrow or wide. Higher holds one spot back for longer.", 1.5f),
        knob ("chase", "Chase", -3, 3, 0, Unit::octaves, "Loudness bends the frequency up or down, so hits squelch as they land."),
        knob ("stereo", "Stereo", 0, 1, 0, Unit::percent, "Tunes left and right apart. Wide, and still fine in mono at low settings."),
        knob ("ring", "Ring", 0, 1, 0, Unit::percent, "Sends the result round again. Springs, then pipes, then lasers."),
        knob ("gap", "Gap", 0.5f, 120, 28, Unit::ms, "Time between rings. Short is metal, long is echo.", 20),
    };
    i.presets = {
        { "Longer Kick", { { "amount", 18 }, { "frequency", 85 }, { "pinch", .8f } }, "Drums" },
        { "Bass Sheen", { { "amount", 24 }, { "frequency", 240 }, { "pinch", 1.1f } }, "Bass" },
        { "Soften Transients", { { "amount", 16 }, { "frequency", 1500 }, { "pinch", .5f } }, "Everyday" },
        { "Laser Snare", { { "amount", 60 }, { "frequency", 900 }, { "pinch", 1.6f }, { "chase", .6f } }, "Drums" },
        { "Wide Smear", { { "amount", 26 }, { "frequency", 600 }, { "pinch", .7f }, { "stereo", .7f }, { "mix", .6f }, { "out", 2.5f } }, "Instruments" },
        { "Squelch Follower", { { "amount", 48 }, { "frequency", 300 }, { "pinch", 2.2f }, { "chase", 2.4f } }, "Bass" },
        { "Spring Tank", { { "amount", 48 }, { "frequency", 3200 }, { "pinch", .6f }, { "ring", .62f }, { "gap", 37 }, { "stereo", .2f }, { "mix", .4f }, { "out", 1.5f } }, "Vocals" },
        { "Pipe Organ Drums", { { "amount", 20 }, { "frequency", 420 }, { "pinch", 3 }, { "ring", .9f }, { "gap", 6 }, { "stereo", .3f }, { "mix", .6f }, { "out", 1.5f } }, "Strange" },
        { "Ray Gun", { { "amount", 64 }, { "frequency", 1500 }, { "pinch", 2.5f }, { "chase", -3 }, { "ring", .85f }, { "gap", 70 }, { "stereo", .5f }, { "mix", .7f } }, "Strange" },
        { "Zap On Everything", { { "amount", 34 }, { "frequency", 1300 }, { "pinch", .8f }, { "chase", .7f } }, "Everyday" },
        { "Mono To Wide", { { "amount", 8 }, { "frequency", 3400 }, { "pinch", .55f }, { "stereo", .6f } }, "Everyday" },
        { "Rubber Toms", { { "amount", 34 }, { "frequency", 150 }, { "pinch", 1.3f }, { "chase", .7f } }, "Drums" },
        { "Breakbeat Zap", { { "amount", 64 }, { "frequency", 600 }, { "pinch", .9f }, { "chase", 1 } }, "Drums" },
        { "Hats Through A Pipe", { { "amount", 24 }, { "frequency", 5200 }, { "pinch", 1.4f }, { "ring", .5f }, { "gap", 9 }, { "stereo", .5f }, { "mix", .5f }, { "out", 1.5f } }, "Drums" },
        { "Falling 808", { { "amount", 40 }, { "frequency", 62 }, { "pinch", 1.4f }, { "chase", .9f } }, "Bass" },
        { "Reese Mover", { { "amount", 26 }, { "frequency", 800 }, { "pinch", 1 }, { "stereo", .1f }, { "chase", 1.2f }, { "mix", .6f }, { "out", 2 } }, "Bass" },
        { "Vocal Halo", { { "amount", 30 }, { "frequency", 3600 }, { "pinch", .5f }, { "ring", .5f }, { "gap", 88 }, { "stereo", .6f }, { "mix", .35f }, { "out", 1.5f } }, "Vocals" },
        { "Whispered Double", { { "amount", 20 }, { "frequency", 1800 }, { "pinch", .5f }, { "ring", .15f }, { "gap", 30 }, { "stereo", .8f }, { "mix", .45f }, { "out", 2 } }, "Vocals" },
        { "Phaser That Listens", { { "amount", 6 }, { "frequency", 500 }, { "pinch", .6f }, { "stereo", .35f }, { "chase", 2 }, { "ring", .25f }, { "gap", .5f }, { "mix", .5f }, { "out", 2 } }, "Instruments" },
        { "Wide Pad", { { "amount", 12 }, { "frequency", 2800 }, { "pinch", .6f }, { "stereo", .5f }, { "ring", .3f }, { "gap", 60 } }, "Instruments" },
        { "Plucks On A Wire", { { "amount", 36 }, { "frequency", 1400 }, { "pinch", 1 }, { "ring", .55f }, { "gap", 23 }, { "stereo", .4f }, { "mix", .5f }, { "out", 1.5f } }, "Instruments" },
        { "Metal Room", { { "amount", 12 }, { "frequency", 1800 }, { "pinch", 1 }, { "ring", .82f }, { "gap", 12 }, { "stereo", .6f }, { "mix", .45f }, { "out", 1.5f } }, "Strange" },
        { "Water Drops", { { "amount", 60 }, { "frequency", 2400 }, { "pinch", 5 }, { "chase", 2.4f }, { "ring", .4f }, { "gap", 48 }, { "stereo", .5f }, { "mix", .75f } }, "Strange" },
        { "Didgeridoo", { { "amount", 10 }, { "frequency", 250 }, { "pinch", 1.5f }, { "chase", 1 }, { "ring", .93f }, { "gap", 13.6f }, { "stereo", .15f }, { "mix", .65f }, { "out", 1 } }, "Strange" },
    };
    return i;
}

class Zinc : public Plugin
{
public:
    Zinc() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    std::atomic<float> centre[2] { 140.0f, 140.0f }, hit { 0 };   // for the picture

private:
    void prepareDsp() override
    {
        for (auto& r : loop) r.prepare ((int) (0.125 * sr) + 64);
    }

    void resetDsp() override
    {
        for (auto& r : loop) r.clear();
        clearStages (0);
        for (auto& c : tune) c.reset();
        width.reset(); fb.reset(); length.reset();
        for (auto& t : tail) t = {};
        env.reset();
        running = previous = (int) val (amount);
        fade = 1;
    }

    void clearStages (int first)
    {
        const V4 zero = V4::set (0.0f);
        for (int s = first; s < kStages; ++s) s1[s] = s2[s] = zero;
    }

    void render (float* l, float* r, int n) override
    {
        const float up = Follower::coef (1.5f, sr), down = Follower::coef (90, sr), forget = Follower::coef (2500, sr);
        float e = 0;
        for (int i = 0; i < n; ++i)
            e = env.tick (std::max (std::fabs (l[i]), std::fabs (r[i])), up, down, forget);
        hit.store (e, std::memory_order_relaxed);

        const float quick = 1.0f - std::exp (-(float) n / (0.003f * (float) sr));
        for (int c = 0; c < 2; ++c)
        {
            const float hz = std::clamp (val (frequency) * std::exp2 (val (chase) * e + (c == 0 ? -0.8f : 0.8f) * val (stereo)), 25.0f, 16000.0f);
            tune[c].set (Svf::coef (hz, sr), quick, n);
            centre[c].store (hz, std::memory_order_relaxed);
        }
        width.set (1.0f / val (pinch), ctl, n);
        fb.set (0.97f * std::sqrt (val (ring)), ctl, n);
        length.set (0.001f * val (gap) * (float) sr, 1.0f - std::exp (-(float) n / (0.06f * (float) sr)), n);

        // Changing the length of the chain crossfades between two taps on it.
        const int wanted = (int) val (amount);
        if (fade >= 1.0f && wanted != running)
        {
            previous = running;
            running = wanted;
            if (running > previous) clearStages (previous);
            fade = 0;
        }
        const float fadeStep = 1.0f / (0.012f * (float) sr);
        const float hp = OnePole::coef (110, sr), lp = OnePole::coef (7500, sr);

        for (int i = 0; i < n; ++i)
        {
            const float f = fb.next(), late = length.next(), k = width.next();
            float x[2] { l[i], r[i] };
            for (int c = 0; c < 2; ++c)
                if (f > 1.0e-4f)
                {
                    const float back = tail[c].lp.lp (tail[c].hp.hp (loop[c].read (late), hp), lp);
                    x[c] += f * back / std::sqrt (1.0f + 0.2f * back * back);
                }

            float a1[2], a2[2], a3[2];
            for (int c = 0; c < 2; ++c)
            {
                const float g = tune[c].next();
                a1[c] = 1.0f / (1.0f + g * (g + k));
                a2[c] = g * a1[c];
                a3[c] = g * a2[c];
            }
            const V4 c1 = V4::set (a1[0], a1[1], 0, 0), c2 = V4::set (a2[0], a2[1], 0, 0), c3 = V4::set (a3[0], a3[1], 0, 0);
            const V4 twoK = V4::set (2.0f * k), two = V4::set (2.0f);
            V4 v = V4::set (x[0], x[1], 0, 0), tapped = v;
            const bool fading = fade < 1.0f;
            const int stages = fading ? std::max (running, previous) : running;
            const int tap = fading ? std::min (running, previous) : -1;
            for (int s = 0; s < stages; ++s)
            {
                if (s == tap) tapped = v;
                const V4 v3 = v - s2[s];
                const V4 band = c1 * s1[s] + c2 * v3;
                const V4 low = s2[s] + c2 * s1[s] + c3 * v3;
                s1[s] = two * band - s1[s];
                s2[s] = two * low - s2[s];
                v = v - twoK * band;
            }
            float y[4];
            if (fading)
            {
                // v is the longer chain; which of the two we are heading for depends on direction.
                const float t = running > previous ? fade : 1.0f - fade;
                (tapped + V4::set (t) * (v - tapped)).store (y);
                fade += fadeStep;
            }
            else
                v.store (y);

            loop[0].push (y[0]);
            loop[1].push (y[1]);
            l[i] = y[0];
            r[i] = y[1];
        }
    }

    V4 s1[kStages], s2[kStages];
    Ctl tune[2], width, fb, length;
    struct Tail { OnePole hp, lp; } tail[2];
    Ring loop[2];
    RelativeEnv env;
    int running = 0, previous = 0;
    float fade = 1;
};

//==============================================================================
struct ZincCanvas : Canvas
{
    explicit ZincCanvas (Zinc& z) : Canvas (z), zinc (z)
    {
        getProperties().set ("hint", "How late each frequency arrives. Drag sideways for frequency, up and down for amount.");
        setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);
    }

    float xFor (float hz) const { return (float) getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const float w = (float) getWidth(), h = (float) getHeight(), floor = h - 30;
        g.fillAll (juce::Colour (0xffb9c0c3));

        const float k = 1.0f / plugin.val (pinch), stages = plugin.val (amount);
        constexpr int points = 300;
        float ms[2][points + 1], top = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i <= points; ++i)
            {
                // Group delay of one second-order allpass, times the number in the chain.
                const float hz = 20.0f * std::pow (1000.0f, (float) i / points), u = hz / zinc.centre[c].load();
                const float d = 1.0f - u * u;
                ms[c][i] = stages * 1000.0f / (kPi * zinc.centre[c].load()) * k * (1.0f + u * u) / (d * d + k * k * u * u);
                top = std::max (top, ms[c][i]);
            }
        // A readable ceiling that steps rather than slides.
        float ceiling = 5;
        while (ceiling < top) ceiling *= 2;
        shownCeiling += 0.2f * (ceiling - shownCeiling);

        for (int c = 1; c >= 0; --c)
        {
            juce::Path p;
            p.startNewSubPath (0, floor);
            for (int i = 0; i <= points; ++i)
                p.lineTo (w * (float) i / points, floor - (floor - 14) * std::min (1.0f, ms[c][i] / shownCeiling));
            p.lineTo (w, floor);
            p.closeSubPath();
            if (c == 0)
            {
                juce::ColourGradient metal (juce::Colour (0xfff4f7f8), 0, 0, juce::Colour (0xff8d979c), 0, floor, false);
                metal.addColour (0.45, juce::Colour (0xffdfe4e6));
                metal.addColour (0.55, juce::Colour (0xffa8b1b5));
                g.setGradientFill (metal);
                g.fillPath (p);
            }
            else
            {
                g.setColour (t.accent.withAlpha (0.55f));
                g.fillPath (p);
            }
        }
        const float x = xFor (zinc.centre[0].load());
        g.setColour (t.accent.withAlpha (0.35f + 0.65f * zinc.hit.load()));
        g.fillRect (x - 1, 0.0f, 2.0f, floor);

        g.setColour (t.ink);
        g.setFont (sans (15.0f));
        g.drawText ("Up to " + (top < 10 ? juce::String (top, 1) : juce::String (juce::roundToInt (top))) + " ms late", juce::Rectangle<float> (w - 200, 10, 178, 20), juce::Justification::centredRight);
        g.setFont (sans (14.0f));
        for (float hz : { 100.0f, 1000.0f, 10000.0f })
            g.drawText (hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", juce::Rectangle<float> (xFor (hz) - 20, floor + 6, 40, 18), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override { startAmount = plugin.val (amount); startHz = plugin.val (frequency); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        plugin.setParam ("frequency", std::clamp (startHz * std::pow (1000.0f, (float) e.getDistanceFromDragStartX() / (float) getWidth()), 30.0f, 12000.0f));
        plugin.setParam ("amount", std::clamp (startAmount - (float) e.getDistanceFromDragStartY() * 0.35f, 0.0f, (float) kStages));
    }

    Zinc& zinc;
    float shownCeiling = 40, startAmount = 0, startHz = 0;
};

std::unique_ptr<Canvas> Zinc::createCanvas() { return std::make_unique<ZincCanvas> (*this); }
} // namespace

LDSP_EXPORT (Zinc)
