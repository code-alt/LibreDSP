// Prowl: a bass player that hears the song. It shares its ears with Racket. plan()
// writes rhythm and roles (root, fifth, a step towards the next chord); which note a
// role means is settled at the last moment, so a surprise chord change is followed.
#include "player.h"

namespace
{
using namespace ldsp;

enum { wander, busy, lockIn, length, glide, swing, loose, bite, sound, octave, keyChoice, notesIn, firstShared };
enum { finger, sub, boom, reese, rubber, fuzz, notesOnly };
enum { fromBelow = 1, fromAbove = 2, stepBelow = 3, degree = 40 };   // degree + n: n scale steps above the chord's root

Info makeInfo()
{
    Info i;
    i.name = "Prowl";
    i.theme = { juce::Colour (0xff1f3d36), juce::Colour (0xffe9efd9), juce::Colour (0xffd7f205) };
    i.mixLaw = MixLaw::balance;
    i.defaultMix = 0.5f;
    i.tailSeconds = 2;
    i.sidechain = true;
    i.notesIn = i.notesOut = true;
    i.canvasHeight = 322;
    i.params = {
        knob ("wander", "Wander", 0, 1, 0.25f, Unit::percent, "Root notes at zero. Then fifths, octaves and steps into the next chord, then lines with a mind of their own."),
        knob ("busy", "Busy", 0, 1, 0.45f, Unit::percent, "How many notes it plays."),
        knob ("lockin", "Lock In", 0, 1, 0.6f, Unit::percent, "How closely it plays with the kick and the low end of what it hears."),
        knob ("length", "Length", 0, 1, 0.6f, Unit::percent, "Short and tight, or held until the next note."),
        knob ("glide", "Glide", 0, 1, 0.12f, Unit::percent, "How often it slides between notes, and how slowly."),
        knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Pushes every other sixteenth late, on top of what the style does already."),
        knob ("loose", "Loose", 0, 1, 0.25f, Unit::percent, "A sequencer at zero, a person in the middle."),
        knob ("bite", "Bite", 0, 1, 0.4f, Unit::percent, "Dark and round, or bright and driven."),
        offPanel (choice ("sound", "Sound", { "Sound: Finger", "Sound: Sub", "Sound: Boom", "Sound: Reese", "Sound: Rubber", "Sound: Fuzz", "Notes only" }, 0, "The built-in sounds. Notes go out either way, so you can play any bass with them.")),
        offPanel (noDice (choice ("octave", "Octave", { "Low", "Middle", "High" }, 0, "How low the bass sits."))),
        offPanel (noDice (choice ("key", "Key", keyChoices(), 0, "Listen works it out from the song. Pick one if it gets it wrong."))),
        offPanel (sticky (choice ("notes", "Notes In", { "In: Chords", "In: Kick" }, 0, "What notes sent to Prowl mean: chords to follow, or a kick drum to play with."))),
    };
    for (auto& p : playerParams()) i.params.push_back (p);
    auto s = [] (int style) { return (float) (style + 1); };
    i.presets = {
        { "Song Bass", {}, "Everyday" },
        { "Just The Roots", { { "wander", 0 }, { "busy", .15f }, { "lockin", .4f }, { "length", .85f }, { "glide", 0 }, { "loose", .1f } }, "Everyday" },
        { "Glued To The Kick", { { "wander", .1f }, { "busy", .5f }, { "lockin", 1 }, { "length", .45f }, { "glide", .05f }, { "loose", .1f } }, "Everyday" },
        { "Clean Sub", { { "sound", sub }, { "wander", .05f }, { "busy", .25f }, { "length", .9f }, { "bite", .15f }, { "loose", .05f } }, "Everyday" },
        { "Radio Pop", { { "style", s (pop) }, { "sound", rubber }, { "wander", .2f }, { "busy", .5f }, { "bite", .3f }, { "length", .5f }, { "loose", .05f } }, "Styles" },
        { "Eighths All Night", { { "style", s (rock) }, { "sound", fuzz }, { "wander", .15f }, { "busy", .6f }, { "length", .55f }, { "bite", .4f }, { "loose", .3f } }, "Styles" },
        { "Pocket", { { "style", s (rnb) }, { "wander", .5f }, { "busy", .45f }, { "glide", .3f }, { "loose", .5f }, { "bite", .3f } }, "Styles" },
        { "Dusty Loop", { { "style", s (boomBap) }, { "wander", .35f }, { "busy", .4f }, { "bite", .12f }, { "loose", .45f }, { "length", .7f } }, "Styles" },
        { "Sliding Boom", { { "style", s (trap) }, { "sound", boom }, { "wander", .3f }, { "busy", .4f }, { "glide", .65f }, { "length", 1 }, { "bite", .45f }, { "loose", .03f } }, "Styles" },
        { "Off The Beat", { { "style", s (house) }, { "sound", rubber }, { "wander", .25f }, { "busy", .5f }, { "length", .35f }, { "bite", .45f }, { "loose", .03f } }, "Styles" },
        { "Rolling Reese", { { "style", s (breaks) }, { "sound", reese }, { "wander", .3f }, { "busy", .5f }, { "glide", .3f }, { "length", .95f }, { "bite", .5f } }, "Styles" },
        { "Slap Happy", { { "style", s (funk) }, { "wander", .55f }, { "busy", .75f }, { "length", .25f }, { "bite", .75f }, { "loose", .3f } }, "Styles" },
        { "One Long Drone", { { "style", s (postRock) }, { "sound", reese }, { "wander", 0 }, { "busy", 0 }, { "length", 1 }, { "bite", .3f }, { "glide", .5f } }, "Styles" },
        { "Walks Off", { { "wander", .85f }, { "busy", .65f }, { "lockin", .3f }, { "loose", .4f } }, "Strange" },
        { "Mind Of Its Own", { { "sound", rubber }, { "wander", 1 }, { "busy", .8f }, { "glide", .5f }, { "bite", .7f }, { "length", .5f } }, "Strange" },
        { "Something Under The Floor", { { "sound", fuzz }, { "wander", .4f }, { "busy", .2f }, { "glide", .9f }, { "length", 1 }, { "bite", .8f } }, "Strange" },
    };
    return i;
}

// R: hold to the next note. r: short. o: octave. 5: fifth. a: step towards what comes next.
struct Line { const char* bar[3][2]; float swing, late; };
const Line lines[kStyles] {
    /* pop */      { { { "R-------R-------", "R---------------" }, { "R-----r-R-----r-", "R--r--r-R--r--r-" }, { "r-r-r-r-r-r-r-r-", "R--r--r-R-r-o-r-" } }, 0, 0 },
    /* rock */     { { { "R-------R-------", "R-----------r-r-" }, { "r-r-r-r-r-r-r-r-", "R---r-r-R---r-r-" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-r-r-5-a-" } }, 0, 0 },
    /* postRock */ { { { "R---------------", "R---------------" }, { "R-------R-------", "R-----5-R-------" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-o-o-r-r-" } }, 0, 0 },
    /* rnb */      { { { "R---------r-----", "R---------------" }, { "R--r------5r--a-", "R------rR-----5-" }, { "R--r--o---r5--a-", "R--5--r-R--o--a-" } }, 0.38f, 0.08f },
    /* boomBap */  { { { "R---------r-----", "R---------------" }, { "R------r--R-----", "R--r----5-R---a-" }, { "R--r-o--R-r---5-", "R------r-rR---a-" } }, 0.5f, 0.06f },
    /* trap */     { { { "R---------------", "R---------------" }, { "R-----r---------", "R---------R-----" }, { "R--r--r---R---o-", "R-----R---r-R---" } }, 0, 0 },
    /* house */    { { { "R-------R-------", "--R---R---R---R-" }, { "--r---r---r---r-", "r--r--r-r--r--r-" }, { "--r-r-o---r-r-o-", "r-ro--r-r-ro--r-" } }, 0.1f, 0 },
    /* breaks */   { { { "R---------------", "R---------R-----" }, { "R-------r--R----", "R---------R---5-" }, { "R--r--R---r--R--", "R-----r---R--r5-" } }, 0.06f, 0 },
    /* funk */     { { { "R-------r-----a-", "R---------r-----" }, { "r--r--o-r---5-a-", "r-----rr--r-o---" }, { "r-rro-r-r-5ro-a-", "r--ro--rr-r-5-oa" } }, 0.15f, 0 },
    /* slowBurn */ { { { "R---------------", "R---------------" }, { "R---------5-----", "R-------R-----a-" }, { "R---5---o---5-a-", "R-----r-R---5-a-" } }, 0.15f, 0.05f },
};

//==============================================================================
class BassVoice
{
public:
    void prepare (double rate) { sr = rate; string.prepare ((int) (sr / 25)); reset(); }
    void reset()
    {
        string.clear();
        env = pluck = amp = 0; held = false; p1 = p2 = p3 = 0;
        for (auto& f : filter) f.reset();
        lp1 = lp2 = {}; dc = {};
        for (auto& s : sat) s.reset();
        note = target = 40;
    }

    void start (int midi, float velocity, bool slide, float slideMs, int kind)
    {
        target = (float) midi;
        const bool legato = slide && amp > 0.02f;
        if (! legato) note = target;
        step = legato ? 1.0f - std::exp (-1000.0f / (slideMs * 0.35f * (float) sr)) : 1.0f;
        vel = velocity;
        held = true;
        if (! legato || kind == finger)
        {
            pluck = 1;
            if (kind == finger) burst = (int) (sr / hz());
            if (! legato) { env = 1; if (kind == sub || kind == boom) p1 = 0; }
        }
        drop = legato ? 0.0f : 1.0f;
    }
    void stop() { held = false; }

    void add (float* out, int n, int kind, float bite)
    {
        const float up = 1.0f - std::exp (-1.0f / (0.0025f * (float) sr)), down = 1.0f - std::exp (-1.0f / ((kind == boom ? 0.09f : 0.028f) * (float) sr));
        const float pluckFall = std::exp (-1.0f / ((kind == rubber ? 0.11f : 0.16f) * (float) sr));
        const float fade = std::exp (-1.0f / ((kind == boom ? 1.1f : kind == rubber ? 1.6f : 6.0f) * (float) sr)), dropFall = std::exp (-1.0f / (0.018f * (float) sr));
        const float drive = kind == fuzz ? 3.0f + 14.0f * bite : kind == boom ? 1.0f + 3.5f * bite : 1.0f + 1.6f * bite;
        for (int i = 0; i < n; ++i)
        {
            note += step * (target - note);
            const float f = hz(), inc = f / (float) sr;
            amp += (held ? up : down) * ((held ? 1.0f : 0.0f) - amp);
            pluck *= pluckFall;
            env *= fade;
            drop *= dropFall;
            float x = 0;
            switch (kind)
            {
                case finger:
                {
                    // A plucked string: a burst of noise going round a delay one cycle long.
                    float in = 0;
                    if (burst > 0) { --burst; in = lp1.lp (rng.bi(), OnePole::coef (500 + 4200 * bite * vel + 900 * vel, sr)) * vel * 2.2f; }
                    const float a = OnePole::coef (1400 + 5000 * bite, sr), late = (1 - a) / a;   // how long the damping filter takes at low pitch
                    const float back = lp2.lp (string.read (std::max (2.0f, (float) sr / f - 1.0f - late)), a);
                    string.push (in + back * (held ? std::exp (-1.0f / (f * 1.9f)) : std::exp (-1.0f / (f * 0.05f))));
                    x = 1.5f * back + 0.30f * vel * amp * env * std::sin (kTau * advance (p1, inc));
                    break;
                }
                case sub:
                    x = std::sin (kTau * advance (p1, inc)) * amp;
                    x += bite * 0.35f * std::sin (2 * kTau * p1) * amp;
                    x *= 0.9f;
                    break;
                case boom:
                    x = std::sin (kTau * advance (p1, inc * (1 + 2.2f * drop))) * amp * (0.15f + 0.85f * env) * 1.05f + 0.12f * drop * rng.bi();
                    break;
                case reese:
                {
                    const float saw = blepSaw (p1, inc * 1.0045f) + blepSaw (p2, inc * 0.9957f) + 0.7f * blepSaw (p3, inc * 0.5f);
                    const float g = Svf::coef (140 + 2600 * bite * bite + 300 * vel, sr);
                    filter[0].tick (saw * 0.42f, g, 1.1f);
                    x = filter[0].lp * amp;
                    break;
                }
                case rubber:
                {
                    const float saw = blepSaw (p1, inc), other = blepSaw (p2, inc);
                    if (std::fabs (p2 - p1) < 0.2f || std::fabs (p2 - p1) > 0.8f) { p2 = p1 + 0.46f; p2 -= std::floor (p2); }
                    const float g = Svf::coef (f * (1.6f + 4 * bite) + (400 + 5200 * bite) * pluck * pluck * vel, sr);
                    filter[0].tick ((saw - other) * 0.55f, g, 0.75f - 0.45f * bite);
                    x = filter[0].lp * amp * (0.55f + 0.45f * env);
                    break;
                }
                case fuzz:
                {
                    const float saw = blepSaw (p1, inc) * 0.5f + 0.5f * std::sin (kTau * p1);
                    x = saw * amp * (0.4f + 0.6f * env);
                    break;
                }
            }
            x *= kind == finger ? 1.0f : 0.55f + 0.45f * vel;
            x = sat[0].tick (x * drive) / std::pow (drive, 0.62f);
            if (kind == fuzz) { filter[1].tick (x, Svf::coef (900 + 4200 * bite, sr), 1.2f); x = filter[1].lp * 1.1f; }
            out[i] += dc.hp (x, OnePole::coef (18, sr)) * 0.62f;
        }
    }

    float level() const { return amp; }

private:
    float hz() const { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
    static float advance (float& p, float inc) { p += inc; p -= std::floor (p); return p; }
    static float blepSaw (float& p, float inc)
    {
        advance (p, inc);
        float y = 2 * p - 1;
        if (p < inc) { const float t = p / inc; y -= t + t - t * t - 1; }
        else if (p > 1 - inc) { const float t = (p - 1) / inc; y -= t * t + t + t + 1; }
        return y;
    }

    double sr = 48000;
    Ring string;
    Svf filter[2];
    OnePole lp1, lp2, dc;
    Sat sat[1];
    Rng rng;
    float note = 40, target = 40, step = 1, vel = 0, env = 0, pluck = 0, amp = 0, drop = 0, p1 = 0, p2 = 0, p3 = 0;
    int burst = 0;
    bool held = false;
};

//==============================================================================
class Prowl : public Player
{
public:
    Prowl() : Player (makeInfo(), firstShared) {}
    std::unique_ptr<Canvas> createCanvas() override;

    Key keyFor (const Moment& m) const
    {
        const int k = (int) val (keyChoice) - 1;
        return k < 0 ? m.key : Key { k % 12, k >= 12, 1 };
    }

    static Chord chordAt (const Moment& m, float at) { return m.chords[at < (float) m.slots * 0.5f - 0.5f ? 0 : 1]; }

    static int stepsUp (int steps, Chord c, Key key)
    {
        // Scale steps above a root, using the chord's own notes where it has them.
        const auto& notes = chordNotes (c.quality);
        const int octaves = (int) std::floor ((float) steps / 7.0f), within = steps - 7 * octaves;
        int semis = 0;
        if (within % 2 == 0 && within / 2 < (int) notes.size()) semis = notes[(size_t) (within / 2)];
        else
        {
            static constexpr int major[7] { 0, 2, 4, 5, 7, 9, 11 }, minorish[7] { 0, 2, 3, 5, 7, 8, 10 };
            const bool dark = c.quality == Quality::minor || c.quality == minor7 || c.quality == diminished;
            semis = (dark ? minorish : major)[within];
            // Bend it to the key if the neighbour fits better.
            if (key.sure > 0.1f && ! inKey (c.root + semis, key))
                for (int d : { -1, 1 }) if (inKey (c.root + semis + d, key)) { semis += d; break; }
        }
        return semis + 12 * octaves;
    }

    int noteFor (const Hit& h, Chord now, Chord next, Key key) const
    {
        const int low = 28 + 12 * (int) val (octave);
        if (now.root < 0) now = { key.root, key.minor ? Quality::minor : Quality::major };
        if (next.root < 0) next = now;
        auto place = [&] (int root) { return low + ((root - low) % 12 + 12) % 12; };
        int n;
        if (h.what >= 20) n = place (now.root) + stepsUp (h.what - degree, now, key);
        else
        {
            n = place (next.root);
            if (h.what == fromBelow) n -= 1;
            else if (h.what == fromAbove) n += 1;
            else for (int d = 1; d <= 2; ++d) if (inKey (n - d, key)) { n -= d; break; }
        }
        n += 12 * h.octave;
        while (n < low - 4) n += 12;
        while (n > low + 26) n -= 12;
        return n;
    }

    int midiNote (const Hit& h, const Moment& m) const override
    {
        const auto now = chordAt (m, h.at);
        return noteFor (h, now, h.at < (float) m.slots * 0.5f - 0.5f && ! (m.chords[1] == now) ? m.chords[1] : m.next, keyFor (m));
    }

    void plan (const Moment& m, std::vector<Hit>& out) const override
    {
        const auto& line = lines[m.style];
        const float roam = val (wander), dense = val (busy), follow = val (lockIn), human = val (loose), hold = val (length);
        const float e = m.energy;
        const int tier = e < 0.34f ? 0 : e < 0.72f ? 1 : 2, slots = m.slots;
        const uint32_t part = seed (m.letter * 41 + m.style * 997 + 23), here = seed (m.bar * 617 + 9);
        auto kept = [&] (int k) { return hash01 (part + (uint32_t) k * 2654435761u); };
        auto once = [&] (int k) { return hash01 (here + (uint32_t) k * 2654435761u); };
        const int phrase = ((m.inSection % 4) + 4) % 4, pair = phrase % 2;

        char role[kSlots];
        const char* pattern = line.bar[std::min (tier, dense < 0.12f ? 0 : 2)][kept (1) < 0.5f ? 0 : 1];
        for (int s = 0; s < slots; ++s)
        {
            role[s] = slots % 16 == 0 || slots > 12 ? pattern[s % 16] : s == 0 ? 'R' : (m.beat == 6 ? s == 6 || (s == 10 && tier > 0) : s == 8 && tier > 0) ? 'r' : '-';
        }
        const bool moves = ! (m.chords[0] == m.chords[1]);
        if (moves) role[slots / 2] = 'R';
        if (role[0] == '-' && m.style != house) role[0] = 'R';

        // Play where the kick plays.
        if (tier > 0 || follow > 0.8f)
        {
            float push[kSlots];
            for (int s = 0; s < slots; ++s) push[s] = std::max (m.music.lowHit[s], 0.55f * m.music.hit[s]);
            for (int s = 1; s < slots; ++s)
                if (role[s] != '-' && ! (moves && s == slots / 2) && push[s] < 0.12f && kept (20 + s) < 0.85f * follow) role[s] = '-';
            for (int add = (int) std::lround (follow * (1.5f + 5 * dense)); --add >= 0;)
            {
                int best = -1;
                float top = 0.3f;
                for (int s = 1; s < slots; ++s)
                    if (const float worth = push[s] * (s % 2 == 0 ? 1.0f : 0.8f); role[s] == '-' && worth > top) { top = worth; best = s; }
                if (best < 0) break;
                role[best] = 'r';
            }
        }
        for (int s = 1; s < slots; ++s)
        {
            if (role[s] != '-' && role[s] != 'R' && kept (60 + s) > 0.3f + 2.2f * dense) role[s] = '-';
            if (dense > 0.6f && tier > 0 && role[s] == '-' && kept (60 + s + 40 * pair) < (dense - 0.6f) * (s % 2 == 0 ? 1.7f : 0.7f)) role[s] = 'r';
        }

        int count = 0, places[kSlots];
        for (int s = 0; s < slots; ++s) if (role[s] != '-') places[count++] = s;
        int step = 0;
        for (int i = 0; i < count; ++i)
        {
            const int s = places[i], until = i + 1 < count ? places[i + 1] : slots;
            const float gap = (float) (until - s);
            Hit h;
            h.at = (float) s;
            const bool lands = s == 0 || (moves && s == slots / 2), leads = i + 1 == count || (moves && until == slots / 2);
            h.what = degree;
            if (role[s] == 'o') h.what = degree + 7;
            if (role[s] == '5') h.what = degree + 4;
            if (role[s] == 'a') h.what = stepBelow;
            if (roam < 0.02f) h.what = degree;
            else if (! lands)
            {
                const float w = kept (100 + s + 40 * pair);
                if (leads && gap <= 6 && kept (180 + phrase) < 0.25f + roam)
                    h.what = roam > 0.45f && w < 0.4f ? fromBelow : roam > 0.6f && w < 0.6f ? fromAbove : stepBelow;
                else if (roam > 0.7f && kept (184) < (roam - 0.55f) * 2.2f)
                {
                    // Walk: small steps, turning round before it gets lost.
                    step += (once (120 + s) < 0.75f ? 1 : 2) * (step > 5 ? -1 : step < -3 ? 1 : once (140 + s) < 0.6f ? 1 : -1);
                    h.what = degree + step;
                }
                else if (w < roam * 0.8f)
                {
                    static constexpr int choices[8] { 4, 7, 4, 2, 7, 6, -3, 1 };   // the safest first
                    h.what = degree + choices[(int) (kept (160 + s + 40 * pair) * (1.5f + 6.4f * roam))];
                }
            }
            if (lands) step = 0;
            const bool sustained = role[s] == 'R' || (hold > 0.8f && gap <= 4);
            h.length = sustained ? std::max (0.4f, gap * lerp (0.35f, 1.0f, std::min (1.0f, hold * 1.15f))) : std::min (gap, lerp (0.35f, 2.2f, hold));
            const float slidy = val (glide);
            h.slide = slidy > 0.01f && i > 0 && kept (200 + s + 40 * pair) < slidy * (h.what == degree && role[s] == 'R' ? 0.6f : 1.1f) ? 1 : 0;
            if (h.slide != 0 && ! out.empty()) out.back().length = std::max (out.back().length, h.at - out.back().at + 0.12f);   // overlap, so the next instrument slides too
            h.velocity = (lands ? 0.92f : s % m.beat == 0 ? 0.8f : 0.7f) * (0.75f + 0.25f * e);
            if (h.what >= 20 && h.what != degree && role[s] == 'r') h.velocity *= 0.95f;
            out.push_back (h);
        }
        // A last-moment note into the next bar can slide as well.
        const float swung = 0.34f * std::min (1.0f, line.swing + val (swing));
        for (size_t i = 0; i < out.size(); ++i)
        {
            auto& h = out[i];
            const uint32_t who = here + (uint32_t) i * 40503u + 91u;
            if ((int) h.at % 2 == 1) h.at += swung;
            h.at += line.late * (0.3f + 1.4f * human) + human * human * 0.2f * (hash01 (who) + hash01 (who + 1) - 1);
            h.at = std::clamp (h.at, -0.3f, (float) slots - 0.05f);
            h.velocity = std::clamp (h.velocity * (1 + human * 0.3f * (hash01 (who + 2) - 0.5f)), 0.1f, 1.0f);
        }
    }

    std::atomic<int> sounding { -1 };
    std::atomic<int> heardRoot { -1 }, heardQuality { 0 };

private:
    void prepareDsp() override { prepareListening(); voice.prepare (sr); }
    void resetDsp() override
    {
        resetListening();
        voice.reset();
        current = -1; previous = -1; left = 0; corrected = {}; correctedHalf = -1; sinceKick = 1 << 30; pendingKick = -1; halfFor = 0; agree = 0;
        sounding = -1;
    }

    void noteEvent (const juce::MidiMessage& msg, int offset) override
    {
        if (msg.isAllNotesOff() || msg.isAllSoundOff()) { std::fill_n (down, 128, false); return; }
        if (! msg.isNoteOnOrOff()) return;
        if ((int) val (notesIn) == 0) down[msg.getNoteNumber()] = msg.isNoteOn();
        else if (msg.isNoteOn() && (msg.getNoteNumber() == 35 || msg.getNoteNumber() == 36 || msg.getNoteNumber() == 24)) { pendingKick = offset; kickVelocity = msg.getFloatVelocity(); }
    }

    bool chordFromKeys (Chord& c) const
    {
        float notes[12] {}, low[12] {};
        int held = 0, lowest = -1;
        for (int k = 0; k < 128; ++k)
            if (down[k]) { notes[k % 12] = 1; ++held; if (lowest < 0) lowest = k; }
        if (held == 0) return false;
        low[lowest % 12] = 1;
        if (held < 3) { c = { lowest % 12, notes[(lowest + 3) % 12] > 0 ? Quality::minor : Quality::major }; return true; }
        c = findChord (notes, low, nullptr);
        return true;
    }

    // The chord to play now: keys first, then what is really sounding, then what was expected.
    Chord settle (Chord expectedChord, const Moment& m)
    {
        Chord c;
        if ((int) val (notesIn) == 0 && chordFromKeys (c)) return c;
        if (! m.known && corrected.root >= 0) return corrected;
        return expectedChord;
    }

    void watch (int n)
    {
        // Live, a wrong guess about the chord is dropped as soon as the ear is sure.
        const double at = where.load (std::memory_order_relaxed);
        if (at < 0) { corrected = {}; return; }
        const int half = (int) std::floor (at * 2);
        if (half > correctedHalf || half < correctedHalf - 1) { correctedHalf = half; corrected = {}; halfFor = 0; agree = 0; }
        halfFor += n;
        if (halfFor < (int64_t) (0.30 * sr) || moment.known || moment.rest || (halfFor / 512) == ((halfFor - n) / 512)) return;
        const auto& ear = hearing();
        const auto expectedChord = moment.chords[half & 1];
        const auto key = keyFor (moment);
        const auto c = findChord (ear.live, ear.liveBass, &key);
        float most = 1.0e-6f;
        for (float v : ear.live) most = std::max (most, v);
        const bool wrong = c.root >= 0 && c.root != expectedChord.root && (expectedChord.root < 0 || ear.live[expectedChord.root] < 0.4f * most || ear.liveBass[c.root] > 2.5f * ear.liveBass[expectedChord.root]);
        agree = wrong && c.root == candidate.root ? agree + 1 : 0;
        candidate = c;
        if (agree >= 6 && corrected.root != c.root)
        {
            corrected = c;
            if (current >= 0 && left > 0)   // move the note that is already ringing
            {
                Hit h;
                h.what = degree;
                begin (noteFor (h, corrected, corrected, key), 0.75f, 0, left, true);
            }
        }
    }

    void render (float* l, float* r, int n) override
    {
        std::fill_n (l, n, 0.0f);
        std::fill_n (r, n, 0.0f);
        pending = 0;
        sinceKick = std::min (1 << 30, sinceKick + n);
        follow (n);
        watch (n);
        if (pendingKick >= 0)
        {
            if (where.load() >= 0 && ! moment.rest && val (lockIn) > 0.05f && sinceNote > (int64_t) (0.05 * sr))
            {
                Hit h;
                h.what = degree;
                const double half = where.load() * 2;
                const auto c = settle (moment.chords[(int) std::floor (half) & 1], moment);
                begin (noteFor (h, c, c, keyFor (moment)), 0.6f + 0.35f * kickVelocity, pendingKick, (int64_t) ((0.1 + 0.4 * val (length)) * sr), false);
            }
            sinceKick = 0;
            pendingKick = -1;
        }
        sinceNote += n;

        int stopAt = -1;
        if (current >= 0)
        {
            if (left < n && pending == 0) { stopAt = (int) std::max<int64_t> (0, left); }
            left -= n;
        }
        const int kind = (int) val (sound);
        int done = 0;
        auto run = [&] (int until) { if (kind != notesOnly && until > done) voice.add (l + done, until - done, kind, val (bite)); done = std::max (done, until); };
        for (int i = 0; i < pending; ++i)
        {
            run (queue[i].offset);
            voice.start (queue[i].note, queue[i].velocity, queue[i].slide, 30 + 260 * val (glide), kind);
        }
        if (stopAt >= 0)
        {
            run (stopAt);
            voice.stop();
            send (juce::MidiMessage::noteOff (1, current), stopAt);
            current = -1;
            sounding.store (-1, std::memory_order_relaxed);
        }
        run (n);
        std::copy_n (l, n, r);
    }

    void play (const Hit& h, int offset, const Moment& m, double samplesPerSixteenth) override
    {
        moment = m;
        if (sinceKick < (int64_t) (0.7 * samplesPerSixteenth)) return;   // a real kick has just been answered
        // What the ear corrected in the last chord says nothing about this one.
        if (const int half = m.bar * 2 + (h.at < (float) m.slots * 0.5f - 0.5f ? 0 : 1); half != correctedHalf) { correctedHalf = half; corrected = {}; halfFor = 0; agree = 0; }
        const auto now = settle (chordAt (m, h.at), m);
        const bool early = h.at < (float) m.slots * 0.5f - 0.5f;
        begin (noteFor (h, now, early && ! (m.chords[0] == m.chords[1]) ? m.chords[1] : m.next, keyFor (m)), h.velocity, offset, (int64_t) (h.length * samplesPerSixteenth), h.slide != 0);
    }

    void begin (int note, float velocity, int offset, int64_t samples, bool slide)
    {
        if (pending >= 8) return;
        if (current >= 0 && ! slide) send (juce::MidiMessage::noteOff (1, current), offset);
        if (current == note && slide) { left = samples + offset; return; }
        send (juce::MidiMessage::noteOn (1, note, velocity), offset);
        if (current >= 0 && slide) send (juce::MidiMessage::noteOff (1, current), offset);
        current = note;
        left = std::max<int64_t> (64, samples) + offset;
        sinceNote = 0;
        queue[pending++] = { note, velocity, offset, slide };
        sounding.store (note, std::memory_order_relaxed);
    }

    void stopPlaying (int offset) override
    {
        releaseNotes (offset);
        voice.stop();
        current = -1;
        moment = {};
        moment.rest = true;
        sounding = -1;
    }

    struct Start { int note; float velocity; int offset; bool slide; } queue[8] {};
    BassVoice voice;
    Moment moment;
    Chord corrected, candidate;
    int pending = 0, current = -1, previous = -1, correctedHalf = -1, agree = 0, pendingKick = -1, sinceKick = 1 << 30;
    int64_t left = 0, halfFor = 0, sinceNote = 0;
    float kickVelocity = 0;
    bool down[128] {};
};

//==============================================================================
struct ProwlCanvas : PlayerCanvas
{
    explicit ProwlCanvas (Prowl& p) : PlayerCanvas (p, "sound", { "octave", "key", "notes" }), prowl (p) {}

    void paintPart (juce::Graphics& g, juce::Rectangle<float> area, const std::vector<Hit>& hits, const Moment& m, double playhead) override
    {
        const auto& t = plugin.info.theme;
        auto names = area.removeFromTop (24);
        const int low = 24 + 12 * (int) prowl.val (octave);
        constexpr int rows = 31;
        const float high = area.getHeight() / rows, left = area.getX() + 34, step = (area.getRight() - left) / (float) m.slots;
        const auto key = prowl.keyFor (m);
        g.setFont (sans (14.0f));
        for (int k = 0; k < rows; ++k)
        {
            const float y = area.getBottom() - high * (float) (k + 1);
            const bool root = (low + k - key.root) % 12 == 0;
            g.setColour (t.ink.withAlpha (root ? 0.20f : inKey (low + k, key) ? 0.09f : 0.03f));
            g.fillRect (left, y, area.getRight() - left, high - 0.6f);
            if (root && ! m.rest)
            {
                g.setColour (t.ink.withAlpha (0.8f));
                g.drawText (noteName (low + k), juce::Rectangle<float> (area.getX(), y - 7, 30, high + 14), juce::Justification::centredLeft);
            }
        }
        for (int s = 0; s <= m.slots; s += m.beat)
        {
            g.setColour (t.ink.withAlpha (s % (m.beat * 2) == 0 ? 0.35f : 0.18f));
            g.fillRect (left + step * (float) s, area.getY(), 1.0f, area.getHeight());
        }
        g.setColour (t.ink);
        g.setFont (sans (17.0f));
        const float middle = left + step * (float) m.slots * 0.5f;
        if (! m.rest)
        {
            g.drawText (chordName (m.chords[0]), juce::Rectangle<float> (left, names.getY(), 120, 22), juce::Justification::centredLeft);
            if (! (m.chords[0] == m.chords[1])) g.drawText (chordName (m.chords[1]), juce::Rectangle<float> (middle, names.getY(), 120, 22), juce::Justification::centredLeft);
            if (m.next.root >= 0) g.drawText ("then " + juce::String (chordName (m.next)), names.withTrimmedRight (2), juce::Justification::centredRight);
        }
        for (auto& h : hits)
        {
            const int note = prowl.midiNote (h, m);
            const float y = area.getBottom() - high * (float) (note - low + 1);
            const bool lit = playhead >= 0 && playhead >= h.at && playhead < h.at + h.length;
            g.setColour (lit ? t.accent : t.ink.withAlpha (0.4f + 0.55f * h.velocity));
            g.fillRect (left + step * h.at + 1, y - 0.5f, std::max (4.0f, step * h.length - 2), high + 0.5f);
        }
        if (playhead >= 0)
        {
            g.setColour (t.accent);
            g.fillRect (left + step * (float) playhead, area.getY(), 2.0f, area.getHeight());
        }
    }

    Prowl& prowl;
};

std::unique_ptr<Canvas> Prowl::createCanvas() { return std::make_unique<ProwlCanvas> (*this); }
} // namespace

LDSP_EXPORT (Prowl)
