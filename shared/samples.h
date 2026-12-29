// Recorded sounds: packs built by tools/sounds.py, loaded away from the audio thread
// and shared by every copy of a plugin, plus a room to put them in.
#pragma once

#include <juce_core/juce_core.h>

#include "dsp.h"

namespace ldsp
{
struct Take
{
    int start = 0, length = 0;
    float note = 0;             // its true pitch, or the drum it is
    int layer = 0;              // 0 is the quietest
    float gain = 1;
    int loopStart = 0, loopEnd = 0;   // from the start of the take; no loop if equal
    float key = 0;              // the note it is played for
};

struct Pack
{
    static constexpr int kRate = 44100;
    struct Layer { int first = 0, count = 0; };
    struct Zone { float note = 0; std::vector<Layer> layers; };

    int channels = 1;
    std::vector<int16_t> data;  // interleaved
    std::vector<Take> takes;
    std::vector<Zone> zones;
    uint8_t nearest[128] {};

    // turn: anything that changes from hit to hit. Neighbouring values never give the same take twice if there is a choice.
    const Take& pick (int note, float velocity, uint32_t turn) const
    {
        const auto& zone = zones[nearest[note & 127]];
        const auto count = (int) zone.layers.size();
        const auto& layer = zone.layers[(size_t) std::clamp ((int) (velocity * (float) count), 0, count - 1)];
        return takes[(size_t) (layer.first + (int) (turn % (uint32_t) layer.count))];
    }
    bool has (int note) const { return std::fabs (zones[nearest[note & 127]].note - (float) note) < 0.5f; }
};

// One take being played, at any speed.
struct Playback
{
    const Pack* pack = nullptr;
    const Take* take = nullptr;
    double pos = 0;

    bool on() const { return take != nullptr; }
    void stop() { take = nullptr; }
    void start (const Pack& p, const Take& t) { pack = &p; take = &t; pos = 0; }

    // Mono packs put the same thing in both.
    void next (double step, float& l, float& r)
    {
        if (take == nullptr) { l = r = 0; return; }
        const int i = (int) pos, ch = pack->channels;
        const float f = (float) (pos - i);
        const int16_t* d = pack->data.data() + (size_t) (take->start + i) * (size_t) ch;
        const auto one = [&] (int c)
        {
            const float ym = i > 0 ? (float) d[c - ch] : 0.0f, y0 = d[c], y1 = d[c + ch], y2 = d[c + 2 * ch];
            const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
            return (((c3 * f + c2) * f + c1) * f + y0) * (1.0f / 32768.0f) * take->gain;
        };
        l = one (0);
        r = ch > 1 ? one (1) : l;
        pos += step;
        if (take->loopEnd > take->loopStart) { while (pos >= take->loopEnd) pos -= take->loopEnd - take->loopStart; }
        else if (pos >= take->length - 3) take = nullptr;
    }
};

using FindSound = const char* (*) (const char* name, int& bytes);   // a BinaryData getNamedResource

// The packs one plugin can choose from. Nothing is loaded until it is needed, and then it stays.
class Shelf : private juce::Thread
{
public:
    Shelf (FindSound, juce::StringArray packNames);
    ~Shelf() override;

    void prepare (int index);                        // loads it now, if it isn't yet
    const Pack* get (int index, bool canWait);       // for the audio thread: the pack, or the last one until it has arrived. canWait: rendering offline

private:
    void run() override;
    void load (int index);

    const FindSound find;
    const juce::StringArray names;
    juce::CriticalSection loading;
    std::vector<std::shared_ptr<const Pack>> owned;
    std::unique_ptr<std::atomic<const Pack*>[]> ready;
    std::atomic<int> wanted { -1 };
    const Pack* current = nullptr;
};

// A room: four smearing stages into eight delays that feed each other.
class Room
{
public:
    void prepare (double rate)
    {
        sr = rate;
        for (int k = 0; k < 4; ++k) smear[k].prepare ((int) (0.001 * kSmear[k] * sr) + 4);
        for (int k = 0; k < 8; ++k) line[k].prepare ((int) (0.001 * kLine[k] * 1.6 * sr) + 64);
        wait.prepare ((int) (0.04 * sr) + 64);
        reset();
    }
    void reset()
    {
        for (auto& r : smear) r.clear();
        for (auto& r : line) r.clear();
        wait.clear();
        for (auto& d : damp) d = {};
        rumble[0] = rumble[1] = {};
        level.reset();
    }

    // Adds the room to what is there. size 0 to 1, bright in hertz.
    void run (float* l, float* r, int n, float amount, float size, float seconds, float bright)
    {
        level.set (amount, 1.0f - std::exp (-(float) n / (0.03f * (float) sr)), n);
        if (amount <= 0 && level.v < 1.0e-5f) return;
        const float scale = 0.45f + 1.1f * size;
        float gain[8];
        int tap[8];
        for (int k = 0; k < 8; ++k)
        {
            tap[k] = (int) (0.001f * kLine[k] * scale * (float) sr);
            gain[k] = std::pow (0.001f, 0.001f * kLine[k] * scale / seconds);
        }
        const float a = OnePole::coef (bright, sr), cut = OnePole::coef (160, sr), turn = 0.55f / (float) sr;
        const int before = (int) ((0.004f + 0.018f * size) * (float) sr);
        for (int i = 0; i < n; ++i)
        {
            phase += turn; phase -= std::floor (phase);
            const float mid = rumble[0].hp (0.5f * (l[i] + r[i]), cut), side = rumble[1].hp (0.5f * (l[i] - r[i]), cut);
            wait.push (mid);
            float x = wait.at (before);
            for (int k = 0; k < 4; ++k)
            {
                const float old = smear[k].at ((int) (0.001 * kSmear[k] * sr) - 1), in = x + 0.62f * old;
                smear[k].push (in);
                x = old - 0.62f * in;
            }
            float o[8], sum = 0;
            for (int k = 0; k < 8; ++k)
            {
                // Two of them drift a little, so nothing rings on one pitch.
                const float raw = k == 2 || k == 5 ? line[k].read ((float) tap[k] + 9.0f * (1.0f + std::sin (kTau * (phase + 0.31f * (float) k)))) : line[k].at (tap[k]);
                o[k] = damp[k].lp (raw, a) * gain[k];
                sum += o[k];
            }
            for (int k = 0; k < 8; ++k) line[k].push (x + (k % 2 == 0 ? side : -side) + o[k] - 0.25f * sum);
            const float g = 0.42f * level.next();
            l[i] += g * (o[0] - o[2] + o[4] - o[6]);
            r[i] += g * (o[1] - o[3] + o[5] - o[7]);
        }
    }

private:
    static constexpr float kSmear[4] { 4.7f, 7.3f, 11.9f, 16.7f }, kLine[8] { 29.7f, 34.3f, 41.1f, 45.7f, 53.3f, 58.9f, 66.7f, 73.1f };
    double sr = 48000;
    Ring smear[4], line[8], wait;
    OnePole damp[8], rumble[2];
    Ctl level;
    float phase = 0;
};
} // namespace ldsp
