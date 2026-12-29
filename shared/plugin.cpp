#include "plugin.h"

namespace ldsp
{
Param knob (juce::String id, juce::String name, float lo, float hi, float def, Unit unit, juce::String hint, float centre)
{
    Param p;
    p.id = id; p.name = name; p.lo = lo; p.hi = hi; p.def = def; p.unit = unit; p.hint = hint; p.centre = centre;
    return p;
}

Param choice (juce::String id, juce::String name, juce::StringArray choices, int def, juce::String hint)
{
    Param p;
    p.id = id; p.name = name; p.choices = choices; p.hi = (float) choices.size() - 1; p.def = (float) def; p.hint = hint; p.unit = Unit::none;
    return p;
}

Param toggle (juce::String id, juce::String name, bool def, juce::String hint)
{
    Param p;
    p.id = id; p.name = name; p.def = def ? 1.0f : 0.0f; p.hint = hint; p.toggle = true; p.unit = Unit::none;
    return p;
}

Param offPanel (Param p) { p.onPanel = false; return p; }
Param noDice (Param p)   { p.dice = false; return p; }
Param late (Param p)     { p.late = true; return p; }
Param sticky (Param p)   { p.dice = false; p.sticky = true; return p; }

// juce::String (x, 0) prints every digit it has, which is not what zero places should mean.
static juce::String number (float v, int places) { return places == 0 ? juce::String (juce::roundToInt (v)) : juce::String (v, places); }

static juce::String toText (float v, const Param& p)
{
    switch (p.unit)
    {
        case Unit::percent: return juce::String (juce::roundToInt (v * 100.0f)) + "%";
        case Unit::hz:      return v < 1000 ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v * 0.001f, v < 10000 ? 2 : 1) + " kHz";
        case Unit::db:      return (v > 0.05f && p.lo < 0 ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB";
        case Unit::ms:      return number (v, v < 10 ? 1 : 0) + " ms";
        case Unit::seconds: return juce::String (v, v < 10 ? 2 : 1) + " s";
        case Unit::metres:  return juce::String (v, 1) + " m";
        case Unit::cents:   return number (v, v < 10 ? 1 : 0) + " ct";
        case Unit::whole:   return juce::String (juce::roundToInt (v));
        case Unit::octaves: return (v > 0.005f ? "+" : "") + juce::String (std::abs (v) < 0.005f ? 0.0f : v, 2) + " oct";
        case Unit::none:    break;
    }
    return juce::String (v, 2);
}

static float fromText (const juce::String& text, const Param& p)
{
    const auto t = text.trim().toLowerCase();
    const float v = t.getFloatValue();
    if (p.unit == Unit::percent) return v * 0.01f;
    if (p.unit == Unit::hz && t.contains ("k")) return v * 1000.0f;
    if (p.unit == Unit::seconds && t.contains ("ms")) return v * 0.001f;
    return v;
}

static std::unique_ptr<juce::RangedAudioParameter> makeParam (const Param& p)
{
    const juce::ParameterID id { p.id, 1 };
    if (p.toggle)
        return std::make_unique<juce::AudioParameterBool> (id, p.name, p.def > 0.5f);
    if (! p.choices.isEmpty())
        return std::make_unique<juce::AudioParameterChoice> (id, p.name, p.choices, (int) p.def);

    juce::NormalisableRange<float> range (p.lo, p.hi, p.unit == Unit::whole ? 1.0f : 0.0f);
    if (p.centre != 0)
        range.setSkewForCentre (p.centre);
    return std::make_unique<juce::AudioParameterFloat> (id, p.name, range, p.def,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([p] (float v, int) { return toText (v, p); })
            .withValueFromStringFunction ([p] (const juce::String& t) { return fromText (t, p); }));
}

static Info complete (Info i)
{
    if (! i.instrument)
        i.params.push_back (noDice (knob ("mix", "Mix", 0, 1, i.defaultMix, Unit::percent,
                                          i.mixLaw == MixLaw::balance ? "Original against effect. In the middle both are at full level."
                                                                      : "Original against effect.")));
    i.params.push_back (noDice (knob ("out", "Output", -24, 12, 0, Unit::db, "Level after everything else.")));
    i.params.push_back (noDice (offPanel (toggle ("bypass", "Bypass", false, "Pass the original through untouched."))));

    // Presets only list what differs from the defaults. Spell them out, then open on the first one.
    for (auto& preset : i.presets)
        for (auto& p : i.params)
            if (p.id != "bypass" && ! p.sticky && std::none_of (preset.values.begin(), preset.values.end(), [&] (auto& s) { return s.id == p.id; }))
                preset.values.push_back ({ p.id, p.def });
    if (! i.presets.empty())
        for (auto& [id, value] : i.presets.front().values)
            for (auto& p : i.params)
                if (p.id == id) p.def = value;
    return i;
}

static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout (const Info& i)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (bool late : { false, true })
        for (auto& p : i.params)
            if (p.late == late) layout.add (makeParam (p));
    return layout;
}

juce::AudioProcessor::BusesProperties Plugin::makeBuses (const Info& i)
{
    if (i.instrument)
        return BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    auto b = BusesProperties()
                 .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                 .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    return i.sidechain ? b.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false) : b;
}

Plugin::Plugin (Info i)
    : AudioProcessor (makeBuses (i)),
      info (complete (std::move (i))),
      state (*this, nullptr, "LibreDSP", makeLayout (info))
{
    for (auto& p : info.params)
        raw.push_back (state.getRawParameterValue (p.id));
    if (! info.instrument) mixValue = state.getRawParameterValue ("mix");
    outValue = state.getRawParameterValue ("out");
    bypassValue = state.getRawParameterValue ("bypass");
}

Plugin::~Plugin() { cancelPendingUpdate(); }

bool Plugin::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (info.instrument)
        return in.isDisabled() && (out == stereo || out == mono);
    if (! (out == stereo && (in == stereo || in == mono)) && ! (out == mono && in == mono))
        return false;
    if (l.inputBuses.size() > 1)
    {
        const auto key = l.getChannelSet (true, 1);
        return key.isDisabled() || key == mono || key == stereo;
    }
    return true;
}

void Plugin::prepareToPlay (double rate, int)
{
    sr = rate;
    maxLatency = 0;
    prepareDsp();
    latency = wantedLatency();
    for (auto& r : dryRing)
        r.prepare (maxLatency + 2 * kChunk);
    for (auto* c : { &wetGain, &dryGain, &outGain, &active, &gate })
        c->reset();
    resetDsp();
    notesGoingOut.ensureSize (8192);
    std::memset (sounding, 0, sizeof (sounding));
    muted = false;
    quietFor = 0;
    asleep = false;
    wasBypassed = false;
    catchUp = 0;
    setLatencySamples (latency.load());
}

void Plugin::handleAsyncUpdate() { setLatencySamples (latency.load()); }

void Plugin::send (const juce::MidiMessage& m, int offset)
{
    if (muted) return;
    if (m.isNoteOnOrOff())
    {
        auto& count = sounding[m.getChannel() - 1][m.getNoteNumber()];
        if (m.isNoteOn()) count = (uint8_t) std::min (255, count + 1);
        else if (count > 0) --count;
    }
    notesGoingOut.addEvent (m, chunkStart + std::max (0, offset));
}

void Plugin::releaseNotes (int offset)
{
    for (int c = 0; c < 16; ++c)
        for (int k = 0; k < 128; ++k)
            if (sounding[c][k] > 0)
            {
                notesGoingOut.addEvent (juce::MidiMessage::noteOff (c + 1, k), chunkStart + std::max (0, offset));
                sounding[c][k] = 0;
            }
}

void Plugin::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    auto in = getBusBuffer (buffer, true, 0);
    auto out = getBusBuffer (buffer, false, 0);
    if ((in.getNumChannels() == 0 && ! info.instrument) || out.getNumChannels() == 0)
        return;
    notesGoingOut.clear();
    auto nextNote = midi.cbegin();

    juce::AudioBuffer<float> key;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
        key = getBusBuffer (buffer, true, 1);

    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto bpm = pos->getBpm(); bpm.hasValue() && *bpm > 1.0)
                transport.bpm = *bpm;
            transport.playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue() && transport.playing)
                transport.ppq = *ppq;
            if (auto sig = pos->getTimeSignature(); sig.hasValue() && sig->numerator > 0 && sig->denominator > 0)
            {
                transport.barLength = 4.0 * sig->numerator / sig->denominator;
                transport.beatUnit = sig->denominator;
            }
            if (auto bar = pos->getPpqPositionOfLastBarStart(); bar.hasValue())
                transport.bar = *bar;
        }

    const float mix = mixValue != nullptr ? mixValue->load() : 1.0f, outTarget = fromDb (outValue->load());
    const bool bypassed = bypassValue->load() > 0.5f;
    const float wetTarget = info.mixLaw == MixLaw::balance ? std::min (1.0f, 2.0f * mix) : mix;
    const float dryTarget = info.mixLaw == MixLaw::balance ? std::min (1.0f, 2.0f - 2.0f * mix) : 1.0f - mix;

    const int total = buffer.getNumSamples();
    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = std::min (kChunk, total - pos);
        ctl = 1.0f - std::exp (-(float) n / (0.012f * (float) sr));

        // Copy first: with a mono input the output can share memory with the sidechain.
        float wet[2][kChunk], dry[2][kChunk], beside[2][kChunk], keyCopy[2][kChunk];
        float peak = 0;

        // A change of latency happens behind a short fade that lasts until render() has caught up, or it would click.
        const int wanted = wantedLatency();
        const bool switching = wanted != latency.load (std::memory_order_relaxed);
        gate.set (switching || catchUp > 0 ? 0.0f : 1.0f, 1.0f - std::exp (-(float) n / (0.004f * (float) sr)), n);
        catchUp = std::max (0, catchUp - n);
        if (switching && gate.v < 0.001f)
        {
            latency = wanted;
            catchUp = wanted + n;
            resetDsp();
            triggerAsyncUpdate();
        }
        const int delay = latency.load (std::memory_order_relaxed);
        for (int c = 0; c < 2; ++c)
        {
            const float* src = in.getNumChannels() > 0 ? in.getReadPointer (std::min (c, in.getNumChannels() - 1), pos) : nullptr;
            for (int i = 0; i < n; ++i)
            {
                const float x = src == nullptr || isBad (src[i]) ? 0.0f : src[i];
                wet[c][i] = x;
                peak = std::max (peak, std::fabs (x));
                dryRing[c].push (x);
                dry[c][i] = beside[c][i] = dryRing[c].at (delay);
            }
            if (key.getNumChannels() > 0)
            {
                const float* k = key.getReadPointer (std::min (c, key.getNumChannels() - 1), pos);
                for (int i = 0; i < n; ++i) keyCopy[c][i] = isBad (k[i]) ? 0.0f : k[i];
            }
            else
                std::copy_n (wet[c], n, keyCopy[c]);
        }
        if (info.notesOut && key.getNumChannels() > 0)
        {
            // Some hosts connect the sidechain whether or not anything feeds it. A player must not sit
            // listening to nothing, so it hears the track until the sidechain makes a sound, and again if it stops for long.
            float loudest = 0;
            for (auto& side : keyCopy) for (int i = 0; i < n; ++i) loudest = std::max (loudest, std::fabs (side[i]));
            sideSilentFor = loudest > 1.0e-4f ? 0 : std::min (sideSilentFor + n, 1.0e9);
            if (sideSilentFor > 4 * sr)
                for (int c = 0; c < 2; ++c) std::copy_n (wet[c], n, keyCopy[c]);
        }
        dryL = dry[0]; dryR = dry[1];
        mixL = beside[0]; mixR = beside[1];
        keyL = keyCopy[0]; keyR = keyCopy[1];

        active.set (bypassed ? 0.0f : 1.0f, ctl, n);
        const bool off = bypassed && active.v < 1.0e-4f;
        chunkStart = pos;
        if (wasBypassed != off)
            releaseNotes (0);
        if (wasBypassed && ! off)
            resetDsp();
        wasBypassed = off;

        for (; nextNote != midi.cend() && (*nextNote).samplePosition < pos + n; ++nextNote)
        {
            const auto m = (*nextNote).getMessage();
            const int offset = std::max (0, (*nextNote).samplePosition - pos);
            if (off && info.notesIn && info.notesOut)
                send (m, offset);
            muted = off;
            noteEvent (m, offset);
            muted = false;
            quietFor = 0;
            asleep.store (false, std::memory_order_relaxed);
        }
        if (keepAwake())
        {
            quietFor = 0;
            asleep.store (false, std::memory_order_relaxed);
        }

        if (peak > 1.0e-6f)
        {
            quietFor = 0;
            asleep.store (false, std::memory_order_relaxed);
        }

        if (off || asleep.load (std::memory_order_relaxed))
        {
            std::fill_n (wet[0], n, 0.0f);
            std::fill_n (wet[1], n, 0.0f);
        }
        else
        {
            render (wet[0], wet[1], n);

            float wetPeak = 0;
            bool bad = false;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    bad |= isBad (wet[c][i]);
                    wetPeak = std::max (wetPeak, std::fabs (wet[c][i]));
                }
            if (bad)
            {
                resetDsp();
                std::fill_n (wet[0], n, 0.0f);
                std::fill_n (wet[1], n, 0.0f);
            }
            if (peak <= 1.0e-6f && wetPeak <= 1.0e-6f)
            {
                quietFor += n;
                if (quietFor > delay + (int64_t) (1.5 * sr))
                    asleep.store (true, std::memory_order_relaxed);
            }
            else
                quietFor = 0;
        }

        wetGain.set (wetTarget, ctl, n);
        dryGain.set (dryTarget, ctl, n);
        outGain.set (outTarget, ctl, n);
        const bool toMono = out.getNumChannels() == 1;
        float* o0 = out.getWritePointer (0, pos);
        float* o1 = toMono ? nullptr : out.getWritePointer (1, pos);
        for (int i = 0; i < n; ++i)
        {
            const float w = wetGain.next(), d = dryGain.next(), g = outGain.next(), a = active.next(), open = gate.next();
            const float l = open * lerp (dry[0][i], (beside[0][i] * d + wet[0][i] * w) * g, a);
            const float r = open * lerp (dry[1][i], (beside[1][i] * d + wet[1][i] * w) * g, a);
            if (toMono) { o0[i] = 0.5f * (l + r); }
            else        { o0[i] = l; o1[i] = r; }
        }

        transport.ppq += n * transport.bpm / (60.0 * sr);
    }
    if (info.notesOut)
        midi.swapWith (notesGoingOut);
}

void Plugin::setParam (const juce::String& id, float value)
{
    if (auto* p = param (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void Plugin::remember()
{
    history.push_back (state.copyState());
    if (history.size() > 32)
        history.erase (history.begin());
}

void Plugin::undo()
{
    if (history.empty())
        return;
    for (auto& p : info.params)
        if (auto child = history.back().getChildWithProperty ("id", p.id); child.isValid() && ! p.sticky)
            setParam (p.id, (float) child.getProperty ("value"));
    history.pop_back();
}

void Plugin::applyPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) info.presets.size()))
        return;
    remember();
    presetIndex = index;
    for (auto& [id, value] : info.presets[(size_t) index].values)
        setParam (id, value);
}

void Plugin::dice()
{
    remember();
    auto& random = juce::Random::getSystemRandom();
    for (auto& p : info.params)
        if (p.dice && ! p.toggle)
            if (auto* target = param (p.id))
                setParam (p.id, target->convertFrom0to1 (lerp (target->getDefaultValue(), random.nextFloat(), 0.85f)));
}

void Plugin::getStateInformation (juce::MemoryBlock& block)
{
    auto copy = state.copyState();
    copy.setProperty ("preset", presetIndex, nullptr);
    saveExtra (copy);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, block);
}

void Plugin::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presetIndex = std::clamp ((int) tree.getProperty ("preset", 0), 0, std::max (0, (int) info.presets.size() - 1));
            loadExtra (tree);
            state.replaceState (tree);
            if (getSampleRate() > 0)
                setLatencySamples (wantedLatency());
        }
}
} // namespace ldsp
