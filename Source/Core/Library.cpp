#include "Library.h"
#include <algorithm>
#include <cstring>
#include <cstdlib>

namespace s94
{
static Zone parseZone (const Json& j)
{
    Zone z;
    z.file = j.getStr ("f"); z.file2 = j.getStr ("f2"); z.name = j.getStr ("n");
    z.root = j.getInt ("root", 60); z.tune = j.getInt ("tune", 0);
    z.klo = j.getInt ("klo", 0); z.khi = j.getInt ("khi", 127);
    z.key = j.getInt ("key", -1); z.layer = j.getInt ("layer", 0); z.choke = j.getInt ("choke", 0);
    z.dyn = j.getStr ("dyn");
    z.len = j.getInt ("len", 0); z.sr = j.getInt ("sr", 44100); z.ch = j.getInt ("ch", 1);
    if (auto* l = j.find ("loop"); l && l->arr.size() >= 2)
    { z.hasLoop = true; z.loopS = (int) l->arr[0].num; z.loopE = (int) l->arr[1].num; }
    if (auto* l = j.find ("rloop"); l && l->arr.size() >= 2)
    { z.hasRLoop = true; z.rloopS = (int) l->arr[0].num; z.rloopE = (int) l->arr[1].num; }
    return z;
}

bool Library::loadFromJson (const char* text, size_t len)
{
    Json root;
    if (! Json::parse (text, len, root) || root.getStr ("format") != "samples94-map") return false;
    rootFolderName = root.getStr ("root", "Samples94");
    categories.clear();
    for (auto& cj : root.getArr ("categories"))
    {
        Category c; c.id = cj.getStr ("id"); c.name = cj.getStr ("name");
        for (auto& ij : cj.getArr ("instruments"))
        {
            Instrument in;
            in.id = ij.getStr ("id"); in.name = ij.getStr ("name"); in.cat = ij.getStr ("cat"); in.group = ij.getStr ("group");
            in.keyed = ij.getStr ("kind") == "keyed"; in.oneshot = ij.getBool ("oneshot", in.keyed);
            in.nsamples = ij.getInt ("nsamples"); in.nlayers = ij.getInt ("nlayers", 1); in.xfade = ij.getInt ("xfade", 16);
            in.keylo = ij.getInt ("keylo", 0); in.keyhi = ij.getInt ("keyhi", 127);
            in.rootlo = ij.getInt ("rootlo", 0); in.roothi = ij.getInt ("roothi", 0); in.octshift = ij.getInt ("octshift", 0);
            for (auto& aj : ij.getArr ("artics"))
            {
                Artic a; a.name = aj.getStr ("name"); a.keyed = aj.getStr ("kind") == "keyed"; a.nlayers = aj.getInt ("nlayers", 1);
                for (auto& zj : aj.getArr ("zones")) a.zones.push_back (parseZone (zj));
                for (auto& zj : aj.getArr ("release")) a.release.push_back (parseZone (zj));
                in.artics.push_back (std::move (a));
            }
            if (! in.artics.empty()) c.instruments.push_back (std::move (in));
        }
        categories.push_back (std::move (c));
    }
    return ! categories.empty();
}

const Instrument* Library::find (const std::string& id) const
{
    for (auto& c : categories) for (auto& i : c.instruments) if (i.id == id) return &i;
    return nullptr;
}
int Library::totalInstruments() const { int n = 0; for (auto& c : categories) n += (int) c.instruments.size(); return n; }

// ------------------------------------------------------------------------------------------
static uint32_t rd32 (const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }
static uint16_t rd16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

bool decodeWav (const std::vector<uint8_t>& b, SampleData& out)
{
    if (b.size() < 44 || std::memcmp (b.data(), "RIFF", 4) || std::memcmp (b.data() + 8, "WAVE", 4)) return false;
    size_t pos = 12; int ch = 0, bits = 0, sr = 0, tag = 0; const uint8_t* data = nullptr; size_t dsz = 0;
    while (pos + 8 <= b.size())
    {
        const uint8_t* p = b.data() + pos; uint32_t sz = rd32 (p + 4);
        if (! std::memcmp (p, "fmt ", 4) && pos + 8 + 16 <= b.size())
        { tag = rd16 (p + 8); ch = rd16 (p + 10); sr = (int) rd32 (p + 12); bits = rd16 (p + 22); }
        else if (! std::memcmp (p, "data", 4))
        { data = p + 8; dsz = std::min<size_t> (sz, b.size() - pos - 8); }
        pos += 8 + (size_t) sz + (sz & 1);
    }
    if (! data || (tag != 1 && tag != 0xFFFE) || bits != 16 || ch < 1 || ch > 2) return false;
    out.ch = ch; out.sr = sr; out.frames = (int) (dsz / (size_t) (2 * ch));
    out.pcm.resize ((size_t) out.frames * (size_t) ch);
    for (size_t i = 0; i < out.pcm.size(); ++i) out.pcm[i] = (int16_t) rd16 (data + 2 * i);
    return out.frames > 0;
}

static std::shared_ptr<SampleData> loadZoneAudio (const Zone& z, const FileReader& reader)
{
    std::vector<uint8_t> bytes;
    auto a = std::make_shared<SampleData>();
    if (! reader (z.file, bytes) || ! decodeWav (bytes, *a)) return nullptr;
    if (! z.file2.empty())      // two mono files = left / right of one stereo sound
    {
        std::vector<uint8_t> b2; SampleData r;
        if (reader (z.file2, b2) && decodeWav (b2, r) && a->ch == 1 && r.ch == 1)
        {
            int n = std::max (a->frames, r.frames);
            std::vector<int16_t> st ((size_t) n * 2, 0);
            for (int i = 0; i < a->frames; ++i) st[(size_t) i * 2] = a->pcm[(size_t) i];
            for (int i = 0; i < r.frames; ++i) st[(size_t) i * 2 + 1] = r.pcm[(size_t) i];
            a->pcm.swap (st); a->frames = n; a->ch = 2;
        }
    }
    return a;
}

std::shared_ptr<LoadedInstrument> LoadedInstrument::load (const Instrument& inst, const FileReader& reader,
                                                          const std::function<bool()>& cancelled)
{
    auto li = std::make_shared<LoadedInstrument>();
    li->def = inst;
    for (auto& a : li->def.artics)
    {
        ArticData ad;
        for (auto* list : { &a.zones, &a.release })
        {
            auto& dst = (list == &a.zones) ? ad.zoneData : ad.releaseData;
            for (auto& z : *list)
            {
                if (cancelled && cancelled()) return nullptr;
                auto s = loadZoneAudio (z, reader);
                if (! s) ++li->missing; else li->bytes += s->pcm.size() * 2;
                dst.push_back (s);
            }
        }
        // ---- key tables ------------------------------------------------------------------
        int nl = std::max (1, a.nlayers);
        for (auto& z : a.zones) nl = std::max (nl, z.layer + 1);
        ad.layerCount = nl;
        ad.keyMap.assign ((size_t) nl * 128, -1);
        ad.relMap.assign (128, -1);
        ad.firstKey = 127; ad.lastKey = 0;
        for (size_t zi = 0; zi < a.zones.size(); ++zi)
        {
            auto& z = a.zones[zi];
            if (! ad.zoneData[zi]) continue;
            int lo = a.keyed ? z.key : z.klo, hi = a.keyed ? z.key : z.khi;
            lo = std::max (0, lo); hi = std::min (127, hi);
            for (int k = lo; k <= hi; ++k)
            {
                auto& slot = ad.keyMap[(size_t) z.layer * 128 + (size_t) k];
                if (slot < 0) slot = (int16_t) zi;
            }
            ad.firstKey = std::min (ad.firstKey, lo); ad.lastKey = std::max (ad.lastKey, hi);
        }
        for (int k = 0; k < 128; ++k)       // release samples: nearest root within an octave
        {
            int best = -1, bd = 13;
            for (size_t zi = 0; zi < a.release.size(); ++zi)
            {
                if (! ad.releaseData[zi]) continue;
                int d = std::abs (a.release[zi].root - k);
                if (d < bd) { bd = d; best = (int) zi; }
            }
            ad.relMap[(size_t) k] = (int16_t) best;
        }
        li->artics.push_back (std::move (ad));
    }
    return li;
}
} // namespace s94
