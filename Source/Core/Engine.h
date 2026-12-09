// Sample playback engine: velocity layers + crossfade, nearest-sample transposition, sustain loops with
// crossfade, tails / release loops, release-trigger samples, key-switching, ADSR + knee envelope.
// No JUCE dependency -> can be unit-tested stand-alone.
#pragma once
#include "Library.h"
#include <array>
#include <atomic>
#include <cmath>

namespace s94
{
struct SlotParams
{
    // knee: -1 = Early, 0 = Natural, +1 = Late (shape of the fade-out after key release)
    float attack = 0.002f, decay = 1.0f, sustain = 1.0f, release = 0.25f, knee = 0.0f, gain = 0.5f;
};

// Fade-out shape.  The release falls from the level at key-up to -72 dB over RELEASE seconds.
//   Natural : straight line in dB      Early : drops fast first, then leaves a long quiet tail
//   Late    : holds its level, then falls away near the end
inline float releaseShape (float p, float knee)
{
    p = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
    if (knee < -0.001f) return 1.0f - std::pow (1.0f - p, 1.0f + 6.0f * (-knee));
    if (knee >  0.001f) return std::pow (p, 1.0f + 2.5f * knee);
    return p;
}

enum SwitchMode { SwitchManual = 0, SwitchKeys = 1, SwitchModWheel = 2 };

class Engine
{
public:
    static constexpr int kSlots = 2;
    static constexpr int kVoices = 56;
    static constexpr int kKeySwitchTop = 24;           // MIDI notes 0..23 select articulations in key-switch mode

    void prepare (double hostSampleRate);
    // audio thread: exchanges the loaded instrument of a slot with 'inOut' (the old one is handed back, never freed here)
    void swapInstrument (int slot, std::shared_ptr<LoadedInstrument>& inOut);
    void setParams (int slot, const SlotParams& p) { params[slot] = p; }
    void setArtic (int slot, int idx);
    int  getArtic (int slot) const { return artic[slot].load(); }
    void setSwitchMode (int slot, int m) { mode[slot] = m; }

    void noteOn (int key, int vel);
    void noteOff (int key);
    void sustainPedal (bool down);
    void pitchBend (float semitones) { bendSemis = semitones; }
    void modWheel (int value);
    void allNotesOff();
    void killSlot (int slot);

    void render (float* left, float* right, int numSamples);       // adds into the buffers
    int  activeVoices() const;
    const LoadedInstrument* instrument (int slot) const { return inst[slot].get(); }

private:
    struct Voice
    {
        bool active = false, released = false, pedalHeld = false, oneshot = false, fixedEnv = false, looping = false;
        int slot = 0, key = 0, choke = 0;
        const SampleData* s = nullptr;
        const Zone* z = nullptr;
        double pos = 0, baseInc = 1;
        int loopS = 0, loopEx = 0, xf = 0;
        float gain = 1;
        enum Stage { Att, Dec, Sus, Rel, Kill } stage = Sus;
        double t = 0; float level = 0, relStart = 0;
        uint64_t age = 0;
        bool pitched = true;
    };

    void startVoice (int slot, int artic, const Zone& z, const SampleData& s, int key, float gain, bool pitched,
                     bool releaseTrigger);
    void releaseVoice (Voice& v, bool force);
    Voice* allocVoice();
    void triggerSlot (int slot, int key, int vel);
    float stepEnv (Voice& v, const SlotParams& p, float dt);
    void renderVoice (Voice& v, float* L, float* R, int n);

    double sr = 44100.0;
    std::array<std::shared_ptr<LoadedInstrument>, kSlots> inst;
    std::array<SlotParams, kSlots> params;
    std::array<std::atomic<int>, kSlots> artic { { 0, 0 } };
    std::array<std::atomic<int>, kSlots> nArtics { { 1, 1 } };
    std::array<int, kSlots> mode { { 0, 0 } };
    std::array<Voice, kVoices> voices;
    std::array<std::array<uint8_t, 128>, kSlots> lastVel {};
    bool pedal = false;
    float bendSemis = 0;
    uint64_t counter = 0;
};
} // namespace s94
