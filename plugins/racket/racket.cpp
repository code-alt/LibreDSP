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

// Every sound it plays, in the order the window lists them. Which note each one sends is up to you.
struct Piece { int note; const char* name; int lane; };
constexpr Piece pieces[] { { crash, "Crash", 0 }, { ride, "Ride", 0 }, { bell, "Bell", 0 },
                           { closed, "Closed hat", 1 }, { open, "Open hat", 1 }, { pedal, "Pedal hat", 1 }, { shaker, "Shaker", 1 }, { tambourine, "Tambourine", 1 },
                           { highTom, "High tom", 2 }, { midTom, "Mid tom", 2 }, { lowTom, "Low tom", 2 }, { floorTom, "Floor tom", 2 },
                           { snare, "Snare", 3 }, { clap, "Clap", 3 }, { stick, "Side stick", 3 }, { kick, "Kick", 4 } };
constexpr int kPieces = (int) std::size (pieces);
constexpr const char* laneNames[5] { "Cymbals", "Hats", "Toms", "Snare", "Kick" };
juce::String noteParam (int piece) { return "note" + juce::String (pieces[piece].note); }
int pieceFor (int note) { for (int i = 0; i < kPieces; ++i) if (pieces[i].note == note) return i; return -1; }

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
    for (int k = 0; k < kPieces; ++k)
        i.params.push_back (offPanel (sticky (knob (noteParam (k), juce::String (pieces[k].name) + " note", 0, 127, (float) pieces[k].note, Unit::whole, "The note this drum sends and answers to."))));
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
        { "Behind The Beat", { { "style", s (neoSoul) }, { "kit", dustyKit }, { "spice", .35f }, { "busy", .45f }, { "loose", .7f }, { "fills", .25f }, { "punch", .4f } }, "Styles" },
        { "Sliding Hats", { { "style", s (drill) }, { "kit", trapKit }, { "spice", .45f }, { "busy", .5f }, { "loose", .03f }, { "fills", .3f }, { "lockin", .3f } }, "Styles" },
        { "Five Kicks", { { "style", s (jersey) }, { "kit", nineKit }, { "spice", .3f }, { "busy", .5f }, { "loose", .03f }, { "punch", .6f } }, "Styles" },
        { "Two Step", { { "style", s (garage) }, { "kit", nineKit }, { "spice", .3f }, { "busy", .5f }, { "loose", .12f }, { "fills", .3f }, { "lockin", .25f } }, "Styles" },
        { "Rollers", { { "style", s (drumAndBass) }, { "kit", dustyKit }, { "spice", .4f }, { "busy", .6f }, { "loose", .1f }, { "fills", .45f }, { "punch", .7f }, { "lockin", .25f } }, "Styles" },
        { "Warehouse", { { "style", s (techno) }, { "kit", nineKit }, { "spice", .2f }, { "busy", .5f }, { "loose", 0 }, { "fills", .2f }, { "punch", .7f }, { "room", .3f } }, "Styles" },
        { "Mirror Ball", { { "style", s (disco) }, { "spice", .2f }, { "busy", .55f }, { "loose", .2f }, { "fills", .45f }, { "punch", .5f } }, "Styles" },
        { "Neon", { { "style", s (synthwave) }, { "kit", bigKit }, { "spice", .1f }, { "busy", .5f }, { "loose", .03f }, { "fills", .5f }, { "punch", .7f }, { "room", .3f } }, "Styles" },
        { "Dembow", { { "style", s (reggaeton) }, { "kit", eightKit }, { "spice", .2f }, { "busy", .45f }, { "loose", .05f }, { "fills", .25f }, { "punch", .5f } }, "Styles" },
        { "Sunset Shakers", { { "style", s (afrobeats) }, { "kit", dustyKit }, { "spice", .3f }, { "busy", .55f }, { "loose", .25f }, { "fills", .3f } }, "Styles" },
        { "One Drop", { { "style", s (reggae) }, { "spice", .2f }, { "busy", .45f }, { "loose", .4f }, { "fills", .35f }, { "room", .2f } }, "Styles" },
        { "Basement Show", { { "style", s (punk) }, { "kit", bigKit }, { "spice", .2f }, { "busy", .5f }, { "fills", .6f }, { "loose", .4f }, { "energy", .4f }, { "punch", .8f }, { "room", .15f } }, "Styles" },
        { "Double Kick", { { "style", s (metal) }, { "spice", .3f }, { "busy", .6f }, { "fills", .7f }, { "loose", .08f }, { "energy", .3f }, { "punch", .8f } }, "Styles" },
        { "Slow Kaleidoscope", { { "style", s (psychedelic) }, { "kit", dustyKit }, { "spice", .45f }, { "busy", .55f }, { "fills", .6f }, { "loose", .45f }, { "punch", .7f }, { "room", .4f } }, "Styles" },
        { "Side Stick", { { "style", s (bossa) }, { "kit", jazzKit }, { "spice", .15f }, { "busy", .5f }, { "fills", .2f }, { "loose", .3f }, { "punch", .1f }, { "room", .15f } }, "Styles" },
        { "Ride Cymbal", { { "style", s (swingTime) }, { "kit", jazzKit }, { "spice", .35f }, { "busy", .45f }, { "fills", .35f }, { "loose", .4f }, { "punch", .05f }, { "room", .2f } }, "Styles" },
        { "Trips Over Itself", { { "spice", .85f }, { "busy", .5f }, { "fills", .5f }, { "loose", .3f } }, "Strange" },
        { "Broken Machine", { { "kit", ironKit }, { "spice", 1 }, { "busy", .7f }, { "fills", .7f }, { "loose", 0 }, { "lockin", .7f } }, "Strange" },
        { "End Of The World", { { "style", s (postRock) }, { "kit", ironKit }, { "spice", .55f }, { "busy", .5f }, { "fills", 1 }, { "energy", .5f }, { "loose", .2f }, { "room", .7f } }, "Strange" },
        { "Hat Scientist", { { "style", s (trap) }, { "kit", trapKit }, { "spice", .9f }, { "busy", .8f }, { "fills", .6f }, { "loose", .05f } }, "Strange" },
        { "Seasick", { { "kit", dustyKit }, { "spice", .7f }, { "busy", .4f }, { "loose", 1 }, { "swing", .6f }, { "fills", .3f } }, "Strange" },
    };
    return i;
}

//==============================================================================
// One bar of sixteenths per string. Digits are how hard, '-' is nothing, 'o' is an open hat.
struct Groove
{
    const char* kick[3][2];   // quiet, normal, big; two of each
    const char* snare[2];     // quiet, then the rest
    const char* hat[3];
    int back[3];              // what plays the backbeat
    int top[3];               // what plays the time
    float swing, late;        // late: how far the backbeat sits behind, in sixteenths
    bool hands;               // a person with sticks rather than a machine
    bool own = false;         // the kick pattern is the style, so the song doesn't get to change it
    float shuffle = 0;        // triplets instead of straight eighths
    const char* other = nullptr;   // the backbeat in every second bar, if it differs
    int extra = 0;            // one more instrument, and what it plays
    const char* extraPart = nullptr;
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
                     { "----------------", "----8-------8---" }, { "--5---5---5---5-", "4-7-4-7-4-7-4-7-", "5474547454745474" }, { stick, clap, clap }, { closed, open, open }, 0.1f, 0, false, true },
    /* breaks */   { { { "8---------7-----", "8---------------" }, { "9-8-------89----", "9---------9-----" }, { "9-8-------89----", "9-8---8---9---7-" } },
                     { "----6-------6---", "----9--3-4--9--4" }, { "6---4---6---4---", "7-5-7-5-7-5-7-5-", "8-6-8-6-8-6-8-6-" }, { stick, snare, snare }, { closed, closed, ride }, 0.06f, 0, true },
    /* funk */     { { { "9---------7-----", "9-----7---------" }, { "9-7---7---8--7--", "9------7--8-----" }, { "9-7---7---8--7--", "9--7--7-7-8--7--" } },
                     { "----7-------7---", "----9--3-3-39--3" }, { "7-4-7-4-7-4-7-4-", "7464746474647464", "8575857585758575" }, { stick, snare, snare }, { closed, closed, closed }, 0.15f, 0.02f, true },
    /* slowBurn */ { { { "8---------------", "8---------5-----" }, { "9---------7-----", "9------6--------" }, { "9--6------8-----", "9------7--8---6-" } },
                     { "----5-------5---", "----8-------8---" }, { "5---4---5---4---", "6-4-6-4-6-4-6-4-", "7-5-7-5-7-5-7-5-" }, { stick, snare, snare }, { ride, closed, ride }, 0.15f, 0.1f, true },
    /* neoSoul */  { { { "8---------6-----", "8------6--------" }, { "9------7--8-----", "9--6---7--8-----" }, { "9--7---7--8--6--", "9------78-8----6" } },
                     { "----6-------6---", "----8--3-2--8--3" }, { "6---4---6---4---", "7-4-6-4-7-4-6-4-", "7-4-6-447-4-6-44" }, { stick, snare, snare }, { closed, closed, closed }, 0.3f, 0.2f, true },
    /* drill */    { { { "9---------------", "9---------6-----" }, { "9------7--8-----", "9-----8-------7-" }, { "9--7---7--8---7-", "9-----8--8----7-" } },
                     { "--------7-------", "--------9-------" }, { "6--5--6-6--5--6-", "8--6--7-8--6--7-", "8-57--858--7-585" }, { stick, clap, clap }, { closed, closed, closed }, 0, 0, false, false, 0, "------------9---" },
    /* jersey */   { { { "8---8---8-------", "8---8---8--8--8-" }, { "9---9---9--9--9-", "9---9---9--9--9-" }, { "9---9---9--9--9-", "9---9---9--9--9-" } },
                     { "----------------", "----7-------7---" }, { "--5---5---5---5-", "--6---6---6---6-", "4-7-4-7-4-7-4-7-" }, { stick, clap, clap }, { closed, closed, open }, 0, 0, false, true, 0, nullptr, stick, "---6--6----6--6-" },
    /* garage */   { { { "9---------------", "9---------7-----" }, { "9---------8-----", "9--7------8-----" }, { "9---------8--7--", "9--7---7--8-----" } },
                     { "----6-------6---", "----9-------9---" }, { "--5---5---5---5-", "--7--57---7--57-", "4-o-45o-4-o-45o5" }, { stick, clap, snare }, { closed, closed, closed }, 0.5f, 0, false, false, 0, nullptr, stick, "-------5-----4--" },
    /* dnb */      { { { "9---------------", "9---------7-----" }, { "9---------8-----", "9-8-------8-----" }, { "9---------8-----", "9-8-------8---6-" } },
                     { "----6-------6---", "----9--3-3--9--3" }, { "6---4---6---4---", "8-6-8-6-8-6-8-6-", "8-6-8-6-8-6-8-6-" }, { stick, snare, snare }, { closed, closed, ride }, 0.04f, 0, false },
    /* techno */   { { { "9---9---9---9---", "9---9---9---9---" }, { "9---9---9---9---", "9---9---9---9---" }, { "9---9---9---9---", "9---9---9---9--6" } },
                     { "----------------", "----6-------6---" }, { "--5---5---5---5-", "--o---o---o---o-", "45o545o545o545o5" }, { clap, clap, clap }, { closed, closed, closed }, 0, 0, false, true, 0, nullptr, lowTom, "---4--4----4--4-" },
    /* disco */    { { { "8---8---8---8---", "8---8---8---8---" }, { "9---9---9---9---", "9---9---9---9---" }, { "9---9---9---9---", "9---9---9---9-7-" } },
                     { "----6-------6---", "----8-------8---" }, { "6-5-6-5-6-5-6-5-", "7-o-7-o-7-o-7-o-", "75o575o575o575o5" }, { stick, snare, snare }, { closed, closed, closed }, 0, 0, true, true, 0, nullptr, tambourine, "4-6-4-6-4-6-4-6-" },
    /* synthwave */{ { { "9---------------", "9-------9-------" }, { "9-------9-------", "9-------9-9-----" }, { "9---9---9---9---", "9-----9-9-------" } },
                     { "------------7---", "----9-------9---" }, { "6---5---6---5---", "7-6-7-6-7-6-7-6-", "8565856585658565" }, { snare, snare, snare }, { closed, closed, closed }, 0, 0, false, true },
    /* reggaeton */{ { { "8-------8-------", "8---7---8---7---" }, { "9---8---9---8---", "9---8---9---8---" }, { "9---9---9---9---", "9---9---9---9-6-" } },
                     { "---6--6----6--6-", "---8--8----8--8-" }, { "5---4---5---4---", "6-5-6-5-6-5-6-5-", "7-576-577-576-57" }, { stick, snare, snare }, { closed, closed, closed }, 0, 0, false, true },
    /* afrobeats */{ { { "8-------7-------", "8-----6-8-------" }, { "9-----7-9-------", "9-----7---8-----" }, { "9--7--7-9-----7-", "9-----7-9--7--7-" } },
                     { "------6-----6---", "---7--7---7-7---" }, { "--4---4---4---4-", "--6---6---6---6-", "6-7-6-7-6-7-6-7-" }, { stick, stick, snare }, { closed, closed, closed }, 0.2f, 0, true, true, 0, nullptr, shaker, "6456645664566456" },
    /* reggae */   { { { "--------8-------", "--------8-------" }, { "--------9-------", "--------9-------" }, { "9---9---9---9---", "9-------9-------" } },
                     { "--------6-------", "--------8-------" }, { "6-4-6-4-6-4-6-4-", "7-4-7-5-7-4-7-5-", "7-5-7-6-7-5-7-o-" }, { stick, stick, snare }, { closed, closed, closed }, 0.1f, 0.05f, true, true, 0.45f },
    /* punk */     { { { "9-------9-------", "9-------9-8-----" }, { "9-9---9-9-9---9-", "9-----9-9-8-----" }, { "9-9---9-9-9---9-", "9-9-9-9-9-9-9-9-" } },
                     { "----8-------8---", "----9-------9---" }, { "8-6-8-6-8-6-8-6-", "9-7-9-7-9-7-9-7-", "9---9---9---9---" }, { snare, snare, snare }, { closed, open, crash }, 0, 0, true },
    /* metal */    { { { "9-------9-------", "9-----9-9-----9-" }, { "9--99--99--9--9-", "9-9-9-9-9-9-9-9-" }, { "9888988898889888", "99-999-999-999-9" } },
                     { "--------8-------", "----9-------9---" }, { "7---6---7---6---", "8-6-8-6-8-6-8-6-", "9---8---9---8---" }, { snare, snare, snare }, { ride, closed, crash }, 0, 0, true, true },
    /* psych */    { { { "8---------7-----", "8-----6---------" }, { "9-----7-9-------", "9--7----9-7-----" }, { "9-7---7-9--7--7-", "9--7--7-9-7---7-" } },
                     { "----6-------6---", "----8--3-3--8---" }, { "6-4-5-4-6-4-5-4-", "8-5-7-5-8-5-7-5-", "8-6-8-6-8-6-8-6-" }, { stick, snare, snare }, { ride, ride, ride }, 0.12f, 0.06f, true, false, 0, nullptr, tambourine, "--6---6---6---6-" },
    /* bossa */    { { { "7--57--57--57--5", "7------57------5" }, { "8--68--68--68--6", "8------68------6" }, { "8--78--78--78--7", "8--68--78--68--7" } },
                     { "6-----5-----5---", "7--6--6---6--6--" }, { "4-3-4-3-4-3-4-3-", "6-4-6-4-6-4-6-4-", "6455645564556455" }, { stick, stick, stick }, { closed, closed, ride }, 0, 0, true, true },
    /* swing */    { { { "4---3---4---3---", "4---3---4---3---" }, { "5---4---5---4-6-", "5---4---5-6-4---" }, { "7---5-6-7---5---", "7-----6-6---5-7-" } },
                     { "----------------", "------3-------4-" }, { "7---6---7---6-4-", "8---7-5-8---7-5-", "9---8-7-9---8-7-" }, { snare, snare, snare }, { ride, ride, ride }, 0, 0, true, true, 1 },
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
    int midiNote (const Hit& h, const Moment&) const override { return sentAs (h.what); }
    int sentAs (int what) const { const int k = pieceFor (what); return k < 0 ? what : (int) val (firstShared + 4 + k); }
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

        struct Cell { float kick = 0, back = 0, top = 0; bool open = false; } cell[kSlots];
        auto digit = [] (char c) { return c == '-' ? 0.0f : c == 'o' ? 0.82f : (float) (c - '0') / 9.0f; };
        const char* const backs = tier == 0 ? g.snare[0] : g.other != nullptr && phrase % 2 == 1 ? g.other : g.snare[1];
        const int which = kept (1) < 0.5f ? 0 : 1;
        for (int s = 0; s < slots; ++s)
        {
            const int k = s % 16;
            if (four)
            {
                cell[s].kick = digit (g.kick[tier][which][k]);
                cell[s].back = digit (backs[k]);
                if (slowTrap) cell[s].back = k == 4 || k == 12 ? 1.0f : 0.0f;
                cell[s].top = digit (g.hat[tier][k]);
                cell[s].open = g.hat[tier][k] == 'o';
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
        if (tier > 0 && follow > 0 && ! g.own)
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
        const int rolls = (int) std::lround (hot * (m.style == trap || m.style == drill ? 2.6f : m.style == swingTime || m.style == bossa ? 0.0f : 1.3f) * (0.5f + dense));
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
            if (c.open) cymbal = open;
            else if (m.style == house) cymbal = s % 4 == 2 ? (tier == 0 ? closed : open) : closed;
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
            if (g.extraPart != nullptr && four && tier > 0 && dense > 0.25f) add ((float) s, g.extra, digit (g.extraPart[s % 16]) * scale * 0.8f);
            // Ghost notes keep the hands moving between the real ones.
            if (g.hands && tier > 0 && c.back == 0 && c.kick == 0 && s % 4 != 0 && kept (260 + s + (answer ? 40 : 0)) < 0.55f * hot * (0.4f + dense) * (s % 2 == 1 ? 1.0f : 0.5f)) add ((float) s, snare, (0.2f + 0.14f * once (270 + s)) * scale, 0.3f);
            if (tier == 2 && dense > 0.5f && ! g.hands && g.extraPart == nullptr && s % 2 == 0) add ((float) s, shaker, (s % 4 == 2 ? 0.5f : 0.3f) * scale, 0.3f);
            if (tier == 2 && g.hands && (m.style == pop || m.style == funk || m.style == rock) && kept (280) < 0.25f + 0.5f * dense && s % 4 == 2) add ((float) s, tambourine, 0.5f * scale, 0.5f);   // big choruses like a tambourine
        }
        if (g.top[tier] == ride && tier > 0 && dense > 0.3f)   // the foot keeps the hat going under the ride
            for (int s = m.beat; s < slots; s += 2 * m.beat) add ((float) s, pedal, 0.45f * scale);

        // When the band plays stabs, play them too.
        if (follow > 0.35f && ! g.own && tier > 0 && strong >= 2 && strong <= 4 && weak <= 2 && g.hands)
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
            if (g.shuffle > 0) h.at = shuffled (h.at, std::min (1.0f, g.shuffle + val (swing)), m.beat);
            else if ((int) slot % 2 == 1) h.at = slot + swung + part16 * (1 - swung);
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
        if (m.style == postRock || m.style == slowBurn || (m.style == psychedelic && kind < 2))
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

    bool keepAwake() const override { return Player::keepAwake() || audition.load (std::memory_order_relaxed) >= 0; }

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
        if (const int k = audition.exchange (-1); k >= 0) { Hit h; h.what = pieces[k].note; h.velocity = 0.8f; play (h, 0, {}, 0.12 * sr); }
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
        const int note = sentAs (h.what);
        for (auto& o : offs) if (o.left >= 0 && o.note == note) { send (juce::MidiMessage::noteOff (10, o.note), offset); o.left = -1; }
        send (juce::MidiMessage::noteOn (10, note, h.velocity), offset);
        for (auto& o : offs) if (o.left < 0) { o = { offset + (int64_t) std::max (64.0, h.length * samplesPerSixteenth * 0.9), note }; break; }
        if (pending < 32) queue[pending++] = { h.what, h.velocity, offset };
        lit[h.what & 127].store (h.velocity, std::memory_order_relaxed);
    }

    // Drums played by hand or from a clip. They sound right away, and go out like the rest.
    void noteEvent (const juce::MidiMessage& m, int offset) override
    {
        if (! m.isNoteOnOrOff()) return;
        if (const int k = learning.load(); k >= 0 && m.isNoteOn()) { learned = m.getNoteNumber(); learning = -1; audition = k; return; }
        // Your own notes first, so a part dragged into the project plays the right drums here too.
        int note = -1;
        for (int k = 0; k < kPieces && note < 0; ++k) if ((int) val (firstShared + 4 + k) == m.getNoteNumber()) note = pieces[k].note;
        if (note < 0) note = nearestDrum (m.getNoteNumber());
        send (m.isNoteOn() ? juce::MidiMessage::noteOn (10, sentAs (note), m.getFloatVelocity()) : juce::MidiMessage::noteOff (10, sentAs (note)), offset);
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
    std::atomic<int> learning { -1 }, learned { -1 };   // a piece waiting for a note from your keys, and the note it got
    std::atomic<int> audition { -1 };                   // a piece to play once, so you hear what its note does
};

//==============================================================================
// Which note each drum in a row sends. Type it, step it, or press Learn and hit a pad.
class NotePrompt : public juce::Component
{
public:
    NotePrompt (Racket& r, int whichLane, std::function<void()> close) : racket (r), lane (whichLane)
    {
        for (int k = 0; k < kPieces; ++k)
            if (pieces[k].lane == lane)
            {
                rows.push_back (std::make_unique<Row>());
                auto& row = *rows.back();
                row.piece = k;
                row.number.setEditable (true);
                row.number.setFont (sans (15.0f));
                row.number.setJustificationType (juce::Justification::centred);
                row.number.setColour (juce::Label::textColourId, r.info.theme.ink);
                row.number.setColour (juce::Label::textWhenEditingColourId, r.info.theme.ink);
                row.number.setColour (juce::TextEditor::highlightedTextColourId, r.info.theme.ground);
                row.number.setColour (juce::TextEditor::highlightColourId, r.info.theme.ink);
                row.number.onEditorShow = [&row] { if (auto* e = row.number.getCurrentTextEditor()) { e->setInputRestrictions (3, "0123456789"); e->setText (row.number.getText().upToFirstOccurrenceOf (" ", false, false)); e->selectAll(); } };
                row.number.onEditorHide = [this, &row] { if (const auto t = row.number.getText().trim(); t.isNotEmpty()) change (row.piece, t.getIntValue()); };
                row.number.setTitle (juce::String (pieces[k].name) + " note");
                row.down.setButtonText ("-");
                row.up.setButtonText ("+");
                row.learn.setButtonText ("Learn");
                row.down.onClick = [this, &row] { change (row.piece, noteOf (row.piece) - 1); };
                row.up.onClick = [this, &row] { change (row.piece, noteOf (row.piece) + 1); };
                row.learn.onClick = [this, &row] { racket.learning = racket.learning.load() == row.piece ? -1 : row.piece; learner = row.piece; };
                for (auto* c : std::initializer_list<juce::Component*> { &row.number, &row.down, &row.up, &row.learn }) addAndMakeVisible (*c);
                row.number.getProperties().set ("hint", "Click to type a note number, 0 to 127.");
                row.learn.getProperties().set ("hint", "Then play a key or a pad, and this drum takes that note.");
            }
        reset.setButtonText ("Standard");
        reset.getProperties().set ("hint", "Back to the General MIDI notes most drum instruments use.");
        reset.onClick = [this] { for (auto& row : rows) set (row->piece, pieces[row->piece].note); };
        done.setButtonText ("Done");
        done.onClick = std::move (close);
        addAndMakeVisible (reset);
        addAndMakeVisible (done);
        setSize (322, 44 + 32 * (int) rows.size() + 44);
        refresh();
    }
    ~NotePrompt() override { racket.learning = -1; }

    void refresh()
    {
        if (const int got = racket.learned.exchange (-1); got >= 0 && learner >= 0) set (learner, got);
        const int waiting = racket.learning.load();
        for (auto& row : rows)
        {
            const int note = noteOf (row->piece);
            if (! row->number.isBeingEdited()) row->number.setText (juce::String (note) + "  " + noteName (note), juce::dontSendNotification);
            row->learn.setButtonText (waiting == row->piece ? "Hit a pad" : "Learn");
            row->learn.setToggleState (waiting == row->piece, juce::dontSendNotification);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14, 0).withTrimmedTop (42);
        for (auto& row : rows)
        {
            auto line = area.removeFromTop (32).withTrimmedBottom (6);
            line.removeFromLeft (90);
            row->down.setBounds (line.removeFromLeft (26));   line.removeFromLeft (4);
            row->number.setBounds (line.removeFromLeft (60)); line.removeFromLeft (4);
            row->up.setBounds (line.removeFromLeft (26));     line.removeFromLeft (8);
            row->learn.setBounds (line);
        }
        auto foot = getLocalBounds().reduced (14, 0).removeFromBottom (40).withTrimmedBottom (14);
        done.setBounds (foot.removeFromRight (76));
        reset.setBounds (foot.removeFromLeft (86));
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = racket.info.theme;
        const auto area = getLocalBounds().toFloat().reduced (0.75f);
        g.setColour (t.ground.interpolatedWith (t.accent, 0.10f));
        g.fillRoundedRectangle (area, 5);
        g.setColour (t.ink);
        g.drawRoundedRectangle (area, 5, 1.5f);
        g.setFont (serif (22.0f));
        g.drawText (juce::String (laneNames[lane]), 14, 8, 200, 28, juce::Justification::centredLeft);
        g.setFont (sans (15.0f));
        for (auto& row : rows)
        {
            g.drawText (pieces[row->piece].name, 14, row->number.getY(), 88, row->number.getHeight(), juce::Justification::centredLeft);
            g.setColour (t.ink.withAlpha (0.12f));
            g.fillRoundedRectangle (row->number.getBounds().toFloat(), 3);
            g.setColour (t.ink);
        }
    }

private:
    struct Row { int piece = 0; juce::Label number; juce::TextButton down, up, learn; };
    int noteOf (int piece) const { return (int) racket.val (firstShared + 4 + piece); }
    void set (int piece, int note) { racket.setParam (noteParam (piece), (float) std::clamp (note, 0, 127)); }
    void change (int piece, int note) { if (note == noteOf (piece)) return; set (piece, note); racket.audition = piece; }

    Racket& racket;
    const int lane;
    int learner = -1;
    std::vector<std::unique_ptr<Row>> rows;
    juce::TextButton reset, done;
};

//==============================================================================
struct RacketCanvas : PlayerCanvas
{
    explicit RacketCanvas (Racket& r) : PlayerCanvas (r, "kit"), racket (r) {}

    void paintPart (juce::Graphics& g, juce::Rectangle<float> area, const std::vector<Hit>& hits, const Moment& m, double playhead) override
    {
        where = area;
        const auto& t = plugin.info.theme;
        const float high = area.getHeight() / 5, left = area.getX() + 76, step = (area.getRight() - left) / (float) m.slots;
        g.setFont (sans (15.0f));
        for (int k = 0; k < 5; ++k)
        {
            const float y = area.getY() + high * (float) k;
            bool now = false;
            for (auto& piece : pieces)
            {
                if (piece.lane != k) continue;
                auto& glow = racket.lit[piece.note];
                const float v = glow.load();
                now |= v > 0.15f;
                glow.store (v * 0.7f);
            }
            g.setColour (t.ink.withAlpha (k == hovered || (prompt != nullptr && k == asked) ? 0.24f : 0.10f));
            g.fillRoundedRectangle (nameArea (k), 3);
            g.setColour (now ? t.accent : t.ink);
            g.drawText (laneNames[k], nameArea (k).withTrimmedLeft (7), juce::Justification::centredLeft);
            for (int s = 0; s < m.slots; ++s)
            {
                g.setColour (t.ink.withAlpha (s % m.beat == 0 ? 0.17f : 0.08f));
                g.fillRect (left + step * (float) s, y + 1, step - 2, high - 2);
            }
        }
        for (auto& h : hits)
            if (const int piece = pieceFor (h.what); piece >= 0)
            {
                const float size = (high - 6) * (0.35f + 0.65f * h.velocity), x = left + step * h.at + 1;
                g.setColour (playhead >= 0 && h.at < playhead && h.at > playhead - 1 ? t.accent : t.ink.withAlpha (0.35f + 0.65f * h.velocity));
                g.fillRect (std::max (left, x), area.getY() + high * (float) (pieces[piece].lane + 1) - 2 - size, std::max (3.0f, std::min (step * std::max (0.25f, h.length * 0.8f), step - 4)), size);
            }
        if (playhead >= 0)
        {
            g.setColour (t.accent);
            g.fillRect (left + step * (float) playhead, area.getY(), 2.0f, area.getHeight());
        }
    }

    juce::Rectangle<float> nameArea (int k) const { const float high = where.getHeight() / 5; return { where.getX(), where.getY() + high * (float) k + 1, 70, high - 2 }; }
    int nameAt (juce::Point<float> p) const { for (int k = 0; k < 5; ++k) if (nameArea (k).contains (p)) return k; return -1; }

    void ask (int k)
    {
        const bool same = prompt != nullptr && asked == k;
        prompt = nullptr;
        if (k < 0 || same) return;
        asked = k;
        prompt = std::make_unique<NotePrompt> (racket, k, [this] { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RacketCanvas> (this)] { if (safe != nullptr) safe->prompt = nullptr; }); });
        prompt->setTopLeftPosition ((int) where.getX() + 80, std::clamp ((int) nameArea (k).getCentreY() - prompt->getHeight() / 2, 8, getHeight() - prompt->getHeight() - 8));
        addAndMakeVisible (*prompt);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int k = nameAt (e.position);
        const bool wasOpen = prompt != nullptr;
        ask (k);
        if (k < 0 && ! wasOpen) PlayerCanvas::mouseDown (e);
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int now = nameAt (e.position);
        if (now == hovered) return;
        if (usual.isEmpty()) usual = getProperties()["hint"].toString();
        hovered = now;
        setMouseCursor (now >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        getProperties().set ("hint", now >= 0 ? juce::String ("Click to choose which MIDI notes these drums send.") : usual);
    }
    void mouseExit (const juce::MouseEvent&) override { hovered = -1; }
    void tick() override { PlayerCanvas::tick(); if (prompt != nullptr) prompt->refresh(); }

    Racket& racket;
    juce::Rectangle<float> where { 22, 50, 856, 160 };
    std::unique_ptr<NotePrompt> prompt;
    int asked = -1, hovered = -1;
    juce::String usual;
};

std::unique_ptr<Canvas> Racket::createCanvas() { return std::make_unique<RacketCanvas> (*this); }
} // namespace

LDSP_EXPORT (Racket)
