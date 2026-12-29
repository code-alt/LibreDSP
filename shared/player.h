// What Racket and Prowl share: following the song, remembering it, planning one bar
// ahead, playing the plan on the beat, and handing it over as a MIDI file.
#pragma once

#include "editor.h"
#include "listen.h"

namespace ldsp
{
struct Hit
{
    float at = 0;           // sixteenths from the start of the bar; a little below zero is allowed
    float length = 0.5f;    // sixteenths
    int what = 0;           // a drum note, or for the bass a role in the chord
    float velocity = 0.8f;
    int octave = 0;
    int slide = 0;
};

// Turns even eighths and sixteenths into a triplet shuffle.
inline float shuffled (float at, float amount, int beat)
{
    if (amount <= 0 || beat != 4 || at < 0) return at;
    const float start = 4 * std::floor (at / 4), x = at - start;
    return start + lerp (x, x < 2 ? x * 4 / 3 : 8.0f / 3 + (x - 2) * 2 / 3, amount);
}

const juce::StringArray& styleNames();              // in the order of enum Style
juce::StringArray keyChoices();                     // "Key: Listen", then C major to B major, then the minors
std::vector<Param> playerParams();                  // Style, Take, Jam, Auto: each player adds them after its own

class Player : public Plugin
{
public:
    Player (Info, int firstShared);                 // firstShared: where playerParams() begin

    // For the window. All of these are safe while audio runs.
    struct View { Song song; Shape shape; };
    bool refresh (View&, uint32_t& version);        // copies the song if it changed
    void forgetSong();
    void learn (const juce::File&);                 // a bounce that starts on bar one, at the project's tempo
    bool isLearning() const { return scan != nullptr && scan->isThreadRunning(); }
    juce::File writeMidi (int from, int to);        // one file holding those bars, ready to be dragged out
    std::vector<Hit> hitsFor (int bar, Moment&);    // what it would play there
    std::vector<Hit> hitsNow (int& bar);            // what it is playing

    std::atomic<double> where { -1 };               // bars, -1 when stopped
    std::atomic<bool> resting { true }, jamming { false }, alone { false };   // alone: nothing to hear and no song known
    bool automatic() const { return val (shared + 3) > 0.5f; }
    virtual bool canLead() const { return true; }   // has enough to go on without a song; play() has to check
    std::atomic<int> styleNow { pop };
    double tempo() const { return bpmNow.load(); }
    int style (int guess) const { const int s = (int) val (shared) - 1; return s < 0 ? guess : s; }

    // Pure: the same bar with the same settings always gives the same part.
    virtual void plan (const Moment&, std::vector<Hit>&) const = 0;
    virtual int midiNote (const Hit&, const Moment&) const = 0;
    virtual int midiChannel() const { return 1; }

    void settle() override { if (scan != nullptr) scan->waitForThreadToExit (120000); }

protected:
    void follow (int n);                            // call first in render()
    virtual void play (const Hit&, int offset, const Moment&, double samplesPerSixteenth) = 0;
    virtual void stopPlaying (int offset) = 0;      // the transport stopped or jumped
    bool keepAwake() const override { return transport.playing || jamming.load (std::memory_order_relaxed); }
    void prepareListening();
    void resetListening();
    void saveExtra (juce::ValueTree&) override;
    void loadExtra (const juce::ValueTree&) override;

    uint32_t seed (int salt) const { return (uint32_t) val (shared + 1) * 7919u + (uint32_t) salt * 104729u; }
    const Ear& hearing() const { return ears; }

private:
    struct Memory { Song song; Shape shape; };
    struct Slot { std::vector<Hit> hits; Moment moment; size_t next = 0; int bar = -1000; };

    void planBar (int bar, double from, Memory&);
    void learnBar (Song&, int index, const BarHeard&) const;
    Moment aloneAt (int bar, const Song&) const;
    bool tryLock() { return ! latch.test_and_set (std::memory_order_acquire); }
    void lock() { while (! tryLock()) juce::Thread::yield(); }
    void unlock() { latch.clear (std::memory_order_release); }

    const int shared;
    std::unique_ptr<Memory> known, jam;
    std::atomic_flag latch;
    std::atomic<double> bpmNow { 120 };
    Ear ears;
    Slot playing, soon;
    double jamPpq = 0, expected = -1.0e9;
    int64_t quiet = 0, wrongMeter = 0;
    bool wasRunning = false, wasJam = false;
    std::atomic<bool> heardAny { false };
    int heldStyle = -1;

    struct Scan;
    std::unique_ptr<juce::Thread> scan;
    std::vector<Hit> shown;
    int shownBar = -1;
};

// A menu for a setting that lives inside a canvas.
class Picker : public juce::Component
{
public:
    Picker (Plugin&, const juce::String& paramId);
    void resized() override { box.setBounds (getLocalBounds()); }
private:
    juce::ComboBox box;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> link;
};

class Switch : public juce::Component
{
public:
    Switch (Plugin&, const juce::String& paramId, const juce::String& text);
    void resized() override { button.setBounds (getLocalBounds()); }
private:
    juce::TextButton button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> link;
};

// Something to drag into the DAW. make() returns the file, or a file that does not exist for "nothing yet".
class Handle : public juce::Component
{
public:
    Handle (Theme t, juce::String text, juce::String hint, std::function<juce::File()> make);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
private:
    Theme theme;
    juce::String text;
    std::function<juce::File()> make;
    bool dragging = false;
};

// Menus on top, the player's own picture in the middle, the song along the bottom.
class PlayerCanvas : public Canvas, public juce::FileDragAndDropTarget
{
public:
    PlayerCanvas (Player&, const juce::String& soundParam, const juce::StringArray& extraParams = {}, std::vector<int> extraWidths = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    void tick() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

protected:
    virtual void paintPart (juce::Graphics&, juce::Rectangle<float>, const std::vector<Hit>&, const Moment&, double playhead) = 0;

    Player& player;
    Player::View view;

private:
    void paintSong (juce::Graphics&, juce::Rectangle<float>);
    juce::Rectangle<int> songArea() const { return getLocalBounds().removeFromBottom (104).reduced (22, 0).withTrimmedBottom (40); }

    Picker style, sound;
    Bar take;
    Switch jam, automatic;
    std::vector<std::unique_ptr<Picker>> extras;
    std::vector<int> widths;
    Handle dragSection, dragSong;
    juce::TextButton forget;
    uint32_t version = 0;
    int picked = -1;    // a bar clicked on while stopped
    bool dropping = false;
};
} // namespace ldsp
