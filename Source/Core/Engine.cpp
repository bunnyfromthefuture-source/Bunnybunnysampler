#include "Engine.h"
#include <cmath>
#include <algorithm>

namespace s94
{
static constexpr float kPi = 3.14159265358979f;
static constexpr int kCtl = 16;                 // envelope control-rate block (samples)

void Engine::prepare (double hostSr)
{
    sr = hostSr > 0 ? hostSr : 44100.0;
    allNotesOff();
    for (auto& v : voices) v.active = false;
}

void Engine::setArtic (int slot, int idx)
{
    int n = std::max (1, nArtics[slot].load());
    artic[slot] = std::max (0, std::min (idx, n - 1));
}

void Engine::swapInstrument (int slot, std::shared_ptr<LoadedInstrument>& inOut)
{
    killSlot (slot);
    inst[slot].swap (inOut);
    nArtics[slot] = inst[slot] ? std::max (1, (int) inst[slot]->artics.size()) : 1;
    if (artic[slot].load() >= (inst[slot] ? (int) inst[slot]->artics.size() : 1)) artic[slot] = 0;
}

void Engine::killSlot (int slot)
{
    for (auto& v : voices) if (v.active && v.slot == slot) v.active = false;
}

int Engine::activeVoices() const
{
    int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n;
}

void Engine::allNotesOff()
{
    for (auto& v : voices) if (v.active) releaseVoice (v, true);
    pedal = false;
}

Engine::Voice* Engine::allocVoice()
{
    for (auto& v : voices) if (! v.active) return &v;
    Voice* best = nullptr;
    for (auto& v : voices)                       // oldest released / killing voice
        if (v.released && (! best || v.age < best->age)) best = &v;
    if (! best) for (auto& v : voices) if (! best || v.age < best->age) best = &v;
    if (best)       // quick fade instead of a click
    {
        // we reuse it immediately; the click is masked by the very short attack of the new voice
        best->active = false;
    }
    return best;
}

void Engine::startVoice (int slot, int ai, const Zone& z, const SampleData& s, int key, float gain, bool pitched,
                         bool releaseTrigger)
{
    (void) ai;
    Voice* v = allocVoice();
    if (! v) return;
    *v = Voice();
    v->active = true; v->slot = slot; v->key = key; v->s = &s; v->z = &z; v->pos = 0;
    v->pitched = pitched;
    double semis = pitched ? (double) (key - z.root) + z.tune / 100.0 : 0.0;
    v->baseInc = std::pow (2.0, semis / 12.0) * (double) s.sr / sr;
    v->gain = gain;
    v->age = ++counter;
    v->choke = z.choke;
    v->oneshot = releaseTrigger || (inst[slot] && inst[slot]->def.oneshot);
    v->fixedEnv = releaseTrigger;
    v->stage = releaseTrigger ? Voice::Sus : Voice::Att;
    v->level = releaseTrigger ? 1.0f : 0.0f;
    if (z.hasLoop && ! releaseTrigger)
    {
        int ls = std::max (0, z.loopS), le = std::min (z.loopE + 1, s.frames);
        if (le - ls > 16)
        {
            v->looping = true; v->loopS = ls; v->loopEx = le;
            v->xf = std::min ({ ls, (le - ls) / 2, 1024 });
        }
    }
}

void Engine::triggerSlot (int slot, int key, int vel)
{
    auto& li = inst[slot];
    if (! li) return;
    int ai = std::min (artic[slot].load(), (int) li->artics.size() - 1);
    auto& ad = li->artics[(size_t) ai];
    auto& art = li->def.artics[(size_t) ai];
    lastVel[(size_t) slot][(size_t) key] = (uint8_t) vel;
    float vf = (float) vel / 127.0f;

    if (art.keyed)
    {
        int zi = ad.keyMap[(size_t) key];
        if (zi < 0) return;
        auto& z = art.zones[(size_t) zi];
        if (z.choke) for (auto& v : voices) if (v.active && v.slot == slot && v.choke == z.choke) releaseVoice (v, true);
        startVoice (slot, ai, z, *ad.zoneData[(size_t) zi], key, 0.35f + 0.65f * vf * vf + 0.0f, false, false);
        return;
    }

    int idx[8], nIdx = 0;
    for (int l = 0; l < ad.layerCount && nIdx < 8; ++l)
    {
        int zi = ad.keyMap[(size_t) l * 128 + (size_t) key];
        if (zi >= 0) idx[nIdx++] = zi;
    }
    if (nIdx == 0) return;
    // order by layer rank
    std::sort (idx, idx + nIdx, [&] (int a, int b) { return art.zones[(size_t) a].layer < art.zones[(size_t) b].layer; });
    const float xfw = (float) std::max (1, li->def.xfade);
    for (int i = 0; i < nIdx; ++i)
    {
        float w = 1.0f;
        if (nIdx > 1)
        {
            float lo = 1.0f + 127.0f * (float) i / (float) nIdx;
            float hi = 127.0f * (float) (i + 1) / (float) nIdx;
            float a = (i == 0) ? 1.0f : std::min (1.0f, std::max (0.0f, ((float) vel - (lo - xfw * 0.5f)) / xfw));
            float b = (i == nIdx - 1) ? 1.0f : std::min (1.0f, std::max (0.0f, ((hi + xfw * 0.5f) - (float) vel) / xfw));
            w = std::sin (std::min (a, b) * kPi * 0.5f);
            if (w < 0.002f) continue;
        }
        float velGain = (nIdx > 1) ? (0.55f + 0.45f * vf) : (0.12f + 0.88f * std::pow (vf, 0.75f));
        auto& z = art.zones[(size_t) idx[i]];
        startVoice (slot, ai, z, *ad.zoneData[(size_t) idx[i]], key, velGain * w, true, false);
    }
}

void Engine::noteOn (int key, int vel)
{
    if (key < 0 || key > 127) return;
    if (vel < 1) vel = 1;
    for (int s = 0; s < kSlots; ++s)
    {
        if (mode[s] == SwitchKeys && key < kKeySwitchTop && inst[s])
        {
            if (key < (int) inst[s]->artics.size()) { artic[s] = key; continue; }
        }
        triggerSlot (s, key, vel);
    }
}

void Engine::modWheel (int value)
{
    for (int s = 0; s < kSlots; ++s)
        if (mode[s] == SwitchModWheel && inst[s])
        {
            int n = (int) inst[s]->artics.size();
            artic[s] = std::min (n - 1, value * n / 128);
        }
}

void Engine::releaseVoice (Voice& v, bool force)
{
    if (v.released) return;
    if (v.oneshot && ! force) return;
    v.released = true; v.pedalHeld = false;
    v.relStart = v.level; v.t = 0;
    v.stage = force ? Voice::Kill : Voice::Rel;
    if (v.z && ! v.fixedEnv)
    {
        if (v.z->hasRLoop && v.s)
        {
            int ls = std::max (0, v.z->rloopS), le = std::min (v.z->rloopE + 1, v.s->frames);
            if (le - ls > 16) { v.looping = true; v.loopS = ls; v.loopEx = le; v.xf = std::min ({ ls, (le - ls) / 2, 1024 }); }
            else v.looping = false;
        }
        else v.looping = false;          // leave the loop: play the natural tail of the sample
    }
}

void Engine::noteOff (int key)
{
    for (int s = 0; s < kSlots; ++s)
    {
        auto& li = inst[s];
        if (! li) continue;
        for (auto& v : voices)
            if (v.active && v.slot == s && v.key == key && ! v.released && ! v.fixedEnv)
            {
                if (pedal) v.pedalHeld = true; else releaseVoice (v, false);
            }
        // dedicated release-trigger samples
        int ai = std::min (artic[s].load(), (int) li->artics.size() - 1);
        auto& ad = li->artics[(size_t) ai];
        if (! li->def.oneshot && ! ad.relMap.empty() && key < 128 && ad.relMap[(size_t) key] >= 0 && lastVel[(size_t) s][(size_t) key] > 0)
        {
            int zi = ad.relMap[(size_t) key];
            float g = 0.25f + 0.55f * (float) lastVel[(size_t) s][(size_t) key] / 127.0f;
            startVoice (s, ai, li->def.artics[(size_t) ai].release[(size_t) zi], *ad.releaseData[(size_t) zi], key, g, true, true);
            lastVel[(size_t) s][(size_t) key] = 0;
        }
    }
}

void Engine::sustainPedal (bool down)
{
    pedal = down;
    if (! down) for (auto& v : voices) if (v.active && v.pedalHeld) releaseVoice (v, false);
}

float Engine::stepEnv (Voice& v, const SlotParams& p, float dt)
{
    if (v.fixedEnv) return 1.0f;
    const float k = 1.0f + 3.0f * p.knee;
    switch (v.stage)
    {
        case Voice::Att:
        {
            v.t += dt;
            float a = std::max (0.0005f, p.attack);
            float pr = (float) std::min (1.0, v.t / a);
            v.level = 1.0f - std::pow (1.0f - pr, k);
            if (pr >= 1.0f) { v.stage = Voice::Dec; v.t = 0; v.level = 1.0f; }
            break;
        }
        case Voice::Dec:
        {
            v.t += dt;
            float d = std::max (0.005f, p.decay);
            float pr = (float) std::min (1.0, v.t / d);
            v.level = p.sustain + (1.0f - p.sustain) * std::pow (1.0f - pr, k);
            if (pr >= 1.0f) { v.stage = Voice::Sus; v.level = p.sustain; }
            break;
        }
        case Voice::Sus: v.level = p.sustain; break;
        case Voice::Rel:
        {
            v.t += dt;
            float r = std::max (0.005f, p.release);
            float pr = (float) std::min (1.0, v.t / r);
            v.level = v.relStart * std::pow (1.0f - pr, k);
            if (pr >= 1.0f) { v.active = false; v.level = 0; }
            break;
        }
        case Voice::Kill:
        {
            v.t += dt;
            float pr = (float) std::min (1.0, v.t / 0.004);
            v.level = v.relStart * (1.0f - pr);
            if (pr >= 1.0f) { v.active = false; v.level = 0; }
            break;
        }
    }
    return v.level;
}

static inline void fetchFrame (const SampleData& s, double pos, float& l, float& r)
{
    const int n = s.frames;
    int i = (int) pos; float f = (float) (pos - (double) i);
    int i0 = std::max (0, std::min (n - 1, i - 1)), i1 = std::max (0, std::min (n - 1, i));
    int i2 = std::max (0, std::min (n - 1, i + 1)), i3 = std::max (0, std::min (n - 1, i + 2));
    auto h = [f] (float y0, float y1, float y2, float y3)
    {
        float c0 = y1, c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    };
    const float sc = 1.0f / 32768.0f;
    if (s.ch == 1)
    {
        const int16_t* p = s.pcm.data();
        l = r = h (p[i0], p[i1], p[i2], p[i3]) * sc;
    }
    else
    {
        const int16_t* p = s.pcm.data();
        l = h (p[i0 * 2], p[i1 * 2], p[i2 * 2], p[i3 * 2]) * sc;
        r = h (p[i0 * 2 + 1], p[i1 * 2 + 1], p[i2 * 2 + 1], p[i3 * 2 + 1]) * sc;
    }
}

void Engine::renderVoice (Voice& v, float* L, float* R, int n)
{
    const SlotParams& p = params[(size_t) v.slot];
    const double bendRatio = v.pitched ? std::pow (2.0, (double) bendSemis / 12.0) : 1.0;
    const double inc = v.baseInc * bendRatio;
    const float dtBlock = (float) kCtl / (float) sr;
    const float slotGain = p.gain * 0.8f * v.gain;
    float envPrev = v.level;
    int done = 0;
    while (done < n && v.active)
    {
        int blk = std::min (kCtl, n - done);
        float envNext = stepEnv (v, p, dtBlock * (float) blk / (float) kCtl);
        if (! v.active && v.stage != Voice::Kill) envNext = 0.0f;
        float e = envPrev, de = (envNext - envPrev) / (float) blk;
        for (int i = 0; i < blk; ++i)
        {
            if (v.looping && v.pos >= (double) v.loopEx) v.pos -= (double) (v.loopEx - v.loopS);
            if (v.pos >= (double) (v.s->frames - 1)) { v.active = false; break; }
            float l, r;
            fetchFrame (*v.s, v.pos, l, r);
            if (v.looping && v.xf > 0 && v.pos > (double) (v.loopEx - v.xf))
            {
                float t = (float) ((v.pos - (double) (v.loopEx - v.xf)) / (double) v.xf);
                float l2, r2;
                fetchFrame (*v.s, v.pos - (double) (v.loopEx - v.loopS), l2, r2);
                l += (l2 - l) * t; r += (r2 - r) * t;
            }
            float tailFade = 1.0f;
            double remain = (double) (v.s->frames - 1) - v.pos;
            if (! v.looping && remain < 48.0) tailFade = (float) (remain / 48.0);
            e += de;
            float g = e * slotGain * tailFade;
            L[done + i] += l * g; R[done + i] += r * g;
            v.pos += inc;
        }
        v.level = envNext;
        envPrev = envNext;
        done += blk;
    }
}

void Engine::render (float* left, float* right, int numSamples)
{
    for (auto& v : voices)
        if (v.active) renderVoice (v, left, right, numSamples);
}
} // namespace s94
