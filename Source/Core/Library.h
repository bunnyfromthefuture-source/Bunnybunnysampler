// Data model of the Samples94 map + loading of instrument audio.
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstdint>
#include "Json.h"

namespace s94
{
struct Zone
{
    std::string file, file2, name;
    int root = 60, tune = 0;          // tune in cents (positive = play back sharper)
    int klo = 0, khi = 127;           // key range (pitched)
    int key = -1;                     // trigger key (keyed / percussion)
    int layer = 0;                    // velocity layer rank, 0 = softest
    int choke = 0;
    std::string dyn;
    bool hasLoop = false, hasRLoop = false;
    int loopS = 0, loopE = 0, rloopS = 0, rloopE = 0;   // inclusive end
    int len = 0, sr = 44100, ch = 1;
};

struct Artic
{
    std::string name;
    bool keyed = false;
    int nlayers = 1;
    std::vector<Zone> zones, release;
};

struct Instrument
{
    std::string id, name, cat, group;
    bool keyed = false, oneshot = false;
    int nsamples = 0, nlayers = 1, xfade = 16, keylo = 0, keyhi = 127, rootlo = 0, roothi = 0, octshift = 0;
    std::vector<Artic> artics;
};

struct Category { std::string id, name; std::vector<Instrument> instruments; };

struct Library
{
    std::string rootFolderName = "Samples94";
    std::vector<Category> categories;
    bool loadFromJson (const char* text, size_t len);
    const Instrument* find (const std::string& id) const;
    int totalInstruments() const;
};

struct SampleData
{
    std::vector<int16_t> pcm;   // interleaved if ch == 2
    int frames = 0, ch = 1, sr = 44100;
    const int16_t* at (int frame) const { return pcm.data() + (size_t) frame * (size_t) ch; }
};

// reads a file (path relative to the Samples94 folder, '/' separated) into memory
using FileReader = std::function<bool (const std::string& relPath, std::vector<uint8_t>& out)>;

bool decodeWav (const std::vector<uint8_t>& bytes, SampleData& out);

struct ArticData
{
    std::vector<std::shared_ptr<SampleData>> zoneData, releaseData;    // parallel to Artic::zones / release
    std::vector<int16_t> keyMap;      // [layer * 128 + key] -> zone index (or -1)
    std::vector<int16_t> relMap;      // [key] -> release zone index (or -1)
    int layerCount = 1;
    int firstKey = 0, lastKey = 127;  // playable range
};

struct LoadedInstrument
{
    Instrument def;                   // own copy
    std::vector<ArticData> artics;
    int missing = 0;                  // number of sample files that could not be read
    size_t bytes = 0;
    static std::shared_ptr<LoadedInstrument> load (const Instrument& inst, const FileReader& reader,
                                                   const std::function<bool()>& cancelled = {});
};
} // namespace s94
