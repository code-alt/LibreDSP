// Lurch: two step patterns and an envelope follower push volume, filter, drive,
// pitch bend, pan and reverb around in time with the song, and cut it into repeats.
#include "editor.h"

namespace
{
using namespace ldsp;

constexpr int kSteps = 32, kSources = 3, kTargets = 8;
enum { cutoff, resonance, filterType, drive, space, swing, stereo, release,
       rateA, stepsA, glideA, rateB, stepsB, glideB,
       patternA, patternB = patternA + kSteps, amounts = patternB + kSteps };
enum { toVolume, toFilter, toDrive, toBend, toPan, toSpace, toStutter, toTape };

const juce::StringArray kRateNames { "1/2", "1/4", "1/8 D", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/32 T", "1/64", "1/64 T", "1/128" };
constexpr double kRates[] = { 2.0, 1.0, 0.75, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625, 1.0 / 24.0, 0.03125 };   // quarter notes per step
const char* const kSourceNames[] = { "A", "B", "Follow" };
const char* const kTargetNames[] = { "Volume", "Filter", "Drive", "Bend", "Pan", "Space", "Stutter", "Tape" };

// What the height of a step means to Stutter: nothing, then ever shorter slices.
const char* const kSliceNames[] = { "1/4", "1/8", "1/8 triplet", "1/16", "1/16 triplet", "1/32", "1/32 triplet", "1/64" };
constexpr double kSlices[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625 };
constexpr float kStutterFrom = 0.06f;
int sliceFor (float x) { return x < kStutterFrom ? -1 : std::min (7, (int) ((x - kStutterFrom) / 0.1175f)); }

using Values = std::vector<Setting>;

juce::String amountId (int source, int target)
{
    return juce::String ("ABF").substring (source, source + 1).toLowerCase() + "_" + juce::String (kTargetNames[target]).toLowerCase();
}

Preset preset (juce::String name, std::vector<float> a, std::vector<float> b, Values rest, juce::String group)
{
    // Steps past the end repeat the pattern, so adding steps carries on from it.
    for (int i = 0; i < kSteps && ! a.empty(); ++i) rest.push_back ({ "a" + juce::String (i + 1), a[(size_t) i % a.size()] });
    for (int i = 0; i < kSteps && ! b.empty(); ++i) rest.push_back ({ "b" + juce::String (i + 1), b[(size_t) i % b.size()] });
    if (! a.empty()) rest.push_back ({ "a_steps", (float) a.size() });
    if (! b.empty()) rest.push_back ({ "b_steps", (float) b.size() });
    return { name, rest, group };
}

Info makeInfo()
{
    Info i;
    i.name = "Lurch";
    i.theme = { juce::Colour (0xff12302f), juce::Colour (0xffe9efe4), juce::Colour (0xffff7d54) };
    i.tailSeconds = 3.0;
    i.sidechain = true;
    i.canvasHeight = 336;

    auto& p = i.params;
    p.push_back (knob ("cutoff", "Cutoff", 30, 20000, 2200, Unit::hz, "Where the filter rests before the patterns move it.", 800));
    p.push_back (knob ("resonance", "Resonance", 0, 1, 0.25f, Unit::percent, "How sharply the filter rings at its cutoff."));
    p.push_back (choice ("filter", "Filter", { "Low", "Band", "High" }, 0, "Low-pass, band-pass or high-pass."));
    p.push_back (knob ("drive", "Drive", 0, 1, 0, Unit::percent, "Saturation before the filter."));
    p.push_back (knob ("space", "Space", 0, 1, 0, Unit::percent, "Steady reverb, on top of whatever the patterns send."));
    p.push_back (knob ("swing", "Swing", 0, 1, 0, Unit::percent, "Delays every second step of both patterns."));
    p.push_back (knob ("stereo", "Stereo", 0, 1, 0, Unit::percent, "Runs the right side late by up to one step, so movement travels across."));
    p.push_back (knob ("release", "Follow", 10, 1000, 160, Unit::ms, "How long the follower takes to fall. It listens to the sidechain if one is connected.", 150));

    const float defA[] = { 1, .15f, .45f, .15f, .9f, .15f, .6f, .3f, 1, .15f, .45f, .7f, .9f, .15f, .6f, .3f };
    const float defB[] = { .1f, .3f, .6f, 1, .7f, .4f, .2f, 0, .1f, .3f, .6f, 1, .7f, .4f, .2f, 0 };
    for (int lane = 0; lane < 2; ++lane)
    {
        const juce::String id = lane == 0 ? "a" : "b", name = lane == 0 ? "A " : "B ";
        p.push_back (offPanel (choice (id + "_rate", name + "Rate", kRateNames, lane == 0 ? 6 : 4, "Length of one step.")));
        p.push_back (offPanel (knob (id + "_steps", name + "Steps", 2, kSteps, lane == 0 ? 16.0f : 8.0f, Unit::whole, "Steps before the pattern repeats. Odd counts drift against the beat.")));
        p.push_back (offPanel (knob (id + "_glide", name + "Glide", 0, 1, lane == 0 ? 0.25f : 1.0f, Unit::percent, "Hard steps at 0%, one smooth curve at 100%.")));
    }
    for (int lane = 0; lane < 2; ++lane)
        for (int s = 0; s < kSteps; ++s)
        {
            auto step = offPanel (knob ((lane == 0 ? "a" : "b") + juce::String (s + 1), (lane == 0 ? "A step " : "B step ") + juce::String (s + 1),
                                        0, 1, lane == 0 ? defA[s % 16] : defB[s % 16], Unit::percent, "Drag across to draw the pattern."));
            p.push_back (s < 16 ? step : late (step));
        }
    for (int s = 0; s < kSources; ++s)
        for (int t = 0; t < kTargets; ++t)
        {
            const float def = (s == 0 && t == toVolume) ? 0.38f : (s == 1 && t == toFilter) ? 0.5f : 0.0f;
            const juce::String what = juce::String (s < 2 ? "Pattern " : "") + kSourceNames[s] + " to " + juce::String (kTargetNames[t]).toLowerCase();
            auto amount = offPanel (knob (amountId (s, t), juce::String (kSourceNames[s]) + " to " + kTargetNames[t], -1, 1, def, Unit::percent,
                                          what + (t == toStutter ? ". Steps repeat the last empty step. Taller is a shorter slice. Drag down to repeat it backwards."
                                                  : t == toTape  ? ". Taller steps slow down, a full one stops. Empty steps snap back. Drag down for reverse."
                                                                 : ". Drag up or down; down flips the direction. Double-click clears it.")));
            p.push_back (t == toStutter || t == toTape ? late (noDice (amount)) : amount);
        }

    const Values off { { "a_volume", 0 }, { "b_filter", 0 }, { "cutoff", 20000 }, { "resonance", 0 } };
    auto with = [&] (Values v) { auto o = off; o.insert (o.end(), v.begin(), v.end()); return o; };
    // Heights that make Stutter repeat a quarter, an eighth, and so on.
    const float r8 = .24f, r8t = .35f, r16 = .47f, r16t = .59f, r32 = .71f, r32t = .82f, r64 = .94f;
    i.presets = {
        { "Easy Pulse", {}, "Everyday" },
        preset ("Sidechain Pump", { 0, .55f, .9f, 1 }, {}, with ({ { "a_rate", 6 }, { "a_glide", .9f }, { "a_volume", .9f }, { "out", 2 } }), "Everyday"),
        preset ("Clean Gate", { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0 }, {}, with ({ { "a_rate", 6 }, { "a_glide", .06f }, { "a_volume", 1 }, { "out", 1.5f } }), "Instruments"),
        preset ("Slow Filter Tide", {}, { 0, .35f, .75f, 1, .8f, .45f, .15f, .05f }, with ({ { "b_rate", 0 }, { "b_glide", 1 }, { "b_filter", .8f }, { "cutoff", 260 }, { "resonance", .35f }, { "stereo", .3f }, { "out", 1.5f } }), "Instruments"),
        preset ("Triplet Wobble", { 0, 1 }, { 1, .4f, .8f }, with ({ { "a_rate", 5 }, { "a_glide", 1 }, { "a_filter", .75f }, { "b_rate", 1 }, { "b_glide", .3f }, { "b_filter", .2f }, { "cutoff", 120 }, { "resonance", .55f }, { "drive", .35f }, { "out", -1 } }), "Bass"),
        preset ("Wide Autopan", { 0, 1 }, { .2f, 1, .5f, .8f }, with ({ { "a_rate", 1 }, { "a_glide", 1 }, { "a_pan", .9f }, { "b_rate", 6 }, { "b_glide", .5f }, { "b_volume", .15f }, { "stereo", .5f }, { "out", 3 } }), "Everyday"),
        preset ("Reverb Throws", { 0, 0, 0, 1, 0, 0, 1, 0 }, {}, with ({ { "a_rate", 4 }, { "a_glide", .15f }, { "a_space", 1 }, { "out", -1.5f } }), "Vocals"),
        preset ("Duck (Needs Sidechain)", {}, {}, with ({ { "f_volume", -.7f }, { "release", 140 } }), "Everyday"),
        preset ("Seasick Tape", { .5f, .7f, .3f, .9f, .1f }, { .4f, 1, .2f }, with ({ { "a_rate", 1 }, { "a_glide", 1 }, { "a_bend", .55f }, { "b_rate", 3 }, { "b_glide", 1 }, { "b_filter", -.3f }, { "cutoff", 9000 }, { "drive", .25f }, { "space", .15f }, { "out", -2.5f } }), "Strange"),
        preset ("Falling Downstairs", { 1, .7f, 0, .9f, .2f, .5f, 0 }, { 1, 0, .6f, .1f, .8f }, with ({ { "a_rate", 6 }, { "a_glide", .1f }, { "a_volume", .8f }, { "a_bend", 1 }, { "b_rate", 5 }, { "b_glide", .4f }, { "b_filter", .9f }, { "b_space", .7f }, { "b_pan", .7f }, { "a_drive", .6f }, { "cutoff", 240 }, { "resonance", .6f }, { "stereo", .4f }, { "out", 2.5f } }), "Strange"),
        preset ("Half-Time Pump", { 0, .7f, 1, 1 }, {}, with ({ { "a_rate", 4 }, { "a_glide", .95f }, { "a_volume", .95f }, { "out", 1.5f } }), "Everyday"),
        preset ("Underwater Then Air", { 0, 0, 0, 0, .3f, .5f, .75f, 1 }, {}, with ({ { "a_rate", 1 }, { "a_glide", .5f }, { "a_filter", 1 }, { "cutoff", 280 }, { "resonance", .3f }, { "a_space", .25f }, { "stereo", .1f }, { "out", 1 } }), "Everyday"),
        preset ("Hat Shuffle", { 1, .35f, .75f, .5f }, { .5f, 0, .5f, 1, .5f, .2f }, with ({ { "a_rate", 6 }, { "a_glide", .12f }, { "a_volume", .7f }, { "swing", .35f }, { "b_rate", 6 }, { "b_glide", .2f }, { "b_pan", .55f }, { "out", 2.5f } }), "Drums"),
        preset ("Filter Opens On Hits", {}, {}, with ({ { "f_filter", .75f }, { "cutoff", 380 }, { "resonance", .45f }, { "drive", .25f }, { "release", 110 }, { "f_space", .12f } }), "Drums"),
        preset ("Room On The Snare", { 0, 1 }, { 1, .6f, .8f, .6f }, with ({ { "a_rate", 1 }, { "a_glide", .08f }, { "a_space", .6f }, { "b_rate", 6 }, { "b_glide", .3f }, { "b_volume", .25f }, { "out", -1 } }), "Drums"),
        preset ("Dub Hits", { 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0 }, { 1, .3f, .7f, .1f }, with ({ { "a_rate", 6 }, { "a_glide", .1f }, { "a_space", .9f }, { "a_drive", .3f }, { "b_rate", 1 }, { "b_glide", 1 }, { "b_filter", .45f }, { "cutoff", 1500 }, { "resonance", .3f } }), "Drums"),
        preset ("Offbeat Bass", { 0, .35f, 1, .75f }, {}, with ({ { "a_rate", 6 }, { "a_glide", .15f }, { "a_volume", 1 }, { "a_filter", .25f }, { "cutoff", 1400 }, { "resonance", .2f }, { "drive", .15f }, { "out", 4 } }), "Bass"),
        preset ("Growl Steps", { .2f, .9f, .4f, 1, .1f, .7f, .5f, .3f }, { 0, 1, .4f, .8f }, with ({ { "a_rate", 6 }, { "a_glide", .35f }, { "a_filter", .7f }, { "a_drive", .3f }, { "b_rate", 0 }, { "b_glide", 1 }, { "b_filter", .15f }, { "cutoff", 130 }, { "resonance", .5f }, { "drive", .4f }, { "out", .5f } }), "Bass"),
        preset ("Talking Bass", { .1f, .8f, .35f, 1, .2f, .6f }, { 0, 1 }, with ({ { "a_rate", 4 }, { "a_glide", .8f }, { "a_filter", .6f }, { "cutoff", 170 }, { "resonance", .8f }, { "drive", .5f }, { "b_rate", 7 }, { "b_glide", 1 }, { "b_filter", .1f }, { "out", 0 } }), "Bass"),
        preset ("Vocal Chop", { 1, 1, 0, 1, 0, 1, 1, 0 }, { .5f, .5f, .5f, 0, .5f, 1, .5f }, with ({ { "a_rate", 6 }, { "a_glide", .08f }, { "a_volume", 1 }, { "a_space", .12f }, { "b_rate", 6 }, { "b_glide", .1f }, { "b_pan", .5f }, { "out", 2 } }), "Vocals"),
        preset ("Last Word Echoes Out", { 0, 0, 0, 0, 0, 0, .3f, 1 }, {}, with ({ { "a_rate", 4 }, { "a_glide", .2f }, { "a_space", .9f }, { "a_filter", -.12f }, { "cutoff", 18000 } }), "Vocals"),
        preset ("Rotor", { 0, .5f, 1, .5f }, { 1, .5f, 0, .5f }, with ({ { "a_rate", 6 }, { "a_glide", 1 }, { "a_pan", .55f }, { "a_bend", .12f }, { "b_rate", 6 }, { "b_glide", 1 }, { "b_volume", .3f }, { "drive", .2f }, { "stereo", .5f }, { "out", 1.5f } }), "Instruments"),
        preset ("Swelling Chords", { 0, .1f, .2f, .35f, .5f, .7f, .85f, 1 }, {}, with ({ { "a_rate", 6 }, { "a_glide", 1 }, { "a_volume", 1 }, { "a_filter", .4f }, { "cutoff", 1200 }, { "resonance", .2f }, { "space", .2f }, { "stereo", .15f }, { "out", 6 } }), "Instruments"),
        preset ("Dotted Rhythm", { 1, .5f, .1f, 1, .5f, .1f, 1, .5f, .1f, .1f, 1, .5f, .1f, 1, .5f, .1f }, { 0, .5f, 1, .6f }, with ({ { "a_rate", 6 }, { "a_glide", .12f }, { "a_volume", .95f }, { "b_rate", 0 }, { "b_glide", 1 }, { "b_filter", .55f }, { "cutoff", 700 }, { "resonance", .3f }, { "space", .14f }, { "out", 4.5f } }), "Instruments"),
        preset ("Pitch Wobble Pad", { .2f, 1 }, { .2f, .8f, .5f }, with ({ { "a_rate", 4 }, { "a_glide", 1 }, { "a_bend", .4f }, { "b_rate", 1 }, { "b_glide", 1 }, { "b_filter", .25f }, { "b_pan", .3f }, { "cutoff", 3500 }, { "resonance", .15f }, { "stereo", .6f }, { "space", .22f }, { "out", -.5f } }), "Instruments"),
        preset ("Five Against Seven", { 1, 0, .6f, 0, .35f }, { 1, .2f, 0, .8f, 0, .4f, .1f }, with ({ { "a_rate", 6 }, { "a_glide", .1f }, { "a_volume", .9f }, { "a_drive", .4f }, { "b_rate", 6 }, { "b_glide", .2f }, { "b_filter", .7f }, { "b_pan", .7f }, { "b_space", .2f }, { "cutoff", 420 }, { "resonance", .5f }, { "out", 4.5f } }), "Strange"),
        preset ("Radio Between Stations", { .2f, .8f, .5f, 1, .1f }, { 1, .4f, 1, 1, .2f, .9f, .5f }, with ({ { "filter", 2 }, { "cutoff", 280 }, { "resonance", .2f }, { "drive", .65f }, { "a_rate", 1 }, { "a_glide", .7f }, { "a_filter", .35f }, { "b_rate", 8 }, { "b_glide", .1f }, { "b_volume", .5f }, { "b_bend", .15f }, { "space", .1f }, { "out", 4.5f } }), "Strange"),
        preset ("Beat Repeat", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, r16, r16, r16 }, {}, with ({ { "a_rate", 6 }, { "a_stutter", 1 } }), "Stutter"),
        preset ("Say It Twice", { 0, r8 }, {}, with ({ { "a_rate", 4 }, { "a_stutter", 1 } }), "Stutter"),
        preset ("Roll Into The Drop", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, r8, r8, r8, r16, r16, r16, r16, r32, r32, r64, r64 }, { 0, 0, .35f, 1 },
                with ({ { "a_rate", 6 }, { "a_stutter", 1 }, { "filter", 2 }, { "cutoff", 30 }, { "b_rate", 0 }, { "b_glide", 1 }, { "b_filter", .9f }, { "a_space", .12f } }), "Stutter"),
        preset ("Trap Rolls", { 0, 0, 0, 0, 0, 0, 0, r32, 0, 0, 0, 0, 0, 0, r32t, r32t, 0, 0, 0, r16t, r16t, 0, 0, r32, 0, 0, 0, r32, 0, r16t, r32t, r64 }, {}, with ({ { "a_rate", 6 }, { "a_stutter", 1 } }), "Stutter"),
        preset ("Falls Into Triplets", { 0, 0, 0, 0, r8t, r8t, 0, 0, 0, 0, r16t, r16t }, {}, with ({ { "a_rate", 5 }, { "a_stutter", 1 } }), "Stutter"),
        preset ("Vocal Stammer", { 0, r16, r16, 0, 0, 0, r32, 0, 0, r16, r16, r16, 0, 0, r32, r32 }, {}, with ({ { "a_rate", 6 }, { "a_stutter", 1 } }), "Stutter"),
        preset ("Backwards Catch", { 0, r8, 0, r16, 0, r8, r8, r16 }, {}, with ({ { "a_rate", 4 }, { "a_stutter", -1 } }), "Stutter"),
        preset ("Glitch Grid", { 0, r32, 0, r16, r16, 0, r64, 0, 0, r16t, r16t, 0, r32, r64, 0, 0, 0, r16, 0, r32t, r32t, 0, 0, r64, 0, r32, r32, r16, 0, r64, r32, r64 }, { .5f, 0, .8f, .3f, 1, .5f, .2f },
                with ({ { "a_rate", 6 }, { "a_stutter", 1 }, { "b_rate", 6 }, { "b_glide", .1f }, { "b_pan", .65f }, { "b_space", .12f }, { "out", 2 } }), "Stutter"),
        preset ("Pump And Repeat", { 0, 0, 0, 0, 0, 0, r16, r16, 0, 0, 0, 0, 0, r16, r32, r32 }, { 0, .55f, .9f, 1 }, with ({ { "a_rate", 6 }, { "a_stutter", 1 }, { "b_rate", 6 }, { "b_glide", .9f }, { "b_volume", .85f }, { "out", 2 } }), "Stutter"),
        preset ("Hits Ricochet", {}, {}, with ({ { "f_stutter", .85f }, { "release", 260 }, { "space", .08f }, { "out", -2 } }), "Stutter"),
        preset ("Buzz Into The Room", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, r32, r64, r64 }, {}, with ({ { "a_rate", 6 }, { "a_stutter", 1 }, { "a_space", .55f }, { "a_pan", .3f } }), "Stutter"),
        preset ("Thirty-Two Step Chop", { 1, 1, 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, { .5f, .5f, 0, .5f, 1, .5f },
                with ({ { "a_rate", 8 }, { "a_glide", .1f }, { "a_volume", 1 }, { "b_rate", 6 }, { "b_glide", .1f }, { "b_pan", .4f }, { "out", 2.5f } }), "Stutter"),
        preset ("Gate Speeds Up", { 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0 }, { 0, .25f, .5f, 1 },
                with ({ { "a_rate", 8 }, { "a_glide", .1f }, { "a_volume", 1 }, { "b_rate", 4 }, { "b_glide", 1 }, { "b_filter", -.5f }, { "cutoff", 20000 }, { "resonance", .2f }, { "out", 2 } }), "Stutter"),
        preset ("Machine Gate", { 1, 0 }, { 1, .15f, 1, 1, .15f, 1, .15f, 1 }, with ({ { "a_rate", 10 }, { "a_glide", .35f }, { "a_volume", .95f }, { "b_rate", 6 }, { "b_glide", .1f }, { "b_volume", .9f }, { "drive", .15f }, { "out", 5 } }), "Stutter"),
        preset ("Half Speed", { .5f, .5f, .5f, .5f }, {}, with ({ { "a_rate", 1 }, { "a_glide", 0 }, { "a_tape", 1 } }), "Stutter"),
        preset ("Drags Behind", { 0, 0, 0, 0, 0, .5f, 0, 0, 0, 0, 0, 0, .5f, .5f, .5f, .5f }, {}, with ({ { "a_rate", 4 }, { "a_glide", .1f }, { "a_tape", 1 } }), "Stutter"),
        preset ("Tape Stop", { 0, 0, 0, 0, 0, 0, 0, 1 }, {}, with ({ { "a_rate", 1 }, { "a_glide", 1 }, { "a_tape", 1 } }), "Stutter"),
        preset ("Rewind", { 0, 0, 0, 0, 0, 0, 1, 1 }, {}, with ({ { "a_rate", 4 }, { "a_glide", .2f }, { "a_tape", -1 } }), "Stutter"),
        preset ("Hand On The Record", { 0, .5f, 1, .4f, 0, 0, .8f, 1, 0, .5f, 1, .4f, 0, 1, 0, 1 }, {}, with ({ { "a_rate", 6 }, { "a_glide", .9f }, { "a_tape", -.9f } }), "Stutter"),
        preset ("Stop, Rewind, Repeat", { 0, 0, 0, 0, 0, 0, 0, 0, 0, r16, r16, r16, 0, 0, 0, 0, 0, r32, r32, r32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 1, 1 },
                with ({ { "a_rate", 6 }, { "a_stutter", 1 }, { "b_rate", 1 }, { "b_glide", .5f }, { "b_tape", -.9f } }), "Stutter"),
    };
    return i;
}

struct Allpass
{
    std::vector<float> d;
    size_t w = 0;
    void prepare (double ms, double sr) { d.assign ((size_t) (ms * 0.001 * sr) + 1, 0.0f); w = 0; }
    float tick (float x)
    {
        const float z = d[w], v = x - 0.6f * z;
        d[w] = v;
        if (++w == d.size()) w = 0;
        return z + 0.6f * v;
    }
};

// Eight-line feedback delay network: small, dense, about three seconds long.
struct Reverb
{
    std::vector<float> d[8];
    size_t w[8] {};
    float damp[8] {}, gain[8] {}, dampCoef = 0.5f;
    Allpass diffuse[2][2];

    void prepare (double sr)
    {
        const double ms[8] = { 29.7, 34.9, 39.1, 44.3, 51.1, 57.7, 64.3, 72.9 };
        for (int i = 0; i < 8; ++i)
        {
            d[i].assign ((size_t) (ms[i] * 0.001 * sr), 0.0f);
            gain[i] = std::pow (10.0f, -3.0f * (float) ms[i] * 0.001f / 2.8f) / std::sqrt (8.0f);
        }
        dampCoef = OnePole::coef (6500, sr);
        for (int c = 0; c < 2; ++c)
        {
            diffuse[c][0].prepare (c == 0 ? 7.1 : 7.7, sr);
            diffuse[c][1].prepare (c == 0 ? 2.3 : 2.6, sr);
        }
        clear();
    }
    void clear()
    {
        for (int i = 0; i < 8; ++i) { std::fill (d[i].begin(), d[i].end(), 0.0f); w[i] = 0; damp[i] = 0; }
        for (auto& c : diffuse) for (auto& a : c) std::fill (a.d.begin(), a.d.end(), 0.0f);
    }
    void tick (float l, float r, float& outL, float& outR)
    {
        const float in[2] { diffuse[0][1].tick (diffuse[0][0].tick (l)), diffuse[1][1].tick (diffuse[1][0].tick (r)) };
        float x[8];
        for (int i = 0; i < 8; ++i)
        {
            damp[i] += dampCoef * (d[i][w[i]] - damp[i]);
            x[i] = damp[i];
        }
        outL = 0.5f * (x[0] - x[2] + x[4] - x[6]);
        outR = 0.5f * (x[1] - x[3] + x[5] - x[7]);
        for (int span = 1; span < 8; span *= 2)
            for (int i = 0; i < 8; i += 2 * span)
                for (int j = i; j < i + span; ++j)
                {
                    const float a = x[j], b = x[j + span];
                    x[j] = a + b;
                    x[j + span] = a - b;
                }
        for (int i = 0; i < 8; ++i)
        {
            d[i][w[i]] = in[i & 1] + x[i] * gain[i];
            if (++w[i] == d[i].size()) w[i] = 0;
        }
    }
};

// Repeats slices of what just played, and slows it down like a hand on the tape.
// Everything it does lands a few milliseconds before the beat, so the hit on the beat stays whole.
struct Cutter
{
    struct Slice { std::vector<float> d; int age = 0; } slice[2];   // age: samples since it began
    struct Head { int from = -1, band = -1; double length = 0; bool back = false; } now, before;   // from -1 plays live
    struct Plan { int at = 0, missing = 0; bool begin = false, release = false; float chop = 0, slow = 0; double beat = 0; };

    void prepare (double sr)
    {
        capacity = (int) (2.0 * sr) + 64;
        for (auto& s : slice) s.d.assign ((size_t) capacity, 0.0f);
        recent.prepare ((int) (0.006 * sr) + 2 * kChunk);
        tape.prepare ((int) (8.0 * sr));
        fadeLength = std::max (8, (int) (0.003 * sr));
        glide = 1.0f - std::exp (-1.0f / (0.003f * (float) sr));
        reset();
    }
    void reset()
    {
        for (auto& s : slice) s.age = 0;
        recent.clear();
        now = before = {};
        recording = fade = tapeFade = onTape = 0;
        lag = oldLag = 0;
        rate = oldRate = loud = oldLoud = 1;
        started = wasOn = false;
        step[0] = step[1] = -1;
    }
    bool busy() const { return now.from >= 0 || fade > 0 || lag > 0 || tapeFade > 0; }

    float read (const Head& h, float live) const
    {
        if (h.from < 0) return live;
        const auto& s = slice[h.from];
        if (s.age < h.length) return live;   // the first time round is the sound itself
        int turn = (int) (s.age / h.length), start = (int) (turn * h.length + 0.5);
        if (start > s.age) start = (int) (--turn * h.length + 0.5);
        if (turn == 0) return live;
        const int p = s.age - start, whole = (int) (h.length + 0.5);
        const float in = p < fadeLength ? ((float) p + 0.5f) / (float) fadeLength : 1.0f;
        if (h.back)
        {
            const float y = s.d[(size_t) std::max (0, whole - 1 - p)];
            return in < 1.0f && turn > 1 ? lerp (s.d[(size_t) p], y, in) : y;
        }
        const float y = s.d[(size_t) std::min (p, capacity - 1)];
        return in < 1.0f ? lerp (s.d[(size_t) (whole + p)], y, in) : y;
    }

    float readTape (double delay) const
    {
        const int i = (int) delay;
        const float f = (float) (delay - i), y0 = tape.at (i), y1 = tape.at (i + 1), y2 = tape.at (i + 2), ym = i > 0 ? tape.at (i - 1) : y0;
        const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }

    void apply (const Plan& p, float target)
    {
        if (p.begin)
        {
            recording ^= 1;
            started = true;
            auto& s = slice[recording];
            s.age = std::min (p.missing, capacity - 1);
            const int have = std::min (s.age, recent.mask);
            std::fill_n (s.d.begin(), s.age - have, 0.0f);
            for (int k = 0; k < have; ++k) s.d[(size_t) (s.age - have + k)] = recent.at (have - 1 - k);
        }
        Head next;
        next.band = sliceFor (std::fabs (p.chop));
        if (next.band >= 0)
        {
            next.from = recording;
            next.back = p.chop < 0;
            next.length = std::clamp (kSlices[next.band] / p.beat, 2.0 * fadeLength + 2.0, (double) (capacity - fadeLength - 2));
        }
        if (next.from != now.from || next.band != now.band || next.back != now.back)
        {
            before = now;
            now = next;
            fade = fadeLength;
        }
        if (p.release)
        {
            if (lag > 0) { oldLag = lag; oldRate = rate; oldLoud = loud; tapeFade = fadeLength; }
            lag = 0;
            rate = target;
            loud = 1;
        }
    }

    void run (float* x, int n, const Plan& p)
    {
        const float target = p.slow >= 0 ? 1.0f - p.slow : 1.0f + 2.0f * p.slow, ramp = p.release ? 0.0f : (target - rate) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            if (i == p.at) apply (p, target);
            const float in = x[i];
            recent.push (in);
            for (auto& s : slice)
                if (s.age < capacity) s.d[(size_t) s.age] = in;
            float y = read (now, in);
            if (fade > 0) y = lerp (y, read (before, in), (float) fade-- / (float) fadeLength);
            for (auto& s : slice)
                if (s.age < (1 << 30)) ++s.age;

            tape.push (y);
            if (onTape < tape.mask - 8) ++onTape;
            rate += ramp;
            const double furthest = std::max (0, onTape - 4);
            if (lag > 0 || rate < 0.999f)
            {
                lag = std::clamp (lag + 1.0 - rate, 0.0, furthest);
                loud += glide * (std::min (1.0f, 8.0f * std::fabs (rate)) - loud);   // a stopped tape is silent
                y = readTape (lag) * loud;
            }
            if (tapeFade > 0)
            {
                oldLag = std::clamp (oldLag + 1.0 - oldRate, 0.0, furthest);
                y = lerp (y, readTape (oldLag) * oldLoud, (float) tapeFade-- / (float) fadeLength);
            }
            x[i] = y;
        }
    }

    Ring recent, tape;
    int capacity = 0, recording = 0, fade = 0, fadeLength = 8, tapeFade = 0, onTape = 0;
    double lag = 0, oldLag = 0;   // how far behind live the tape is
    float rate = 1, oldRate = 1, loud = 1, oldLoud = 1, glide = 1;
    bool started = false, wasOn = false;
    int step[2] { -1, -1 };
    double since[2] {};
};

class Lurch : public Plugin
{
public:
    Lurch() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    std::atomic<float> head[2] {}, follow { 0 };   // for the picture

    // Where a pattern has got to, in steps, with swing applied to each pair.
    double position (int lane, double ppq, double lateBy) const
    {
        const double p = ppq / kRates[(int) val (lane == 0 ? rateA : rateB)] - lateBy;
        const double pair = 2.0 * std::floor (p * 0.5), into = p - pair, s = 0.6 * val (swing);
        return pair + (into < 1.0 + s ? into / (1.0 + s) : 1.0 + (into - 1.0 - s) / (1.0 - s));
    }

    float playing (int lane, double steps) const
    {
        const double count = std::floor (val (lane == 0 ? stepsA : stepsB));
        return (float) (steps - count * std::floor (steps / count));
    }

    float level (int lane, double steps, float minGlide = 0) const
    {
        const int count = (int) val (lane == 0 ? stepsA : stepsB), base = lane == 0 ? patternA : patternB;
        const double whole = std::floor (steps);
        const int i = (int) (((int64_t) whole % count + count) % count);
        const float glide = std::clamp (val (lane == 0 ? glideA : glideB), minGlide, 1.0f);
        const float t = glide > 0 ? std::min (1.0f, (float) (steps - whole) / glide) : 1.0f;
        return lerp (val (base + (i + count - 1) % count), val (base + i), smoothstep (t));
    }

private:
    void prepareDsp() override
    {
        for (auto& r : bendRing) r.prepare ((int) (0.04 * sr) + 64);
        reverb.prepare (sr);
        for (auto& c : cutter) c.prepare (sr);
    }

    void resetDsp() override
    {
        for (auto& r : bendRing) r.clear();
        for (auto& c : channel) c = {};
        reverb.clear();
        for (auto& c : cutter) c.reset();
        env.reset();
        lowMix.reset(); bandMix.reset(); highMix.reset(); ringing.reset();
        reverbTail = 0;
    }

    // Works out what Stutter and Tape should be doing at the end of this chunk, and exactly when it starts.
    void cut (int c, float* x, int n, float e)
    {
        auto& k = cutter[c];
        const double beat = transport.bpm / (60.0 * sr), look = 0.004 * sr;
        auto amount = [&] (int source, int target) { return val (amounts + source * kTargets + target); };
        Cutter::Plan plan;
        plan.beat = beat;
        double since = 1.0e12;
        bool lanes = false, fresh = false, chopFirst = false, tapeFirst = false;
        for (int lane = 0; lane < 2; ++lane)
        {
            const float chop = amount (lane, toStutter), slow = amount (lane, toTape);
            if (chop == 0 && slow == 0) { k.step[lane] = -1; continue; }
            lanes = true;
            const double p = position (lane, transport.ppq + (n + look) * beat, c == 1 ? (double) val (stereo) : 0.0), whole = std::floor (p);
            const int count = (int) val (lane == 0 ? stepsA : stepsB), i = (int) (((int64_t) whole % count + count) % count);
            const double late = 0.6 * val (swing), stretch = ((int64_t) whole & 1) != 0 ? 1.0 - late : 1.0 + late;
            const double into = (p - whole) * stretch * kRates[(int) val (lane == 0 ? rateA : rateB)] / beat;
            if (i != k.step[lane] || into + 64.0 < k.since[lane])
            {
                fresh = true;
                since = std::min (since, into);
                chopFirst |= i == 0 && chop != 0;
                tapeFirst |= i == 0 && slow != 0;
            }
            k.step[lane] = i;
            k.since[lane] = into;
            const float height = val ((lane == 0 ? patternA : patternB) + i);
            plan.chop += chop * height;
            if (height > 0.005f) plan.slow += slow * level (lane, p);
        }
        const float chopFollow = amount (2, toStutter), slowFollow = amount (2, toTape);
        plan.chop = std::clamp (plan.chop + chopFollow * e, -1.0f, 1.0f);
        plan.slow = std::clamp (plan.slow + slowFollow * e, -1.0f, 1.0f);
        if (! lanes && chopFollow == 0 && slowFollow == 0 && ! k.busy())
        {
            k.started = k.wasOn = false;
            k.onTape = 0;
            return;
        }
        if (std::fabs (plan.slow) < 0.02f) plan.slow = 0;

        const bool on = std::fabs (plan.chop) >= kStutterFrom;
        if (fresh)
        {
            const int at = n - (int) std::min (since, 1.0e9);
            plan.at = std::clamp (at, 0, n - 1);
            plan.missing = std::max (0, -at);
            plan.begin = ! on || chopFirst || ! k.started;
        }
        else if (on && (! k.wasOn || (! lanes && k.slice[k.recording].age * beat > 4.0)))
        {
            // The follower has no steps to go by, so it catches the hit that set it off.
            plan.begin = true;
            plan.missing = (int) look;
        }
        k.wasOn = on;
        plan.release = tapeFirst || plan.slow == 0;
        k.run (x, n, plan);
    }

    void render (float* l, float* r, int n) override
    {
        const float up = Follower::coef (2.0f, sr), down = Follower::coef (val (release), sr), forget = Follower::coef (3000, sr);
        float e = 0;
        for (int i = 0; i < n; ++i)
            e = env.tick (std::max (std::fabs (keyL[i]), std::fabs (keyR[i])), up, down, forget);

        const double beat = transport.bpm / (60.0 * sr), end = transport.ppq + n * beat;
        const float quick = 1.0f - std::exp (-(float) n / (0.0012f * (float) sr));
        const float amt = val (drive);

        for (int c = 0; c < 2; ++c)
        {
            float s[kSources];
            for (int lane = 0; lane < 2; ++lane)
            {
                const double stepSeconds = kRates[(int) val (lane == 0 ? rateA : rateB)] * 60.0 / transport.bpm;
                const double p = position (lane, end, c == 1 ? (double) val (stereo) : 0.0);
                s[lane] = level (lane, p, (float) std::min (1.0, 0.004 / stepSeconds));
                if (c == 0) head[lane].store (playing (lane, p), std::memory_order_relaxed);
            }
            s[2] = clamp01 (e);

            float volume = 1, octaves = 0, grit = amt, bend = 0, pan = 0, send = val (space);
            for (int k = 0; k < kSources; ++k)
            {
                const float* const v = s;
                auto a = [&] (int target) { return val (amounts + k * kTargets + target); };
                const float av = a (toVolume), ab = a (toBend);
                volume *= av >= 0 ? 1.0f - av * (1.0f - v[k]) : 1.0f + av * v[k];
                octaves += a (toFilter) * v[k];
                grit += a (toDrive) * v[k];
                bend += std::fabs (ab) * (ab >= 0 ? v[k] : 1.0f - v[k]);
                pan += a (toPan) * (k < 2 ? 2.0f * v[k] - 1.0f : v[k]);
                send += a (toSpace) * v[k];
            }
            grit = clamp01 (grit);
            pan = std::clamp (pan, -1.0f, 1.0f);

            auto& ch = channel[c];
            ch.volume.set (volume * volume * std::min (1.0f, c == 0 ? 1.0f - pan : 1.0f + pan), quick, n);
            ch.g.set (Svf::coef (std::clamp (val (cutoff) * std::exp2 (5.0f * octaves), 20.0f, 20000.0f), sr), quick, n);
            ch.gain.set (fromDb (36.0f * grit), quick, n);
            ch.wetDrive.set (std::min (1.0f, grit * 8.0f), quick, n);
            ch.bend.set (std::min (bend, 1.5f) * 0.018f * (float) sr, 1.0f - std::exp (-(float) n / (0.010f * (float) sr)), n);
            ch.send.set (clamp01 (send), quick, n);
        }
        follow.store (clamp01 (e), std::memory_order_relaxed);

        const int type = (int) val (filterType);
        const float k1 = 1.35f, k2 = lerp (1.35f, 0.07f, std::pow (val (resonance), 0.7f));
        lowMix.set (type == 0 ? 1.0f : 0.0f, ctl, n);
        bandMix.set (type == 1 ? 1.0f : 0.0f, ctl, n);
        highMix.set (type == 2 ? 1.0f : 0.0f, ctl, n);
        ringing.set (k2, ctl, n);

        const bool spaceOn = channel[0].send.y > 1.0e-4f || channel[1].send.y > 1.0e-4f;
        if (spaceOn) reverbTail = (int) (4.0 * sr);
        float* io[2] { l, r };
        for (int c = 0; c < 2; ++c) cut (c, io[c], n, clamp01 (e));
        for (int i = 0; i < n; ++i)
        {
            const float lw = lowMix.next(), bw = bandMix.next(), hw = highMix.next(), k = ringing.next();
            float send[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& ch = channel[c];
                float x = io[c][i];

                const float gain = ch.gain.next();
                const float hot = ch.sat.tick (x * gain) / std::sqrt (gain) * 1.15f;
                x = lerp (x, hot, ch.wetDrive.next());

                const float g = ch.g.next();
                ch.f1.tick (x, g, k1);
                ch.f2.tick (lw * ch.f1.lp + hw * ch.f1.hp + bw * x, g, k);
                x = (lw * ch.f2.lp + hw * ch.f2.hp + bw * ch.f2.bp * k) * (0.6f + 0.3f * k);

                bendRing[c].push (x);
                const float b = ch.bend.next();
                if (b > 0.0001f) x = bendRing[c].read (b);

                x *= ch.volume.next();
                send[c] = x * ch.send.next();
                io[c][i] = x;
            }
            if (reverbTail > 0)
            {
                float wl, wr;
                reverb.tick (send[0], send[1], wl, wr);
                l[i] += wl;
                r[i] += wr;
            }
        }
        reverbTail = std::max (0, reverbTail - n);
    }

    Cutter cutter[2];
    struct Channel { Ctl volume, g, gain, wetDrive, bend, send; Svf f1, f2; Sat sat; } channel[2];
    Ctl lowMix, bandMix, highMix, ringing;
    Ring bendRing[2];
    Reverb reverb;
    RelativeEnv env;
    int reverbTail = 0;
};

//==============================================================================
struct Lane : juce::Component
{
    Lane (Lurch& p, int which) : plugin (p), lane (which) { getProperties().set ("hint", "Drag across to draw the pattern."); }

    int shown() const { return plugin.val (lane == 0 ? stepsA : stepsB) > 16.5f ? kSteps : 16; }

    // While this pattern drives Stutter, say which slice each step stands for.
    void describe (int s)
    {
        const float amount = std::fabs (plugin.val (amounts + lane * kTargets + toStutter));
        juce::String hint = "Drag across to draw the pattern.";
        if (amount > 0)
        {
            const int slice = sliceFor (amount * plugin.val ((lane == 0 ? patternA : patternB) + s));
            hint = "Step " + juce::String (s + 1) + (slice < 0 ? juce::String (" plays live, and is what the steps after it repeat.") : " repeats in " + juce::String (kSliceNames[slice]) + " slices.");
        }
        getProperties().set ("hint", hint);
    }
    void mouseMove (const juce::MouseEvent& e) override { describe (std::clamp ((int) ((float) e.x / (float) getWidth() * (float) shown()), 0, shown() - 1)); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const int count = (int) plugin.val (lane == 0 ? stepsA : stepsB);
        const int cells = shown();
        const float w = (float) getWidth() / (float) cells, h = (float) getHeight();
        const float pos = std::fmod (plugin.head[lane].load(), (float) count);
        for (int s = 0; s < cells; ++s)
        {
            const float v = plugin.val ((lane == 0 ? patternA : patternB) + s);
            const juce::Rectangle<float> cell (w * (float) s + 1, 0, w - 2, h);
            g.setColour (t.ink.withAlpha (s < count ? 0.09f : 0.03f));
            g.fillRect (cell);
            g.setColour (s >= count ? t.ink.withAlpha (0.08f) : s == (int) pos ? t.accent : t.ink.withAlpha (0.42f));
            g.fillRect (cell.withTop (h - std::max (2.0f, v * h)));
        }

        // The curve the sound actually follows.
        juce::Path curve;
        const int points = count * 12;
        for (int i = 0; i <= points; ++i)
        {
            const double steps = (double) i / 12.0 * 0.99999;
            const juce::Point<float> pt (w * (float) steps, h - 1 - (h - 2) * plugin.level (lane, steps));
            i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
        }
        g.setColour (t.ink);
        g.strokePath (curve, juce::PathStrokeType (1.5f));
        g.setColour (t.accent);
        g.fillRect (w * pos - 0.75f, 0.0f, 1.5f, h);
    }

    void mouseDown (const juce::MouseEvent& e) override { last = -1; mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const int s = std::clamp ((int) ((float) e.x / (float) getWidth() * (float) shown()), 0, shown() - 1);
        const float v = clamp01 (1.0f - (float) e.y / (float) getHeight());
        // Fill in any steps a fast drag jumped over.
        const int from = last < 0 ? s : last;
        for (int i = std::min (from, s); i <= std::max (from, s); ++i)
        {
            const float mix = from == s ? 1.0f : (float) (i - from) / (float) (s - from);
            plugin.setParam ((lane == 0 ? "a" : "b") + juce::String (i + 1), last < 0 ? v : lerp (lastValue, v, mix));
        }
        last = s;
        lastValue = v;
        describe (s);
    }

    Lurch& plugin;
    int lane, last = -1;
    float lastValue = 0;
};

struct Matrix : juce::Component
{
    explicit Matrix (Lurch& p) : plugin (p) {}
    static constexpr int left = 48, top = 22;

    juce::Rectangle<float> cell (int s, int t) const
    {
        const float w = (float) (getWidth() - left) / kTargets, h = (float) (getHeight() - top) / kSources;
        return juce::Rectangle<float> ((float) left + w * (float) t, (float) top + h * (float) s, w, h).reduced (1.5f);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        g.setFont (sans (14.0f));
        g.setColour (t.ink);
        for (int c = 0; c < kTargets; ++c)
            g.drawText (kTargetNames[c], cell (0, c).expanded (3, 0).withY (0).withHeight ((float) top - 2), juce::Justification::centred, false);
        for (int s = 0; s < kSources; ++s)
        {
            g.setColour (t.ink);
            g.drawText (kSourceNames[s], cell (s, 0).withX (0).withWidth ((float) left - 8), juce::Justification::centredLeft);
            for (int c = 0; c < kTargets; ++c)
            {
                const auto r = cell (s, c);
                const float v = plugin.val (amounts + s * kTargets + c);
                const bool over = s == overSource && c == overTarget;
                g.setColour (t.ink.withAlpha (over ? 0.18f : 0.09f));
                g.fillRect (r);
                const float mid = r.getCentreY(), len = v * (r.getHeight() * 0.5f - 1);
                g.setColour (v >= 0 ? t.accent : t.ink.withAlpha (0.75f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX() + 5, std::min (mid, mid - len), r.getRight() - 5, std::max (mid, mid - len)));
                g.setColour (t.ink.withAlpha (0.35f));
                g.fillRect (r.getX() + 5, mid - 0.5f, r.getWidth() - 10, 1.0f);
                if (over)
                {
                    g.setColour (t.ink);
                    g.drawText (juce::String (juce::roundToInt (v * 100)), v >= 0 ? r.withTrimmedTop (r.getHeight() - 20) : r.withHeight (20), juce::Justification::centred);
                }
            }
        }
    }

    void find (juce::Point<int> pos)
    {
        overSource = overTarget = -1;
        for (int s = 0; s < kSources; ++s)
            for (int c = 0; c < kTargets; ++c)
                if (cell (s, c).expanded (1.5f).contains (pos.toFloat())) { overSource = s; overTarget = c; }
        if (auto* p = target())
            for (auto& spec : plugin.info.params)
                if (spec.id == p->paramID) getProperties().set ("hint", spec.hint);
    }
    juce::RangedAudioParameter* target() const { return overSource < 0 ? nullptr : plugin.param (amountId (overSource, overTarget)); }

    void mouseMove (const juce::MouseEvent& e) override { find (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override   { overSource = overTarget = -1; }
    void mouseDown (const juce::MouseEvent& e) override { find (e.getPosition()); if (auto* p = target()) { grabbed = p->getValue(); p->beginChangeGesture(); } }
    void mouseUp (const juce::MouseEvent&) override     { if (auto* p = target()) p->endChangeGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (auto* p = target()) p->setValueNotifyingHost (clamp01 (grabbed - (float) e.getDistanceFromDragStartY() / 180.0f)); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (auto* p = target()) p->setValueNotifyingHost (0.5f); }

    Lurch& plugin;
    int overSource = -1, overTarget = -1;
    float grabbed = 0;
};

struct LurchCanvas : Canvas
{
    explicit LurchCanvas (Lurch& p)
        : Canvas (p), lanes { { p, 0 }, { p, 1 } }, matrix (p),
          bars { { p, "a_steps" }, { p, "a_glide" }, { p, "b_steps" }, { p, "b_glide" } }
    {
        for (int i = 0; i < 2; ++i)
        {
            rate[i].addItemList (kRateNames, 1);
            rate[i].setJustificationType (juce::Justification::centred);
            rate[i].setTitle (i == 0 ? "Pattern A step length" : "Pattern B step length");
            rate[i].getProperties().set ("hint", "Length of one step.");
            links[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, i == 0 ? "a_rate" : "b_rate", rate[i]);
            addAndMakeVisible (rate[i]);
            addAndMakeVisible (lanes[i]);
        }
        for (auto& b : bars) addAndMakeVisible (b);
        addAndMakeVisible (matrix);
    }
    void resized() override
    {
        for (int i = 0; i < 2; ++i)
        {
            const int y = 4 + i * 166;
            rate[i].setBounds (50, y, 92, 26);
            bars[i * 2].setBounds (150, y, 120, 26);
            bars[i * 2 + 1].setBounds (278, y, 130, 26);
            lanes[i].setBounds (22, y + 34, 472, 122);
        }
        matrix.setBounds (514, 6, 364, 320);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (plugin.info.theme.ink);
        g.setFont (serif (22.0f));
        g.drawText ("A", 22, 4, 26, 26, juce::Justification::centredLeft);
        g.drawText ("B", 22, 170, 26, 26, juce::Justification::centredLeft);
    }

    Lane lanes[2];
    Matrix matrix;
    Bar bars[4];
    juce::ComboBox rate[2];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> links[2];
};

std::unique_ptr<Canvas> Lurch::createCanvas() { return std::make_unique<LurchCanvas> (*this); }
} // namespace

LDSP_EXPORT (Lurch)
