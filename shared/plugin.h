// The parts every LibreDSP plugin has in common: parameters, presets, dry/wet,
// latency, bypass, sleeping when idle, and the window. A plugin adds its DSP
// (render) and its picture (createCanvas).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp.h"

namespace ldsp
{
enum class Unit { none, percent, hz, db, ms, seconds, metres, cents, whole, octaves };

struct Param
{
    juce::String id, name;
    float lo = 0, hi = 1, def = 0, centre = 0;   // centre: value at 12 o'clock, 0 for linear
    Unit unit = Unit::percent;
    juce::String hint;
    juce::StringArray choices;
    bool toggle = false, onPanel = true, dice = true, sticky = false, late = false;
};

Param knob (juce::String id, juce::String name, float lo, float hi, float def, Unit unit, juce::String hint, float centre = 0);
Param choice (juce::String id, juce::String name, juce::StringArray choices, int def, juce::String hint);
Param toggle (juce::String id, juce::String name, bool def, juce::String hint);
Param offPanel (Param p);   // drawn by the canvas instead of the knob row
Param noDice (Param p);     // left alone by the Dice button
Param sticky (Param p);     // left alone by Dice, presets and undo: how you work, not how it sounds
Param late (Param p);       // added after a release: the host sees it last, so automation that goes by position stays put

struct Setting { juce::String id; float value; };

// Headings in the preset menu, in order.
inline constexpr const char* kGroups[] { "Everyday", "Styles", "Moving", "Stutter", "Drums", "Bass", "Vocals", "Instruments", "Strange" };

struct Preset
{
    juce::String name;
    std::vector<Setting> values;   // anything not listed goes to its default; the first preset is how the plugin opens
    juce::String group;            // heading it sits under in the menu, one of kGroups
};

enum class MixLaw
{
    crossfade,   // for effects that replace the sound
    balance      // both at full level in the middle; for effects that sit beside it
};

struct Theme { juce::Colour ground, ink, accent; };

struct Info
{
    juce::String name;
    Theme theme;
    MixLaw mixLaw = MixLaw::crossfade;
    float defaultMix = 1.0f;
    double tailSeconds = 1.0;
    bool sidechain = false;
    bool instrument = false;               // no Mix, and no audio input except a sidechain
    bool notesIn = false, notesOut = false;
    int canvasHeight = 270;
    std::vector<Param> params;
    std::vector<Preset> presets;   // projects remember these by position, so add new ones at the end
};

struct Transport
{
    double ppq = 0, bpm = 120;          // ppq counts quarter notes
    double bar = 0, barLength = 4;      // where a bar starts, and how long bars are, in quarter notes
    int beatUnit = 4;                   // the lower number of the time signature
    bool playing = false;
};

class Plugin;

class Canvas : public juce::Component
{
public:
    explicit Canvas (Plugin& owner) : plugin (owner) {}
    virtual void tick() { repaint(); }   // 30 times a second while visible
protected:
    Plugin& plugin;
};

class Plugin : public juce::AudioProcessor,
               public juce::VST3ClientExtensions,
               private juce::AsyncUpdater
{
public:
    explicit Plugin (Info);
    ~Plugin() override;

    const Info info;
    juce::AudioProcessorValueTreeState state;

    float val (int index) const { return raw[(size_t) index]->load (std::memory_order_relaxed); }
    juce::RangedAudioParameter* param (const juce::String& id) const { return state.getParameter (id); }
    void setParam (const juce::String& id, float value);

    void applyPreset (int index);
    void dice();
    void undo();
    bool canUndo() const { return ! history.empty(); }
    int presetIndex = 0;

    bool isAsleep() const { return asleep.load (std::memory_order_relaxed); }

    virtual std::unique_ptr<Canvas> createCanvas() = 0;
    virtual juce::File played (bool /*lastPhrase*/) const { return {}; }   // what was played on it, as MIDI
    virtual void settle() {}   // finish background work now; used by the offline tests

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                             { return true; }
    const juce::String getName() const override                 { return info.name; }
    bool acceptsMidi() const override                           { return info.notesIn; }
    bool producesMidi() const override                          { return info.notesOut; }
    double getTailLengthSeconds() const override                { return info.tailSeconds; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return "Default"; }
    void changeProgramName (int, const juce::String&) override  {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }
    bool getPluginHasMainInput() const override                 { return ! info.instrument; }   // or hosts would take the sidechain for the track's own sound
    juce::AudioProcessorParameter* getBypassParameter() const override { return param ("bypass"); }

protected:
    virtual void prepareDsp() = 0;                       // allocate for the current sr
    virtual void resetDsp() = 0;                         // silence everything
    virtual void render (float* l, float* r, int n) = 0; // replace with the fully wet sound; n <= kChunk

    // Notes arrive just before the render() they belong to, even while bypassed. A plugin that is due to play must keepAwake().
    virtual void noteEvent (const juce::MidiMessage&, int /*offset*/) {}
    virtual bool keepAwake() const { return false; }
    void send (const juce::MidiMessage&, int offset);   // offset: samples into this chunk
    void releaseNotes (int offset);                     // ends every note sent so far

    // Anything a project has to remember besides the settings.
    virtual void saveExtra (juce::ValueTree&) {}
    virtual void loadExtra (const juce::ValueTree&) {}

    virtual int wantedLatency() const { return 0; }   // how late render()'s output is; may change while playing
    int latencyNow() const { return latency.load (std::memory_order_relaxed); }   // what render() has to deliver this chunk

    double sr = 48000;
    float ctl = 1;                       // smoothing factor for Ctl::set this chunk
    Transport transport;                 // at the start of this chunk
    const float *dryL = nullptr, *dryR = nullptr;   // input delayed to line up with the output
    float *mixL = nullptr, *mixR = nullptr;         // what Mix blends with: starts as dryL and dryR, render() may line it up better
    const float *keyL = nullptr, *keyR = nullptr;   // sidechain if connected, otherwise the input
    int maxLatency = 0;                  // set in prepareDsp

private:
    void handleAsyncUpdate() override;
    void remember();
    static BusesProperties makeBuses (const Info&);

    std::vector<std::atomic<float>*> raw;
    std::atomic<float>*mixValue = nullptr, *outValue = nullptr, *bypassValue = nullptr;
    std::vector<juce::ValueTree> history;

    Ring dryRing[2];
    Ctl wetGain, dryGain, outGain, active, gate;
    std::atomic<int> latency { 0 };
    std::atomic<bool> asleep { false };
    int64_t quietFor = 0;
    int catchUp = 0;
    bool wasBypassed = false;

    juce::MidiBuffer notesGoingOut;
    uint8_t sounding[16][128] {};
    int chunkStart = 0;
    bool muted = false;
};

// Every plugin file ends with LDSP_EXPORT. The lab builds them all into one program instead.
struct Registry
{
    using Make = std::unique_ptr<Plugin> (*)();
    static std::vector<Make>& all() { static std::vector<Make> v; return v; }
    explicit Registry (Make m) { all().push_back (m); }
};
} // namespace ldsp

#if LDSP_LAB
 #define LDSP_EXPORT(Class) static ldsp::Registry registerMe { [] () -> std::unique_ptr<ldsp::Plugin> { return std::make_unique<Class>(); } };
#else
 #define LDSP_EXPORT(Class) juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Class(); }
#endif
