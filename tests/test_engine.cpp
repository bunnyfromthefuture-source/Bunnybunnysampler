// Offline renderer used to verify the engine against the real library.
// stdin lines:  <instrument-id> <artic> <key> <vel> <holdSec> <tailSec> <out.wav>
#include "../Source/Core/Engine.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdio>
#include <cstdlib>
using namespace s94;

static void writeWav (const std::string& p, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    std::ofstream f (p, std::ios::binary);
    uint32_t n = (uint32_t) L.size(), dsz = n * 4, riff = 36 + dsz, fmtsz = 16, srr = (uint32_t) sr, br = srr * 4;
    uint16_t tag = 1, ch = 2, ba = 4, bits = 16;
    f.write ("RIFF", 4); f.write ((char*) &riff, 4); f.write ("WAVEfmt ", 8); f.write ((char*) &fmtsz, 4);
    f.write ((char*) &tag, 2); f.write ((char*) &ch, 2); f.write ((char*) &srr, 4); f.write ((char*) &br, 4);
    f.write ((char*) &ba, 2); f.write ((char*) &bits, 2); f.write ("data", 4); f.write ((char*) &dsz, 4);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t) std::max (-32768.0f, std::min (32767.0f, L[i] * 32767.0f));
        int16_t b = (int16_t) std::max (-32768.0f, std::min (32767.0f, R[i] * 32767.0f));
        f.write ((char*) &a, 2); f.write ((char*) &b, 2);
    }
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::cerr << "usage: test_engine map.json samplesRoot\n"; return 1; }
    std::ifstream mf (argv[1], std::ios::binary);
    std::string js ((std::istreambuf_iterator<char> (mf)), std::istreambuf_iterator<char>());
    Library lib;
    if (! lib.loadFromJson (js.data(), js.size())) { std::cerr << "map load failed\n"; return 2; }
    std::cerr << "instruments: " << lib.totalInstruments() << "\n";
    std::string root = argv[2];
    FileReader rd = [&] (const std::string& rel, std::vector<uint8_t>& out)
    {
        std::ifstream f (root + "/" + rel, std::ios::binary);
        if (! f) return false;
        out.assign ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        return true;
    };
    const int SR = 44100;
    std::string line;
    while (std::getline (std::cin, line))
    {
        std::istringstream is (line);
        std::string id, out; int art, key, vel; double hold, tail;
        if (! (is >> id >> art >> key >> vel >> hold >> tail >> out)) continue;
        auto* in = lib.find (id);
        if (! in) { std::cerr << "no such instrument " << id << "\n"; continue; }
        auto li = LoadedInstrument::load (*in, rd);
        if (li->missing) std::cerr << "missing files: " << li->missing << " in " << id << "\n";
        Engine e; e.prepare (SR);
        e.swapInstrument (0, li);
        SlotParams p; p.release = 0.3f; p.attack = 0.001f;
        if (const char* e = getenv ("S94_REL")) p.release = (float) atof (e);
        if (const char* e = getenv ("S94_KNEE")) p.knee = (float) atof (e);
        e.setParams (0, p); e.setArtic (0, art);
        int total = (int) ((hold + tail) * SR);
        std::vector<float> L ((size_t) total, 0.f), R ((size_t) total, 0.f);
        int offOn = (int) (hold * SR);
        e.noteOn (key, vel);
        int pos = 0;
        while (pos < total)
        {
            int n = std::min (256, total - pos);
            if (pos <= offOn && offOn < pos + n) { e.render (L.data() + pos, R.data() + pos, offOn - pos); e.noteOff (key); e.render (L.data() + offOn, R.data() + offOn, pos + n - offOn); }
            else e.render (L.data() + pos, R.data() + pos, n);
            pos += n;
        }
        writeWav (out, L, R, SR);
        std::cout << "ok " << out << " voices_end=" << e.activeVoices() << "\n";
    }
}
