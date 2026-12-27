// Suede: finds the frequencies that stick out from their neighbours and pulls them
// back in. Turned the other way it makes them ring until the sound is all resonance.
//
// Normally the spectrum itself is reshaped, which costs one window of latency. In Low
// Latency the same analysis only designs a filter, and the sound runs straight through it.
#include "editor.h"

namespace
{
using namespace ldsp;

enum { amount, sharpness, threshold, speed, from, to, delta, low };
constexpr int kPoints = 220;   // resolution of the picture

Info makeInfo()
{
    Info i;
    i.name = "Suede";
    i.theme = { juce::Colour (0xffc39a6e), juce::Colour (0xff2a170c), juce::Colour (0xff7d2413) };
    i.sidechain = true;
    i.canvasHeight = 270;
    i.params = {
        knob ("amount", "Smooth", -1, 1, 0.45f, Unit::percent, "Right smooths harsh resonances. Left makes them ring instead."),
        knob ("sharpness", "Sharpness", 0, 1, 0.5f, Unit::percent, "Low treats broad build-ups, high picks out single whistles."),
        knob ("threshold", "Threshold", 0, 18, 3, Unit::db, "How far a peak has to stick out before anything happens."),
        knob ("speed", "Speed", 5, 500, 60, Unit::ms, "How quickly it lets go again. Fast is transparent, slow is steady.", 60),
        noDice (knob ("from", "From", 20, 20000, 150, Unit::hz, "Leaves everything below this alone.", 640)),
        noDice (knob ("to", "To", 20, 20000, 16000, Unit::hz, "Leaves everything above this alone.", 640)),
        noDice (toggle ("delta", "Delta", false, "Plays only what is being changed.")),
        sticky (toggle ("low", "Low Latency", false, "No delay, for recording and playing live. Off is a little cleaner and quicker to react.")),
    };
    i.presets = {
        { "Gentle Polish", { { "amount", .3f }, { "sharpness", .45f }, { "threshold", 4 } }, "Everyday" },
        { "Harsh Vocal", { { "amount", .6f }, { "sharpness", .55f }, { "threshold", 2.5f }, { "speed", 45 }, { "from", 1800 }, { "to", 12000 } }, "Vocals" },
        { "Tame Cymbals", { { "amount", .6f }, { "sharpness", .35f }, { "threshold", 2 }, { "speed", 30 }, { "from", 4000 }, { "to", 20000 } }, "Drums" },
        { "Boxy Guitar", { { "amount", .55f }, { "sharpness", .3f }, { "threshold", 2 }, { "speed", 120 }, { "from", 150 }, { "to", 1200 } }, "Instruments" },
        { "Make Room For Sidechain", { { "amount", .7f }, { "sharpness", .3f }, { "threshold", 1 }, { "speed", 80 }, { "from", 120 }, { "to", 9000 } }, "Everyday" },
        { "Velvet Wash", { { "amount", 1 }, { "sharpness", .6f }, { "threshold", 0 }, { "speed", 15 }, { "from", 80 }, { "to", 20000 }, { "out", 5 } }, "Strange" },
        { "Glass Harp", { { "amount", -.6f }, { "sharpness", .8f }, { "threshold", 2 }, { "speed", 250 }, { "from", 200 }, { "to", 9000 } }, "Strange" },
        { "Singing Wires", { { "amount", -1 }, { "sharpness", 1 }, { "threshold", 0 }, { "speed", 500 }, { "from", 100 }, { "to", 14000 } }, "Strange" },
    };
    return i;
}

class Suede : public Plugin
{
public:
    Suede() : Plugin (makeInfo()) {}
    std::unique_ptr<Canvas> createCanvas() override;

    std::atomic<float> shownLevel[kPoints] {}, shownGain[kPoints] {};   // dB, for the picture
    static float pointHz (int i) { return 20.0f * std::pow (1000.0f, (float) i / (kPoints - 1)); }

private:
    void prepareDsp() override
    {
        n = 2048 * (sr > 150000 ? 4 : sr > 75000 ? 2 : 1);
        hop = n / 4;
        bins = n / 2 + 1;
        fft.prepare (n, false);
        window.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (kTau * (float) i / (float) n);
        time.resize ((size_t) n);
        for (auto* set : { &in, &key, &out })
            for (auto& b : *set) b.resize ((size_t) n);
        for (auto* set : { &spec, &keySpec })
            for (auto& b : *set) b.resize ((size_t) n);
        edgeFrom = edgeTo = around = -1;
        first.assign ((size_t) bins, 0);
        last.assign ((size_t) bins, 0);
        share.assign ((size_t) bins, 0.0f);
        for (int i = 0; i < kPoints; ++i)
            pointBin[i] = std::clamp ((int) (pointHz (i) * (float) n / (float) sr + 0.5f), 1, bins - 1);
        for (auto* v : { &level, &sum, &want, &gainDb, &average, &edge }) v->assign ((size_t) bins + 1, 0.0f);
        maxLatency = n;

        // Low Latency looks at the same stretch of sound, but leans on the newest part of it.
        liveHop = n / 8;
        liveWindow.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const int rise = n - liveHop;
            const float a = i < rise ? (float) i / (float) rise : (float) (n - i) / (float) liveHop;
            liveWindow[(size_t) i] = 0.5f - 0.5f * std::cos (kPi * a);
        }
        parts = std::min (n / 2, 2048) / kHead - 1;
        shape.resize ((size_t) n);
        fold.resize ((size_t) n / 2);
        for (int i = 0; i < n / 2; ++i)
            fold[(size_t) i] = (1.0f + std::cos (kPi * (float) i / (float) (n / 2))) / (float) n;   // twice, and fading out
        partFft.prepare (2 * kHead, false);
        block.resize (2 * kHead);
        for (int i = 0; i < 2; ++i)
        {
            headTaps[i].resize (kHead);
            tailTaps[i].resize ((size_t) (parts * 2 * kHead));
            past[i].resize (kPast);
            heard[i].resize ((size_t) (parts * 2 * kHead));
            for (auto& b : tail[i]) b.resize (2 * kHead);
        }
    }

    int wantedLatency() const override { return val (low) > 0.5f ? 0 : n; }

    void resetDsp() override
    {
        for (auto* set : { &in, &key, &out })
            for (auto& b : *set) b.clear();
        std::fill (gainDb.begin(), gainDb.end(), 0.0f);
        std::fill (average.begin(), average.end(), 0.0f);
        fill = 0;
        makeup = 1;
        for (int i = 0; i < 2; ++i)
        {
            for (auto* b : { &headTaps[i], &tailTaps[i], &past[i], &heard[i], &tail[i][0], &tail[i][1] }) b->clear();
            headTaps[i][kHead - 1] = 1.0f;   // stored back to front: this passes sound unchanged
        }
        pastAt = 2 * kHead;
        inBlock = 0;
        newestHeard = 0;
        newest = 0;
        blend = 1;
    }

    void render (float* l, float* r, int count) override
    {
        const float* source[2] { l, r };
        const float* keys[2] { keyL, keyR };
        float* io[2] { l, r };
        if (latencyNow() == 0)
        {
            renderLive (l, r, count);
            return;
        }
        for (int i = 0; i < count; ++i)
        {
            const size_t at = (size_t) (n - hop + fill);
            for (int c = 0; c < 2; ++c)
            {
                in[c][at] = source[c][i];
                key[c][at] = keys[c][i];
                io[c][i] = out[c][(size_t) fill];
            }
            if (++fill == hop)
            {
                frame (false);
                fill = 0;
            }
        }
    }

    // The filter is long, so it runs in two halves. The first few taps are worked out sample by
    // sample, which is what keeps it free of latency. The rest can wait for a block to fill up
    // and go through the FFT. Both run through the outgoing and the incoming filter at once.
    void convolveHead (const float* x, float& before, float& after) const
    {
        const float* a = headTaps[newest ^ 1].get();
        const float* b = headTaps[newest].get();
        V4 s0 = V4::set (0.0f), s1 = s0, t0 = s0, t1 = s0;
        for (int k = 0; k < kHead; k += 8)
        {
            const V4 x0 = V4::load (x + k), x1 = V4::load (x + k + 4);
            s0 = s0 + x0 * V4::load (a + k);  s1 = s1 + x1 * V4::load (a + k + 4);
            t0 = t0 + x0 * V4::load (b + k);  t1 = t1 + x1 * V4::load (b + k + 4);
        }
        float s[4], t[4];
        (s0 + s1).store (s);
        (t0 + t1).store (t);
        before = s[0] + s[1] + s[2] + s[3];
        after = t[0] + t[1] + t[2] + t[3];
    }

    void convolveTail()
    {
        constexpr int size = 2 * kHead;
        newestHeard = (newestHeard + parts - 1) % parts;
        for (int c = 0; c < 2; ++c)
        {
            std::memcpy (block.get(), past[c].get() + pastAt - size, size * sizeof (float));
            partFft.forwardRaw (block.get(), heard[c].get() + newestHeard * size);
            for (int which = 0; which < 2; ++which)
            {
                block.clear();
                for (int p = 0; p < parts; ++p)
                    partFft.multiplyAdd (heard[c].get() + (newestHeard + p) % parts * size, tailTaps[which].get() + p * size, block.get(), 1.0f / (float) size);
                partFft.inverseRaw (block.get(), tail[c][which].get());
            }
        }
    }

    void renderLive (float* l, float* r, int count)
    {
        const float* source[2] { l, r };
        const float* keys[2] { keyL, keyR };
        float* io[2] { l, r };
        if (pastAt + count > kPast)
        {
            for (auto& b : past) std::memmove (b.get(), b.get() + pastAt - 2 * kHead, 2 * kHead * sizeof (float));
            pastAt = 2 * kHead;
        }
        for (int i = 0; i < count; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                in[c][(size_t) (n - liveHop + fill)] = source[c][i];
                key[c][(size_t) (n - liveHop + fill)] = keys[c][i];
                past[c][(size_t) pastAt] = source[c][i];
            }
            ++pastAt;
            blend = std::min (1.0f, blend + 1.0f / (float) liveHop);
            const size_t t = (size_t) (kHead + inBlock);
            for (int c = 0; c < 2; ++c)
            {
                float before, after;
                convolveHead (past[c].get() + pastAt - kHead, before, after);
                io[c][i] = lerp (before + tail[c][newest ^ 1][t], after + tail[c][newest][t], blend);
            }
            if (++fill == liveHop)
            {
                frame (true);
                fill = 0;
            }
            if (++inBlock == kHead)
            {
                convolveTail();
                inBlock = 0;
            }
        }
    }

    // The filter with these gains that reacts soonest (minimum phase), by way of the cepstrum.
    void designFilter (bool onlyChange)
    {
        float* s = shape.get();
        for (int k = 0; k < bins; ++k)
        {
            const float nepers = gainDb[(size_t) k] * 0.115129255f;
            if (k == 0) s[0] = nepers;
            else if (k == bins - 1) s[1] = nepers;
            else { s[2 * k] = nepers; s[2 * k + 1] = 0; }
        }
        fft.inverse (s, time.get());
        const int half = n / 2;
        time[0] /= (float) n;
        for (int i = 1; i < half; ++i)
            time[(size_t) i] *= fold[(size_t) i];
        for (int i = half; i < n; ++i) time[(size_t) i] = 0;
        fft.forward (time.get(), s);
        s[0] = std::exp (s[0]);
        s[1] = std::exp (s[1]);
        for (int k = 1; k < half; ++k)
        {
            const float size = fastExp (s[2 * k]);
            float sine, cosine;
            fastSinCos (s[2 * k + 1], sine, cosine);
            s[2 * k] = size * cosine;
            s[2 * k + 1] = size * sine;
        }
        fft.inverse (s, time.get());

        newest ^= 1;
        blend = 0;
        const float scale = makeup / (float) n;
        const int taps = (parts + 1) * kHead, fadeFrom = taps * 3 / 4;
        for (int i = 0; i < taps; ++i)
            time[(size_t) i] *= scale * (i < fadeFrom ? 1.0f : 0.5f + 0.5f * std::cos (kPi * (float) (i - fadeFrom) / (float) (taps - fadeFrom)));
        if (onlyChange) time[0] -= 1.0f;

        for (int i = 0; i < kHead; ++i) headTaps[newest][(size_t) (kHead - 1 - i)] = time[(size_t) i];
        block.clear();
        for (int p = 0; p < parts; ++p)
        {
            std::memcpy (block.get(), time.get() + (p + 1) * kHead, kHead * sizeof (float));
            partFft.forwardRaw (block.get(), tailTaps[newest].get() + p * 2 * kHead);
        }
    }

    static float power (const float* s, int k, int bins)
    {
        if (k == 0) return s[0] * s[0];
        if (k == bins - 1) return s[1] * s[1];
        return s[2 * k] * s[2 * k] + s[2 * k + 1] * s[2 * k + 1];
    }

    void frame (bool live)
    {
        const int step = live ? liveHop : hop;
        const Aligned& look = live ? liveWindow : window;
        const bool external = getBusCount (true) > 1 && getBus (true, 1)->isEnabled();
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < n; ++i) time[(size_t) i] = in[c][(size_t) i] * look[(size_t) i];
            fft.forward (time.get(), spec[c].get());
            if (external)
            {
                for (int i = 0; i < n; ++i) time[(size_t) i] = key[c][(size_t) i] * look[(size_t) i];
                fft.forward (time.get(), keySpec[c].get());
            }
        }

        // Loudness per bin in dB, both sides together so the image stays put. Averaged for a
        // moment first: a resonance stays where it is, the peaks in plain noise do not.
        const float steady = 1.0f - std::exp (-(float) step / ((0.012f + 0.0006f * val (speed)) * (float) sr));
        const Aligned* listen = external ? keySpec : spec;
        const float scale = 4.0f / ((float) n * (float) n);
        sum[0] = 0;

        // When the music stops, forget it at once instead of holding on to its last shape.
        float now = 0, remembered = 0;
        for (int k = 0; k < bins; ++k)
        {
            want[(size_t) k] = std::max (power (listen[0].get(), k, bins), power (listen[1].get(), k, bins)) * scale;
            now += want[(size_t) k];
            remembered += average[(size_t) k];
        }
        const float settle = now < 0.05f * remembered ? std::max (steady, 0.6f) : steady;

        for (int k = 0; k < bins; ++k)
        {
            average[(size_t) k] += settle * (want[(size_t) k] - average[(size_t) k]);
            level[(size_t) k] = 3.01029996f * fastLog2 (average[(size_t) k] + 1.0e-11f);
            sum[(size_t) k + 1] = sum[(size_t) k] + level[(size_t) k];
        }

        const float amt = val (amount), limit = val (threshold);
        // On its own sound it looks for narrow peaks. A sidechain is there to be made room for,
        // so there it looks for the whole region the other sound lives in.
        const float ratio = std::exp2 (lerp (external ? 5.0f : 1.1f, 0.16f, val (sharpness)) * 0.5f);
        const int nearest = external ? 8 : 3;
        if (ratio + (float) nearest != around)
        {
            // The neighbourhood a bin is compared with is a fixed musical width,
            // but never fewer than a few bins or the lows would only see themselves.
            around = ratio + (float) nearest;
            for (int k = 0; k < bins; ++k)
            {
                const int reach = std::max (nearest, (int) ((float) k * (ratio - 1.0f)));
                first[(size_t) k] = std::max (0, (int) std::min ((float) k / ratio, (float) (k - reach)));
                last[(size_t) k] = std::min (bins - 1, k + reach) + 1;
                share[(size_t) k] = 1.0f / (float) (last[(size_t) k] - first[(size_t) k]);
            }
        }
        const float hz = (float) sr / (float) n, lo = std::min (val (from), val (to)), hi = std::max (val (from), val (to));
        if (lo != edgeFrom || hi != edgeTo)
        {
            edgeFrom = lo;
            edgeTo = hi;
            for (int k = 0; k < bins; ++k)
            {
                const float f = std::max ((float) k * hz, 1.0f);
                edge[(size_t) k] = clamp01 (3.0f * std::log2 (f / lo) + 1.0f) * clamp01 (3.0f * std::log2 (hi / f) + 1.0f);
            }
        }
        const float attack = 1.0f - std::exp (-(float) step / (0.004f * (float) sr));
        const float release = 1.0f - std::exp (-(float) step / (0.001f * val (speed) * (float) sr));

        float before = 1.0e-12f, after = 1.0e-12f;
        for (int k = 0; k < bins; ++k)
        {
            const float sticksOut = level[(size_t) k] - (sum[(size_t) last[(size_t) k]] - sum[(size_t) first[(size_t) k]]) * share[(size_t) k];

            const float audible = clamp01 ((level[(size_t) k] + 90.0f) / 15.0f);

            float g = 0;
            if (amt >= 0)
                g = -std::min (30.0f, 1.6f * amt * std::max (0.0f, sticksOut - limit));
            else   // lift what sticks out and sink the rest
                g = sticksOut > limit ? std::min (15.0f, -amt * 1.5f * (sticksOut - limit)) : std::max (-60.0f, -amt * 5.0f * (sticksOut - limit));
            want[(size_t) k] = g * edge[(size_t) k] * audible;
        }

        for (int k = 0; k < bins; ++k)
        {
            const float w = 0.5f * want[(size_t) k] + 0.25f * (want[(size_t) std::max (0, k - 1)] + want[(size_t) std::min (bins - 1, k + 1)]);
            float& g = gainDb[(size_t) k];
            g += (std::fabs (w) > std::fabs (g) ? attack : release) * (w - g);
        }

        const bool onlyChange = val (delta) > 0.5f;
        for (int k = live && amt >= 0 ? bins : 0; k < bins; ++k)   // a live filter only needs this to hold its level
        {
            float g = fastExp (gainDb[(size_t) k] * 0.115129255f);
            const float p = power (spec[0].get(), k, bins) + power (spec[1].get(), k, bins);
            before += p;
            after += p * g * g;
            if (live) continue;
            if (onlyChange) g -= 1.0f;
            for (auto& s : spec)
            {
                if (k == 0) s[0] *= g;
                else if (k == bins - 1) s[1] *= g;
                else { s[2 * (size_t) k] *= g; s[2 * (size_t) k + 1] *= g; }
            }
        }

        // Ringing changes the level a lot, so hold it. Smoothing is left honest.
        const float wantedMakeup = amt < 0 && ! onlyChange ? std::clamp (std::sqrt (before / after), 0.1f, 8.0f) : 1.0f;
        makeup += (live ? 0.08f : 0.15f) * (wantedMakeup - makeup);
        const float norm = makeup / (1.5f * (float) n);
        if (live) designFilter (onlyChange);
        for (int c = 0; c < 2 && ! live; ++c)
        {
            fft.inverse (spec[c].get(), time.get());
            std::memmove (out[c].get(), out[c].get() + hop, (size_t) (n - hop) * sizeof (float));
            std::memset (out[c].get() + n - hop, 0, (size_t) hop * sizeof (float));
            for (int i = 0; i < n; ++i)
                out[c][(size_t) i] += time[(size_t) i] * window[(size_t) i] * norm;
        }
        for (auto* set : { &in, &key })
            for (auto& b : *set) std::memmove (b.get(), b.get() + step, (size_t) (n - step) * sizeof (float));

        // Keep the loudest bin under each point of the picture.
        int k = 1;
        for (int i = 0; i < kPoints; ++i)
        {
            const int end = pointBin[i];
            float top = level[(size_t) end], g = gainDb[(size_t) end];
            for (; k < end; ++k)
            {
                top = std::max (top, level[(size_t) k]);
                if (std::fabs (gainDb[(size_t) k]) > std::fabs (g)) g = gainDb[(size_t) k];
            }
            shownLevel[i].store (std::max (top, lerp (shownLevel[i].load(), top, live ? 0.13f : 0.25f)), std::memory_order_relaxed);
            shownGain[i].store (g, std::memory_order_relaxed);
        }
    }

    Fft fft;
    int n = 2048, hop = 512, bins = 1025, fill = 0;
    float makeup = 1;
    Aligned window, time, in[2], key[2], out[2], spec[2], keySpec[2];

    std::vector<float> level, sum, want, gainDb, average, edge;
    std::vector<float> share;
    std::vector<int> first, last;
    int pointBin[kPoints] {};
    float edgeFrom = -1, edgeTo = -1, around = -1;   // the settings edge, first, last and share were made for

    // Low Latency only
    static constexpr int kHead = 128, kPast = 4096;
    int liveHop = 256, parts = 7, pastAt = 2 * kHead, inBlock = 0, newest = 0, newestHeard = 0;
    float blend = 1;
    Fft partFft;
    Aligned liveWindow, shape, fold, block, headTaps[2], tailTaps[2], past[2], heard[2], tail[2][2];
};

//==============================================================================
struct SuedeCanvas : Canvas
{
    explicit SuedeCanvas (Suede& s) : Canvas (s), suede (s)
    {
        std::fill (std::begin (level), std::end (level), -100.0f);
    }

    float xFor (float hz) const { return (float) getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    float hzFor (float x) const { return 20.0f * std::pow (1000.0f, clamp01 (x / (float) getWidth())); }

    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        const float w = (float) getWidth(), h = (float) getHeight(), zero = 74.0f;
        g.fillAll (juce::Colour (0xffb0855a));

        const float a = xFor (plugin.val (from)), b = xFor (plugin.val (to));
        g.setColour (juce::Colour (0xffbf966a));
        g.fillRect (std::min (a, b), 0.0f, std::fabs (b - a), h);

        // The sound, as a pile of nap brushed upwards.
        juce::Path body;
        body.startNewSubPath (0, h);
        for (int i = 0; i < kPoints; ++i)
        {
            level[i] += 0.45f * (std::clamp (suede.shownLevel[i].load(), -96.0f, 0.0f) - level[i]);
            // Tilted 4 dB per octave so music reads as roughly level.
            const float db = level[i] + 4.0f * std::log2 (Suede::pointHz (i) / 1000.0f);
            body.lineTo (w * (float) i / (kPoints - 1), std::clamp (h - (db + 92.0f) / 92.0f * (h - zero), zero, h));
        }
        body.lineTo (w, h);
        body.closeSubPath();
        g.setColour (t.ink.withAlpha (0.34f));
        g.fillPath (body);

        juce::Path change;
        change.startNewSubPath (0, zero);
        for (int i = 0; i < kPoints; ++i)
        {
            gain[i] += 0.5f * (suede.shownGain[i].load() - gain[i]);
            change.lineTo (w * (float) i / (kPoints - 1), std::clamp (zero - gain[i] * 4.0f, 6.0f, h - 6));
        }
        g.setColour (t.accent);
        g.strokePath (change, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
        change.lineTo (w, zero);
        change.closeSubPath();
        g.setColour (t.accent.withAlpha (0.35f));
        g.fillPath (change);
        g.setColour (t.ink.withAlpha (0.35f));
        g.fillRect (0.0f, zero, w, 1.0f);

        for (int s = 0; s < 2; ++s)
        {
            const float x = s == 0 ? a : b;
            g.setColour (over == s ? t.accent : t.ink.withAlpha (0.6f));
            g.fillRect (std::clamp (x, 1.0f, w - 2) - 1, 0.0f, 2.0f, h);
        }
        g.setFont (sans (14.0f));
        g.setColour (t.ink.withAlpha (0.85f));
        for (float hz : { 100.0f, 1000.0f, 10000.0f })
            g.drawText (hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", juce::Rectangle<float> (xFor (hz) - 20, h - 22, 40, 18), juce::Justification::centred);
    }

    int near (float x) const
    {
        const float a = std::fabs (x - xFor (plugin.val (from))), b = std::fabs (x - xFor (plugin.val (to)));
        return std::min (a, b) > 12 ? -1 : a < b ? 0 : 1;
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        over = near ((float) e.x);
        setMouseCursor (over < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
        getProperties().set ("hint", over < 0 ? "Dark is the sound, red is the change being made. Drag the two borders to choose where it works."
                                              : over == 0 ? "Leaves everything below this alone." : "Leaves everything above this alone.");
    }
    void mouseExit (const juce::MouseEvent&) override   { if (! isMouseButtonDown()) over = -1; }
    void mouseDown (const juce::MouseEvent& e) override { over = near ((float) e.x); }
    void mouseDrag (const juce::MouseEvent& e) override { if (over >= 0) plugin.setParam (over == 0 ? "from" : "to", hzFor ((float) e.x)); }

    Suede& suede;
    float level[kPoints], gain[kPoints] {};
    int over = -1;
};

std::unique_ptr<Canvas> Suede::createCanvas() { return std::make_unique<SuedeCanvas> (*this); }
} // namespace

LDSP_EXPORT (Suede)
