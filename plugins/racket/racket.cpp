// Racket: a drummer that hears the song. shared/listen.h works out what each bar is
// like, plan() writes a drum part for it one bar ahead, and Kit makes the sound.
// Everything it plays also goes out as notes, for any other drum instrument.
#include "player.h"
#include "racket_sounds.h"
#include "samples.h"

namespace
{
using namespace ldsp;

enum { spice, energy, busy, fills, lockIn, swing, loose, punch, room, kit, firstShared };
enum Drum { kick = 36, stick = 37, snare = 38, clap = 39, floorTom = 41, closed = 42, pedal = 44, lowTom = 45, open = 46, midTom = 47, crash = 49, highTom = 50, ride = 51, tambourine = 54, bell = 56, shaker = 70 };
enum { studioKit, bigKit, jazzKit, brushKit, dustyKit, eightKit, nineKit, trapKit, ironKit, notesOnly };

Info makeInfo()
{
    Info i;
    i.name = "Racket";
    i.theme = { juce::Colour (0xffe4572e), juce::Colour (0xff1b0f0b), juce::Colour (0xfffff1d6) };
    i.tailSeconds = 5;
    i.instrument = i.sidechain = true;
    i.notesIn = i.notesOut = true;
    i.canvasHeight = 322;
    i.params = {
        knob ("spice", "Spice", 0, 1, 0.25f, Unit::percent, "Conventional to strange. Ghost notes and rolls first, then odd accents, then beats that trip over themselves."),
        knob ("energy", "Energy", -1, 1, 0, Unit::percent, "It follows how big the song feels. This makes it hold back or go harder."),
        knob ("busy", "Busy", 0, 1, 0.45f, Unit::percent, "How many notes it plays."),
        knob ("fills", "Fills", 0, 1, 0.4f, Unit::percent, "How often it fills, and how long for. It always tries to fill into a new section."),
        knob ("lockin", "Lock In", 0, 1, 0.5f, Unit::percent, "How closely the kick follows the rhythm of the song instead of the style's own pattern."),
        knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Pushes every other sixteenth late, on top of what the style does already."),
        knob ("loose", "Loose", 0, 1, 0.3f, Unit::percent, "A machine at zero, a person in the middle, a late night at the top."),
        knob ("punch", "Punch", 0, 1, 0.35f, Unit::percent, "Squashes the kit and mixes that back under it. More weight and more of the room, without losing the hits."),
        knob ("room", "Room", 0, 1, 0.1f, Unit::percent, "Space around the kit, from a booth to a hall."),
        offPanel (choice ("kit", "Kit", { "Kit: Studio", "Kit: Big Room", "Kit: Jazz", "Kit: Brushes", "Kit: Dusty", "Kit: 808", "Kit: 909", "Kit: Trap", "Kit: Iron", "Notes only" }, 0, "The built-in sounds. Notes go out either way, for any other drum instrument. Play these from your own keys or pads too.")),
    };
    for (auto& p : playerParams()) i.params.push_back (p);
    auto s = [] (int style) { return (float) (style + 1); };
    i.presets = {
        { "Song Drummer", {}, "Everyday" },
        { "Just Keep Time", { { "spice", 0 }, { "busy", .2f }, { "fills", .1f }, { "lockin", .2f }, { "loose", .15f } }, "Everyday" },
        { "Plays The Riff", { { "spice", .2f }, { "busy", .5f }, { "fills", .4f }, { "lockin", 1 }, { "loose", .25f } }, "Everyday" },
        { "Held Back", { { "kit", jazzKit }, { "energy", -.6f }, { "spice", .15f }, { "busy", .25f }, { "fills", .2f }, { "punch", .15f } }, "Everyday" },
        { "Everything Louder", { { "kit", bigKit }, { "energy", .7f }, { "spice", .3f }, { "busy", .65f }, { "fills", .75f }, { "loose", .35f }, { "punch", .6f } }, "Everyday" },
        { "Radio Pop", { { "style", s (pop) }, { "kit", nineKit }, { "spice", .15f }, { "busy", .4f }, { "loose", .05f }, { "punch", .5f } }, "Styles" },
        { "Garage Rock", { { "style", s (rock) }, { "spice", .2f }, { "busy", .5f }, { "fills", .55f }, { "loose", .45f }, { "energy", .2f }, { "punch", .7f }, { "room", .25f } }, "Styles" },
        { "Post-Rock Climb", { { "style", s (postRock) }, { "kit", bigKit }, { "spice", .3f }, { "busy", .55f }, { "fills", .8f }, { "loose", .3f }, { "room", .3f } }, "Styles" },
        { "Pocket", { { "style", s (rnb) }, { "kit", dustyKit }, { "spice", .35f }, { "busy", .45f }, { "loose", .6f }, { "fills", .3f } }, "Styles" },
        { "Night Drive", { { "style", s (rnb) }, { "kit", eightKit }, { "spice", .3f }, { "busy", .4f }, { "loose", .15f }, { "fills", .25f }, { "room", .2f } }, "Styles" },
        { "Dusty Loop", { { "style", s (boomBap) }, { "kit", dustyKit }, { "spice", .2f }, { "busy", .35f }, { "loose", .5f }, { "fills", .15f }, { "punch", .5f } }, "Styles" },
        { "Dark Bounce", { { "style", s (trap) }, { "kit", trapKit }, { "spice", .4f }, { "busy", .5f }, { "loose", .05f }, { "fills", .35f } }, "Styles" },
        { "Cloud Trap", { { "style", s (trap) }, { "kit", eightKit }, { "spice", .55f }, { "busy", .35f }, { "loose", .1f }, { "fills", .3f }, { "room", .45f }, { "energy", -.2f } }, "Styles" },
        { "Four On The Floor", { { "style", s (house) }, { "kit", nineKit }, { "spice", .15f }, { "busy", .55f }, { "loose", .08f }, { "lockin", .2f }, { "punch", .5f } }, "Styles" },
        { "Break Science", { { "style", s (breaks) }, { "kit", dustyKit }, { "spice", .6f }, { "busy", .7f }, { "fills", .6f }, { "loose", .15f }, { "punch", .7f } }, "Styles" },
        { "Ghost Notes", { { "style", s (funk) }, { "spice", .5f }, { "busy", .65f }, { "loose", .35f }, { "lockin", .6f } }, "Styles" },
        { "Brushes At Closing", { { "style", s (slowBurn) }, { "kit", brushKit }, { "spice", .2f }, { "busy", .35f }, { "loose", .55f }, { "fills", .3f }, { "punch", .1f }, { "room", .15f } }, "Styles" },
        { "Trips Over Itself", { { "spice", .85f }, { "busy", .5f }, { "fills", .5f }, { "loose", .3f } }, "Strange" },
        { "Broken Machine", { { "kit", ironKit }, { "spice", 1 }, { "busy", .7f }, { "fills", .7f }, { "loose", 0 }, { "lockin", .7f } }, "Strange" },
        { "End Of The World", { { "style", s (postRock) }, { "kit", ironKit }, { "spice", .55f }, { "busy", .5f }, { "fills", 1 }, { "energy", .5f }, { "loose", .2f }, { "room", .7f } }, "Strange" },
        { "Hat Scientist", { { "style", s (trap) }, { "kit", trapKit }, { "spice", .9f }, { "busy", .8f }, { "fills", .6f }, { "loose", .05f } }, "Strange" },
        { "Seasick", { { "kit", dustyKit }, { "spice", .7f }, { "busy", .4f }, { "loose", 1 }, { "swing", .6f }, { "fills", .3f } }, "Strange" },
    };
    return i;
}

//==============================================================================
// One bar of sixteenths per string. Digits are how hard, '-' is nothing.
struct Groove
{
    const char* kick[3][2];   // quiet, normal, big; two of each
    const char* snare[2];     // quiet, then the rest
    const char* hat[3];
    int back[3];              // what plays the backbeat
    int top[3];               // what plays the time
    float swing, late;        // late: how far the backbeat sits behind, in sixteenths
    bool hands;               // a person with sticks rather than a machine
};

const Groove grooves[kStyles] {
    /* pop */      { { { "9-------8-------", "9-------9-------" }, { "9-------9-8-----", "9-----8-9-------" }, { "9-----8-9-8-----", "9--8--8---8-----" } },
                     { "----6-------6---", "----9-------9---" }, { "6---4---6---4---", "7-5-7-5-7-5-7-5-", "8-6-8-6-8-6-8-6-" }, { stick, snare, snare }, { closed, closed, closed }, 0, 0, true },
    /* rock */     { { { "9-------8-------", "9---------8-----" }, { "9-------9-8-----", "9-----8-9-------" }, { "9-8---8-9-8-----", "9-----8-9-8---7-" } },
                     { "----7-------7---", "----9-------9---" }, { "7---5---7---5---", "8-5-8-5-8-5-8-5-", "9-6-9-6-9-6-9-6-" }, { stick, snare, snare }, { closed, closed, ride }, 0, 0.02f, true },
    /* postRock */ { { { "8---------------", "8---------6-----" }, { "9-----7---------", "9---------8-----" }, { "9---8-8-9---8-8-", "9-8---8-9-8---8-" } },
                     { "----------------", "--------9-------" }, { "5---4---5---4---", "7-4-6-4-7-4-6-4-", "9---7---9---7---" }, { stick, snare, snare }, { ride, ride, crash }, 0, 0.03f, true },
    /* rnb */      { { { "8---------7-----", "8------6--------" }, { "9------6--8-----", "9--7------8--6--" }, { "9--7---7--9--6--", "9-----7--89-----" } },
                     { "----6-------6---", "----8-------8---" }, { "6---4---6---4---", "7-4-6-447-4-6-4-", "7454746474547464" }, { stick, snare, snare }, { closed, closed, closed }, 0.38f, 0.12f, true },
    /* boomBap */  { { { "8---------7-----", "8------7--------" }, { "9------7--9-----", "9-7-----7-8-----" }, { "9------7-89-----", "9-7----7--9--7--" } },
                     { "----7-------7---", "----9-------9---" }, { "7---5---7---5---", "8-5-8-5-8-5-8-5-", "8-5-8-548-5-8-5-" }, { stick, snare, snare }, { closed, closed, closed }, 0.5f, 0.08f, true },
    /* trap */     { { { "9---------------", "9---------7-----" }, { "9-----8---------", "9--8------8-----" }, { "9--8--8---8---8-", "9-----8---8--8--" } },
                     { "--------7-------", "--------9-------" }, { "6-----5-6-----5-", "7-5-7-5-7-5-7-5-", "8-5-85858-5-8585" }, { stick, clap, clap }, { closed, closed, closed }, 0, 0, false },
    /* house */    { { { "8---8---8---8---", "8---8---8---8---" }, { "9---9---9---9---", "9---9---9---9---" }, { "9---9---9---9---", "9---9---9---9-7-" } },
                     { "----------------", "----8-------8---" }, { "--5---5---5---5-", "4-7-4-7-4-7-4-7-", "5474547454745474" }, { stick, clap, clap }, { closed, open, open }, 0.1f, 0, false },
    /* breaks */   { { { "8---------7-----", "8---------------" }, { "9-8-------89----", "9---------9-----" }, { "9-8-------89----", "9-8---8---9---7-" } },
                     { "----6-------6---", "----9--3-4--9--4" }, { "6---4---6---4---", "7-5-7-5-7-5-7-5-", "8-6-8-6-8-6-8-6-" }, { stick, snare, snare }, { closed, closed, ride }, 0.06f, 0, true },
    /* funk */     { { { "9---------7-----", "9-----7---------" }, { "9-7---7---8--7--", "9------7--8-----" }, { "9-7---7---8--7--", "9--7--7-7-8--7--" } },
                     { "----7-------7---", "----9--3-3-39--3" }, { "7-4-7-4-7-4-7-4-", "7464746474647464", "8575857585758575" }, { stick, snare, snare }, { closed, closed, closed }, 0.15f, 0.02f, true },
    /* slowBurn */ { { { "8---------------", "8---------5-----" }, { "9---------7-----", "9------6--------" }, { "9--6------8-----", "9------7--8---6-" } },
                     { "----5-------5---", "----8-------8---" }, { "5---4---5---4---", "6-4-6-4-6-4-6-4-", "7-5-7-5-7-5-7-5-" }, { stick, snare, snare }, { ride, closed, ride }, 0.15f, 0.1f, true },
};

// The same idea for bars that are not four beats long.
const char* const waltzKick[3] { "9-----------", "9---------6-", "9-----7-8---" };
const char* const waltzSnare[3] { "----4---4---", "--------8---", "----9---9---" };
const char* const sixKick[3] { "9-----------", "9---------7-", "9---7-----8-" };
const char* const sixSnare[3] { "------6-----", "------9-----", "------9-----" };

//==============================================================================
struct DrumVoice
{
    Playback sound;
    int note = 0, age = 0;
    float level = 0, stop = 1, stopFall = 1;

    void fadeOut (float ms, double sr) { stopFall = std::min (stopFall, std::exp (-4600.0f / (ms * (float) sr))); }

    void add (float* l, float* r, int n, double step)
    {
        for (int i = 0; i < n && sound.on(); ++i)
        {
            float a, b;
            sound.next (step, a, b);
            stop *= stopFall;
            l[i] += a * level * stop;
            r[i] += b * level * stop;
        }
        age += n;
        if (stop < 1.0e-3f) sound.stop();
    }
};

// What a drum pad or a drum clip might send, as one of the sounds a kit has.
int nearestDrum (int note)
{
    switch (note)
    {
        case 35: return kick;
        case 40: return snare;
        case 43: return floorTom;
        case 48: return highTom;
        case 52: case 55: case 57: return crash;
        case 53: case 59: return ride;
        case 69: case 82: return shaker;
        default: return note;
    }
}

//==============================================================================
class Racket : public Player
{
public:
    Racket() : Player (makeInfo(), firstShared), shelf (racket_sounds::getNamedResource, { "studio", "bigroom", "jazz", "brushes", "dusty", "eight", "nine", "trap", "iron" }) {}
    std::unique_ptr<Canvas> createCanvas() override;
    int midiNote (const Hit& h, const Moment&) const override { return h.what; }
    int midiChannel() const override { return 10; }

    void plan (const Moment& m, std::vector<Hit>& out) const override
    {
        const auto& g = grooves[m.style];
        const float hot = val (spice), dense = val (busy), follow = m.alone ? 0.0f : val (lockIn), human = val (loose), fillWish = val (fills);
        const float e = clamp01 (m.energy + 0.5f * val (energy));
        const int tier = e < 0.36f ? 0 : e < 0.70f ? 1 : 2, slots = m.slots;
        const bool four = slots % 16 == 0 || (slots > 12 && m.beat == 4), slowTrap = m.style == trap && tempo() < 100;

        // Things decided once per section come back whenever that section does.
        const uint32_t part = seed (m.letter * 37 + m.style * 1009 + 11), here = seed (m.bar * 613 + 5);
        auto kept = [&] (int k) { return hash01 (part + (uint32_t) k * 2654435761u); };
        auto once = [&] (int k) { return hash01 (here + (uint32_t) k * 2654435761u); };
        const int phrase = ((m.inSection % 8) + 8) % 8;
        const float scale = 0.5f + 0.5f * e;

        struct Cell { float kick = 0, back = 0, top = 0; } cell[kSlots];
        auto digit = [] (char c) { return c == '-' ? 0.0f : (float) (c - '0') / 9.0f; };
        const int which = kept (1) < 0.5f ? 0 : 1;
        for (int s = 0; s < slots; ++s)
        {
            const int k = s % 16;
            if (four)
            {
                cell[s].kick = digit (g.kick[tier][which][k]);
                cell[s].back = digit (g.snare[tier == 0 ? 0 : 1][k]);
                if (slowTrap) cell[s].back = k == 4 || k == 12 ? 1.0f : 0.0f;
                cell[s].top = digit (g.hat[tier][k]);
            }
            else if (m.beat == 6)
            {
                cell[s].kick = digit (sixKick[tier][s % 12]);
                cell[s].back = digit (sixSnare[tier][s % 12]);
                cell[s].top = s % 6 == 0 ? 0.85f : s % 2 == 0 ? 0.5f : 0.0f;
            }
            else
            {
                cell[s].kick = digit (waltzKick[tier][s % 12]);
                cell[s].back = digit (waltzSnare[tier][s % 12]);
                cell[s].top = s % 4 == 0 ? 0.8f : s % 2 == 0 && tier > 0 ? 0.5f : 0.0f;
            }
            if (slowTrap && tier > 0 && s % 2 == 1) cell[s].top = std::max (cell[s].top, 0.45f);
        }

        // Lock in with the song: kicks land where its rhythm does, and leave where it does not.
        float push[kSlots] {};
        int strong = 0, weak = 0;
        for (int s = 0; s < slots; ++s)
        {
            push[s] = 0.55f * m.music.lowHit[s] + 0.45f * m.music.hit[s];
            strong += m.music.hit[s] > 0.55f;
            weak += m.music.hit[s] > 0.2f && m.music.hit[s] <= 0.55f;
        }
        if (tier > 0 && follow > 0 && m.style != house)
        {
            for (int s = 1; s < slots; ++s)
                if (cell[s].kick > 0 && push[s] < 0.12f && kept (40 + s) < 0.75f * follow * (s == slots / 2 ? 0.4f : 1.0f)) cell[s].kick = 0;
            for (int add = (int) std::lround (follow * (1 + 3.5f * dense)); --add >= 0;)
            {
                int best = -1;
                float top = 0.34f;
                for (int s = 1; s < slots; ++s)
                {
                    const bool nextTo = cell[s - 1].kick > 0 || (s + 1 < slots && cell[s + 1].kick > 0);
                    const float worth = push[s] * (s % 2 == 0 ? 1.0f : 0.72f) * (nextTo && dense < 0.7f ? 0.6f : 1.0f);
                    if (cell[s].kick == 0 && cell[s].back < 0.5f && worth > top) { top = worth; best = s; }
                }
                if (best < 0) break;
                cell[best].kick = 0.68f + 0.25f * push[best];
            }
        }

        // How many notes.
        for (int s = 0; s < slots; ++s)
        {
            if (dense < 0.3f && s % m.beat != 0 && ! (m.style == house && s % 4 == 2) && kept (80 + s) > dense * 3.0f) cell[s].top = 0;
            if (dense > 0.6f && cell[s].top == 0 && tier > 0 && kept (80 + s) < (dense - 0.6f) * 2.2f) cell[s].top = 0.32f;
            if (dense < 0.2f && s % 2 == 1) cell[s].kick = 0;
        }

        // Spice, from a touch of it to far too much.
        const bool answer = m.inSection % 2 != 0;
        if (hot > 0.12f && answer)
            for (int s = slots / 2 + 1; s < slots; ++s)
                if (cell[s].kick > 0 && kept (120 + s) < 0.7f * hot)
                {
                    const int to = std::clamp (s + (kept (140 + s) < 0.5f ? -1 : 1), 1, slots - 1);
                    if (cell[to].back < 0.5f) { cell[to].kick = cell[s].kick; cell[s].kick = 0; }
                    break;
                }
        if (hot > 0.5f && tier > 0 && kept (160) < (hot - 0.45f) * 1.8f && (answer || hot > 0.8f))
            for (int s = slots - 1; s > slots / 3; --s)
                if (cell[s].back > 0.5f)   // the last backbeat turns up early or late
                {
                    static constexpr int moves[4] { -1, 2, -2, 1 };
                    const int to = std::clamp (s + moves[(int) (kept (161) * 3.99f)], 0, slots - 1);
                    std::swap (cell[s].back, cell[to].back);
                    break;
                }
        const int cycle = hot > 0.6f && kept (170) < (hot - 0.5f) * 1.6f ? (kept (171) < 0.6f ? 3 : 5) : 0;
        if (cycle > 0 && tier > 0)
            for (int s = 0; s < slots; ++s)   // hats that go round in threes or fives, over the bar line
                cell[s].top = (s + std::max (0, m.inSection) * slots) % cycle == 0 ? 0.9f : (dense > 0.5f ? 0.3f : 0.0f);

        const size_t first = out.size();
        auto add = [&] (float at, int what, float v, float length = 0.5f) { if (v > 0.02f && out.size() < 900) out.push_back ({ at, length, what, std::min (1.0f, v), 0, 0 }); };
        const int back = slowTrap || tier > 0 ? g.back[tier == 0 ? 1 : tier] : g.back[0];
        const int rolls = (int) std::lround (hot * (m.style == trap ? 2.6f : 1.3f) * (0.5f + dense));
        int rollAt[3] { -1, -1, -1 };
        for (int k = 0; k < std::min (3, rolls); ++k)
            if ((k == 0 ? kept (200 + phrase % 4) : once (200 + k)) < 0.45f + 0.5f * hot) rollAt[k] = 2 * (int) (kept (210 + k + 5 * (phrase % 4)) * (float) slots * 0.499f);

        for (int s = 0; s < slots; ++s)
        {
            const auto& c = cell[s];
            add ((float) s, kick, c.kick * scale);
            add ((float) s, back, c.back * scale * (c.back < 0.5f ? 0.8f : 1.0f));
            if (c.back > 0.5f && tier == 2 && hot > 0.3f && g.hands == false) add ((float) s, snare, 0.6f * scale);
            float top = c.top * scale * (m.style == house ? 0.95f : 0.85f);
            int cymbal = g.top[tier];
            if (m.style == house) cymbal = s % 4 == 2 ? (tier == 0 ? closed : open) : closed;
            else if (cymbal == closed && top > 0 && s == slots - 2 && (tier == 2 || kept (220) < hot) && phrase % 2 == 1) cymbal = open;
            else if (cymbal == closed && top > 0 && s % 4 == 2 && kept (230 + s) < 0.30f * hot) cymbal = open;
            const bool rolled = s == rollAt[0] || s == rollAt[1] || s == rollAt[2];
            if (rolled && cymbal != crash)
            {
                static constexpr int counts[4] { 3, 4, 6, 8 };
                const int count = counts[(int) (once (240 + s) * (1.6f + 2.3f * hot))];
                const bool rising = once (250 + s) < 0.5f;
                for (int k = 0; k < count; ++k) add ((float) s + 2.0f * (float) k / (float) count, closed, (0.35f + 0.4f * (float) (rising ? k : count - 1 - k) / (float) count) * scale, 0.2f);
                cell[std::min (slots - 1, s + 1)].top = 0;
            }
            else
                add ((float) s, cymbal, top, cymbal == open ? 1.5f : 0.5f);
            // Ghost notes keep the hands moving between the real ones.
            if (g.hands && tier > 0 && c.back == 0 && c.kick == 0 && s % 4 != 0 && kept (260 + s + (answer ? 40 : 0)) < 0.55f * hot * (0.4f + dense) * (s % 2 == 1 ? 1.0f : 0.5f)) add ((float) s, snare, (0.2f + 0.14f * once (270 + s)) * scale, 0.3f);
            if (tier == 2 && dense > 0.5f && ! g.hands && s % 2 == 0) add ((float) s, shaker, (s % 4 == 2 ? 0.5f : 0.3f) * scale, 0.3f);
            if (tier == 2 && g.hands && (m.style == pop || m.style == funk || m.style == rock) && kept (280) < 0.25f + 0.5f * dense && s % 4 == 2) add ((float) s, tambourine, 0.5f * scale, 0.5f);   // big choruses like a tambourine
        }
        if (g.top[tier] == ride && tier > 0 && dense > 0.3f)   // the foot keeps the hat going under the ride
            for (int s = m.beat; s < slots; s += 2 * m.beat) add ((float) s, pedal, 0.45f * scale);

        // When the band plays stabs, play them too.
        if (follow > 0.35f && tier > 0 && strong >= 2 && strong <= 4 && weak <= 2 && g.hands)
            for (int s = 0; s < slots; ++s)
                if (m.music.hit[s] > 0.55f && cell[s].back < 0.5f)
                {
                    if (cell[s].kick == 0) add ((float) s, kick, 0.85f * scale);
                    if (tier == 2 && s != 0) add ((float) s, crash, 0.6f * scale, 2);
                }

        auto clear = [&] (float from, float to, bool kicksToo)
        {
            out.erase (std::remove_if (out.begin() + (long) first, out.end(), [&] (auto& h) { return h.at >= from - 0.01f && h.at < to && (kicksToo || h.what != kick); }), out.end());
        };

        // A slice gets stuck and repeats.
        if (hot > 0.72f && tier > 0 && once (300) < (hot - 0.62f) * 1.9f && slots >= 12)
        {
            static constexpr float sizes[5] { 1.5f, 3, 1, 2, 0.75f };
            const float size = sizes[(int) (once (301) * 4.99f)], start = (float) m.beat * (float) (1 + (int) (once (302) * (float) (slots / m.beat - 1) * 0.99f));
            const float until = std::min ((float) slots, start + (float) m.beat * (once (303) < 0.5f ? 1.0f : 2.0f));
            std::vector<Hit> slice;
            for (size_t i = first; i < out.size(); ++i) if (out[i].at >= start - 0.01f && out[i].at < start + size - 0.01f) slice.push_back (out[i]);
            if (slice.empty()) slice.push_back ({ start, 0.3f, snare, 0.7f * scale, 0, 0 });
            clear (start, until, true);
            for (float t = 0; start + t < until - 0.01f; t += size)
                for (auto h : slice) if (h.at + t < until) { h.at += t; out.push_back (h); }
        }

        // Fills. A known ending is certain; otherwise phrases usually turn over every four and eight bars.
        const int beats = slots / m.beat;
        const bool ending = m.toEnd == 1;
        const bool turn = m.toEnd < 0 && ((phrase == 7 && once (310) < fillWish * 1.5f) || (phrase == 3 && once (311) < fillWish * 0.7f));
        const float rise = m.nextEnergy < 0 ? 0 : m.nextEnergy - m.energy;
        if (fillWish > 0.01f && (ending || turn))
        {
            const float size = fillWish * 1.7f + (ending ? 0.7f : 0.0f) + (rise > 0.1f ? 0.8f : 0.0f) + 0.5f * once (312);
            const float from = (float) slots - (float) m.beat * (size < 0.8f ? 0.5f : (float) std::min (beats, (int) size));
            if (rise < -0.14f && once (313) < 0.35f + hot)
                clear (from, (float) slots, true);   // into something quieter: get out of the way
            else
                fill (m, out, first, from, tier, scale, hot, dense, g.hands, once, add, clear);
        }
        else if (m.toEnd == 2 && rise > 0.2f && fillWish > 0.35f && tier < 2)
            for (int s = slots / 2; s < slots; s += 2) add ((float) s, snare, (0.25f + 0.35f * (float) s / (float) slots) * scale, 0.4f);

        // Something to mark a new section.
        const bool arrived = m.newSection || (m.toEnd < 0 && m.inSection > 0 && phrase == 0 && tier == 2 && fillWish > 0.2f);
        if (arrived && e > 0.45f && ! (m.known && m.bar == 0 && e < 0.6f)) { clear (0, 0.5f, false); add (0, crash, 0.95f * scale, 4); }

        // Feel.
        const float swung = 0.34f * std::min (1.0f, g.swing + val (swing));
        for (size_t i = first; i < out.size(); ++i)
        {
            auto& h = out[i];
            const uint32_t who = here + (uint32_t) i * 40503u + 77u;
            const float slot = std::floor (h.at), part16 = h.at - slot;
            if ((int) slot % 2 == 1) h.at = slot + swung + part16 * (1 - swung);
            else if (part16 > 0) h.at = slot + part16 * (1 + swung);
            const bool hat = h.what == closed || h.what == open || h.what == ride || h.what == shaker;
            h.at += human * human * (hat ? 0.16f : 0.22f) * (hash01 (who) + hash01 (who + 1) - 1.0f);
            if (h.what == snare || h.what == clap || h.what == stick) h.at += g.late * (0.3f + 1.4f * human);
            h.velocity *= 1 + human * 0.34f * (hash01 (who + 2) - 0.5f) + (hat ? human * 0.1f * std::sin (h.at * 0.7f) : 0);
            h.at = std::clamp (h.at, -0.35f, (float) slots - 0.02f);
            h.velocity = std::clamp (h.velocity, 0.04f, 1.0f);
        }
        // Two sticks can't hit one drum at once.
        std::sort (out.begin() + (long) first, out.end(), [] (auto& a, auto& b) { return a.at < b.at; });
        for (size_t i = first; i < out.size(); ++i)
            for (size_t j = i + 1; j < out.size() && out[j].at - out[i].at < 0.12f; ++j)
                if (out[j].what == out[i].what) { out[i].velocity = std::max (out[i].velocity, out[j].velocity); out[j].velocity = 0; }
        out.erase (std::remove_if (out.begin() + (long) first, out.end(), [] (auto& h) { return h.velocity <= 0; }), out.end());
    }

private:
    template <typename Once, typename Add, typename Clear>
    static void fill (const Moment& m, std::vector<Hit>&, size_t, float from, int tier, float scale, float hot, float dense, bool hands, Once once, Add add, Clear clear)
    {
        const float end = (float) m.slots, length = end - from;
        clear (from, end, false);
        const float loud = scale * (tier == 0 ? 0.75f : 1.0f);
        const int kind = (int) (once (320) * 3.99f);
        if (m.style == postRock || m.style == slowBurn)
        {
            // A swell on the low drums.
            const float step = dense > 0.5f ? 1.0f : 2.0f;
            for (float t = from; t < end - 0.01f; t += step)
            {
                const float up = (t - from) / length;
                add (t, up < 0.7f || kind == 0 ? floorTom : lowTom, (0.35f + 0.6f * up) * loud);
                if (up > 0.5f && tier > 0) add (t, snare, (0.25f + 0.6f * up) * loud);
            }
            if (tier > 0) for (float t = from; t < end - 0.01f; t += 1) add (t, ride, (0.2f + 0.5f * (t - from) / length) * loud);
        }
        else if (! hands)
        {
            // Machines roll: eighths, sixteenths, then too fast to count.
            for (float t = from; t < end - 0.01f;)
            {
                const float up = (t - from) / length;
                const float step = kind == 0 ? 2.0f / 3.0f * (up < 0.5f ? 2 : 1) : up < 0.5f && length > 4 ? 2.0f : up < 0.8f ? 1.0f : 0.5f;
                add (t, m.style == trap && kind == 1 ? closed : up > 0.5f && kind == 2 ? midTom : snare, (0.3f + 0.6f * up) * loud, 0.3f);
                t += step;
            }
            if (kind == 3) for (float t = end - std::min (4.0f, length); t < end; t += 1.0f) add (t, clap, 0.5f * loud);
        }
        else
        {
            // Hands move round the kit, one figure per beat.
            static constexpr int drums[4][4] { { snare, highTom, midTom, floorTom }, { snare, snare, lowTom, floorTom }, { highTom, highTom, floorTom, floorTom }, { snare, snare, snare, snare } };
            static constexpr const char* figures[6] { "9676", "9-76", "96-7", "9--7", "7996", "-979" };
            const int path = (int) (once (321) * (3.2f + 0.79f * dense));
            const int beats = std::max (1, (int) std::ceil (length / (float) m.beat));
            for (int b = 0; b < beats; ++b)
            {
                const float start = end - (float) (beats - b) * (float) m.beat;
                const int drum = drums[path][std::min (3, beats == 1 ? 2 + b : b * 4 / beats)];
                if (once (330 + b) < 0.25f + 0.35f * hot && m.beat == 4)
                    for (int k = 0; k < 6; ++k) add (std::max (from, start + (float) k * 4 / 6), k == 0 ? snare : drum, (k % 3 == 0 ? 0.95f : 0.6f) * loud, 0.3f);
                else
                {
                    const char* figure = figures[(int) (once (340 + b) * (dense > 0.4f ? 5.99f : 3.99f))];
                    for (int k = 0; k < m.beat; ++k)
                        if (const char c = figure[k % 4]; c != '-' && start + (float) k >= from - 0.01f)
                            add (start + (float) k, once (350 + b * 7 + k) < 0.25f ? snare : drum, (float) (c - '0') / 9.0f * loud * (0.8f + 0.2f * (float) b / (float) beats));
                }
                if (start >= from - 0.01f && tier > 0) add (start, kick, 0.7f * loud);
            }
        }
    }

    void prepareDsp() override { prepareListening(); shelf.prepare ((int) val (kit)); space.prepare (sr); }

    void resetDsp() override
    {
        resetListening();
        for (auto& v : voices) v.sound.stop();
        space.reset();
        squeeze = 0;
        pending = 0;
        for (auto& o : offs) o.left = -1;
        rng.s = 0x9e3779b9u;
    }

    void render (float* l, float* r, int n) override
    {
        std::fill_n (l, n, 0.0f);
        std::fill_n (r, n, 0.0f);
        follow (n);
        for (auto& o : offs)
            if (o.left >= 0)
            {
                if (o.left < n) { send (juce::MidiMessage::noteOff (10, o.note), (int) o.left); o.left = -1; }
                else o.left -= n;
            }
        const int k = (int) val (kit);
        const auto* pack = k == notesOnly ? nullptr : shelf.get (k, isNonRealtime());
        std::stable_sort (queue, queue + pending, [] (auto& a, auto& b) { return a.offset < b.offset; });
        int done = 0;
        for (int i = 0; i <= pending; ++i)
        {
            const int until = i < pending ? std::max (done, queue[i].offset) : n;
            if (until > done)
                for (auto& v : voices) if (v.sound.on()) v.add (l + done, r + done, until - done, Pack::kRate / sr);
            done = until;
            if (i < pending && pack != nullptr) strike (queue[i], *pack);
        }
        pending = 0;

        // Punch: a hard, quick compressor underneath the untouched kit.
        const float amount = val (punch), up = Follower::coef (1.5f, sr), down = Follower::coef (110, sr);
        for (int i = 0; i < n; ++i)
        {
            const float top = std::max (std::fabs (l[i]), std::fabs (r[i]));
            squeeze += (top > squeeze ? up : down) * (top - squeeze);
            const float pressed = squeeze > 0.06f ? std::pow (squeeze / 0.06f, -0.82f) : 1.0f;
            const float gain = (1.0f + amount * 1.7f * pressed) / (1.0f + 0.35f * amount);
            l[i] *= gain;
            r[i] *= gain;
        }
        const float size = val (room);
        space.run (l, r, n, 0.75f * size * (0.35f + 0.65f * size), 0.15f + 0.85f * size, 0.25f + 2.2f * size * size, 6500 - 2500 * size);
        for (int i = 0; i < n; ++i)
            for (float* x : { l + i, r + i }) *x = *x * 0.8f / std::sqrt (1 + 0.45f * *x * *x);
    }

    void play (const Hit& h, int offset, const Moment&, double samplesPerSixteenth) override
    {
        for (auto& o : offs) if (o.left >= 0 && o.note == h.what) { send (juce::MidiMessage::noteOff (10, o.note), offset); o.left = -1; }
        send (juce::MidiMessage::noteOn (10, h.what, h.velocity), offset);
        for (auto& o : offs) if (o.left < 0) { o = { offset + (int64_t) std::max (64.0, h.length * samplesPerSixteenth * 0.9), h.what }; break; }
        if (pending < 32) queue[pending++] = { h.what, h.velocity, offset };
        lit[h.what & 127].store (h.velocity, std::memory_order_relaxed);
    }

    // Drums played by hand or from a clip. They sound right away, and go out like the rest.
    void noteEvent (const juce::MidiMessage& m, int offset) override
    {
        if (! m.isNoteOnOrOff()) return;
        const int note = nearestDrum (m.getNoteNumber());
        send (m.isNoteOn() ? juce::MidiMessage::noteOn (10, note, m.getFloatVelocity()) : juce::MidiMessage::noteOff (10, note), offset);
        if (! m.isNoteOn()) return;
        if (pending < 32) queue[pending++] = { note, m.getFloatVelocity(), offset };
        lit[note & 127].store (m.getFloatVelocity(), std::memory_order_relaxed);
    }

    void stopPlaying (int offset) override { for (auto& o : offs) o.left = -1; releaseNotes (offset); }

    struct Strike { int note; float velocity; int offset; };
    void strike (const Strike& s, const Pack& pack)
    {
        if (! pack.has (s.note)) return;
        const bool hat = s.note == closed || s.note == pedal || s.note == open;
        DrumVoice* free = &voices[0];
        for (auto& v : voices)
        {
            if (! v.sound.on()) { if (free->sound.on()) free = &v; continue; }
            if (hat && (v.note == open || v.note == closed || v.note == pedal)) v.fadeOut (v.note == open ? 26.0f : 45.0f, sr);
            else if (v.note == s.note && s.note != crash && s.note != ride) v.fadeOut (s.note == kick ? 18.0f : 90.0f, sr);   // the same skin, hit again
            if (free->sound.on() && v.age > free->age) free = &v;
        }
        // Never the same recording twice in a row.
        const auto any = rng.next() >> 8;
        const auto* take = &pack.pick (s.note, s.velocity, any);
        if (take == last[s.note & 127]) take = &pack.pick (s.note, s.velocity, any + 1);
        last[s.note & 127] = take;
        auto& v = *free;
        v = {};
        v.note = s.note;
        v.level = 0.9f * std::pow (s.velocity, 1.6f);
        v.sound.start (pack, *take);
    }

    DrumVoice voices[28];
    Shelf shelf;
    Room space;
    float squeeze = 0;
    const Take* last[128] {};
    Rng rng;
    Strike queue[32] {};
    int pending = 0;
    struct Off { int64_t left = -1; int note = 0; } offs[64];

public:
    std::atomic<float> lit[128] {};   // for the picture
};

//==============================================================================
struct RacketCanvas : PlayerCanvas
{
    explicit RacketCanvas (Racket& r) : PlayerCanvas (r, "kit"), racket (r) {}

    void paintPart (juce::Graphics& g, juce::Rectangle<float> area, const std::vector<Hit>& hits, const Moment& m, double playhead) override
    {
        struct Lane { const char* name; std::initializer_list<int> notes; };
        static const Lane lanes[] { { "Cymbals", { crash, ride, bell } }, { "Hats", { closed, open, pedal, shaker, tambourine } }, { "Toms", { highTom, midTom, lowTom, floorTom } }, { "Snare", { snare, clap, stick } }, { "Kick", { kick } } };
        const auto& t = plugin.info.theme;
        const float high = area.getHeight() / 5, left = area.getX() + 66, step = (area.getRight() - left) / (float) m.slots;
        g.setFont (sans (15.0f));
        for (int k = 0; k < 5; ++k)
        {
            const float y = area.getY() + high * (float) k;
            bool now = false;
            for (int note : lanes[k].notes)
            {
                auto& glow = racket.lit[note];
                const float v = glow.load();
                now |= v > 0.15f;
                glow.store (v * 0.7f);
            }
            g.setColour (now && playhead >= 0 ? t.accent : t.ink);
            g.drawText (lanes[k].name, juce::Rectangle<float> (area.getX(), y, 60, high), juce::Justification::centredLeft);
            for (int s = 0; s < m.slots; ++s)
            {
                g.setColour (t.ink.withAlpha (s % m.beat == 0 ? 0.17f : 0.08f));
                g.fillRect (left + step * (float) s, y + 1, step - 2, high - 2);
            }
        }
        for (auto& h : hits)
            for (int k = 0; k < 5; ++k)
                for (int note : lanes[k].notes)
                    if (note == h.what)
                    {
                        const float size = (high - 6) * (0.35f + 0.65f * h.velocity), x = left + step * h.at + 1;
                        g.setColour (playhead >= 0 && h.at < playhead && h.at > playhead - 1 ? t.accent : t.ink.withAlpha (0.35f + 0.65f * h.velocity));
                        g.fillRect (std::max (left, x), area.getY() + high * (float) (k + 1) - 2 - size, std::max (3.0f, std::min (step * std::max (0.25f, h.length * 0.8f), step - 4)), size);
                    }
        if (playhead >= 0)
        {
            g.setColour (t.accent);
            g.fillRect (left + step * (float) playhead, area.getY(), 2.0f, area.getHeight());
        }
    }

    Racket& racket;
};

std::unique_ptr<Canvas> Racket::createCanvas() { return std::make_unique<RacketCanvas> (*this); }
} // namespace

LDSP_EXPORT (Racket)
