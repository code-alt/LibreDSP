#include "samples.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <map>

namespace ldsp
{
static std::shared_ptr<const Pack> decode (FindSound find, const juce::String& name)
{
    auto pack = std::make_shared<Pack>();
    int textSize = 0, soundSize = 0;
    const char* text = find ((name + "_txt").toRawUTF8(), textSize);
    const char* sound = find ((name + "_ogg").toRawUTF8(), soundSize);
    if (text == nullptr || sound == nullptr) { jassertfalse; return {}; }

    std::unique_ptr<juce::AudioFormatReader> reader (juce::OggVorbisAudioFormat().createReaderFor (new juce::MemoryInputStream (sound, (size_t) soundSize, false), true));
    if (reader == nullptr) { jassertfalse; return {}; }
    const auto length = (int) reader->lengthInSamples;
    const int channels = pack->channels = std::min (2, (int) reader->numChannels);
    pack->data.resize ((size_t) (length + 8) * (size_t) channels);   // a few extra, so reading ahead is always safe
    juce::AudioBuffer<float> buffer (channels, 16384);
    for (int pos = 0; pos < length; pos += buffer.getNumSamples())
    {
        const int n = std::min (buffer.getNumSamples(), length - pos);
        reader->read (&buffer, 0, n, pos, true, true);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
                pack->data[(size_t) (pos + i) * (size_t) channels + (size_t) c] = (int16_t) std::clamp (32767.0f * buffer.getSample (c, i), -32767.0f, 32767.0f);
    }

    for (auto& row : juce::StringArray::fromLines (juce::String::fromUTF8 (text, textSize)))
    {
        const auto v = juce::StringArray::fromTokens (row, " ", "");
        if (v.size() < 8) continue;
        const Take t { v[0].getIntValue(), v[1].getIntValue(), v[2].getFloatValue(), v[3].getIntValue(), v[5].getFloatValue(), v[6].getIntValue(), v[7].getIntValue(), v.size() > 8 ? v[8].getFloatValue() : v[2].getFloatValue() };
        if (t.start >= 0 && t.length > 8 && t.start + t.length <= length) pack->takes.push_back (t);
    }
    if (pack->takes.empty()) { jassertfalse; return {}; }

    // Takes of one note are a few cents apart. Anything further is the next note.
    std::stable_sort (pack->takes.begin(), pack->takes.end(), [] (auto& a, auto& b) { return a.key < b.key; });
    for (size_t from = 0; from < pack->takes.size();)
    {
        size_t to = from + 1;
        while (to < pack->takes.size() && pack->takes[to].key - pack->takes[to - 1].key < 0.8f) ++to;
        std::stable_sort (pack->takes.begin() + (long) from, pack->takes.begin() + (long) to, [] (auto& a, auto& b) { return a.layer < b.layer; });
        Pack::Zone zone;
        zone.note = pack->takes[from].key;
        for (size_t i = from; i < to; ++i)
        {
            if (i == from || pack->takes[i].layer != pack->takes[i - 1].layer) zone.layers.push_back ({ (int) i, 0 });
            ++zone.layers.back().count;
        }
        pack->zones.push_back (zone);
        from = to;
    }
    for (int note = 0; note < 128; ++note)
        for (size_t z = 1; z < pack->zones.size(); ++z)
            if (std::fabs (pack->zones[z].note - (float) note) < std::fabs (pack->zones[pack->nearest[note]].note - (float) note)) pack->nearest[note] = (uint8_t) z;
    return pack;
}

Shelf::Shelf (FindSound f, juce::StringArray packNames) : Thread ("LibreDSP sounds"), find (f), names (std::move (packNames)), owned ((size_t) names.size()), ready (new std::atomic<const Pack*>[(size_t) names.size()])
{
    for (int i = 0; i < names.size(); ++i) ready[(size_t) i] = nullptr;
}

Shelf::~Shelf() { stopThread (20000); }

void Shelf::load (int index)
{
    if (! juce::isPositiveAndBelow (index, names.size())) return;
    const juce::ScopedLock mine (loading);
    if (ready[(size_t) index].load() != nullptr) return;

    // Every copy of the plugin in this process plays from the same memory.
    static juce::CriticalSection door;
    static std::map<juce::String, std::weak_ptr<const Pack>> all;
    const juce::ScopedLock ours (door);
    auto pack = all[names[index]].lock();
    if (pack == nullptr) all[names[index]] = pack = decode (find, names[index]);
    owned[(size_t) index] = pack;
    ready[(size_t) index].store (pack.get(), std::memory_order_release);
}

void Shelf::prepare (int index)
{
    load (index);
    if (! isThreadRunning()) startThread();
}

const Pack* Shelf::get (int index, bool canWait)
{
    if (! juce::isPositiveAndBelow (index, names.size())) return nullptr;
    const auto* p = ready[(size_t) index].load (std::memory_order_acquire);
    if (p == nullptr && canWait) { load (index); p = ready[(size_t) index].load(); }
    if (p != nullptr) current = p;
    else if (wanted.exchange (index) != index) notify();
    return current;
}

void Shelf::run()
{
    while (! threadShouldExit())
    {
        if (const int index = wanted.exchange (-1); index >= 0) load (index);
        else wait (-1);
    }
}
} // namespace ldsp
