// Racket: a drummer that hears the song. shared/listen.h works out what each bar is
// like, plan() writes a drum part for it one bar ahead, and Kit makes the sound.
// Everything it plays also goes out as notes, for any other drum instrument.
#include "player.h"

namespace
{
using namespace ldsp;

enum { spice, energy, busy, fills, lockIn, swing, loose, kit, firstShared };
enum Drum { kick = 36, stick = 37, snare = 38, clap = 39, floorTom = 41, closed = 42, pedal = 44, lowTom = 45, open = 46, midTom = 47, crash = 49, highTom = 50, ride = 51, bell = 56, shaker = 70 };
enum { roomKit, analogKit, dustyKit, ironKit, toyKit, notesOnly };

Info makeInfo()
{
    Info i;
    i.name = "Racket";
    i.theme = { juce::Colour (0xffe4572e), juce::Colour (0xff1b0f0b), juce::Colour (0xfffff1d6) };
    i.mixLaw = MixLaw::balance;
    i.defaultMix = 0.5f;
    i.tailSeconds = 3;
    i.sidechain = true;
    i.notesOut = true;
    i.canvasHeight = 322;
    i.params = {
        knob ("spice", "Spice", 0, 1, 0.25f, Unit::percent, "Conventional to strange. Ghost notes and rolls first, then odd accents, then beats that trip over themselves."),
        knob ("energy", "Energy", -1, 1, 0, Unit::percent, "It follows how big the song feels. This makes it hold back or go harder."),
        knob ("busy", "Busy", 0, 1, 0.45f, Unit::percent, "How many notes it plays."),
        knob ("fills", "Fills", 0, 1, 0.4f, Unit::percent, "How often it fills, and how long for. It always tries to fill into a new section."),
        knob ("lockin", "Lock In", 0, 1, 0.5f, Unit::percent, "How closely the kick follows the rhythm of the song instead of the style's own pattern."),
        knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Pushes every other sixteenth late, on top of what the style does already."),
        knob ("loose", "Loose", 0, 1, 0.3f, Unit::percent, "A machine at zero, a person in the middle, a late night at the top."),
        offPanel (choice ("kit", "Kit", { "Kit: Room", "Kit: Analog", "Kit: Dusty", "Kit: Iron", "Kit: Toybox", "Notes only" }, 0, "The built-in sounds. Notes go out either way, so you can play any drum instrument with them.")),
    };
    for (auto& p : playerParams()) i.params.push_back (p);
    auto s = [] (int style) { return (float) (style + 1); };
    i.presets = {
        { "Song Drummer", {}, "Everyday" },
        { "Just Keep Time", { { "spice", 0 }, { "busy", .2f }, { "fills", .1f }, { "lockin", .2f }, { "loose", .15f } }, "Everyday" },
        { "Plays The Riff", { { "spice", .2f }, { "busy", .5f }, { "fills", .4f }, { "lockin", 1 }, { "loose", .25f } }, "Everyday" },
        { "Held Back", { { "energy", -.6f }, { "spice", .15f }, { "busy", .25f }, { "fills", .2f } }, "Everyday" },
        { "Everything Louder", { { "energy", .7f }, { "spice", .3f }, { "busy", .65f }, { "fills", .75f }, { "loose", .35f } }, "Everyday" },
        { "Radio Pop", { { "style", s (pop) }, { "kit", analogKit }, { "spice", .15f }, { "busy", .4f }, { "loose", .05f } }, "Styles" },
        { "Garage Rock", { { "style", s (rock) }, { "spice", .2f }, { "busy", .5f }, { "fills", .55f }, { "loose", .45f }, { "energy", .2f } }, "Styles" },
        { "Post-Rock Climb", { { "style", s (postRock) }, { "spice", .3f }, { "busy", .55f }, { "fills", .8f }, { "loose", .3f } }, "Styles" },
        { "Pocket", { { "style", s (rnb) }, { "kit", dustyKit }, { "spice", .35f }, { "busy", .45f }, { "loose", .6f }, { "fills", .3f } }, "Styles" },
        { "Dusty Loop", { { "style", s (boomBap) }, { "kit", dustyKit }, { "spice", .2f }, { "busy", .35f }, { "loose", .5f }, { "fills", .15f } }, "Styles" },
        { "Dark Bounce", { { "style", s (trap) }, { "kit", analogKit }, { "spice", .4f }, { "busy", .5f }, { "loose", .05f }, { "fills", .35f } }, "Styles" },
        { "Four On The Floor", { { "style", s (house) }, { "kit", analogKit }, { "spice", .15f }, { "busy", .55f }, { "loose", .08f }, { "lockin", .2f } }, "Styles" },
        { "Break Science", { { "style", s (breaks) }, { "kit", dustyKit }, { "spice", .6f }, { "busy", .7f }, { "fills", .6f }, { "loose", .15f } }, "Styles" },
        { "Ghost Notes", { { "style", s (funk) }, { "spice", .5f }, { "busy", .65f }, { "loose", .35f }, { "lockin", .6f } }, "Styles" },
        { "Slow Burn", { { "style", s (slowBurn) }, { "spice", .2f }, { "busy", .3f }, { "loose", .55f }, { "fills", .3f } }, "Styles" },
        { "Trips Over Itself", { { "spice", .85f }, { "busy", .5f }, { "fills", .5f }, { "loose", .3f } }, "Strange" },
        { "Broken Machine", { { "kit", ironKit }, { "spice", 1 }, { "busy", .7f }, { "fills", .7f }, { "loose", 0 }, { "lockin", .7f } }, "Strange" },
        { "End Of The World", { { "style", s (postRock) }, { "kit", ironKit }, { "spice", .55f }, { "busy", .5f }, { "fills", 1 }, { "energy", .5f }, { "loose", .2f } }, "Strange" },
        { "Wind-Up Toy", { { "kit", toyKit }, { "spice", .65f }, { "busy", .75f }, { "fills", .5f }, { "loose", .1f } }, "Strange" },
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
// Drums from oscillators and noise. No samples.
struct Sound
{
    float hz, sweep, sweepMs, ring;                 // tone: pitch, how far above it starts, how fast it falls, decay in ms
    float tone, second, ratio;                      // level, level and pitch ratio of a second tone
    float hiss, hissHz, hissQ, hissRing;            // noise band; negative q: everything above
    float metal, metalHz, metalRing;
    float click, drive, pan;
    int bursts, choke;
};

const Sound silence {};

Sound soundFor (int kitIndex, int note)
{
    switch (kitIndex)
    {
        case roomKit: switch (note)
        {
            case kick:     return { 52, 2.6f, 14, 210, 1.05f, .25f, 1.58f, .10f, 3200, .8f, 14, 0, 0, 0, .30f, 1.3f, 0, 1, 0 };
            case snare:    return { 186, .5f, 9, 120, .52f, .34f, 1.72f, .58f, 2900, -.8f, 150, 0, 0, 0, .25f, 1.3f, .04f, 1, 0 };
            case stick:    return { 420, .3f, 5, 40, .40f, .45f, 2.6f, .14f, 3800, 1.2f, 22, 0, 0, 0, .40f, 1, .1f, 1, 0 };
            case clap:     return { 0, 0, 0, 0, 0, 0, 0, .85f, 1500, 1.3f, 130, 0, 0, 0, 0, 1.2f, .05f, 3, 0 };
            case closed:   return { 0, 0, 0, 0, 0, 0, 0, .10f, 9000, -1, 26, .20f, 7600, 42, .05f, 1, .28f, 1, 1 };
            case pedal:    return { 0, 0, 0, 0, 0, 0, 0, .08f, 8000, -1, 22, .15f, 6800, 34, 0, 1, .28f, 1, 1 };
            case open:     return { 0, 0, 0, 0, 0, 0, 0, .10f, 8500, -1, 240, .20f, 7000, 330, .05f, 1, .28f, 1, 1 };
            case ride:     return { 0, 0, 0, 0, 0, 0, 0, .05f, 7500, -1, 260, .11f, 5200, 700, .22f, 1, -.32f, 1, 0 };
            case crash:    return { 0, 0, 0, 0, 0, 0, 0, .24f, 5200, -1, 900, .22f, 4600, 1300, 0, 1.1f, -.25f, 1, 0 };
            case highTom:  return { 178, .5f, 28, 260, .85f, .22f, 1.6f, .06f, 2500, .8f, 24, 0, 0, 0, .16f, 1.2f, .2f, 1, 0 };
            case midTom:   return { 134, .5f, 32, 300, .90f, .22f, 1.6f, .06f, 2200, .8f, 26, 0, 0, 0, .16f, 1.2f, 0, 1, 0 };
            case lowTom:   return { 104, .5f, 36, 340, .95f, .20f, 1.6f, .06f, 2000, .8f, 28, 0, 0, 0, .16f, 1.2f, -.15f, 1, 0 };
            case floorTom: return { 78, .5f, 40, 420, 1.0f, .20f, 1.6f, .06f, 1800, .8f, 30, 0, 0, 0, .16f, 1.2f, -.3f, 1, 0 };
            case bell:     return { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, .22f, 3400, 420, .2f, 1, -.32f, 1, 0 };
            case shaker:   return { 0, 0, 0, 0, 0, 0, 0, .15f, 7000, 1.2f, 46, 0, 0, 0, 0, 1, .4f, 1, 0 };
        } break;
        case analogKit: switch (note)
        {
            case kick:     return { 46, 2.2f, 18, 520, 1.05f, 0, 1, .02f, 2500, .8f, 6, 0, 0, 0, .22f, 1.35f, 0, 1, 0 };
            case snare:    return { 182, .2f, 8, 110, .50f, .40f, 1.82f, .50f, 3600, -.9f, 170, 0, 0, 0, .12f, 1.1f, 0, 1, 0 };
            case stick:    return { 455, 0, 1, 26, .45f, .55f, 3.7f, 0, 0, 1, 1, 0, 0, 0, .3f, 1.4f, .1f, 1, 0 };
            case clap:     return { 0, 0, 0, 0, 0, 0, 0, 1.0f, 1150, 1.7f, 190, 0, 0, 0, 0, 1.3f, 0, 4, 0 };
            case closed:   return { 0, 0, 0, 0, 0, 0, 0, .02f, 9000, -1, 30, .26f, 8600, 48, 0, 1, .15f, 1, 1 };
            case pedal:    return { 0, 0, 0, 0, 0, 0, 0, .02f, 9000, -1, 24, .22f, 8600, 36, 0, 1, .15f, 1, 1 };
            case open:     return { 0, 0, 0, 0, 0, 0, 0, .02f, 9000, -1, 200, .25f, 8200, 340, 0, 1, .15f, 1, 1 };
            case ride:     return { 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, .15f, 6000, 520, .1f, 1, -.2f, 1, 0 };
            case crash:    return { 0, 0, 0, 0, 0, 0, 0, .14f, 6000, -1, 700, .24f, 6200, 1100, 0, 1, -.2f, 1, 0 };
            case highTom:  return { 196, .35f, 40, 260, .85f, 0, 1, .05f, 1500, .8f, 60, 0, 0, 0, .05f, 1.2f, .25f, 1, 0 };
            case midTom:   return { 144, .35f, 45, 310, .9f, 0, 1, .05f, 1200, .8f, 70, 0, 0, 0, .05f, 1.2f, 0, 1, 0 };
            case lowTom:   return { 108, .35f, 50, 360, .95f, 0, 1, .05f, 1000, .8f, 80, 0, 0, 0, .05f, 1.2f, -.15f, 1, 0 };
            case floorTom: return { 78, .35f, 55, 440, 1.0f, 0, 1, .05f, 900, .8f, 90, 0, 0, 0, .05f, 1.2f, -.3f, 1, 0 };
            case bell:     return { 540, 0, 1, 190, .30f, .30f, 1.48f, 0, 0, 1, 1, 0, 0, 0, .1f, 2.2f, .2f, 1, 0 };
            case shaker:   return { 0, 0, 0, 0, 0, 0, 0, .16f, 6200, 1.4f, 34, 0, 0, 0, 0, 1, .35f, 1, 0 };
        } break;
        case dustyKit:
        {
            auto s = soundFor (note == clap ? analogKit : roomKit, note);
            s.drive *= 1.7f;
            s.hz *= note == kick ? 1.12f : 0.94f;
            s.ring *= 0.75f; s.hissRing *= 0.8f; s.metalRing *= 0.8f;
            s.metalHz *= 0.7f;
            return s;
        }
        case ironKit: switch (note)
        {
            case kick:     return { 44, 4.5f, 22, 300, 1.05f, .16f, 2.41f, .16f, 1800, .7f, 40, .05f, 900, 60, .4f, 3.0f, 0, 1, 0 };
            case snare:    return { 148, 1.2f, 14, 130, .5f, .4f, 2.77f, .75f, 1900, -.6f, 210, .16f, 2600, 170, .3f, 2.6f, 0, 2, 0 };
            case stick:    return { 870, .5f, 6, 70, .3f, .35f, 1.43f, .1f, 3000, 2, 20, .1f, 3800, 90, .4f, 2, .2f, 1, 0 };
            case clap:     return { 0, 0, 0, 0, 0, 0, 0, .9f, 900, .9f, 230, .1f, 2400, 160, 0, 2.6f, 0, 5, 0 };
            case closed:   return { 0, 0, 0, 0, 0, 0, 0, .10f, 6500, 2, 24, .22f, 5200, 36, .1f, 2, .25f, 1, 1 };
            case pedal:    return { 0, 0, 0, 0, 0, 0, 0, .08f, 5000, 2, 20, .18f, 4200, 30, .1f, 2, .25f, 1, 1 };
            case open:     return { 0, 0, 0, 0, 0, 0, 0, .14f, 5500, 1, 260, .20f, 4600, 380, .05f, 2, .25f, 1, 1 };
            case ride:     return { 310, 0, 1, 380, .08f, .1f, 2.76f, .04f, 6000, -1, 200, .13f, 3400, 640, .2f, 1.6f, -.3f, 1, 0 };
            case crash:    return { 0, 0, 0, 0, 0, 0, 0, .30f, 3000, -.7f, 1200, .22f, 2900, 1700, 0, 2.2f, -.2f, 1, 0 };
            case bell:     return { 392, 0, 1, 520, .25f, .25f, 2.756f, 0, 0, 1, 1, .1f, 2600, 300, .2f, 1.8f, .3f, 1, 0 };
            case shaker:   return { 0, 0, 0, 0, 0, 0, 0, .16f, 3600, 3, 60, 0, 0, 0, 0, 1.5f, .4f, 2, 0 };
            default:       { auto s = soundFor (roomKit, note); s.drive = 3.0f; s.sweep = 1.4f; s.metal = .06f; s.metalHz = 1500; s.metalRing = 160; return s; }
        } break;
        case toyKit: switch (note)
        {
            case kick:     return { 96, 1.6f, 12, 90, .95f, .2f, 2.1f, 0, 0, 1, 1, 0, 0, 0, .3f, 1.2f, 0, 1, 0 };
            case snare:    return { 520, .3f, 6, 60, .4f, .3f, 1.5f, .35f, 5200, 1.4f, 60, 0, 0, 0, .2f, 1.1f, .05f, 1, 0 };
            case stick:    return { 1250, .1f, 3, 30, .45f, .2f, 2.7f, 0, 0, 1, 1, 0, 0, 0, .3f, 1, .2f, 1, 0 };
            case clap:     return { 880, .8f, 8, 40, .4f, .3f, 1.33f, .3f, 3000, 2, 50, 0, 0, 0, 0, 1, -.1f, 2, 0 };
            case closed:   return { 3700, .1f, 3, 16, .14f, .12f, 1.73f, .08f, 9500, 2, 14, 0, 0, 0, .1f, 1, .3f, 1, 1 };
            case pedal:    return { 2900, .1f, 3, 16, .14f, .1f, 1.73f, .06f, 9000, 2, 12, 0, 0, 0, .1f, 1, .3f, 1, 1 };
            case open:     return { 3700, .05f, 3, 130, .13f, .12f, 1.73f, .06f, 9500, 2, 110, 0, 0, 0, .1f, 1, .3f, 1, 1 };
            case ride:     return { 1568, 0, 1, 300, .16f, .1f, 2.756f, 0, 0, 1, 1, 0, 0, 0, .1f, 1, -.3f, 1, 0 };
            case crash:    return { 2093, 0, 1, 900, .14f, .14f, 1.414f, .06f, 8000, -1, 500, .06f, 6500, 800, 0, 1, -.3f, 1, 0 };
            case highTom:  return { 523, .2f, 12, 130, .5f, .15f, 2.7f, 0, 0, 1, 1, 0, 0, 0, .2f, 1, .3f, 1, 0 };
            case midTom:   return { 392, .2f, 12, 150, .55f, .15f, 2.7f, 0, 0, 1, 1, 0, 0, 0, .2f, 1, .1f, 1, 0 };
            case lowTom:   return { 294, .2f, 12, 170, .6f, .15f, 2.7f, 0, 0, 1, 1, 0, 0, 0, .2f, 1, -.1f, 1, 0 };
            case floorTom: return { 220, .2f, 12, 200, .65f, .15f, 2.7f, 0, 0, 1, 1, 0, 0, 0, .2f, 1, -.3f, 1, 0 };
            case bell:     return { 2637, 0, 1, 500, .2f, .1f, 2.756f, 0, 0, 1, 1, 0, 0, 0, .05f, 1, .4f, 1, 0 };
            case shaker:   return { 0, 0, 0, 0, 0, 0, 0, .16f, 8000, 3, 26, 0, 0, 0, 0, 1, .4f, 1, 0 };
        } break;
    }
    return silence;
}

struct DrumVoice
{
    Sound s {};
    bool on = false;
    int note = 0, age = 0;
    float vel = 0, p1 = 0, p2 = 0, bend = 1, bendFall = 0, a1 = 0, f1 = 0, aHiss = 0, fHiss = 0, aMetal = 0, fMetal = 0, aClick = 0, stop = 1, stopFall = 1, left = 1, right = 1;
    float metalPhase[6] {};
    Svf hissBand, metalBand;
    OnePole soft;
    int burst = 0, burstGap = 0;
    float gHiss = 0, kHiss = 1, gMetal = 0, bright = 1;

    static float fall (float ms, double sr) { return ms <= 0 ? 0.0f : std::exp (-2.3f / (0.001f * ms * (float) sr)); }   // to a tenth in this long

    void hit (const Sound& sound, int which, float velocity, double sr, Rng& rng)
    {
        *this = {};
        s = sound; note = which; vel = velocity; on = true;
        // Played harder, a drum is brighter and rings a little longer, not just louder.
        const float loud = std::pow (velocity, 1.5f), vary = 1 + 0.03f * rng.bi();
        s.hz *= 1 + 0.004f * rng.bi();
        bend = 1 + s.sweep * (0.5f + 0.5f * velocity);
        bendFall = fall (s.sweepMs * 2.3f, sr);
        a1 = loud; f1 = fall (s.ring * (0.8f + 0.25f * velocity), sr);
        aHiss = loud * vary; fHiss = fall (s.hissRing * (0.75f + 0.3f * velocity), sr);
        aMetal = loud * vary; fMetal = fall (s.metalRing * (0.75f + 0.3f * velocity), sr);
        aClick = loud * velocity;
        burst = s.bursts; burstGap = (int) (0.0105 * sr);
        gHiss = Svf::coef (std::max (60.0f, s.hissHz * (0.75f + 0.3f * velocity) * vary), sr);
        kHiss = 1.0f / std::max (0.4f, std::fabs (s.hissQ));
        gMetal = Svf::coef (std::max (200.0f, s.metalHz), sr);
        bright = OnePole::coef (3000 + 15000 * velocity, sr);
        for (auto& p : metalPhase) p = rng.uni();
        const float angle = (s.pan + 1) * 0.25f * kPi;
        left = std::cos (angle) * 1.414f; right = std::sin (angle) * 1.414f;
    }

    void choke (double sr) { stopFall = fall (18, sr); }

    void add (float* l, float* r, int n, double sr, Rng& rng)
    {
        static constexpr float ratios[6] { 1, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f };
        const float metalHz = 0.045f * s.metalHz + 40;   // squares far below the band leave a dense, clangy top
        for (int i = 0; i < n; ++i, ++age)
        {
            float x = 0;
            if (s.tone + s.second > 0)
            {
                bend = 1 + (bend - 1) * bendFall;
                const float step = s.hz * bend / (float) sr;
                p1 += step; p1 -= std::floor (p1);
                p2 += step * s.ratio; p2 -= std::floor (p2);
                a1 *= f1;
                x += a1 * (s.tone * std::sin (kTau * p1) + s.second * a1 / (vel + 0.05f) * std::sin (kTau * p2));
            }
            const float noise = rng.bi();
            if (s.hiss > 0)
            {
                if (burst > 1 && age > 0 && age % burstGap == 0) { aHiss = std::pow (vel, 1.5f); --burst; }
                hissBand.tick (noise, gHiss, kHiss);
                aHiss *= burst > 1 ? 0.9965f : fHiss;
                x += s.hiss * aHiss * (s.hissQ < 0 ? hissBand.hp : hissBand.bp * 1.6f);
            }
            if (s.metal > 0)
            {
                float m = 0;
                for (int k = 0; k < 6; ++k)
                {
                    metalPhase[k] += metalHz * ratios[k] / (float) sr;
                    metalPhase[k] -= std::floor (metalPhase[k]);
                    m += metalPhase[k] < 0.5f ? 1.0f : -1.0f;
                }
                metalBand.tick (0.5f * m, gMetal, 0.7f);
                aMetal *= fMetal;
                x += s.metal * aMetal * (metalBand.hp + 0.6f * metalBand.bp);
            }
            if (aClick > 1.0e-4f) { x += s.click * aClick * noise; aClick *= 0.982f; }
            x = soft.lp (x, bright);
            if (s.drive > 1.01f) x = x * s.drive / std::sqrt (1 + (s.drive * s.drive - 1) * x * x) / std::sqrt (s.drive);
            stop *= stopFall;
            x *= stop;
            l[i] += x * left;
            r[i] += x * right;
        }
        if (stop < 1.0e-4f || std::max ({ s.tone + s.second > 0 ? a1 : 0.0f, s.hiss > 0 ? aHiss : 0.0f, s.metal > 0 ? aMetal : 0.0f, aClick }) < 1.0e-5f) on = false;
    }
};

// A small room, and for the dusty kit a worn sampler.
struct Space
{
    Ring line[4], wait;
    OnePole damp[4];
    void prepare (double sr) { for (auto& l : line) l.prepare ((int) (0.06 * sr)); wait.prepare ((int) (0.03 * sr)); rate = sr; }
    void reset() { for (auto& l : line) l.clear(); wait.clear(); for (auto& d : damp) d = {}; hold[0] = hold[1] = 0; heldFor = 0; low[0] = low[1] = {}; }
    void run (float* l, float* r, int n, float amount, float seconds, bool worn)
    {
        static constexpr float ms[4] { 21.3f, 26.9f, 33.7f, 41.1f };
        float gain[4];
        for (int k = 0; k < 4; ++k) gain[k] = std::pow (0.001f, ms[k] * 0.001f / seconds);
        const float a = OnePole::coef (5200, rate), dull = OnePole::coef (9000, rate);
        for (int i = 0; i < n; ++i)
        {
            if (worn)
            {
                // 26 kHz, 12 bits, and a filter on the way out.
                heldFor += 26040.0 / rate;
                if (heldFor >= 1) { heldFor -= 1; hold[0] = std::round (l[i] * 2048) / 2048; hold[1] = std::round (r[i] * 2048) / 2048; }
                l[i] = low[0].lp (hold[0], dull);
                r[i] = low[1].lp (hold[1], dull);
            }
            if (amount > 0)
            {
                wait.push (0.5f * (l[i] + r[i]));
                const float in = wait.at ((int) (0.006 * rate));
                float o[4], sum = 0;
                for (int k = 0; k < 4; ++k) { o[k] = damp[k].lp (line[k].at ((int) (0.001f * ms[k] * (float) rate)), a); sum += o[k]; }
                for (int k = 0; k < 4; ++k) line[k].push (in + gain[k] * (o[k] - 0.5f * sum));
                l[i] += amount * (o[0] - o[2]);
                r[i] += amount * (o[1] - o[3]);
            }
        }
    }
    double rate = 48000, heldFor = 0;
    float hold[2] {};
    OnePole low[2];
};

//==============================================================================
class Racket : public Player
{
public:
    Racket() : Player (makeInfo(), firstShared) {}
    std::unique_ptr<Canvas> createCanvas() override;
    int midiNote (const Hit& h, const Moment&) const override { return h.what; }
    int midiChannel() const override { return 10; }

    void plan (const Moment& m, std::vector<Hit>& out) const override
    {
        const auto& g = grooves[m.style];
        const float hot = val (spice), dense = val (busy), follow = val (lockIn), human = val (loose), fillWish = val (fills);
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

    int soundFor() const { return (int) val (kit); }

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

    void prepareDsp() override { prepareListening(); space.prepare (sr); }

    void resetDsp() override
    {
        resetListening();
        for (auto& v : voices) v.on = false;
        space.reset();
        for (auto& o : offs) o.left = -1;
        rng.s = 0x9e3779b9u;
    }

    void render (float* l, float* r, int n) override
    {
        std::fill_n (l, n, 0.0f);
        std::fill_n (r, n, 0.0f);
        pending = 0;
        follow (n);
        for (auto& o : offs)
            if (o.left >= 0)
            {
                if (o.left < n) { send (juce::MidiMessage::noteOff (10, o.note), (int) o.left); o.left = -1; }
                else o.left -= n;
            }
        const int k = soundFor();
        int done = 0;
        for (int i = 0; i <= pending; ++i)
        {
            const int until = i < pending ? std::max (done, queue[i].offset) : n;
            for (auto& v : voices) if (v.on && until > done) v.add (l + done, r + done, until - done, sr, rng);
            done = until;
            if (i < pending && k != notesOnly) strike (queue[i], k);
        }
        if (k == notesOnly) return;
        static constexpr float room[5] { 0.16f, 0.03f, 0.10f, 0.22f, 0.05f }, seconds[5] { 0.38f, 0.2f, 0.3f, 1.1f, 0.25f };
        space.run (l, r, n, room[k], seconds[k], k == dustyKit);
        for (int i = 0; i < n; ++i)
            for (float* x : { l + i, r + i }) *x = *x * 0.8f / std::sqrt (1 + 0.16f * *x * *x);
    }

    void play (const Hit& h, int offset, const Moment&, double samplesPerSixteenth) override
    {
        for (auto& o : offs) if (o.left >= 0 && o.note == h.what) { send (juce::MidiMessage::noteOff (10, o.note), offset); o.left = -1; }
        send (juce::MidiMessage::noteOn (10, h.what, h.velocity), offset);
        for (auto& o : offs) if (o.left < 0) { o = { offset + (int64_t) std::max (64.0, h.length * samplesPerSixteenth * 0.9), h.what }; break; }
        if (pending < 32) queue[pending++] = { h.what, h.velocity, offset };
        lit[h.what & 127].store (h.velocity, std::memory_order_relaxed);
    }

    void stopPlaying (int offset) override { for (auto& o : offs) o.left = -1; releaseNotes (offset); }

    struct Strike { int note; float velocity; int offset; };
    void strike (const Strike& s, int k)
    {
        const auto sound = ::soundFor (k, s.note);
        DrumVoice* free = &voices[0];
        for (auto& v : voices)
        {
            if (v.on && sound.choke > 0 && v.s.choke == sound.choke) v.choke (sr);
            if (! v.on) { if (free->on) free = &v; }
            else if (free->on && v.age > free->age) free = &v;
        }
        free->hit (sound, s.note, s.velocity, sr, rng);
    }

    DrumVoice voices[28];
    Space space;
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
        static const Lane lanes[] { { "Cymbals", { crash, ride, bell } }, { "Hats", { closed, open, pedal, shaker } }, { "Toms", { highTom, midTom, lowTom, floorTom } }, { "Snare", { snare, clap, stick } }, { "Kick", { kick } } };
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
