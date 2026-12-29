// Swoon: one finger in, a whole chord out. It knows which chord belongs on each note of
// the key, moves between chords the way a pianist would, and can strum or pulse them.
// Has sounds of its own, and sends the notes on to any other instrument.
#include "player.h"
#include "samples.h"
#include "swoon_sounds.h"

namespace
{
using namespace ldsp;

enum { colour, strange, openness, smooth, strum, soft, ring, tone, wobble, space, root, scale, sound, motion, rate, octaves, hold, swing, latch, shape, bassNote, keyMode };
enum { rhodes, grand, felt, fm, guitar, vibes, strings, organ, pad, pluck, notesOnly };   // up to strings: recordings
enum { together, strumDown, arpUp, arpDown, arpUpDown, arpOutside, arpThumb, arpWander, pulse, offbeats };
constexpr int kMost = 12, kModes = 11;   // keys that change the chord instead of playing one: six kinds of chord, then five extensions

const int scales[7][7] { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 } };
const double rates[10] { 2, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.375, 0.25, 1.0 / 6, 0.125 };
const char* const shapeNames[kModes + 1] { "Auto", "Major", "Minor", "Sus2", "Sus4", "Dim", "Aug", "6", "7", "Maj7", "9", "11" };

Info makeInfo()
{
    Info i;
    i.name = "Swoon";
    i.theme = { juce::Colour (0xff5b2333), juce::Colour (0xfff7e7ce), juce::Colour (0xffff8c61) };
    i.instrument = true;
    i.tailSeconds = 8;
    i.notesIn = i.notesOut = true;
    i.canvasHeight = 334;
    juce::StringArray roots;
    for (int r = 0; r < 12; ++r) roots.add ("Key: " + juce::String (noteName (r)));
    i.params = {
        knob ("colour", "Colour", 0, 1, 0.35f, Unit::percent, "Plain three-note chords, then sevenths, ninths and beyond. For Auto Chords and the keyboard in this window. With Hold, you add those yourself."),
        knob ("strange", "Strange", 0, 1, 0, Unit::percent, "Swaps in chords you wouldn't expect. A little is jazz, a lot is another planet. Each key keeps its own surprise."),
        knob ("open", "Open", 0, 1, 0.3f, Unit::percent, "Close together, or spread across the keyboard."),
        knob ("smooth", "Inversions", 0, 1, 0.5f, Unit::percent, "None at zero: every chord is built up from the key you press. Higher turns chords over so your hands move less. A big jump up or down always goes there."),
        knob ("strum", "Strum", 0, 150, 8, Unit::ms, "Time between the notes of a chord.", 40),
        knob ("soft", "Soft", 0, 1, 0.1f, Unit::percent, "Fades each chord in."),
        knob ("ring", "Ring", 0.03f, 6, 0.6f, Unit::seconds, "How long chords ring after you let go.", 0.8f),
        knob ("tone", "Tone", 0, 1, 0.5f, Unit::percent, "Dark to bright."),
        knob ("wobble", "Wobble", 0, 1, 0.3f, Unit::percent, "Chorus first, then a tape machine that needs repair."),
        knob ("space", "Space", 0, 1, 0.22f, Unit::percent, "A small room, then a hall, then somewhere with no walls."),
        offPanel (noDice (choice ("root", "Key", roots, 0, "The key you are in."))),
        offPanel (noDice (choice ("scale", "Scale", { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "Harmonic Minor" }, 0, "Notes outside the scale still work. They borrow a chord from somewhere close by."))),
        offPanel (choice ("sound", "Sound", { "Sound: Rhodes", "Sound: Grand", "Sound: Felt", "Sound: FM Piano", "Sound: Guitar", "Sound: Vibes", "Sound: Strings", "Sound: Organ", "Sound: Pad", "Sound: Pluck", "Notes only" }, 0, "The built-in sounds. Notes go out either way, so you can play any instrument with them.")),
        offPanel (choice ("motion", "Play", { "Together", "Strum down", "Arp: Up", "Arp: Down", "Arp: Up and down", "Arp: Outside in", "Arp: Thumb", "Arp: Wander", "Pulse", "Off-beats" }, 0, "What the chord does while you hold the key. With Bass on, arps leave the root ringing underneath.")),
        offPanel (choice ("rate", "Rate", { "1/2", "1/4", "1/4 triplet", "1/8 dotted", "1/8", "1/8 triplet", "1/16 dotted", "1/16", "1/16 triplet", "1/32" }, 4, "Speed of arps and pulses, on the project's beat.")),
        offPanel (choice ("octaves", "Octaves", { "1 octave", "2 octaves", "3 octaves" }, 0, "How far up an arp climbs before it starts over.")),
        offPanel (knob ("gate", "Gate", 0.1f, 1.6f, 0.7f, Unit::percent, "How long each step of an arp or pulse lasts. Past 100% the notes run into each other.")),
        offPanel (knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Pushes every other step late.")),
        offPanel (sticky (toggle ("latch", "Latch", false, "Keeps the chord going after you let go, until you play the next one."))),
        offPanel (noDice (choice ("shape", "Shape", juce::StringArray (shapeNames, kModes + 1), 0, "Force a kind of chord."))),
        offPanel (toggle ("bass", "Bass", true, "Adds the root down low.")),
        offPanel (sticky (choice ("keys", "Keys", { "Auto Chords", "Hold: Low", "Hold: Middle", "Hold: High" }, 1, "Hold: your keys play plain chords, and the marked keys change them while held: Minor and 9 together is a minor ninth. Auto Chords: every key picks its own. Keys below the marked ones, or below the lowest C, do nothing."))),
    };
    i.presets = {
        { "Rhodes Chords", {}, "Everyday" },
        { "Plain Piano", { { "sound", grand }, { "colour", 0 }, { "open", .15f }, { "wobble", 0 }, { "strum", 0 }, { "space", .12f } }, "Everyday" },
        { "Soft Felt", { { "sound", felt }, { "colour", .3f }, { "open", .5f }, { "strum", 14 }, { "wobble", .1f }, { "space", .35f }, { "ring", .9f } }, "Everyday" },
        { "Warm Pad", { { "sound", pad }, { "colour", .4f }, { "open", .6f }, { "soft", .45f }, { "ring", 1.8f }, { "tone", .35f }, { "space", .4f } }, "Everyday" },
        { "Strings Behind", { { "sound", strings }, { "colour", .25f }, { "open", .7f }, { "soft", .35f }, { "ring", .9f }, { "wobble", 0 }, { "strum", 0 }, { "space", .35f } }, "Everyday" },
        { "Acoustic Strum", { { "sound", guitar }, { "colour", .1f }, { "open", .5f }, { "strum", 26 }, { "wobble", 0 }, { "ring", .5f }, { "space", .12f } }, "Everyday" },
        { "Neo Soul Rolls", { { "colour", .8f }, { "strange", .2f }, { "strum", 48 }, { "open", .35f }, { "tone", .45f }, { "scale", 2 } }, "Styles" },
        { "2 AM", { { "colour", .75f }, { "open", .5f }, { "strum", 22 }, { "tone", .3f }, { "wobble", .5f }, { "ring", 1 }, { "scale", 1 }, { "space", .4f } }, "Styles" },
        { "Dark R&B Keys", { { "sound", fm }, { "colour", .6f }, { "open", .4f }, { "tone", .33f }, { "wobble", .35f }, { "ring", .8f }, { "scale", 1 }, { "space", .4f } }, "Styles" },
        { "Big Ballad", { { "sound", fm }, { "colour", .35f }, { "open", .55f }, { "wobble", .4f }, { "ring", 1.2f }, { "space", .45f } }, "Styles" },
        { "Sunday Organ", { { "sound", organ }, { "colour", .3f }, { "open", .4f }, { "ring", .08f }, { "tone", .45f }, { "wobble", .5f }, { "strum", 0 } }, "Styles" },
        { "House Stabs", { { "sound", pluck }, { "motion", offbeats }, { "rate", 1 }, { "gate", .3f }, { "colour", .6f }, { "tone", .5f }, { "ring", .15f }, { "strum", 0 }, { "bass", 0 }, { "scale", 1 } }, "Styles" },
        { "Trance Gate", { { "sound", pad }, { "motion", pulse }, { "rate", 7 }, { "gate", .5f }, { "colour", .25f }, { "open", .5f }, { "tone", .7f }, { "ring", .1f }, { "scale", 1 } }, "Styles" },
        { "Cloud Arp", { { "sound", fm }, { "motion", arpUpDown }, { "rate", 7 }, { "octaves", 1 }, { "gate", .9f }, { "colour", .5f }, { "tone", .4f }, { "ring", 1.2f }, { "scale", 1 }, { "space", .6f } }, "Moving" },
        { "Post-Rock Shimmer", { { "sound", guitar }, { "motion", arpWander }, { "rate", 7 }, { "octaves", 1 }, { "gate", 1.4f }, { "colour", .5f }, { "open", .7f }, { "ring", 2.5f }, { "space", .7f } }, "Moving" },
        { "Piano Ostinato", { { "sound", grand }, { "motion", arpThumb }, { "rate", 4 }, { "gate", 1.2f }, { "colour", .25f }, { "open", .3f }, { "wobble", 0 }, { "ring", .7f }, { "space", .3f } }, "Moving" },
        { "Music Box", { { "sound", vibes }, { "motion", arpUp }, { "rate", 7 }, { "octaves", 1 }, { "colour", .5f }, { "ring", 1.5f }, { "bass", 0 }, { "space", .4f } }, "Moving" },
        { "Rolling Rhodes", { { "motion", arpOutside }, { "rate", 7 }, { "gate", 1 }, { "swing", .35f }, { "colour", .6f }, { "open", .4f }, { "scale", 2 } }, "Moving" },
        { "Saw Runner", { { "sound", pluck }, { "motion", arpUp }, { "rate", 7 }, { "octaves", 1 }, { "gate", .45f }, { "colour", .25f }, { "tone", .45f }, { "ring", .2f }, { "scale", 1 }, { "space", .3f } }, "Moving" },
        { "Pumping Eighths", { { "sound", guitar }, { "motion", pulse }, { "rate", 4 }, { "gate", .95f }, { "colour", .15f }, { "open", .5f }, { "wobble", .15f }, { "ring", .3f } }, "Moving" },
        { "Falling Harp", { { "sound", vibes }, { "motion", strumDown }, { "strum", 95 }, { "colour", .65f }, { "open", 1 }, { "ring", 2.5f }, { "space", .55f } }, "Moving" },
        { "Wrong Planet", { { "sound", vibes }, { "strange", .6f }, { "colour", .7f }, { "open", .7f }, { "strum", 40 }, { "ring", 2.5f }, { "wobble", .5f }, { "space", .7f } }, "Strange" },
        { "The Rapture", { { "sound", strings }, { "strange", .9f }, { "colour", .9f }, { "open", .9f }, { "soft", .6f }, { "ring", 3 }, { "tone", .6f }, { "scale", 5 }, { "space", .9f }, { "out", -2 } }, "Strange" },
        { "Melted Tape", { { "strange", .4f }, { "colour", .6f }, { "wobble", 1 }, { "tone", .25f }, { "ring", 2 }, { "strum", 60 } }, "Strange" },
        { "Broken Clock", { { "sound", felt }, { "motion", arpWander }, { "rate", 8 }, { "octaves", 1 }, { "swing", .7f }, { "strange", .35f }, { "colour", .5f }, { "wobble", .75f }, { "ring", 1.2f }, { "space", .5f } }, "Strange" },
    };
    return i;
}

//==============================================================================
struct Built
{
    int root = 60, count = 0;
    int steps[kMost] {};      // semitones above the root, root included
    juce::String name() const;
};

int inScale (int rel, const int (&s)[7]) { for (int d = 0; d < 7; ++d) if (s[d] == rel) return d; return -1; }

Built chordFor (int note, int key, int mode, float rich, float odd, int forced, unsigned lowKeys)
{
    Built b;
    b.root = note;
    const auto& s = scales[mode];
    const int rel = ((note - key) % 12 + 12) % 12, deg = inScale (rel, s);
    const bool dark = s[2] == 3;
    int third = 4, fifth = 7, seventh = 11, ninth = 14, eleventh = 18, thirteenth = 21;
    if (deg >= 0)
    {
        auto up = [&] (int steps) { const int d = deg + steps; return s[d % 7] + 12 * (d / 7) - s[deg]; };
        third = up (2); fifth = up (4); seventh = up (6); ninth = up (8); eleventh = up (10); thirteenth = up (12);
    }
    else
    {
        // Notes between the scale's own: each borrows the chord it most often gets in songs.
        struct Loan { int third, fifth, seventh; };
        static constexpr Loan sunny[12] { {}, { 4, 7, 11 }, { 3, 7, 10 }, { 4, 7, 11 }, { 3, 7, 10 }, { 3, 7, 10 }, { 3, 6, 10 }, { 3, 7, 10 }, { 4, 7, 11 }, { 3, 7, 10 }, { 4, 7, 10 }, { 3, 6, 10 } };
        static constexpr Loan gloomy[12] { {}, { 4, 7, 11 }, { 3, 7, 10 }, { 4, 7, 11 }, { 3, 6, 9 }, { 4, 7, 10 }, { 3, 6, 9 }, { 4, 7, 10 }, { 4, 7, 11 }, { 3, 6, 10 }, { 4, 7, 10 }, { 3, 6, 9 } };
        const auto& loan = (dark ? gloomy : sunny)[rel];
        third = loan.third; fifth = loan.fifth; seventh = loan.seventh;
        ninth = 14; eleventh = third == 3 ? 17 : 18; thirteenth = 21;
    }

    // Strange: each key draws its own ticket, so a progression you like can be played again.
    const float ticket = hash01 ((uint32_t) rel * 7907u + (uint32_t) mode * 101u + 3u), what = hash01 ((uint32_t) rel * 104729u + 17u);
    bool stack = false, two = false;
    if (odd > 0.02f && ticket < 0.25f + odd * 0.9f && ! (rel == 0 && odd < 0.45f))
    {
        const float depth = odd * (0.6f + 0.6f * what);
        if (depth < 0.22f)      { if (third == 4 && seventh == 10) { b.root = note + 6; third = 4; fifth = 7; } else { ninth = 14; rich = std::max (rich, 0.55f); } }
        else if (depth < 0.42f) { third = third == 4 ? 3 : 4; seventh = third == 4 ? 11 : 10; fifth = 7; ninth = 14; eleventh = third == 4 ? 18 : 17; }
        else if (depth < 0.62f) { fifth = third == 4 ? 8 : 6; seventh = third == 4 ? 11 : 9; rich = std::max (rich, 0.4f); }
        else if (depth < 0.85f) stack = true;
        else                    two = true;
    }

    int extra = rich < 0.2f ? 0 : rich < 0.48f ? 1 : rich < 0.72f ? 2 : rich < 0.9f ? 3 : 4;
    bool sixth = false;
    const bool lydian = deg >= 0 && third == 4 && eleventh == 18;
    // What the held keys, or the buttons, insist on.
    auto force = [&] (int which)
    {
        stack = two = false;
        switch (which)
        {
            case 1: third = 4; fifth = 7; if (seventh == 9) seventh = 11; ninth = 14; eleventh = 18; break;
            case 2: third = 3; fifth = 7; seventh = 10; ninth = 14; eleventh = 17; break;
            case 3: third = 2; fifth = 7; if (seventh == 9) seventh = 10; ninth = 14; eleventh = 21; break;
            case 4: third = 5; fifth = 7; if (seventh == 9) seventh = 10; ninth = 14; eleventh = 21; break;
            case 5: third = 3; fifth = 6; seventh = 9; ninth = 14; break;
            case 6: third = 4; fifth = 8; seventh = 10; ninth = 14; eleventh = 18; break;
            case 7: sixth = true; extra = std::min (extra, 1); break;
            case 8: seventh = fifth == 6 ? 9 : 10; extra = 1; break;
            case 9: seventh = 11; extra = 1; break;
            case 10: extra = 2; break;
            case 11: extra = 3; break;
        }
    };
    if (forced > 0) force (forced);
    for (int k = 0; k < kModes; ++k) if ((lowKeys >> k & 1u) != 0) force (k + 1);

    // Extensions add up: 7 and 9 is a ninth, 6 and 7 is a thirteenth, and an eleventh brings the ninth along.
    enum { ext6 = 1, ext7 = 2, extMaj7 = 4, ext9 = 8, ext11 = 16 };
    const unsigned asked = lowKeys >> 6 | (forced > 6 ? 1u << (forced - 7) : 0u);
    auto insisted = [&] (int which) { return forced == which || (lowKeys >> (which - 1) & 1u) != 0; };
    if (third == 3 && ! insisted (2) && ! insisted (5))
    {
        // Maj7 means a major seventh chord, even where the key has a minor one. Only Minor and Maj7 together make the film noir one.
        if ((asked & extMaj7) != 0) { third = 4; fifth = 7; }
        else if (asked != 0 && seventh == 11) seventh = 10;
    }
    const bool thirteen = (asked & ext6) != 0 && (asked & (ext7 | extMaj7)) != 0, eleven = (asked & ext11) != 0;
    bool noThird = false;
    if (asked != 0) extra = eleven ? 3 : (asked & ext9) != 0 ? 2 : (asked & ext6) != 0 ? std::min (extra, 1) : 1;
    if (thirteen) { sixth = false; extra = std::max (extra, 1); }
    if (eleven || (asked & ext9) != 0) ninth = 14;
    if (eleven)
    {
        // Over a major third the eleventh grates, so the third makes way, unless the key raises it anyway.
        const bool raised = third == 4 && (fifth == 8 || lydian);
        eleventh = raised ? 18 : 17;
        noThird = third == 4 && ! raised;
    }

    auto add = [&] (int step) { for (int k = 0; k < b.count; ++k) if ((b.steps[k] - step) % 12 == 0) return; if (b.count < kMost) b.steps[b.count++] = step; };
    if (stack) { for (int k = 0; k < 4 + (extra > 2 ? 1 : 0); ++k) add (5 * k); return b; }                      // fourths
    if (two)   { for (int x : { 0, third, fifth }) add (x); const int shift = what < 0.5f ? 14 : 18; for (int x : { 0, 4, 7 }) add (shift + x); return b; }   // two chords at once
    add (0);
    if (! noThird) add (third);
    add (fifth);
    if (sixth) add (9);
    else if (extra >= 1) add (seventh);
    if (extra >= 2) add (ninth == 13 ? (eleventh == 17 && third == 3 ? 17 : 14) : ninth);                        // a flat ninth is rarely what anyone wants
    if (extra >= 3) add (! eleven && third == 4 && eleventh == 17 ? 21 : eleventh);                                          // nor is a fourth against a major third
    if (extra >= 4 && thirteenth != 20) add (thirteenth);
    if (thirteen) add (21);
    return b;
}

juce::String Built::name() const
{
    if (count == 0) return {};
    bool has[24] {};
    for (int i = 0; i < count; ++i) has[steps[i] % 24] = true;
    auto any = [&] (int s) { return has[s] || (s + 12 < 24 && has[s + 12]); };
    juce::String n (noteName (root));
    const bool minorThird = any (3), majorThird = any (4), flat = any (6) && ! any (7), sharp = any (8) && ! any (7);
    if (! minorThird && ! majorThird && any (5) && any (10) && ! any (7)) return n + " fourths";
    const bool seven = any (10), major = any (11), dim7 = flat && minorThird && any (9);
    if (minorThird && flat) n << (dim7 ? "dim7" : seven ? "m7b5" : "dim");
    else
    {
        if (minorThird && ! majorThird) n << "m";
        const juce::String top = has[21] && (seven || major) ? "13" : has[17] ? "11" : has[14] && (seven || major) ? "9" : "7";
        if (major) n << "maj" << top;
        else if (seven) n << top;
        else if (any (9)) n << (has[14] ? "6/9" : "6");
        else if (has[14]) n << "add9";
        if (has[18] && majorThird) n << "#11";
        if (! minorThird && ! majorThird && ! has[17]) n << (any (5) ? "sus4" : has[2] ? "sus2" : "5");
        if (sharp) n << "+";
    }
    return n;
}

// Puts the chord on the keyboard. Without inversions it stands on the key you pressed. With
// them it turns over to stay near the last chord, but never far from where you are playing.
int voice (const Built& b, float open, float turning, bool bass, const int* last, int lastCount, bool jumped, int* outNotes)
{
    const int spread = open < 0.3f ? 0 : open < 0.6f ? 1 : open < 0.85f ? 2 : 3;
    int upright[kMost], pcs[kMost], n = 0, m = 0;
    for (int i = 0; i < b.count; ++i)
    {
        if (b.count > 5 && b.steps[i] == 7) continue;      // the fifth is the first to go when it gets crowded
        upright[m++] = b.root + b.steps[i];
        if (bass && b.count > 4 && i == 0) continue;       // the bass has the root
        pcs[n++] = ((b.root + b.steps[i]) % 12 + 12) % 12;
    }
    // Opened up from the root, which stays at the bottom.
    std::sort (upright, upright + m);
    if (spread == 1 && m > 2) upright[1] += 12;
    if (spread >= 2) for (int i = 1; i < m; i += 2) upright[i] += 12;
    if (spread == 3) upright[0] -= 12;
    std::sort (upright, upright + m);
    while (upright[m - 1] > 108) for (int i = 0; i < m; ++i) upright[i] -= 12;
    float centre = 0;
    for (int i = 0; i < m; ++i) centre += (float) upright[i] / (float) m;

    int chosen[kMost] {};
    if (turning < 0.02f) { n = m; std::copy_n (upright, m, chosen); }
    else
    {
        std::sort (pcs, pcs + n);
        const float pull = std::pow (turning, 0.6f), reach = jumped ? 3.0f : lerp (3.0f, 6.0f, pull);   // so the middle of the knob already does something
        float best = 1.0e9f;
        for (int turn = 0; turn < n; ++turn)
            for (int octave = 1; octave <= 8; ++octave)
            {
                int v[kMost];
                v[0] = pcs[turn] + 12 * octave;
                for (int i = 1; i < n; ++i) { v[i] = pcs[(turn + i) % n]; while (v[i] <= v[i - 1]) v[i] += 12; }
                if (spread == 1 && n > 2) v[n - 2] -= 12;
                if (spread >= 2) for (int i = 1; i < n; i += 2) v[i] += 12;
                if (spread == 3) v[0] -= 12;
                std::sort (v, v + n);
                float mean = 0;
                for (int i = 0; i < n; ++i) mean += (float) v[i] / (float) n;
                const float away = std::fabs (mean - centre);
                float cost = away * (lastCount > 0 ? lerp (0.7f, 0.05f, pull) : 1.0f) + 12 * std::max (0.0f, away - reach);
                if (lastCount > 0)
                {
                    float moved = 0;
                    for (int i = 0; i < n; ++i)
                    {
                        int near = 99;
                        for (int j = 0; j < lastCount; ++j) near = std::min (near, std::abs (v[i] - last[j]));
                        moved += (float) near / (float) n;
                    }
                    cost += pull * (1.6f * moved + 0.25f * (float) std::abs (v[n - 1] - last[lastCount - 1]));
                }
                for (int i = 1; i < n; ++i)
                {
                    if (v[i] - v[i - 1] < 3 && v[i - 1] < 52) cost += 6;         // mud
                    if (v[i] - v[i - 1] == 1 && i == n - 1) cost += 1.5f;        // a semitone on top is harsh
                }
                if (v[0] < 36) cost += (float) (36 - v[0]);
                if (v[n - 1] > 108) cost += 20.0f * (float) (v[n - 1] - 108);
                if (cost < best) { best = cost; std::copy_n (v, n, chosen); }
            }
    }
    int count = 0;
    if (bass)
    {
        int low = 36 + (b.root % 12 + 12) % 12;
        if (low > 43) low -= 12;
        if (low < chosen[0]) outNotes[count++] = low;
    }
    for (int i = 0; i < n && count < kMost; ++i) outNotes[count++] = std::clamp (chosen[i], 0, 127);
    return count;
}

//==============================================================================
struct Tone
{
    bool on = false, held = false, leaving = false;
    int note = 0;
    float vel = 0, env = 0, age = 0, pan = 0, level = 1;
    float phase[6] {};
    Svf filter[4];
    Playback sound;

    void start (int n, float v, Rng& rng, const Take* take, const Pack* pack)
    {
        *this = {};
        on = held = true;
        note = n; vel = v;
        for (auto& p : phase) p = rng.uni();
        pan = std::clamp (((float) n - 62.0f) / 40.0f, -0.6f, 0.6f);
        if (take != nullptr) sound.start (*pack, *take);
    }
    void leave() { leaving = true; held = false; note = -1; }   // the same key was struck again

    static float turn (float& p, float inc) { p += inc; p -= std::floor (p); return p; }
    static float saw (float& p, float inc)
    {
        turn (p, inc);
        float y = 2 * p - 1;
        if (p < inc) { const float t = p / inc; y -= t + t - t * t - 1; }
        else if (p > 1 - inc) { const float t = (p - 1) / inc; y -= t * t + t + t + 1; }
        return y;
    }

    void add (float* l, float* r, int n, int kind, double sr, float softness, float release, float bright, float bend)
    {
        const float dt = 1.0f / (float) sr, slowest = kind == pad ? 0.02f : 0.0012f;
        const float up = 1.0f - std::exp (-dt / (slowest + 0.7f * softness * softness)), down = 1.0f - std::exp (-dt * 3.0f / release), quick = std::exp (-dt / 0.008f);
        const float left = std::cos ((pan + 1) * 0.25f * kPi) * 1.414f, right = std::sin ((pan + 1) * 0.25f * kPi) * 1.414f;
        const auto shape = [&]
        {
            env += (held ? up : down) * ((held ? 1.0f : 0.0f) - env);
            if (leaving) level *= quick;
            age += dt;
            return env * level;
        };

        if (sound.on())
        {
            const double step = std::exp2 (((leaving ? sound.take->note : (float) note) - sound.take->note) / 12.0f) * bend * Pack::kRate / sr;
            const bool wide = sound.pack->channels > 1;
            const float loud = (kind == strings ? 1.18f : 0.80f) * (0.22f + 0.78f * std::pow (vel, 1.4f)), gl = wide ? loud : loud * left, gr = wide ? loud : loud * right;
            if (! leaving) speed = step;
            for (int i = 0; i < n && sound.on(); ++i)
            {
                float a, b;
                sound.next (speed, a, b);
                const float e = shape();
                l[i] += a * e * gl;
                r[i] += b * e * gr;
            }
            if (! sound.on()) on = false;
        }
        else if (kind < organ)
            on = false;   // was a recording, and has run out
        else
        {
            const float hz = 440.0f * std::exp2 (((float) std::max (0, note) - 69.0f) / 12.0f) * bend;
            if (! leaving) speed = std::min (0.45f, hz / (float) sr);
            const auto inc = (float) speed;
            const float loud = (0.35f + 0.65f * vel);
            for (int i = 0; i < n; ++i)
            {
                const float e = shape() * loud;
                float a = 0, b = 0;
                switch (kind)
                {
                    case organ:
                    {
                        // Drawbars: the first three always out, the rest pulled by Tone. A click and a short high knock as the key goes down.
                        turn (phase[0], inc * 0.5f);
                        const float p = kTau * phase[0], room = clamp01 ((0.40f - inc * 4.0f) * 8.0f);
                        a = 0.30f * std::sin (p) + 0.34f * std::sin (2 * p) + 0.24f * std::sin (3 * p)
                            + bright * (0.24f * std::sin (4 * p) + 0.12f * std::sin (6 * p) + room * (0.17f * std::sin (8 * p) + 0.07f * std::sin (10 * p) + 0.08f * std::sin (12 * p) + 0.07f * std::sin (16 * p)));
                        a += room * (0.30f * std::exp (-age * 9) * std::sin (6 * p) + 0.10f * std::exp (-age * 300) * std::sin (23 * p));
                        a = b = a * 0.34f;
                        break;
                    }
                    case pad:
                    {
                        // Five saws spread over the room, through a filter that breathes.
                        if (i % 16 == 0) cut = Svf::coef (std::min (14000.0f, (hz * (1.1f + 3.5f * bright) + 180 + 4200 * bright * bright) * (1.0f + 0.22f * std::sin (kTau * (0.11f * age + phase[5])))), sr);
                        const float middle = saw (phase[0], inc) + 0.7f * std::sin (kTau * turn (phase[4], inc * 0.5f));
                        a = middle + saw (phase[1], inc * 1.0048f) + saw (phase[2], inc * 0.9931f);
                        b = middle + saw (phase[3], inc * 0.9955f) + saw (extra, inc * 1.0066f);
                        filter[0].tick (a * 0.10f, cut, 1.5f); filter[1].tick (filter[0].lp, cut, 0.9f); a = filter[1].lp;
                        filter[2].tick (b * 0.10f, cut, 1.5f); filter[3].tick (filter[2].lp, cut, 0.9f); b = filter[3].lp;
                        break;
                    }
                    default:
                    {
                        // Pluck: saws a little apart, and a filter that snaps shut.
                        if (i % 8 == 0) cut = Svf::coef (std::min (15000.0f, hz * (1.0f + 2.0f * bright) + 120 + (900 + 9000 * bright) * (0.35f + 0.65f * vel) * std::exp (-age * (11.0f - 5.0f * bright))), sr);
                        const float middle = saw (phase[0], inc) + 0.5f * saw (phase[1], inc * 0.5f);
                        a = middle + 0.8f * saw (phase[2], inc * 1.0058f);
                        b = middle + 0.8f * saw (phase[3], inc * 0.9942f);
                        const float decay = 0.22f + 0.78f * std::exp (-age * 3.2f);
                        filter[0].tick (a * 0.17f, cut, 1.4f); filter[1].tick (filter[0].lp, cut, 0.55f); a = filter[1].lp * decay;
                        filter[2].tick (b * 0.17f, cut, 1.4f); filter[3].tick (filter[2].lp, cut, 0.55f); b = filter[3].lp * decay;
                        break;
                    }
                }
                l[i] += a * e * (kind == organ ? left : 1.0f);
                r[i] += b * e * (kind == organ ? right : 1.0f);
            }
        }
        if ((! held && env < 2.0e-5f) || level < 1.0e-3f) on = false;
    }

private:
    double speed = 0;
    float cut = 0.1f, extra = 0;
};

//==============================================================================
class Swoon : public Plugin
{
public:
    Swoon() : Plugin (makeInfo()), shelf (swoon_sounds::getNamedResource, { "rhodes", "grand", "felt", "fm", "guitar", "vibes", "strings" }) { for (auto& s : lit) s = 0; }
    std::unique_ptr<Canvas> createCanvas() override;

    std::atomic<uint8_t> lit[128];                    // notes sounding now, for the picture
    std::atomic<int> fromWindow { -1 };               // key held with the mouse
    std::atomic<int> lastKey { -1 };
    std::atomic<unsigned> lowKeys { 0 }, lastMods { 0 };
    std::atomic<bool> lastPlain { false };

    int firstMode() const { static constexpr int at[4] { -1, 24, 36, 48 }; return at[(int) val (keyMode)]; }   // the lowest of the held keys
    Built build (int note, unsigned mods, bool plain) const { return chordFor (note, (int) val (root), (int) val (scale), plain ? 0.0f : val (colour), val (strange), (int) val (shape), mods); }

    // What has been played, as a MIDI file: the last phrase only, or everything since the last long pause.
    juce::File played (bool phrase) const override
    {
        const uint32_t end = logged.load (std::memory_order_acquire);
        const double now = beats.load (std::memory_order_relaxed), bpm = std::max (1.0, tempo.load (std::memory_order_relaxed));
        // A phrase ends where the hands left the keys for two seconds, or a bar if that is shorter.
        const double pause = phrase ? std::clamp (2.0 * bpm / 60.0, 1.5, 4.0) : 16.0;
        auto at = [&] (uint32_t i) -> const Logged& { return log[i % kLog]; };

        // Forwards, so notes that are still held don't count as a pause.
        uint32_t begin = end > kLog - 8 ? end - (kLog - 8) : 0;
        int open = 0;
        double silentSince = -1.0e9;
        for (uint32_t i = begin; i < end; ++i)
        {
            const auto& e = at (i);
            if (e.velocity > 0)
            {
                if (open == 0 && e.at - silentSince > pause) begin = i;
                ++open;
            }
            else if (open > 0 && --open == 0)
                silentSince = e.at;
        }
        while (begin < end && at (begin).velocity == 0) ++begin;
        if (begin >= end) return {};

        // On the project's grid if it was running, otherwise from the first note.
        const auto& first = at (begin);
        const double bar = std::max (1.0, barLength.load (std::memory_order_relaxed));
        const double lead = first.song > -1.0e8 ? std::max (0.0, first.song - std::floor ((first.song + 0.12) / bar) * bar) : 0.0;
        auto tick = [&] (double t) { return std::max (0.0, std::round ((t - first.at + lead) * 960)); };
        juce::MidiMessageSequence track;
        track.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60.0e6 / bpm)));
        int ringing[128] {};
        double finish = 0;
        for (uint32_t i = begin; i < end; ++i)
        {
            const auto& e = at (i);
            if (e.velocity == 0 && ringing[e.note] == 0) continue;
            ringing[e.note] += e.velocity > 0 ? 1 : -1;
            finish = std::max (finish, tick (e.at));
            track.addEvent (e.velocity > 0 ? juce::MidiMessage::noteOn (1, e.note, e.velocity) : juce::MidiMessage::noteOff (1, e.note), tick (e.at));
        }
        for (int k = 0; k < 128; ++k)
            for (; ringing[k] > 0; --ringing[k])
            {
                finish = std::max (finish, std::min (tick (now), finish + 4 * 960));
                track.addEvent (juce::MidiMessage::noteOff (1, k), finish);
            }
        track.updateMatchedPairs();
        track.addEvent (juce::MidiMessage::endOfTrack(), std::ceil (finish / (960 * bar) - 0.05) * 960 * bar);
        juce::MidiFile midi;
        midi.setTicksPerQuarterNote (960);
        midi.addTrack (track);
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("LibreDSP").getChildFile (phrase ? "Swoon last phrase.mid" : "Swoon session.mid");
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        if (auto stream = file.createOutputStream()) midi.writeTo (*stream, 0);
        return file;
    }

private:
    struct Held { int key = -1, count = 0, skip = 0, step = 0, lastStep = -1; float velocity = 0; int notes[kMost] {}; bool down = false, first = false, played = false, plain = false; uint32_t order = 0; };   // skip: 1 if the bass holds its own note
    struct Due { int64_t at = -1; int note = 0, owner = -1; float velocity = 0; uint32_t id = 0; };   // velocity 0: note off, for the note started with the same id

    bool keepAwake() const override
    {
        for (auto& h : held) if (h.key >= 0) return true;
        for (auto& d : due) if (d.at >= 0) return true;
        return fromWindow.load (std::memory_order_relaxed) >= 0 || mouseKey >= 0;
    }

    void prepareDsp() override
    {
        for (auto& c : tape) c.prepare ((int) (0.06 * sr));
        shelf.prepare ((int) val (sound));
        room.prepare (sr);
        for (auto& h : held) h = {};
        pedal = false;
        clearModes();
        lastCount = 0;
        lastPressed = -1;
        mouseKey = -1;
    }

    void resetDsp() override
    {
        for (auto& t : tones) t.on = false;
        for (auto& c : tape) c.clear();
        room.reset();
        for (auto& f : colouring) f.reset();
        for (auto& o : owned) o = {};
        for (auto& d : due) d.at = -1;
        for (auto& c : counts) c = 0;
        for (auto& s : lit) s = 0;
        for (auto& h : held) h = {};
        depth.reset();
        clock = 0; quarter = 0; lfo = lfo2 = 0; reached = -1.0e9; starts = 0;
    }

    void noteEvent (const juce::MidiMessage& m, int offset) override
    {
        if (m.isNoteOn())
        {
            const int from = firstMode(), k = m.getNoteNumber() - from;
            if (m.getNoteNumber() < std::max (from, 24)) return;   // the few keys left of the marked ones on a big keyboard, ignored with Auto Chords too
            if (from >= 0 && k < kModes)
            {
                modeNote[k] = m.getNoteNumber();
                lowHeld |= 1u << k;
                lowKeys = lowHeld;
                Held* newest = nullptr;
                for (auto& h : held) if (h.key >= 0 && h.down && h.plain && (newest == nullptr || h.order > newest->order)) newest = &h;
                if (newest != nullptr) amend (*newest, offset);
            }
            else press (m.getNoteNumber(), m.getFloatVelocity(), offset, from >= 0);
        }
        else if (m.isNoteOff())
        {
            for (int k = 0; k < kModes; ++k)
                if (modeNote[k] == m.getNoteNumber()) { modeNote[k] = -1; lowHeld &= ~(1u << k); lowKeys = lowHeld; return; }
            for (auto& h : held) if (h.key == m.getNoteNumber() && h.down) { h.down = false; if (! pedal && val (latch) < 0.5f) letGo (h, offset); }
        }
        else if (m.isSustainPedalOn()) pedal = true;
        else if (m.isSustainPedalOff()) { pedal = false; if (val (latch) < 0.5f) for (auto& h : held) if (h.key >= 0 && ! h.down) letGo (h, offset); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { clearModes(); for (auto& h : held) if (h.key >= 0) letGo (h, offset); }
        else if (m.isPitchWheel()) { bend = std::exp2 ((float) (m.getPitchWheelValue() - 8192) / 8192.0f / 6.0f); send (m, offset); }
        else if (! m.isSustainPedalOn()) send (m, offset);
    }

    void clearModes() { lowHeld = 0; lowKeys = 0; for (auto& k : modeNote) k = -1; }

    // A mode key arrived while the chord was already sounding: change only the notes that differ.
    void amend (Held& h, int offset)
    {
        const auto b = build (h.key, lowHeld, true);
        lastMods.store (lowHeld, std::memory_order_relaxed);
        int fresh[kMost] {};
        const bool bass = val (bassNote) > 0.5f;
        const int count = voice (b, val (openness), val (smooth), bass, last, lastCount, false, fresh);
        auto in = [] (const int* notes, int n, int note) { return std::find (notes, notes + n, note) != notes + n; };
        const int how = (int) val (motion), skip = lowest (fresh, count, bass);
        const bool whole = how <= strumDown;
        if (whole || (h.skip > 0 && fresh[0] != h.notes[0]))
        {
            const int still = whole ? count : 0, mine = whole ? h.count : 0;
            for (auto& d : due) if (d.at >= 0 && d.owner == h.key && d.velocity > 0 && ! in (fresh, still, d.note)) d.at = -1;
            for (auto& s : owned) if (s.owner == h.key && ! in (fresh, still, s.note)) { off (s.note, offset); s.owner = -1; }
            for (int i = 0; i < (whole ? count : 1); ++i)
                if (! in (h.notes, mine, fresh[i])) plan (offset, fresh[i], h.velocity * 0.9f, h.key);
        }
        h.count = count;
        h.skip = how > strumDown && how < pulse ? skip : 0;
        std::copy_n (fresh, count, h.notes);
        keepLast (h, skip);
    }

    // 1 if the first note is the bass, which doesn't take part in the next chord's voice leading.
    static int lowest (const int* notes, int count, bool bass) { return bass && count > 1 && notes[1] - notes[0] > 2 && notes[0] < 44 ? 1 : 0; }
    void keepLast (const Held& h, int skip) { lastCount = h.count - skip; std::copy_n (h.notes + skip, lastCount, last); }

    void press (int key, float velocity, int offset, bool plain)
    {
        if (val (latch) > 0.5f && ! pedal && std::none_of (held, held + 8, [] (auto& h) { return h.key >= 0 && h.down; }))
            for (auto& h : held) if (h.key >= 0) letGo (h, offset);   // the next chord replaces the latched one
        for (auto& h : held) if (h.key == key) letGo (h, offset);
        Held* slot = nullptr;
        bool alone = true;
        for (auto& h : held) { if (h.key < 0 && slot == nullptr) slot = &h; alone &= h.key < 0; }
        if (slot == nullptr) { letGo (held[0], offset); slot = &held[0]; }
        auto& h = *slot;
        const unsigned mods = plain ? lowHeld : 0;
        const auto b = build (key, mods, plain);
        lastPlain.store (plain, std::memory_order_relaxed);
        lastMods.store (mods, std::memory_order_relaxed);
        h = {};
        h.plain = plain;
        h.key = key;
        h.down = true;
        h.velocity = velocity;
        h.count = voice (b, val (openness), val (smooth), val (bassNote) > 0.5f, last, lastCount, lastPressed >= 0 && std::abs (key - lastPressed) > 7, h.notes);
        lastPressed = key;
        h.order = ++presses;
        h.first = alone;
        const int skip = lowest (h.notes, h.count, val (bassNote) > 0.5f);
        keepLast (h, skip);
        lastKey.store (key, std::memory_order_relaxed);

        const int how = (int) val (motion);
        if (alone && ! transport.playing) quarter = 0;
        if (how <= strumDown)
        {
            const double gap = 0.001 * val (strum) * sr;
            for (int i = 0; i < h.count; ++i)
            {
                const int order = how == strumDown ? h.count - 1 - i : i;
                // Strums speed up a little on the way, and the top note sings.
                const double wait = gap * i * (1.0 - 0.03 * i);
                plan (offset + (int64_t) wait, h.notes[order], velocity * (order == h.count - 1 ? 1.0f : 0.86f) * (0.96f + 0.08f * rng.uni()), key);
            }
        }
        else
        {
            // Waits for the clock, except for the bass under an arp.
            h.skip = how < pulse ? skip : 0;
            if (h.skip > 0) plan (offset, h.notes[0], velocity * 0.9f, key);
        }
    }

    void letGo (Held& h, int offset)
    {
        const int key = h.key;
        h = {};
        for (auto& d : due)
            if (d.at >= 0 && d.owner == key && d.velocity > 0) d.at = -1;
        for (auto& s : owned)
            if (s.owner == key) { off (s.note, offset); s.owner = -1; }
        for (auto& d : due) if (d.at >= 0 && d.owner == key) d.at = -1;
    }

    void step (Held& h, int how, double beat, int offset, int64_t lasting)
    {
        // Loudest on the beat, softer between.
        const double part = beat - std::floor (beat + 1.0e-6);
        const float accent = (how == offbeats || part < 0.01 ? 1.0f : std::fabs (part - 0.5) < 0.01 ? 0.86f : 0.74f) * (0.97f + 0.06f * rng.uni());
        const auto id = ++serial;
        auto one = [&] (int note, float v) { plan (offset, note, v, h.key, id); plan (offset + std::max<int64_t> (32, lasting), note, 0, h.key, id); };
        h.played = true;
        if (how >= pulse)
        {
            for (int i = 0; i < h.count; ++i) one (h.notes[i], h.velocity * accent);
            return;
        }
        const int n = h.count - h.skip, range = n * (1 + (int) val (octaves)), s = h.step++;
        int i = 0;
        switch (how)
        {
            case arpUp:      i = s % range; break;
            case arpDown:    i = range - 1 - s % range; break;
            case arpUpDown:  { const int around = std::max (1, 2 * range - 2), j = s % around; i = j < range ? j : around - j; break; }
            case arpOutside: { const int j = s % range; i = j % 2 == 0 ? j / 2 : range - 1 - j / 2; break; }
            case arpThumb:   { const int order[4] { 0, n - 1, n / 2, n - 1 }; i = order[s % 4] + n * ((s / 4) % (range / n)); break; }
            default:         { i = (int) (rng.uni() * 0.9999f * (float) range); if (i == h.lastStep) i = (i + 1 + (int) (rng.uni() * 0.9999f * (float) std::max (1, range - 1))) % range; break; }
        }
        h.lastStep = i;
        int note = h.notes[h.skip + i % n] + 12 * (i / n);
        while (note > 108) note -= 12;
        one (note, h.velocity * accent);
    }

    void plan (int64_t wait, int note, float velocity, int owner, uint32_t id = 0)
    {
        for (auto& d : due) if (d.at < 0) { d = { clock + wait, note, owner, velocity, id }; return; }
    }

    void on (int note, float velocity, int owner, int offset, uint32_t id)
    {
        for (auto& s : owned) if (s.owner == owner && s.note == note) { off (note, offset); s.owner = -1; }
        if (counts[note] > 0) send (juce::MidiMessage::noteOff (1, note), offset);
        ++counts[note];
        send (juce::MidiMessage::noteOn (1, note, std::clamp (velocity, 0.02f, 1.0f)), offset);
        remember (note, velocity);
        for (auto& s : owned) if (s.owner < 0) { s = { note, owner, id }; break; }
        lit[note].store (1, std::memory_order_relaxed);
        if (starts < 64) queue[starts++] = { note, velocity, offset };
    }

    void off (int note, int offset)
    {
        if (counts[note] == 0 || --counts[note] > 0) return;
        send (juce::MidiMessage::noteOff (1, note), offset);
        remember (note, 0);
        lit[note].store (0, std::memory_order_relaxed);
        if (starts < 64) queue[starts++] = { note, 0, offset };
    }

    void remember (int note, float velocity)
    {
        const auto i = logged.load (std::memory_order_relaxed);
        log[i % kLog] = { beats.load (std::memory_order_relaxed), transport.playing ? transport.ppq - transport.bar + transport.barLength * std::round (transport.bar / transport.barLength) : -1.0e9, note, velocity };
        logged.store (i + 1, std::memory_order_release);
    }

    void render (float* l, float* r, int n) override
    {
        if (const int from = firstMode(); from != modesFrom) { if (modesFrom != -2) clearModes(); modesFrom = from; }
        if (const int k = fromWindow.load (std::memory_order_relaxed); k != mouseKey)
        {
            if (mouseKey >= 0) for (auto& h : held) if (h.key == mouseKey) letGo (h, 0);
            mouseKey = k;
            if (k >= 0) press (k, 0.75f, 0, false);
        }

        // Arps and pulses, on the project's beat when it runs and on their own when it doesn't.
        const int how = (int) val (motion);
        const double perSample = transport.bpm / 60.0 / sr;
        double q0 = transport.playing ? transport.ppq : quarter;
        const double q1 = q0 + n * perSample;
        if (std::fabs (q0 - reached) < 1.0e-3) q0 = reached;   // hosts round their positions. Don't let a step fall between two blocks, or into both.
        reached = q1;
        if (val (latch) < 0.5f && ! pedal)
            for (auto& h : held) if (h.key >= 0 && ! h.down) letGo (h, 0);
        Held* top = nullptr;   // with several keys down, the newest one moves
        for (auto& h : held) if (h.key >= 0 && (top == nullptr || h.order > top->order)) top = &h;
        if (how > strumDown && top != nullptr)
        {
            const double length = rates[(int) val (rate)], shift = how == offbeats ? 0.5 * length : 0;
            const auto from = (int64_t) std::floor ((q0 - shift) / length) - 1;
            bool played = false;
            double before = -1.0e9;
            for (auto k = from; k <= from + 3; ++k)
            {
                const double at = (double) k * length + shift + ((k & 1) != 0 ? 0.36 * val (swing) * length : 0.0);
                if (at < q0) before = std::max (before, at);
                if (at >= q0 && at < q1)
                {
                    step (*top, how, (double) k * length, std::clamp ((int) ((at - q0) / perSample), 0, n - 1), (int64_t) (length * val (hold) / perSample));
                    played = true;
                }
            }
            // The first chord, a touch late: play it now instead of leaving a hole.
            if (! played && ! top->played && top->first && transport.playing && how != offbeats && q0 - before < 0.4 * length)
                step (*top, how, 0, 0, (int64_t) (length * val (hold) / perSample));
        }
        quarter += n * perSample;
        beats.store (beats.load (std::memory_order_relaxed) + n * perSample, std::memory_order_relaxed);
        tempo.store (transport.bpm, std::memory_order_relaxed);
        barLength.store (transport.barLength, std::memory_order_relaxed);

        // In order of time, endings first.
        for (;;)
        {
            Due* next = nullptr;
            for (auto& d : due)
                if (d.at >= 0 && d.at < clock + n && (next == nullptr || d.at < next->at || (d.at == next->at && d.velocity == 0 && next->velocity > 0))) next = &d;
            if (next == nullptr) break;
            const auto d = *next;
            next->at = -1;
            const int offset = (int) std::max<int64_t> (0, d.at - clock);
            if (d.velocity > 0) on (d.note, d.velocity, d.owner, offset, d.id);
            else for (auto& s : owned) if (s.owner == d.owner && s.note == d.note && s.id == d.id) { off (d.note, offset); s.owner = -1; break; }
        }
        clock += n;

        std::fill_n (l, n, 0.0f);
        std::fill_n (r, n, 0.0f);
        const int kind = (int) val (sound);
        const auto* pack = kind <= strings ? shelf.get (kind, isNonRealtime()) : nullptr;
        std::stable_sort (queue, queue + starts, [] (auto& a, auto& b) { return a.offset < b.offset; });
        const float amount = val (wobble);
        lfo += 0.7f * (float) n / (float) sr; lfo -= std::floor (lfo);
        lfo2 += 5.3f * (float) n / (float) sr; lfo2 -= std::floor (lfo2);
        int done = 0;
        auto run = [&] (int until)
        {
            if (kind != notesOnly && until > done)
                for (auto& t : tones) if (t.on) t.add (l + done, r + done, until - done, kind, sr, val (soft), val (ring), val (tone), bend);
            done = std::max (done, until);
        };
        for (int i = 0; i < starts; ++i)
        {
            run (queue[i].offset);
            if (queue[i].velocity > 0)
            {
                Tone* t = nullptr;
                for (auto& v : tones) if (v.on && v.note == queue[i].note) v.leave();
                for (auto& v : tones) if (! v.on) { t = &v; break; }
                if (t == nullptr) { t = &tones[0]; for (auto& v : tones) if (v.env * v.level < t->env * t->level) t = &v; }
                if (kind <= strings && pack == nullptr) continue;
                t->start (queue[i].note, queue[i].velocity, rng, pack != nullptr ? &pack->pick (queue[i].note, queue[i].velocity, 0) : nullptr, pack);
            }
            else
                for (auto& v : tones) if (v.on && v.note == queue[i].note) v.held = false;
        }
        run (n);
        starts = 0;
        if (kind == notesOnly) return;

        // The synths have Tone in their filters. Recordings get it here: dull below the middle, airy above.
        const float bright = val (tone);
        if (kind <= strings)
        {
            const float g = Svf::coef (bright < 0.5f ? 700.0f * std::exp2 (9.4f * bright) : 2600.0f, sr), lift = 1.1f * std::max (0.0f, bright - 0.5f) * 2;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    float& x = c == 0 ? l[i] : r[i];
                    colouring[c].tick (x, g, 1.414f);
                    x = bright < 0.5f ? colouring[c].lp : x + lift * colouring[c].hp;
                }
        }

        // Chorus that turns into a failing tape machine, then the room.
        const float quick = std::sin (kTau * lfo2);
        depth.set ((float) sr * 0.001f * (1.6f * amount + 3.2f * amount * amount * amount * (0.7f + 0.5f * quick)), ctl, n);
        const float wet = std::min (0.5f, 0.9f * amount);
        for (int i = 0; i < n; ++i)
        {
            const float d = depth.next();
            const float part = (float) i / (float) n * 0.7f * (float) n / (float) sr;
            const float turn = kTau * (lfo + part - 0.7f * (float) n / (float) sr);
            tape[0].push (l[i]); tape[1].push (r[i]);
            const float base = 0.004f * (float) sr + 1.6f * depth.v;
            const float cl = tape[0].read (base + d * std::sin (turn)), cr = tape[1].read (base + d * std::sin (turn + 1.9f));
            // Past halfway the straight sound goes away and only the tape is left.
            const float straight = 1.0f - smoothstep (clamp01 (amount * 2 - 1));
            l[i] = l[i] * straight * (1 - wet) + cl * (wet + (1 - wet) * (1 - straight));
            r[i] = r[i] * straight * (1 - wet) + cr * (wet + (1 - wet) * (1 - straight));
        }
        const float size = val (space);
        room.run (l, r, n, 1.1f * std::pow (size, 1.3f), 0.25f + 0.75f * size, 0.5f + 5.5f * size * size, 5200);
        for (int i = 0; i < n; ++i)
            for (float* x : { l + i, r + i }) *x = *x * 1.35f / std::sqrt (1 + *x * *x * 1.8f);
    }

    struct Start { int note; float velocity; int offset; };
    struct Owned { int note = 0, owner = -1; uint32_t id = 0; };
    static constexpr uint32_t kLog = 8192;
    struct Logged { double at, song; int note; float velocity; };   // beats since the plugin was loaded, and in the project if it was running

    Shelf shelf;

    Tone tones[40];
    Held held[8];
    Due due[256];
    Owned owned[128];
    Start queue[64] {};
    Logged log[kLog] {};
    std::atomic<uint32_t> logged { 0 };
    int counts[128] {}, last[kMost] {}, lastCount = 0, starts = 0, mouseKey = -1;
    unsigned lowHeld = 0;
    int modeNote[kModes] { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, modesFrom = -2, lastPressed = -1;
    bool pedal = false;
    int64_t clock = 0;
    double quarter = 0, reached = -1.0e9;
    std::atomic<double> beats { 0 }, tempo { 120 }, barLength { 4 };
    uint32_t serial = 0, presses = 0;
    float bend = 1, lfo = 0, lfo2 = 0;
    Ring tape[2];
    Room room;
    Svf colouring[2];
    Ctl depth;
    Rng rng;
};

//==============================================================================
struct SwoonCanvas : Canvas
{
    explicit SwoonCanvas (Swoon& s) : Canvas (s), swoon (s), rootBox (s, "root"), scaleBox (s, "scale"), soundBox (s, "sound"), motionBox (s, "motion"), rateBox (s, "rate"), octaveBox (s, "octaves"), keysBox (s, "keys"), gateBar (s, "gate"), swingBar (s, "swing"), bass (s, "bass", "Bass"), latched (s, "latch", "Latch"),
        dragLast (s.info.theme, "Drag last phrase", "Drag only the last thing you played into the project as MIDI: everything since you last lifted your hands for a couple of seconds.", [&s] { return s.played (true); }),
        dragAll (s.info.theme, "Drag everything", "Drag all of it as MIDI, short pauses included, back to the last time you stopped for four bars.", [&s] { return s.played (false); })
    {
        for (auto* c : std::initializer_list<juce::Component*> { &rootBox, &scaleBox, &soundBox, &motionBox, &rateBox, &octaveBox, &keysBox, &gateBar, &swingBar, &bass, &latched, &dragLast, &dragAll }) addAndMakeVisible (*c);
        getProperties().set ("hint", "Click a key to hear its chord. The buttons force a kind of chord. On your own keyboard, hold the marked keys and add them up.");
    }

    void resized() override
    {
        auto top = getLocalBounds().reduced (22, 0).withTrimmedTop (12).removeFromTop (26);
        rootBox.setBounds (top.removeFromLeft (92));    top.removeFromLeft (8);
        scaleBox.setBounds (top.removeFromLeft (134));  top.removeFromLeft (8);
        soundBox.setBounds (top.removeFromLeft (142));  top.removeFromLeft (8);
        bass.setBounds (top.removeFromLeft (58));
        dragAll.setBounds (top.removeFromRight (140));  top.removeFromRight (8);
        dragLast.setBounds (top.removeFromRight (146));
        auto moves = getLocalBounds().reduced (22, 0).withTrimmedTop (46).removeFromTop (26);
        motionBox.setBounds (moves.removeFromLeft (150)); moves.removeFromLeft (8);
        rateBox.setBounds (moves.removeFromLeft (112));   moves.removeFromLeft (8);
        octaveBox.setBounds (moves.removeFromLeft (106)); moves.removeFromLeft (8);
        gateBar.setBounds (moves.removeFromLeft (118));   moves.removeFromLeft (8);
        swingBar.setBounds (moves.removeFromLeft (118));  moves.removeFromLeft (8);
        latched.setBounds (moves.removeFromLeft (62));    moves.removeFromLeft (8);
        keysBox.setBounds (moves);
    }

    juce::Rectangle<float> board() const { return getLocalBounds().toFloat().reduced (22, 0).withTrimmedTop (184).withTrimmedBottom (12); }
    juce::Rectangle<float> button (int i) const { return { 878.0f - 52.0f * (float) (kModes + 1 - i) + 4, 114, 48, 34 }; }
    int modeAt (int note) const { const int from = swoon.firstMode(), k = note - from; return from >= 0 && k >= 0 && k < kModes ? k : -1; }

    static constexpr int kFirst = 24, kWhites = 42;   // six octaves
    static int white (int i) { static constexpr int w[7] { 0, 2, 4, 5, 7, 9, 11 }; return kFirst + 12 * (i / 7) + w[i % 7]; }
    static bool isBlack (int n) { const int p = n % 12; return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }
    juce::Rectangle<float> keyArea (int n) const
    {
        const auto b = board();
        const float w = b.getWidth() / kWhites;
        static constexpr float slot[12] { 0, 0.65f, 1, 1.75f, 2, 3, 3.62f, 4, 4.7f, 5, 5.78f, 6 };
        const float x = b.getX() + w * (7.0f * (float) ((n - kFirst) / 12) + slot[n % 12]);
        return isBlack (n) ? juce::Rectangle<float> (x, b.getY(), w * 0.6f, b.getHeight() * 0.6f) : juce::Rectangle<float> (x, b.getY(), w - 1.5f, b.getHeight());
    }
    int keyAt (juce::Point<float> p) const
    {
        for (int black : { 1, 0 })
            for (int n = kFirst; n <= white (kWhites - 1); ++n)
                if (isBlack (n) == (black == 1) && keyArea (n).contains (p)) return n;
        return -1;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        g.fillAll (t.ground.interpolatedWith (juce::Colours::black, 0.16f));

        const int last = swoon.lastKey.load();
        const auto built = last >= 0 ? swoon.build (last, swoon.lastMods.load(), swoon.lastPlain.load()) : Built();
        g.setColour (t.ink);
        g.setFont (serif (46.0f));
        g.drawText (last >= 0 ? built.name() : juce::String ("Press a key"), juce::Rectangle<float> (22, 94, 232, 70), juce::Justification::centredLeft);

        const int forced = (int) swoon.val (shape);
        const unsigned lowKeys = swoon.lowKeys.load();
        g.setFont (sans (15.0f));
        for (int i = 0; i <= kModes; ++i)
        {
            const bool on = (i == forced && (i > 0 || lowKeys == 0)) || (i > 0 && (lowKeys >> (i - 1) & 1u) != 0);
            g.setColour (on ? t.accent : t.ink.withAlpha (button (i).contains (getMouseXYRelative().toFloat()) ? 0.22f : 0.12f));
            g.fillRoundedRectangle (button (i), 3);
            g.setColour (on ? t.ground : t.ink);
            g.drawText (shapeNames[i], button (i), juce::Justification::centred);
        }

        const auto& s = scales[(int) swoon.val (scale)];
        const int key = (int) swoon.val (root);
        for (int black : { 0, 1 })
            for (int n = kFirst; n <= white (kWhites - 1); ++n)
            {
                if (isBlack (n) != (black == 1)) continue;
                const auto area = keyArea (n);
                const bool lit = swoon.lit[n].load() != 0, mine = inScale (((n - key) % 12 + 12) % 12, s) >= 0;
                g.setColour (lit ? t.accent : black == 1 ? t.ground.interpolatedWith (juce::Colours::black, 0.55f) : t.ink.withMultipliedBrightness (mine ? 1.0f : 0.72f));
                g.fillRoundedRectangle (area, 2);
                if (const int k = modeAt (n); k >= 0)
                {
                    // Keys that change the chord carry the name of what they do.
                    const bool down = k + 1 == forced || (lowKeys >> k & 1u) != 0;
                    g.setColour (down ? t.accent : black == 1 ? t.ground.interpolatedWith (juce::Colours::black, 0.30f) : t.ink.interpolatedWith (t.ground, 0.38f));
                    g.fillRoundedRectangle (area, 2);
                    if (black == 1) { g.setColour (t.ground.interpolatedWith (juce::Colours::black, 0.16f)); g.drawRoundedRectangle (area, 2, 1.5f); }
                    if (lit) { g.setColour (t.accent); g.fillRect (area.withTop (area.getBottom() - 5)); }
                    juce::Graphics::ScopedSaveState keep (g);
                    g.setColour (black == 1 && ! down ? t.ink : t.ground.interpolatedWith (juce::Colours::black, 0.4f));
                    g.setFont (sans (14.0f));
                    const auto spot = area.withTop (area.getBottom() - 60).withTrimmedBottom (10);
                    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, spot.getCentreX(), spot.getCentreY()));
                    g.drawText (shapeNames[k + 1], juce::Rectangle<float> (spot.getHeight(), 18).withCentre (spot.getCentre()), juce::Justification::centredLeft);
                    continue;
                }
                if (black == 1) { g.setColour (t.ground.interpolatedWith (juce::Colours::black, 0.16f)); g.drawRoundedRectangle (area, 2, 1.5f); }
                if (mine && ! lit)
                {
                    g.setColour ((black == 1 ? t.ink : t.ground).withAlpha ((n - key) % 12 == 0 ? 0.95f : 0.4f));
                    g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre ({ area.getCentreX(), area.getBottom() - 11 }));
                }
                if (n % 12 == key && black == 0 && ! lit)
                {
                    g.setColour (t.ground);
                    g.setFont (sans (14.0f));
                    g.drawText (noteName (n), area.withTrimmedBottom (18).removeFromBottom (18), juce::Justification::centred);
                }
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto choose = [&] (int i) { plugin.setParam ("shape", i == (int) swoon.val (shape) ? 0.0f : (float) i); };
        for (int i = 0; i <= kModes; ++i)
            if (button (i).contains (e.position)) { choose (i); return; }
        const int key = keyAt (e.position);
        if (const int k = modeAt (key); key >= 0 && k >= 0) { choose (k + 1); return; }
        swoon.fromWindow = key;
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (swoon.fromWindow.load() >= 0) if (const int k = keyAt (e.position); k >= 0 && modeAt (k) < 0) swoon.fromWindow = k; }
    void mouseUp (const juce::MouseEvent&) override { swoon.fromWindow = -1; }
    ~SwoonCanvas() override { swoon.fromWindow = -1; }

    Swoon& swoon;
    Picker rootBox, scaleBox, soundBox, motionBox, rateBox, octaveBox, keysBox;
    Bar gateBar, swingBar;
    Switch bass, latched;
    Handle dragLast, dragAll;
};

std::unique_ptr<Canvas> Swoon::createCanvas() { return std::make_unique<SwoonCanvas> (*this); }
} // namespace

LDSP_EXPORT (Swoon)
