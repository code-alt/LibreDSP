// Throng: a chorus whose voices fly as a flock. Each voice is a copy of the sound
// moving around your head, so detune comes from real Doppler shift and width from
// the time and level difference between two ears.
#include "editor.h"

namespace
{
using namespace ldsp;

enum { voices, detune, width, distance, tight, orbit, startle, air, keepLow, mixIndex };
constexpr int kMax = 32;
constexpr float kSound = 343.0f;   // metres per second

Info makeInfo()
{
    Info i;
    i.name = "Throng";
    i.theme = { juce::Colour (0xffd5dde0), juce::Colour (0xff1c2a33), juce::Colour (0xffc4481f) };
    i.mixLaw = MixLaw::balance;
    i.defaultMix = 0.4f;
    i.canvasHeight = 280;
    i.params = {
        knob ("voices", "Voices", 1, 32, 8, Unit::whole, "How many copies fly around the sound."),
        knob ("detune", "Detune", 0, 100, 12, Unit::cents, "Roughly how far copies drift out of tune. They fly faster to get there.", 20),
        knob ("width", "Width", 0, 1, 0.8f, Unit::percent, "How strongly each copy leans to its own side."),
        knob ("distance", "Distance", 0.5f, 15, 3, Unit::metres, "How far away the flock is. Close is a doubler, far is a slap or a crowd.", 4),
        knob ("tight", "Tightness", 0, 1, 0.45f, Unit::percent, "Tight flocks move as one voice. Loose ones smear."),
        knob ("orbit", "Orbit", 0, 1, 0, Unit::percent, "The whole flock circles your head."),
        knob ("startle", "Startle", 0, 1, 0, Unit::percent, "Hits scare the flock. It bursts apart, then regroups."),
        knob ("air", "Air", 0, 1, 0.3f, Unit::percent, "How much treble is lost on the way over."),
        knob ("keeplow", "Keep Low", 20, 600, 120, Unit::hz, "Everything below this stays solid and centred.", 140),
    };
    i.presets = {
        { "Everyday Chorus", {}, "Everyday" },
        { "Vocal Doubler", { { "voices", 2 }, { "detune", 8 }, { "width", 1 }, { "distance", 5 }, { "tight", .3f }, { "air", .35f }, { "keeplow", 180 }, { "mix", .42f } }, "Vocals" },
        { "Wide And Still", { { "voices", 6 }, { "detune", 3 }, { "width", 1 }, { "distance", 2.5f }, { "tight", .1f }, { "air", .1f }, { "keeplow", 160 }, { "mix", .45f } }, "Everyday" },
        { "Supersaw Anything", { { "voices", 20 }, { "detune", 24 }, { "width", 1 }, { "distance", 2 }, { "tight", .35f }, { "air", 0 }, { "keeplow", 190 }, { "mix", .6f } }, "Instruments" },
        { "String Section", { { "voices", 16 }, { "detune", 15 }, { "width", .95f }, { "distance", 7 }, { "tight", .3f }, { "air", .5f }, { "keeplow", 160 }, { "mix", .65f } }, "Instruments" },
        { "Snare Scatter", { { "voices", 14 }, { "detune", 10 }, { "width", 1 }, { "distance", 5 }, { "tight", .5f }, { "startle", .8f }, { "air", .3f }, { "keeplow", 180 }, { "mix", .45f } }, "Drums" },
        { "Circling Overhead", { { "voices", 5 }, { "detune", 18 }, { "width", 1 }, { "distance", 5 }, { "tight", .85f }, { "orbit", .45f }, { "air", .5f }, { "mix", .7f } }, "Strange" },
        { "Locusts", { { "voices", 32 }, { "detune", 85 }, { "width", 1 }, { "distance", 9 }, { "tight", .1f }, { "orbit", .2f }, { "startle", 1 }, { "air", .15f }, { "keeplow", 60 }, { "mix", .85f } }, "Strange" },
        { "Eighties Chorus", { { "voices", 2 }, { "detune", 28 }, { "width", 1 }, { "distance", 1 }, { "tight", 0 }, { "air", .05f }, { "keeplow", 140 }, { "mix", .5f } }, "Instruments" },
        { "Short Slap", { { "voices", 3 }, { "detune", 3 }, { "width", 1 }, { "distance", 15 }, { "tight", .75f }, { "air", .35f }, { "keeplow", 200 }, { "mix", .4f } }, "Everyday" },
        { "Clap Stack", { { "voices", 9 }, { "detune", 6 }, { "width", 1 }, { "distance", 6 }, { "tight", 0 }, { "startle", .35f }, { "air", .2f }, { "keeplow", 250 }, { "mix", .5f } }, "Drums" },
        { "Drums In A Crowd", { { "voices", 28 }, { "detune", 5 }, { "width", 1 }, { "distance", 11 }, { "tight", 0 }, { "air", .5f }, { "keeplow", 200 }, { "mix", .4f } }, "Drums" },
        { "Wide Bass, Solid Low", { { "voices", 6 }, { "detune", 11 }, { "width", 1 }, { "distance", 1.5f }, { "tight", .2f }, { "air", .15f }, { "keeplow", 230 }, { "mix", .5f } }, "Bass" },
        { "Reese Maker", { { "voices", 3 }, { "detune", 28 }, { "width", .7f }, { "distance", 1 }, { "tight", .1f }, { "air", 0 }, { "keeplow", 90 }, { "mix", .5f } }, "Bass" },
        { "Thick Lead Vocal", { { "voices", 4 }, { "detune", 10 }, { "width", 1 }, { "distance", 3.5f }, { "tight", .15f }, { "air", .3f }, { "keeplow", 200 }, { "mix", .42f } }, "Vocals" },
        { "Backing Choir", { { "voices", 26 }, { "detune", 15 }, { "width", 1 }, { "distance", 8 }, { "tight", .15f }, { "air", .5f }, { "keeplow", 200 }, { "mix", .62f } }, "Vocals" },
        { "Twelve String", { { "voices", 3 }, { "detune", 9 }, { "width", 1 }, { "distance", .8f }, { "tight", .1f }, { "air", 0 }, { "keeplow", 160 }, { "mix", .5f } }, "Instruments" },
        { "Hyper Lead", { { "voices", 14 }, { "detune", 36 }, { "width", 1 }, { "distance", 1.2f }, { "tight", .2f }, { "air", 0 }, { "keeplow", 200 }, { "mix", .68f } }, "Instruments" },
        { "Dream Detune", { { "voices", 12 }, { "detune", 42 }, { "width", 1 }, { "distance", 4 }, { "tight", .6f }, { "air", .65f }, { "keeplow", 150 }, { "mix", .62f } }, "Instruments" },
        { "Slow Rotation", { { "voices", 3 }, { "detune", 7 }, { "width", 1 }, { "distance", 3 }, { "tight", .9f }, { "orbit", .3f }, { "air", .6f }, { "mix", .8f } }, "Strange" },
        { "Gulls", { { "voices", 9 }, { "detune", 65 }, { "width", 1 }, { "distance", 6 }, { "tight", .75f }, { "orbit", .3f }, { "startle", .5f }, { "air", .3f }, { "mix", .78f } }, "Strange" },
        { "Everyone Runs", { { "voices", 26 }, { "detune", 22 }, { "width", 1 }, { "distance", 13 }, { "tight", .2f }, { "startle", 1 }, { "air", .4f }, { "keeplow", 100 }, { "mix", .9f } }, "Strange" },
    };
    return i;
}

struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+ (Vec a, Vec b)   { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec operator- (Vec a, Vec b)   { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec operator* (Vec a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float length (Vec a)           { return std::sqrt (a.x * a.x + a.y * a.y + a.z * a.z); }

class Throng : public Plugin
{
public:
    Throng() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    struct Seen { std::atomic<float> x { 0 }, y { 0 }, z { 0 }, vx { 0 }, vz { 0 }; } seen[kMax];
    std::atomic<int> seenCount { 0 };

private:
    void prepareDsp() override
    {
        for (auto& r : ring) r.prepare ((int) (0.12 * sr) + 64);
        simEvery = (int) (0.005 * sr);
    }

    void resetDsp() override
    {
        for (auto& r : ring) r.clear();
        for (auto& s : split) s.reset();
        lowGain.reset();
        rng.s = 0x51ab37c1u;
        angle = 0;
        fear = 0;
        fast = slow = 0;
        placed = false;
        untilSim = 0;
    }

    Vec randomDirection()
    {
        const Vec v { rng.bi(), rng.bi(), rng.bi() };
        return v * (1.0f / (length (v) + 0.05f));
    }

    void simulate (int count, float dt)
    {
        const float d = val (distance), speed = std::max (0.02f, val (detune) * 0.198f * 0.95f);
        const float spread = lerp (1.1f, 0.12f, val (tight)) * d * 0.7f + 0.05f;
        const float turn = speed * speed / spread;   // the acceleration that keeps a circle of that size
        angle += dt * kTau * 0.35f * val (orbit) * val (orbit);
        if (angle > kTau) angle -= kTau;
        const Vec home { d * std::sin (angle), d * std::cos (angle), 0.15f * d };

        if (! placed)
        {
            for (int i = 0; i < kMax; ++i)
            {
                pos[i] = home + randomDirection() * (spread * (0.4f + 0.6f * rng.uni()));
                vel[i] = randomDirection() * speed;
                wander[i] = {};
            }
        }

        Vec drift;
        for (int i = 0; i < count; ++i) drift = drift + vel[i];
        drift = drift * (1.0f / (float) count);

        for (int i = 0; i < count; ++i)
        {
            const Vec out = pos[i] - home;
            const float r = length (out);
            Vec a = out * (-turn / spread * (0.6f + std::min (4.0f, r / spread)));
            for (int j = 0; j < count; ++j)
            {
                const Vec gap = pos[i] - pos[j];
                const float g2 = gap.x * gap.x + gap.y * gap.y + gap.z * gap.z;
                a = a + gap * (0.35f * turn * spread / (g2 * (float) count * 0.5f + 0.1f * spread * spread));
            }
            a = a + (drift - vel[i]) * (0.4f * val (tight) * speed / spread);
            wander[i] = wander[i] * 0.97f + randomDirection() * 0.3f;
            a = a + wander[i] * turn;

            vel[i] = vel[i] + a * dt;
            const float v = length (vel[i]);
            const float limit = speed * (1.0f + 6.0f * fear);
            vel[i] = vel[i] * (1.0f + std::clamp ((limit / (v + 1.0e-4f) - 1.0f) * dt * 6.0f, -0.5f, 0.5f));
            pos[i] = pos[i] + vel[i] * dt;

            seen[i].x = pos[i].x / d; seen[i].y = pos[i].y / d; seen[i].z = pos[i].z / d;
            seen[i].vx = vel[i].x; seen[i].vz = vel[i].z;
        }
        fear *= std::exp (-dt / 0.25f);
        seenCount = count;

        const float wide = val (width), dull = val (air);
        // The flock is mostly ahead of you, so past 80% each voice is also pushed out to its own side.
        const float push = 1.0f + 15.0f * std::max (0.0f, wide - 0.8f);
        // Voices close together add up in step, spread out they add up like a crowd.
        const float n = (float) count, norm = 1.05f / lerp (std::sqrt (n), n, std::exp (-spread / 0.45f));
        for (int i = 0; i < kMax; ++i)
            for (int e = 0; e < 2; ++e)
            {
                const Vec ear { (e == 0 ? -0.09f : 0.09f) * wide, 0, 0 };
                const Vec to = pos[i] - ear;
                const float m = length (to) + 0.02f;
                const float ahead = push * (e == 0 ? -to.x : to.x) / m;
                const float facing = push > 1.0f ? ahead / std::sqrt (1.0f + (1.0f - 1.0f / (push * push)) * ahead * ahead) : ahead;
                Tap& t = tap[i][e];
                const float delay = std::min ((float) (m / kSound * sr) + 2.0f, 0.115f * (float) sr);
                const float gain = i < count ? norm * std::clamp (1.4f * d / (m + 0.4f * d), 0.2f, 1.6f) * (1.0f + 0.85f * wide * facing) : 0.0f;
                const float hz = 19000.0f * std::pow (0.12f, dull * (0.55f + 0.03f * m - 0.45f * wide * facing));
                t.damp = OnePole::coef (std::min (hz, 0.45f * (float) sr), sr);
                if (! placed) { t.delay = delay; t.gain = 0; }
                t.delayStep = (delay - t.delay) / (float) simEvery;
                t.gainStep = (gain - t.gain) / (float) simEvery;
            }
        placed = true;
    }

    void render (float* l, float* r, int n) override
    {
        const int count = (int) val (voices);

        // A hit is the fast envelope jumping clear of the slow one.
        const float upF = Follower::coef (1, sr), downF = Follower::coef (40, sr), upS = Follower::coef (60, sr), downS = Follower::coef (250, sr);
        for (int i = 0; i < n; ++i)
        {
            const float a = std::fabs (l[i]) + std::fabs (r[i]);
            fast += (a > fast ? upF : downF) * (a - fast);
            slow += (a > slow ? upS : downS) * (a - slow);
        }
        const float scare = val (startle);
        if (scare > 0 && fear < 0.15f && fast > 2.2f * slow + 0.004f)
        {
            fear = scare;
            for (int i = 0; i < count; ++i)
                vel[i] = vel[i] + randomDirection() * (scare * (4.0f + 14.0f * rng.uni()));
        }

        if (untilSim <= 0)
        {
            simulate (count, (float) (simEvery / sr));
            untilSim += simEvery;
        }
        untilSim -= n;

        const float g = Svf::coef (val (keepLow), sr);
        float low[2][kChunk];
        float* io[2] { l, r };
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                // Q of one half: low minus high is flat, so the lows can be set aside and added back.
                split[c].tick (io[c][i], g, 2.0f);
                low[c][i] = split[c].lp;
                flown[c][i] = -split[c].hp;
            }

        // One lone voice should carry both channels.
        if (count == 1)
            for (int i = 0; i < n; ++i)
                flown[0][i] = 0.5f * (flown[0][i] + flown[1][i]);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                ring[c].push (flown[c][i]);

        float sum[2][kChunk] {};
        // Two voices at a time, two ears each, fill one set of four lanes.
        for (int v = 0; v < kMax; v += 2)
        {
            Tap* t[4] { &tap[v][0], &tap[v][1], &tap[v + 1][0], &tap[v + 1][1] };
            if (v >= count && t[0]->gain + t[1]->gain + t[2]->gain + t[3]->gain < 1.0e-5f)
                continue;
            auto gather = [&t] (float Tap::* field) { return V4::set (t[0]->*field, t[1]->*field, t[2]->*field, t[3]->*field); };
            V4 delay = gather (&Tap::delay), gain = gather (&Tap::gain), z = gather (&Tap::z);
            const V4 delayStep = gather (&Tap::delayStep), gainStep = gather (&Tap::gainStep), damp = gather (&Tap::damp);
            const V4 half = V4::set (0.5f), one5 = V4::set (1.5f), two = V4::set (2.0f), two5 = V4::set (2.5f);
            for (int i = 0; i < n; ++i)
            {
                float at[4], f[4], y[4][4], out[4];
                delay.store (at);
                for (int k = 0; k < 4; ++k)
                {
                    const Ring& source = ring[k >> 1];
                    const int whole = (int) at[k], back = whole + n - 1 - i;
                    f[k] = at[k] - (float) whole;
                    for (int j = 0; j < 4; ++j) y[j][k] = source.at (back - 1 + j);
                }
                const V4 ym = V4::load (y[0]), y0 = V4::load (y[1]), y1 = V4::load (y[2]), y2 = V4::load (y[3]), fr = V4::load (f);
                const V4 c1 = half * (y1 - ym), c2 = ym - two5 * y0 + two * y1 - half * y2, c3 = half * (y2 - ym) + one5 * (y0 - y1);
                z = z + damp * (((c3 * fr + c2) * fr + c1) * fr + y0 - z);
                (z * gain).store (out);
                sum[0][i] += out[0] + out[2];
                sum[1][i] += out[1] + out[3];
                delay = delay + delayStep;
                gain = gain + gainStep;
            }
            float d[4], level[4], s[4];
            delay.store (d);
            gain.store (level);
            z.store (s);
            for (int k = 0; k < 4; ++k) { t[k]->delay = d[k]; t[k]->gain = std::max (0.0f, level[k]); t[k]->z = s[k]; }
        }

        // The original already carries the lows until Mix passes halfway; only fill in what it drops.
        lowGain.set (std::max (0.0f, 2.0f * val (mixIndex) - 1.0f), ctl, n);
        for (int i = 0; i < n; ++i)
        {
            const float k = lowGain.next();
            l[i] = low[0][i] * k + sum[0][i];
            r[i] = low[1][i] * k + sum[1][i];
        }
    }

    struct Tap { float delay = 0, delayStep = 0, gain = 0, gainStep = 0, damp = 1, z = 0; } tap[kMax][2];
    Vec pos[kMax], vel[kMax], wander[kMax];
    Ring ring[2];
    Svf split[2];
    Ctl lowGain;
    Rng rng;
    float flown[2][kChunk] {};
    float angle = 0, fear = 0, fast = 0, slow = 0;
    int simEvery = 240, untilSim = 0;
    bool placed = false;
};

//==============================================================================
struct ThrongCanvas : Canvas
{
    explicit ThrongCanvas (Throng& t) : Canvas (t), throng (t)
    {
        getProperties().set ("hint", "Each bird is one voice. You are standing at the bottom, looking out.");
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const float w = (float) getWidth(), h = (float) getHeight();
        juce::ColourGradient sky (t.ground, 0, 0, juce::Colour (0xfff1d9c4), 0, h, false);
        g.setGradientFill (sky);
        g.fillAll();

        const float near = lerp (1.25f, 0.55f, plugin.val (distance) / 15.0f);
        for (int i = 0; i < throng.seenCount.load(); ++i)
        {
            const auto& s = throng.seen[i];
            const float depth = std::max (0.25f, 1.0f + 0.5f * s.y);   // behind you or far ahead
            const float px = w * 0.5f + s.x * w * 0.30f, py = h * 0.52f - (s.z - 0.15f) * h * 0.42f;
            const float size = near * 24.0f / depth;
            const float lean = std::clamp (s.vx.load() * 0.06f, -0.5f, 0.5f);
            const float flap = 0.35f + 0.35f * std::sin ((float) frame * 0.45f + (float) i * 1.7f);

            juce::Path bird;
            bird.startNewSubPath (-size, -size * flap);
            bird.quadraticTo (-size * 0.4f, -size * (flap * 0.9f + 0.12f), 0, 0);
            bird.quadraticTo (size * 0.4f, -size * (flap * 0.9f + 0.12f), size, -size * flap);
            g.setColour (t.ink.withAlpha (std::clamp (1.15f - 0.3f * depth, 0.35f, 1.0f)));
            g.strokePath (bird, juce::PathStrokeType (std::max (1.2f, size * 0.17f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                          juce::AffineTransform::rotation (lean).translated (px, py));
        }
        ++frame;
    }

    Throng& throng;
    int frame = 0;
};

std::unique_ptr<Canvas> Throng::createCanvas() { return std::make_unique<ThrongCanvas> (*this); }
} // namespace

LDSP_EXPORT (Throng)
