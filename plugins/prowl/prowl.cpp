// Prowl: a bass player that hears the song. It shares its ears with Racket. plan()
// writes rhythm and roles (root, fifth, a step towards the next chord); which note a
// role means is settled at the last moment, so a surprise chord change is followed.
#include "player.h"
#include "prowl_sounds.h"
#include "samples.h"

namespace
{
using namespace ldsp;

enum { roots, busy, lockIn, length, glide, swing, loose, bite, sound, octave, keyChoice, notesIn, scaleChoice, lineChoice, firstShared };
enum { finger, pick, mellow, upright, fuzz, sub, boom, analog, reese, notesOnly };   // up to fuzz: recordings
enum { fromBelow = 1, fromAbove = 2, stepBelow = 3, home = 10, degree = 40 };   // degree + n: n scale steps above the chord's root. home: the key's own root
enum { lineStyle, rootFifth, octaves, arpeggio, walking, pedalNote };

// Scales to pick from, as semitones above the key's root. The first is the song's own major or minor.
const std::vector<int> scales[12] { {}, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 },
                                    { 0, 1, 3, 5, 6, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 } };

Info makeInfo()
{
    Info i;
    i.name = "Prowl";
    i.theme = { juce::Colour (0xff1f3d36), juce::Colour (0xffe9efd9), juce::Colour (0xffd7f205) };
    i.tailSeconds = 2;
    i.instrument = i.sidechain = true;
    i.notesIn = i.notesOut = true;
    i.canvasHeight = 322;
    i.params = {
        knob ("roots", "Roots", 0, 1, 0.75f, Unit::percent, "How much it sticks to the root of each chord. Nothing else at 100%. Lower brings fifths, octaves and steps into the next chord, then lines with a mind of their own."),
        knob ("busy", "Busy", 0, 1, 0.45f, Unit::percent, "How many notes it plays."),
        knob ("lockin", "Lock In", 0, 1, 0.6f, Unit::percent, "How closely it plays with the kick and the low end of what it hears."),
        knob ("length", "Length", 0, 1, 0.6f, Unit::percent, "Short and tight, or held until the next note."),
        knob ("glide", "Glide", 0, 1, 0.12f, Unit::percent, "How often it slides between notes, and how slowly."),
        knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Pushes every other sixteenth late, on top of what the style does already."),
        knob ("loose", "Loose", 0, 1, 0.25f, Unit::percent, "A sequencer at zero, a person in the middle."),
        knob ("bite", "Bite", 0, 1, 0.4f, Unit::percent, "Dark and round, or bright and driven."),
        offPanel (choice ("sound", "Sound", { "Sound: Finger", "Sound: Pick", "Sound: Vintage", "Sound: Upright", "Sound: Fuzz", "Sound: Sub", "Sound: 808", "Sound: Analog", "Sound: Reese", "Notes only" }, 0, "The built-in sounds. Notes go out either way, for any other bass. With the project stopped, or Auto off, your keys play them.")),
        offPanel (noDice (choice ("octave", "Octave", { "Low", "Middle", "High" }, 0, "How low the bass sits."))),
        offPanel (noDice (choice ("key", "Key", keyChoices(), 0, "Listen works it out from the song. Pick one if it gets it wrong."))),
        offPanel (sticky (choice ("notes", "Notes In", { "In: Chords", "In: Kick" }, 0, "What notes sent to Prowl mean while it plays: chords to follow, or a kick drum to play with."))),
        offPanel (noDice (choice ("scale", "Scale", { "Scale: Song", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Locrian", "Harmonic min", "Major penta", "Minor penta", "Blues" }, 0, "Where the notes between the chord's own come from, counted from the key. Turn Roots down to hear more of it."))),
        offPanel (choice ("line", "Line", { "Line: Style", "Root and 5th", "Octaves", "Arpeggio", "Walking", "Pedal" }, 0, "What it plays with the rhythm. Style decides by itself. Pedal stays on the key's own root while the chords move.")),
    };
    for (auto& p : playerParams()) i.params.push_back (p);
    auto s = [] (int style) { return (float) (style + 1); };
    i.presets = {
        { "Song Bass", {}, "Everyday" },
        { "Just The Roots", { { "roots", 1 }, { "busy", .15f }, { "lockin", .4f }, { "length", .85f }, { "glide", 0 }, { "loose", .1f } }, "Everyday" },
        { "Glued To The Kick", { { "sound", pick }, { "roots", .9f }, { "busy", .5f }, { "lockin", 1 }, { "length", .45f }, { "glide", .05f }, { "loose", .1f } }, "Everyday" },
        { "Clean Sub", { { "sound", sub }, { "roots", .95f }, { "busy", .25f }, { "length", .9f }, { "bite", .15f }, { "loose", .05f } }, "Everyday" },
        { "Round And Warm", { { "sound", mellow }, { "roots", .8f }, { "busy", .35f }, { "length", .8f }, { "bite", .35f } }, "Everyday" },
        { "Radio Pop", { { "style", s (pop) }, { "sound", analog }, { "roots", .8f }, { "busy", .5f }, { "bite", .35f }, { "length", .5f }, { "loose", .05f } }, "Styles" },
        { "Eighths All Night", { { "style", s (rock) }, { "sound", pick }, { "roots", .85f }, { "busy", .6f }, { "length", .55f }, { "bite", .65f }, { "loose", .3f } }, "Styles" },
        { "Wall Of Fuzz", { { "style", s (rock) }, { "sound", fuzz }, { "roots", .85f }, { "busy", .5f }, { "length", .8f }, { "bite", .5f }, { "loose", .25f } }, "Styles" },
        { "Pocket", { { "style", s (rnb) }, { "sound", mellow }, { "roots", .5f }, { "busy", .45f }, { "glide", .3f }, { "loose", .5f }, { "bite", .5f } }, "Styles" },
        { "Dusty Loop", { { "style", s (boomBap) }, { "sound", upright }, { "roots", .65f }, { "busy", .4f }, { "bite", .35f }, { "loose", .45f }, { "length", .7f } }, "Styles" },
        { "Sliding Boom", { { "style", s (trap) }, { "sound", boom }, { "roots", .7f }, { "busy", .4f }, { "glide", .65f }, { "length", 1 }, { "bite", .4f }, { "loose", .03f } }, "Styles" },
        { "Off The Beat", { { "style", s (house) }, { "sound", analog }, { "roots", .75f }, { "busy", .5f }, { "length", .35f }, { "bite", .5f }, { "loose", .03f } }, "Styles" },
        { "Rolling Reese", { { "style", s (breaks) }, { "sound", reese }, { "roots", .7f }, { "busy", .5f }, { "glide", .3f }, { "length", .95f }, { "bite", .5f } }, "Styles" },
        { "Sixteenth Funk", { { "style", s (funk) }, { "roots", .45f }, { "busy", .75f }, { "length", .25f }, { "bite", .75f }, { "loose", .3f } }, "Styles" },
        { "Post-Rock Floor", { { "style", s (postRock) }, { "sound", pick }, { "roots", .9f }, { "busy", .5f }, { "length", .9f }, { "bite", .55f }, { "loose", .3f } }, "Styles" },
        { "Smoky Upright", { { "style", s (slowBurn) }, { "sound", upright }, { "roots", .4f }, { "busy", .4f }, { "length", .75f }, { "loose", .55f }, { "bite", .5f } }, "Styles" },
        { "One Long Drone", { { "style", s (postRock) }, { "sound", reese }, { "roots", 1 }, { "busy", 0 }, { "length", 1 }, { "bite", .3f }, { "glide", .5f } }, "Styles" },
        { "Behind The Beat", { { "style", s (neoSoul) }, { "sound", mellow }, { "roots", .5f }, { "busy", .45f }, { "glide", .35f }, { "loose", .7f }, { "length", .7f } }, "Styles" },
        { "Sliding 808s", { { "style", s (drill) }, { "sound", boom }, { "roots", .6f }, { "busy", .45f }, { "glide", .85f }, { "length", 1 }, { "bite", .5f }, { "loose", 0 } }, "Styles" },
        { "Club Bounce", { { "style", s (jersey) }, { "sound", boom }, { "roots", .85f }, { "busy", .5f }, { "length", .6f }, { "bite", .5f }, { "loose", 0 } }, "Styles" },
        { "Skips", { { "style", s (garage) }, { "sound", sub }, { "roots", .65f }, { "busy", .5f }, { "length", .45f }, { "bite", .6f }, { "loose", .08f } }, "Styles" },
        { "Rollers", { { "style", s (drumAndBass) }, { "sound", reese }, { "roots", .6f }, { "busy", .5f }, { "glide", .35f }, { "length", .95f }, { "bite", .6f }, { "loose", .05f } }, "Styles" },
        { "Rumble", { { "style", s (techno) }, { "sound", sub }, { "roots", 1 }, { "busy", .5f }, { "length", .4f }, { "bite", .5f }, { "loose", 0 }, { "glide", 0 } }, "Styles" },
        { "Octave Disco", { { "style", s (disco) }, { "roots", .8f }, { "busy", .6f }, { "length", .35f }, { "bite", .6f }, { "loose", .15f }, { "glide", 0 } }, "Styles" },
        { "Neon Eighths", { { "style", s (synthwave) }, { "sound", analog }, { "roots", .95f }, { "busy", .55f }, { "length", .45f }, { "bite", .45f }, { "loose", 0 }, { "glide", 0 } }, "Styles" },
        { "Low Dembow", { { "style", s (reggaeton) }, { "sound", sub }, { "roots", .75f }, { "busy", .45f }, { "length", .6f }, { "bite", .5f }, { "loose", .05f } }, "Styles" },
        { "Sunset Groove", { { "style", s (afrobeats) }, { "sound", mellow }, { "roots", .5f }, { "busy", .5f }, { "length", .5f }, { "bite", .5f }, { "loose", .25f } }, "Styles" },
        { "Heavy Dub", { { "style", s (reggae) }, { "sound", mellow }, { "roots", .6f }, { "busy", .4f }, { "length", .7f }, { "bite", .15f }, { "loose", .4f } }, "Styles" },
        { "Downstrokes", { { "style", s (punk) }, { "sound", pick }, { "roots", .85f }, { "busy", .65f }, { "length", .5f }, { "bite", .8f }, { "loose", .35f }, { "glide", .05f } }, "Styles" },
        { "Under The Riff", { { "style", s (metal) }, { "sound", fuzz }, { "roots", .85f }, { "busy", .6f }, { "length", .45f }, { "bite", .6f }, { "loose", .08f }, { "lockin", .9f }, { "scale", 4 } }, "Styles" },
        { "Circles", { { "style", s (psychedelic) }, { "sound", mellow }, { "roots", .4f }, { "busy", .55f }, { "length", .75f }, { "bite", .6f }, { "loose", .4f }, { "scale", 6 } }, "Styles" },
        { "Beach Chair", { { "style", s (bossa) }, { "sound", upright }, { "roots", .75f }, { "busy", .5f }, { "length", .7f }, { "loose", .3f }, { "glide", .05f } }, "Styles" },
        { "Walking", { { "style", s (swingTime) }, { "sound", upright }, { "line", walking }, { "roots", .6f }, { "busy", .5f }, { "length", .85f }, { "loose", .35f }, { "glide", .05f } }, "Styles" },
        { "Walks Off", { { "sound", upright }, { "roots", .15f }, { "busy", .65f }, { "lockin", .3f }, { "loose", .4f } }, "Strange" },
        { "Mind Of Its Own", { { "sound", analog }, { "roots", 0 }, { "busy", .8f }, { "glide", .5f }, { "bite", .7f }, { "length", .5f } }, "Strange" },
        { "Something Under The Floor", { { "sound", fuzz }, { "roots", .6f }, { "busy", .2f }, { "glide", .9f }, { "length", 1 }, { "bite", .8f } }, "Strange" },
    };
    return i;
}

// R: hold to the next note. r: short. o: octave. 3: third. 5: fifth. a: step towards what comes next.
struct Line
{
    const char* bar[3][2];
    float swing, late;
    bool own = false;      // the rhythm is the style, so the song doesn't get to change it
    bool floats = false;   // may leave the first beat to the kick
    float shuffle = 0;
};
const Line lines[kStyles] {
    /* pop */      { { { "R-------R-------", "R---------------" }, { "R-----r-R-----r-", "R--r--r-R--r--r-" }, { "r-r-r-r-r-r-r-r-", "R--r--r-R-r-o-r-" } }, 0, 0 },
    /* rock */     { { { "R-------R-------", "R-----------r-r-" }, { "r-r-r-r-r-r-r-r-", "R---r-r-R---r-r-" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-r-r-5-a-" } }, 0, 0 },
    /* postRock */ { { { "R---------------", "R---------------" }, { "R-------R-------", "R-----5-R-------" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-o-o-r-r-" } }, 0, 0 },
    /* rnb */      { { { "R---------r-----", "R---------------" }, { "R--r------5r--a-", "R------rR-----5-" }, { "R--r--o---r5--a-", "R--5--r-R--o--a-" } }, 0.38f, 0.08f },
    /* boomBap */  { { { "R---------r-----", "R---------------" }, { "R------r--R-----", "R--r----5-R---a-" }, { "R--r-o--R-r---5-", "R------r-rR---a-" } }, 0.5f, 0.06f },
    /* trap */     { { { "R---------------", "R---------------" }, { "R-----r---------", "R---------R-----" }, { "R--r--r---R---o-", "R-----R---r-R---" } }, 0, 0 },
    /* house */    { { { "R-------R-------", "--R---R---R---R-" }, { "--r---r---r---r-", "r--r--r-r--r--r-" }, { "--r-r-o---r-r-o-", "r-ro--r-r-ro--r-" } }, 0.1f, 0, false, true },
    /* breaks */   { { { "R---------------", "R---------R-----" }, { "R-------r--R----", "R---------R---5-" }, { "R--r--R---r--R--", "R-----r---R--r5-" } }, 0.06f, 0 },
    /* funk */     { { { "R-------r-----a-", "R---------r-----" }, { "r--r--o-r---5-a-", "r-----rr--r-o---" }, { "r-rro-r-r-5ro-a-", "r--ro--rr-r-5-oa" } }, 0.15f, 0 },
    /* slowBurn */ { { { "R---------------", "R---------------" }, { "R---------5-----", "R-------R-----a-" }, { "R---5---o---5-a-", "R-----r-R---5-a-" } }, 0.15f, 0.05f },
    /* neoSoul */  { { { "R---------r-----", "R------r--------" }, { "R--r---o--R--5a-", "R------r--5-o-a-" }, { "R--r-o-r--R-5-a-", "R--3-5-o--R--ra-" } }, 0.3f, 0.12f },
    /* drill */    { { { "R---------------", "R---------R-----" }, { "R------R--R-----", "R-----R-------o-" }, { "R--R---o--R---a-", "R-----R--R----o-" } }, 0, 0 },
    /* jersey */   { { { "R-------R-------", "R---------------" }, { "R-------R--r--r-", "R---r---R--r--r-" }, { "R---r---R--r--o-", "r---r---r--r--r-" } }, 0, 0, true },
    /* garage */   { { { "R---------r-----", "R---------------" }, { "R--r--r----r--5-", "r-----r--or---r-" }, { "R--r--o---r--r5-", "r--r-or---r-o-r-" } }, 0.5f, 0 },
    /* dnb */      { { { "R---------------", "R---------R-----" }, { "R---------R---5-", "R-----R---------" }, { "R-----R---o---a-", "R--r--R---R--r5-" } }, 0.04f, 0 },
    /* techno */   { { { "--r---r---r---r-", "--r---r---r---r-" }, { "--rr--rr--rr--rr", "--r---r---r---r-" }, { "-rrr-rrr-rrr-rrr", "--rr-rrr--rr-rrr" } }, 0, 0, true, true },
    /* disco */    { { { "R-------R-------", "R---r---R---r---" }, { "r-o-r-o-r-o-r-o-", "R---r-o-r-o-r-o-" }, { "r-o-r-o-r-o-r-oa", "r-oor-o-r-oor-o-" } }, 0, 0, true },
    /* synthwave */{ { { "R---------------", "R-------R-------" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-r-r-r-r-" }, { "rrrrrrrrrrrrrrrr", "r-rrr-rrr-rrr-oo" } }, 0, 0, true },
    /* reggaeton */{ { { "R-------R-------", "R---------------" }, { "R-----r-R-----r-", "R--r--r-R--r--5-" }, { "R--r--o-R--r--5-", "r---r-r-r---r-o-" } }, 0, 0, true },
    /* afrobeats */{ { { "R---------r-----", "R-----R---------" }, { "R--r--R----r5---", "r--r--5---r-o---" }, { "r--r-o5---r-o-a-", "R--r--5-r--r5-o-" } }, 0.2f, 0 },
    /* reggae */   { { { "R---------------", "----R-------R---" }, { "----R-r-R---5---", "R--r--5-----r-r-" }, { "R-r-5---R-r-3---", "----r-r-R-5-3-a-" } }, 0.1f, 0.06f, true, true, 0.45f },
    /* punk */     { { { "R-------R-------", "r-r-r-r-r-r-r-r-" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-r-r-5-a-" }, { "r-r-r-r-r-r-r-r-", "r-r-r-r-o-o-5-a-" } }, 0, 0 },
    /* metal */    { { { "R-------R-------", "R---------------" }, { "r--rr--rr--r--r-", "r-r-r-r-r-r-r-a-" }, { "rrrrrrrrrrrrrrrr", "rr-rrr-rrr-rrr-r" } }, 0, 0 },
    /* psych */    { { { "R---------5-----", "R-------o-------" }, { "R---r-5-o---5---", "R-5-o-5-R-5-o-a-" }, { "r-5-o-5-r-5-o-5-", "R--ro-5-R--r3-a-" } }, 0.12f, 0.03f, true },
    /* bossa */    { { { "R-------5-------", "R------5R-------" }, { "R--55--rR--55--r", "R------5R------5" }, { "R--55--oR--55--a", "R--r5--5R--r5--a" } }, 0, 0, true },
    /* swing */    { { { "R-------5-------", "R-------R-------" }, { "R---3---5---a---", "R---5---3---a---" }, { "R---3---5-r-a---", "R-r-3---5---a---" } }, 0, 0, true, false, 1 },
};

//==============================================================================
class BassVoice
{
public:
    void prepare (double rate) { sr = rate; reset(); }
    void reset()
    {
        for (auto& s : strings) s = {};
        for (auto& f : filter) f.reset();
        for (auto& s : sat) s.reset();
        lows = highs = dc[0] = dc[1] = sideCut = {};
        env = pluck = amp = drop = click = squeeze = punch = swell = 0;
        p1 = p2 = p3 = drift = 0;
        held = false;
        note = target = 40;
    }

    void start (int midi, float velocity, bool slide, float slideMs, int kind, const Pack* pack, uint32_t turn)
    {
        target = (float) midi;
        const bool legato = slide && amp > 0.02f;
        if (! legato) note = target;
        step = legato ? 1.0f - std::exp (-1000.0f / (slideMs * 0.35f * (float) sr)) : 1.0f;
        vel = velocity;
        held = true;
        if (pack != nullptr && (! legato || std::fabs (target - note) > 7.5f || ! strings[live].sound.on()))
        {
            // A far slide lands on a freshly played string. Stretching one recording that far sounds like a toy.
            note = target;
            strings[live].leaving = true;
            live ^= 1;
            auto& s = strings[live];
            const auto* take = &pack->pick (midi, velocity, turn);
            if (take == lastTake) take = &pack->pick (midi, velocity, turn + 1);
            lastTake = take;
            s.sound.start (*pack, *take);
            s.level = 1;
            s.leaving = false;
        }
        if (! legato)
        {
            if (amp < 0.02f) touch = 0.42f + 0.58f * vel;
            pluck = env = drop = punch = 1;
            click = kind == boom ? 1.0f : 0.0f;
            if (kind == sub || kind == boom) { if (amp < 0.02f) p1 = 0; }
        }
        else pluck = std::max (pluck, 0.5f);
    }
    void stop() { held = false; }

    void add (float* l, float* r, int n, int kind, float bite)
    {
        const bool recorded = kind <= fuzz;
        const float up = 1.0f - std::exp (-1.0f / (0.002f * (float) sr)), down = 1.0f - std::exp (-1.0f / ((kind == boom ? 0.07f : kind == upright ? 0.10f : recorded ? 0.045f : kind == reese ? 0.05f : 0.035f) * (float) sr));
        const float swap = std::exp (-1.0f / (0.012f * (float) sr)), pluckFall = std::exp (-1.0f / ((0.10f + 0.12f * (1 - bite)) * (float) sr));
        const float fade = std::exp (-1.0f / ((kind == boom ? 1.0f : kind == analog ? 2.2f : 30.0f) * (float) sr)), dropFall = std::exp (-1.0f / (0.011f * (float) sr)), clickFall = std::exp (-1.0f / (0.0024f * (float) sr)), punchFall = std::exp (-1.0f / (0.045f * (float) sr)), soften = OnePole::coef (180, sr);
        const float squash = Follower::coef (kind == fuzz ? 6.0f : 30.0f, sr), let = Follower::coef (kind == fuzz ? 60.0f : 260.0f, sr);   // slow enough to let the pluck through
        const float open = Svf::coef (std::min (18000.0f, 700.0f * std::exp2 (6.8f * bite) * (0.55f + 0.45f * vel)), sr);   // softer playing is darker
        const float edge = clamp01 ((bite - 0.35f) / 0.65f), push = 1.0f + 5.0f * edge * edge;
        for (int i = 0; i < n; ++i)
        {
            note += step * (target - note);
            const float f = hz(), inc = f / (float) sr;
            amp += (held ? up : down) * ((held ? 1.0f : 0.0f) - amp);
            env *= fade;
            pluck *= pluckFall;
            drop *= dropFall;
            click *= clickFall;
            punch *= punchFall;
            drift += 0.23f / (float) sr; drift -= std::floor (drift);
            float x = 0, side = 0;
            if (recorded)
            {
                for (auto& s : strings)
                    if (s.sound.on())
                    {
                        if (s.leaving) { s.level *= swap; if (s.level < 1.0e-3f) { s.sound.stop(); continue; } }
                        float a, b;
                        s.sound.next (std::exp2 ((note - s.sound.take->note) / 12.0f) * Pack::kRate / sr, a, b);
                        x += a * s.level * (s.leaving ? 1.0f : amp);
                    }
                x *= 0.55f + 0.45f * vel;
                // Evens out the strings, the way every recorded bass is.
                squeeze += (std::fabs (x) > squeeze ? squash : let) * (std::fabs (x) - squeeze);
                x *= squeeze > 0.10f ? std::pow (squeeze / 0.10f, kind == fuzz ? -0.75f : -0.28f) : 1.0f;
                if (kind == fuzz)
                {
                    // The lows stay clean. Everything else goes through two overdriven stages and a speaker.
                    const float low = lows.lp (x, OnePole::coef (130, sr)), rest = x - low;
                    filter[0].tick (rest, Svf::coef (850, sr), 1.1f);
                    float y = sat[0].tick ((rest + 1.2f * filter[0].bp) * (14.0f + 90.0f * bite * bite));
                    y = sat[1].tick (highs.hp (y, OnePole::coef (90, sr)) * (1.6f + 3.0f * bite));
                    filter[1].tick (y, Svf::coef (1700 + 3600 * bite, sr), 1.15f);
                    filter[2].tick (filter[1].lp, Svf::coef (3000 + 3800 * bite, sr), 0.9f);
                    x = 1.5f * low + 0.30f * filter[2].lp;
                }
                else
                {
                    x = sat[0].tick (x * 1.3f * push) / (1.3f * std::pow (push, 0.7f));   // hardly there until Bite passes the middle
                    filter[0].tick (x, open, 1.3f);
                    filter[1].tick (filter[0].lp, Svf::coef (1900, sr), 1.0f);
                    x = 1.5f * (filter[0].lp + 0.6f * edge * filter[1].bp);
                }
            }
            else switch (kind)
            {
                case sub:
                {
                    advance (p1, inc);
                    x = std::sin (kTau * p1) + bite * (0.30f * std::sin (2 * kTau * p1) + 0.16f * std::sin (3 * kTau * p1));
                    x = sat[0].tick (x * (1.0f + bite)) * 0.62f * amp * (0.7f + 0.3f * vel);
                    break;
                }
                case boom:
                {
                    // A drum: it drops into the note, hits, then rings away. The note itself stays clean, and
                    // the overdrive sits on top of it, so it can be heard on small speakers without losing weight.
                    advance (p1, inc * (1.0f + 3.6f * drop + 0.07f * punch));
                    swell += soften * (env * (1.0f + 0.75f * punch) - swell);
                    const float body = std::sin (kTau * p1) * amp * swell * (0.75f + 0.25f * vel), bias = 0.35f;
                    const float grit = lows.hp (sat[0].tick (body * (1.8f + 7.0f * bite * bite) + bias), OnePole::coef (3.0f * f, sr));                    filter[0].tick (grit, Svf::coef (900 + 5000 * bite, sr), 1.2f);
                    x = 0.74f * body + (0.30f + 0.75f * bite) * filter[0].lp + click * highs.lp (rng.bi(), OnePole::coef (3200, sr)) * (0.25f + 0.5f * bite) * vel;
                    break;
                }
                case analog:
                {
                    // Two oscillators and a sub into a filter with a bit of a growl.
                    const float saw1 = saw (p1, inc), saw2 = saw (p2, inc * 1.0036f), below = saw (p3, inc * 0.5f);
                    float half = p3 + 0.5f; half -= std::floor (half);
                    const float square = below - (2 * half - 1);
                    x = sat[0].tick ((0.55f * saw1 + 0.40f * saw2 + 0.27f * square) * 1.3f);
                    const float g = Svf::coef (std::min (14000.0f, f * (1.3f + 2.5f * bite) + (180 + 5200 * bite) * pluck * (0.35f + 0.65f * vel)), sr);
                    filter[0].tick (x, g, 1.35f);
                    filter[1].tick (filter[0].lp, g, 0.95f - 0.60f * bite);
                    x = sat[1].tick (filter[1].lp * 1.6f) * 0.62f * amp * (0.35f + 0.65f * env);
                    break;
                }
                case reese:
                {
                    // Saws a hair apart. What differs between them goes to the sides, above the lows, so it stays solid in mono.
                    const float a = saw (p1, inc * 1.0052f), b = saw (p2, inc * 0.9948f), below = std::sin (kTau * advance (p3, inc * 0.5f));
                    const float g = Svf::coef (110 + 170 * bite + 3400 * bite * bite * (0.65f + 0.35f * std::sin (kTau * drift)) + 350 * vel * pluck, sr);
                    filter[0].tick (0.5f * (a + b), g, 0.95f);
                    filter[1].tick (0.5f * (a - b), g, 0.95f);
                    x = (sat[0].tick (filter[0].lp * (1.4f + 2 * bite)) * 0.62f + 0.24f * below) * amp;
                    side = sideCut.hp (filter[1].lp, OnePole::coef (220, sr)) * 0.55f * amp;
                    break;
                }
            }
            // How hard it is played, on top of what that does to the tone.
            touch += 0.004f * (0.42f + 0.58f * vel - touch);
            static constexpr float trims[9] { 0.84f, 0.84f, 0.84f, 0.88f, 0.90f, 0.72f, 0.54f, 0.80f, 0.60f };
            const float low = OnePole::coef (20, sr), g = touch * trims[kind];
            l[i] += dc[0].hp ((x + side) * g, low);
            r[i] += dc[1].hp ((x - side) * g, low);
        }
    }

private:
    float hz() const { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
    static float advance (float& p, float inc) { p += inc; p -= std::floor (p); return p; }
    static float saw (float& p, float inc)
    {
        advance (p, inc);
        float y = 2 * p - 1;
        if (p < inc) { const float t = p / inc; y -= t + t - t * t - 1; }
        else if (p > 1 - inc) { const float t = (p - 1) / inc; y -= t * t + t + t + 1; }
        return y;
    }

    struct String { Playback sound; float level = 0; bool leaving = false; } strings[2];
    int live = 0;
    const Take* lastTake = nullptr;
    double sr = 48000;
    Svf filter[3];
    OnePole lows, highs, dc[2], sideCut;
    Sat sat[2];
    Rng rng;
    float note = 40, target = 40, step = 1, vel = 0, env = 0, pluck = 0, amp = 0, drop = 0, click = 0, squeeze = 0, punch = 0, swell = 0, touch = 1, p1 = 0, p2 = 0, p3 = 0, drift = 0;
    bool held = false;
};

//==============================================================================
class Prowl : public Player
{
public:
    Prowl() : Player (makeInfo(), firstShared), shelf (prowl_sounds::getNamedResource, { "finger", "pick", "mellow", "upright" }) {}
    std::unique_ptr<Canvas> createCanvas() override;

    // Without a song it needs chords from your keys, or at least a key.
    bool canLead() const override { return (int) val (keyChoice) > 0 || keysRoot.load (std::memory_order_relaxed) >= 0; }

    Key keyFor (const Moment& m) const
    {
        const int k = (int) val (keyChoice) - 1;
        return k < 0 ? m.key : Key { k % 12, k >= 12, 1 };
    }

    static Chord chordAt (const Moment& m, float at) { return m.chords[at < (float) m.slots * 0.5f - 0.5f ? 0 : 1]; }

    bool fits (int note, Key key) const
    {
        const auto& s = scales[(int) val (scaleChoice)];
        return s.empty() ? inKey (note, key) : std::find (s.begin(), s.end(), ((note - key.root) % 12 + 12) % 12) != s.end();
    }
    int rootRole() const { return (int) val (lineChoice) == pedalNote ? (int) home : (int) degree; }

    int stepsUp (int steps, Chord c, Key key) const
    {
        // Scale steps above a root, using the chord's own notes where it has them.
        const auto& notes = chordNotes (c.quality);
        const int octaves = (int) std::floor ((float) steps / 7.0f), within = steps - 7 * octaves;
        int semis = 0;
        if (within % 2 == 0 && within / 2 < (int) notes.size()) semis = notes[(size_t) (within / 2)];
        else if (const auto& s = scales[(int) val (scaleChoice)]; s.size() == 7 && fits (c.root, key))
        {
            // Climb the scale that was picked, starting where the chord does.
            const auto from = (size_t) (std::find (s.begin(), s.end(), ((c.root - key.root) % 12 + 12) % 12) - s.begin()), to = from + (size_t) within;
            semis = s[to % 7] + 12 * (int) (to / 7) - s[from];
        }
        else
        {
            static constexpr int major[7] { 0, 2, 4, 5, 7, 9, 11 }, minorish[7] { 0, 2, 3, 5, 7, 8, 10 };
            const bool dark = c.quality == Quality::minor || c.quality == minor7 || c.quality == diminished;
            semis = (dark ? minorish : major)[within];
            // Bend it to the key if the neighbour fits better.
            if ((key.sure > 0.1f || ! s.empty()) && ! fits (c.root + semis, key))
                for (int d : { -1, 1, -2, 2 }) if (fits (c.root + semis + d, key)) { semis += d; break; }
        }
        return semis + 12 * octaves;
    }

    int noteFor (const Hit& h, Chord now, Chord next, Key key) const
    {
        const int low = 28 + 12 * (int) val (octave);
        if (now.root < 0)
        {
            // No chords to go by: the one that belongs on the key's own root.
            const bool dark = scaleChoiceIs (0) ? key.minor : fits (key.root + 3, key) && ! fits (key.root + 4, key);
            now = { key.root, dark ? (fits (key.root + 7, key) ? Quality::minor : Quality::diminished) : Quality::major };
        }
        if (next.root < 0) next = now;
        auto place = [&] (int root) { return low + ((root - low) % 12 + 12) % 12; };
        int n;
        if (h.what == home) n = place (key.root);
        else if (h.what >= 20) n = place (now.root) + stepsUp (h.what - degree, now, key);
        else
        {
            n = place (next.root);
            if (h.what == fromBelow) n -= 1;
            else if (h.what == fromAbove) n += 1;
            else for (int d = 1; d <= 3; ++d) if (fits (n - d, key)) { n -= d; break; }
        }
        n += 12 * h.octave;
        while (n < low - 4) n += 12;
        while (n > low + 26) n -= 12;
        return n;
    }

    int midiNote (const Hit& h, const Moment& m) const override
    {
        auto now = chordAt (m, h.at);
        if (m.alone) if (const int r = keysRoot.load(); r >= 0) now = { r, keysQuality.load() };
        return noteFor (h, now, h.at < (float) m.slots * 0.5f - 0.5f && ! (m.chords[1] == now) ? m.chords[1] : m.next, keyFor (m));
    }

    void plan (const Moment& m, std::vector<Hit>& out) const override
    {
        const auto& line = lines[m.style];
        const float roam = 1 - val (roots), dense = val (busy), follow = m.alone ? 0.0f : val (lockIn), human = val (loose), hold = val (length);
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
        if (role[0] == '-' && ! line.floats) role[0] = 'R';
        const int choice = (int) val (lineChoice);
        if (choice == walking && m.beat == 4)
            for (int s = 0; s < slots; ++s) role[s] = s % 4 == 0 ? 'R' : s % 4 == 2 && line.shuffle > 0 && dense > 0.6f && kept (60 + s + 40 * pair) < dense - 0.5f ? 'r' : '-';

        // Play where the kick plays.
        if ((tier > 0 || follow > 0.8f) && ! line.own && choice != walking)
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
            if (choice == walking) break;
            if (role[s] != '-' && role[s] != 'R' && kept (60 + s) > 0.3f + 2.2f * dense) role[s] = '-';
            if (dense > 0.6f && tier > 0 && role[s] == '-' && kept (60 + s + 40 * pair) < (dense - 0.6f) * (s % 2 == 0 ? 1.7f : 0.7f)) role[s] = 'r';
        }

        int count = 0, places[kSlots];
        for (int s = 0; s < slots; ++s) if (role[s] != '-') places[count++] = s;
        int step = 0, since = 0;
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
            if (role[s] == '3') h.what = degree + 2;
            if (role[s] == 'a') h.what = stepBelow;
            since = lands ? 0 : since + 1;
            if (choice == pedalNote) h.what = home;
            else if (roam < 0.02f) h.what = degree;
            else if (choice != lineStyle)
            {
                // A line you asked for. Above its usual place, Roots pulls it back to the root note by note.
                static constexpr int climb[6] { 0, 2, 4, 7, 4, 2 }, walks[4][4] { { 0, 2, 4, 5 }, { 0, 4, 2, 1 }, { 0, 1, 2, 4 }, { 0, 7, 5, 4 } };
                h.what = degree;
                if (! lands && kept (220 + s) >= 1 - 4 * roam)
                {
                    if (choice == rootFifth) h.what = degree + (since % 2 == 1 ? 4 : 0);
                    if (choice == octaves)   h.what = degree + (since % 2 == 1 ? 7 : 0);
                    if (choice == arpeggio)  h.what = degree + climb[since % 6];
                    if (choice == walking)
                    {
                        const float w = once (190 + s);
                        h.what = leads ? (w < 0.4f ? fromBelow : w < 0.55f ? fromAbove : stepBelow) : degree + walks[(int) (once (186) * 3.99f)][since % 4];
                    }
                }
            }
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
            if (line.shuffle > 0) h.at = shuffled (h.at, std::min (1.0f, line.shuffle + val (swing)), m.beat);
            else if ((int) h.at % 2 == 1) h.at += swung;
            h.at += line.late * (0.3f + 1.4f * human) + human * human * 0.2f * (hash01 (who) + hash01 (who + 1) - 1);
            // A chord sent as notes arrives on the beat, so don't get there first.
            if (keysRoot.load (std::memory_order_relaxed) >= 0) h.at = std::max (h.at, 0.02f);
            h.at = std::clamp (h.at, -0.3f, (float) slots - 0.05f);
            h.velocity = std::clamp (h.velocity * (1 + human * 0.3f * (hash01 (who + 2) - 0.5f)), 0.1f, 1.0f);
        }
    }

    bool scaleChoiceIs (int k) const { return (int) val (scaleChoice) == k; }

    std::atomic<int> sounding { -1 };
    std::atomic<int> keysRoot { -1 }, keysQuality { 0 };   // the chord last sent to it

private:
    void prepareDsp() override { prepareListening(); shelf.prepare (packFor ((int) val (sound))); voice.prepare (sr); }
    static int packFor (int kind) { return kind == fuzz ? (int) pick : kind; }   // fuzz is the pick bass through an amp
    bool keepAwake() const override { return Player::keepAwake() || current >= 0; }
    void resetDsp() override
    {
        resetListening();
        voice.reset();
        current = -1; left = 0; pending = 0; keysFor = 0; byHand = false;
        std::fill_n (down, 128, false);
        keysRoot = -1; corrected = {}; correctedHalf = -1; sinceKick = 1 << 30; pendingKick = -1; halfFor = 0; agree = 0;
        sounding = -1;
    }

    void noteEvent (const juce::MidiMessage& msg, int offset) override
    {
        if (msg.isAllNotesOff() || msg.isAllSoundOff()) { std::fill_n (down, 128, false); if (byHand && current >= 0) left = offset; return; }
        if (! msg.isNoteOnOrOff()) return;
        const int key = msg.getNoteNumber();
        if ((! transport.playing && ! jamming.load (std::memory_order_relaxed)) || ! automatic())
        {
            // Nothing else is playing, so this is an ordinary bass: one note at a time, the last key wins.
            down[key] = msg.isNoteOn();
            if (msg.isNoteOn())
            {
                begin (key, msg.getFloatVelocity(), offset, (int64_t) 1 << 40, current >= 0 && byHand && current < 128 && down[current] && val (glide) > 0.01f);
                byHand = true;
            }
            else if (key == current && byHand)
            {
                int other = -1;
                for (int k = 0; k < 128; ++k) if (down[k]) other = k;
                if (other >= 0) begin (other, 0.7f, offset, (int64_t) 1 << 40, val (glide) > 0.01f);
                else left = offset;
            }
            return;
        }
        if ((int) val (notesIn) == 0) down[key] = msg.isNoteOn();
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
        if (keysFor > 0) return { keysRoot.load(), keysQuality.load() };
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
                h.what = rootRole();
                begin (noteFor (h, corrected, corrected, key), 0.75f, 0, left, true);
            }
        }
    }

    // Chords sent as notes. The last one stays in force for a bar and a bit, so short stabs still lead.
    void watchKeys (int n)
    {
        if ((int) val (notesIn) != 0 || (! transport.playing && ! jamming.load (std::memory_order_relaxed)) || ! automatic()) { keysFor = moveIn = 0; return; }
        Chord c;
        if (! chordFromKeys (c))
        {
            if (keysFor > 0 && (keysFor -= n) <= 0) { keysFor = 0; keysRoot = -1; }
            return;
        }
        if (c.root != keysRoot.load()) moveIn = (int64_t) (0.045 * sr);
        keysFor = (int64_t) (transport.barLength * 1.3 * 60.0 / transport.bpm * sr);
        keysRoot = c.root;
        keysQuality = c.quality;
        if (moveIn > 0 && (moveIn -= n) <= 0 && current >= 0 && left > (int64_t) (0.03 * sr))
        {
            // No new note came with the new chord, and the one still ringing belongs to the old one.
            Hit h;
            h.what = rootRole();
            begin (noteFor (h, c, c, keyFor (moment)), 0.8f, 0, left, true);
        }
    }

    void render (float* l, float* r, int n) override
    {
        std::fill_n (l, n, 0.0f);
        std::fill_n (r, n, 0.0f);
        sinceKick = std::min (1 << 30, sinceKick + n);
        watchKeys (n);
        follow (n);
        watch (n);
        if (pendingKick >= 0)
        {
            if (where.load() >= 0 && ! moment.rest && val (lockIn) > 0.05f && sinceNote > (int64_t) (0.05 * sr))
            {
                Hit h;
                h.what = rootRole();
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
        const auto* pack = kind <= fuzz ? shelf.get (packFor (kind), isNonRealtime()) : nullptr;
        auto run = [&] (int until) { if (kind != notesOnly && until > done) voice.add (l + done, r + done, until - done, kind, val (bite)); done = std::max (done, until); };
        for (int i = 0; i < pending; ++i)
        {
            run (queue[i].offset);
            voice.start (queue[i].note, queue[i].velocity, queue[i].slide, 30 + 260 * val (glide), kind, pack, rng.next() >> 8);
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
        pending = 0;
    }

    void play (const Hit& h, int offset, const Moment& m, double samplesPerSixteenth) override
    {
        moment = m;
        if (m.alone && ! canLead()) return;
        byHand = false;
        moveIn = 0;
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
        pending = 0;
        byHand = false;
        moment = {};
        moment.rest = true;
        sounding = -1;
    }

    struct Start { int note; float velocity; int offset; bool slide; } queue[8] {};
    Shelf shelf;
    Rng rng;
    BassVoice voice;
    Moment moment;
    Chord corrected, candidate;
    int pending = 0, current = -1, correctedHalf = -1, agree = 0, pendingKick = -1, sinceKick = 1 << 30;
    int64_t keysFor = 0, moveIn = 0;
    bool byHand = false;   // the note sounding is one of yours
    int64_t left = 0, halfFor = 0, sinceNote = 0;
    float kickVelocity = 0;
    bool down[128] {};
};

//==============================================================================
struct ProwlCanvas : PlayerCanvas
{
    explicit ProwlCanvas (Prowl& p) : PlayerCanvas (p, "sound", { "key", "scale", "line", "octave", "notes" }, { 102, 108, 108, 76, 92 }), prowl (p) {}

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
            g.setColour (t.ink.withAlpha (root ? 0.20f : prowl.fits (low + k, key) ? 0.09f : 0.03f));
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
