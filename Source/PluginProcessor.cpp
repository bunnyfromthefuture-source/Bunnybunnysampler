#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>

//==============================================================================================
// Background loader: reads all WAVs of an instrument without blocking the audio or GUI thread.
class S94Processor::Loader : public juce::Thread
{
public:
    struct Req { int slot = 0; juce::String id; int serial = 0; };
    explicit Loader (S94Processor& o) : juce::Thread ("Sample Player 94 loader"), owner (o) {}
    ~Loader() override { stopThread (4000); }

    void push (const Req& r)
    {
        { const juce::ScopedLock sl (cs); queue.push_back (r); }
        notify();
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            Req r; bool have = false;
            {
                const juce::ScopedLock sl (cs);
                if (! queue.empty()) { r = queue.front(); queue.erase (queue.begin()); have = true; }
            }
            if (! have) { wait (-1); continue; }
            if (r.serial != owner.requestSerial[r.slot].load()) continue;     // superseded

            const s94::Instrument* inst = owner.library.find (r.id.toStdString());
            if (inst == nullptr) { owner.postLoaded (r.slot, nullptr, r.serial); continue; }

            const juce::File folder = owner.getSamplesFolder();
            s94::FileReader reader = [folder] (const std::string& rel, std::vector<uint8_t>& out)
            {
                juce::File f = folder.getChildFile (juce::String::fromUTF8 (rel.c_str()));
                juce::FileInputStream in (f);
                if (! in.openedOk()) return false;
                const auto size = (size_t) in.getTotalLength();
                out.resize (size);
                return in.read (out.data(), (int) size) == (int) size;
            };
            const int slot = r.slot, serial = r.serial;
            auto li = s94::LoadedInstrument::load (*inst, reader, [this, slot, serial]
            { return threadShouldExit() || owner.requestSerial[slot].load() != serial; });
            if (li == nullptr) continue;                                       // cancelled
            owner.postLoaded (slot, li, serial);
        }
    }

private:
    S94Processor& owner;
    juce::CriticalSection cs;
    std::vector<Req> queue;
};

//==============================================================================================
juce::AudioProcessorValueTreeState::ParameterLayout S94Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto timeText = [] (float v, int) { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s"; };
    auto pctText  = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto dbText   = [] (float v, int) { return v <= -47.9f ? String ("-inf") : String (v, 1) + " dB"; };
    auto kneeText = [] (float v, int) { return std::abs (v) < 0.03f ? String ("Natural") : (v < 0 ? "Early " : "Late ") + String (roundToInt (std::abs (v) * 100.0f)) + " %"; };

    for (int s = 0; s < kSlots; ++s)
    {
        const String n = "INST " + String (s + 1) + " ";
        auto timeRange = [] (float lo, float hi) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (std::sqrt (lo * hi) * 0.6f); return r; };
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "attack"), 1 }, n + "Attack", timeRange (0.0005f, 5.0f), 0.002f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (timeText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "decay"), 1 }, n + "Decay", timeRange (0.005f, 10.0f), 1.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (timeText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "sustain"), 1 }, n + "Sustain", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (pctText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "release"), 1 }, n + "Release", timeRange (0.005f, 10.0f), 0.25f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (timeText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "knee"), 1 }, n + "Knee (Early - Natural - Late)", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (kneeText)));
        NormalisableRange<float> gr (-48.0f, 12.0f, 0.1f); gr.setSkewForCentre (-8.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (s, "gain"), 1 }, n + "Gain", gr, -6.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid (s, "swmode"), 1 }, n + "Articulation Switch",
                    StringArray { "Manual", "Key-switch", "Mod wheel" }, 0));
    }
    return layout;
}

//==============================================================================================
S94Processor::S94Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "S94", createLayout())
{
    locateLibrary();
    loader = std::make_unique<Loader> (*this);
    loader->startThread();
    startTimer (500);
}

S94Processor::~S94Processor()
{
    stopTimer();
    for (int s = 0; s < kSlots; ++s) ++requestSerial[s];       // cancel running loads
    loader.reset();
}

static juce::File findVst3Bundle()
{
    using juce::File;
    File self = File::getSpecialLocation (File::currentExecutableFile);
    for (File f = self; f != File() && f.getParentDirectory() != f; f = f.getParentDirectory())
        if (f.hasFileExtension ("vst3")) return f;
    return {};
}

static juce::File standardVst3Folder()
{
    using juce::File;
   #if JUCE_WINDOWS
    return File (juce::SystemStats::getEnvironmentVariable ("CommonProgramFiles", "C:\\Program Files\\Common Files")).getChildFile ("VST3");
   #elif JUCE_MAC
    return File ("/Library/Audio/Plug-Ins/VST3");
   #else
    return File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3");
   #endif
}

// The ONLY folder name accepted is "Samples94" (a folder called "Samples" may belong to another plug-in).
void S94Processor::computeExpectedFolder()
{
    pluginFile = findVst3Bundle();
    expectedFolder = (pluginFile != juce::File() ? pluginFile.getParentDirectory() : standardVst3Folder()).getChildFile ("Samples94");
}

juce::File S94Processor::findSamplesFolder (juce::StringArray& tried) const
{
    using juce::File;
    std::vector<File> candidates;

    // 1) right next to the plug-in
    candidates.push_back (expectedFolder);
    // 2) a path written by the user in  Documents/Sample Player '94/samples_path.txt   (optional)
    File cfg = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Sample Player '94").getChildFile ("samples_path.txt");
    if (cfg.existsAsFile())
    {
        auto p = cfg.loadFileAsString().trim();
        if (p.isNotEmpty()) candidates.push_back (File (p));
    }
    // 3) the standard VST3 folder of the system (and of the user on macOS)
    candidates.push_back (standardVst3Folder().getChildFile ("Samples94"));
   #if JUCE_MAC
    candidates.push_back (File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/VST3/Samples94"));
   #endif

    for (auto f : candidates)
    {
        tried.add (f.getFullPathName());
        if (! f.isDirectory()) continue;
        // tolerate a doubled folder  (Samples94/Samples94/KEYBOARD/...)
        if (! f.getChildFile ("KEYBOARD").isDirectory() && f.getChildFile ("Samples94").getChildFile ("KEYBOARD").isDirectory())
            f = f.getChildFile ("Samples94");
        if (f.getChildFile ("KEYBOARD").isDirectory() || f.getChildFile ("SYNTHS").isDirectory())
            return f;
    }
    return {};
}

void S94Processor::locateLibrary()
{
    computeExpectedFolder();
    juce::StringArray tried;
    auto found = findSamplesFolder (tried);
    { const juce::ScopedLock sl (folderLock); samplesFolder = found; }
    searched = tried;

    bool ok = false;
    if (found != juce::File())
    {
        auto ext = found.getChildFile ("Samples94_map.json");
        if (ext.existsAsFile())
        {
            const juce::String text = ext.loadFileAsString();
            const auto utf8 = text.toStdString();
            ok = library.loadFromJson (utf8.data(), utf8.size());
        }
    }
    if (! ok)
        ok = library.loadFromJson (BinaryData::Samples94_map_json, (size_t) BinaryData::Samples94_map_jsonSize);

    if (! ok)                          libraryStatus = "MAP FILE UNREADABLE";
    else if (found == juce::File())    libraryStatus = "SAMPLES94 FOLDER NOT FOUND";
    else                               libraryStatus = juce::String (library.totalInstruments()) + " INSTRUMENTS READY";
}

bool S94Processor::retryLocateLibrary()
{
    juce::StringArray tried;
    auto found = findSamplesFolder (tried);
    { const juce::ScopedLock sl (folderLock); samplesFolder = found; }
    searched = tried;
    if (found == juce::File())
    {
        libraryStatus = "SAMPLES94 FOLDER NOT FOUND";
        return false;
    }
    libraryStatus = juce::String (library.totalInstruments()) + " INSTRUMENTS READY";
    for (int s = 0; s < kSlots; ++s)                       // load again whatever was selected while the folder was missing
        if (instId[s].isNotEmpty()) loadInstrument (s, instId[s], wantedArtic[s].load());
    return true;
}

//==============================================================================================
void S94Processor::postLoaded (int slot, std::shared_ptr<s94::LoadedInstrument> li, int serial)
{
    if (serial != requestSerial[slot].load()) return;
    int total = 0;
    if (li) for (auto& a : li->def.artics) total += (int) (a.zones.size() + a.release.size());
    const bool failed = (li == nullptr) || (total > 0 && li->missing >= total);
    loadMissing[slot] = li ? li->missing : 0;
    {
        const juce::SpinLock::ScopedLockType sl (swapLock);
        pending[slot] = failed ? nullptr : li;
        pendingFlag[slot] = true;
    }
    loadState[slot] = failed ? Failed : Ready;
}

void S94Processor::loadInstrument (int slot, const juce::String& id, int articulation)
{
    if (slot < 0 || slot >= kSlots) return;
    instId[slot] = id;
    wantedArtic[slot] = articulation;
    const int serial = ++requestSerial[slot];

    if (id.isEmpty() || library.find (id.toStdString()) == nullptr)
    {
        instId[slot] = {};
        {
            const juce::SpinLock::ScopedLockType sl (swapLock);
            pending[slot] = nullptr; pendingFlag[slot] = true;
        }
        loadState[slot] = Empty;
        return;
    }
    if (! samplesFolderFound())
    {
        {
            const juce::SpinLock::ScopedLockType sl (swapLock);
            pending[slot] = nullptr; pendingFlag[slot] = true;
        }
        loadState[slot] = Failed;
        return;
    }
    loadState[slot] = Loading;
    loader->push ({ slot, id, serial });
}

void S94Processor::setArticulation (int slot, int idx)
{
    wantedArtic[slot] = idx;
    engine.setArtic (slot, idx);
}

void S94Processor::timerCallback()
{
    for (int s = 0; s < kSlots; ++s)               // free retired instruments on the message thread
    {
        std::shared_ptr<s94::LoadedInstrument> trash;
        {
            const juce::SpinLock::ScopedLockType sl (swapLock);
            if (! pendingFlag[s].load()) trash.swap (pending[s]);
        }
        trash.reset();
    }
}

//==============================================================================================
void S94Processor::prepareToPlay (double sampleRate, int)
{
    hostRate = sampleRate;
    engine.prepare (sampleRate);
}

bool S94Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void S94Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) return;

    for (int s = 0; s < kSlots; ++s)
    {
        if (pendingFlag[s].load())
        {
            const juce::SpinLock::ScopedTryLockType sl (swapLock);
            if (sl.isLocked())
            {
                engine.swapInstrument (s, pending[s]);          // the old instrument stays in pending[] until the timer frees it
                pendingFlag[s] = false;
                engine.setArtic (s, wantedArtic[s].load());
            }
        }
        s94::SlotParams p;
        p.attack  = apvts.getRawParameterValue (pid (s, "attack"))->load();
        p.decay   = apvts.getRawParameterValue (pid (s, "decay"))->load();
        p.sustain = apvts.getRawParameterValue (pid (s, "sustain"))->load();
        p.release = apvts.getRawParameterValue (pid (s, "release"))->load();
        p.knee    = apvts.getRawParameterValue (pid (s, "knee"))->load();
        p.gain    = juce::Decibels::decibelsToGain (apvts.getRawParameterValue (pid (s, "gain"))->load(), -47.9f);
        engine.setParams (s, p);
        engine.setSwitchMode (s, (int) apvts.getRawParameterValue (pid (s, "swmode"))->load());
    }

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, numSamples, meta.samplePosition);
        if (t > pos) { engine.render (L + pos, R + pos, t - pos); pos = t; }
        const auto m = meta.getMessage();
        if (m.isNoteOn())            { engine.noteOn (m.getNoteNumber(), m.getVelocity()); midiActivity = 1; }
        else if (m.isNoteOff())      engine.noteOff (m.getNoteNumber());
        else if (m.isPitchWheel())   engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
        else if (m.isController())
        {
            const int cc = m.getControllerNumber(), v = m.getControllerValue();
            if (cc == 64) engine.sustainPedal (v >= 64);
            else if (cc == 1) engine.modWheel (v);
            else if (cc == 123 || cc == 120) engine.allNotesOff();
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
    }
    if (pos < numSamples) engine.render (L + pos, R + pos, numSamples - pos);

    // hard safety limiter against overs when many layers stack
    for (int i = 0; i < numSamples; ++i)
    {
        L[i] = juce::jlimit (-2.0f, 2.0f, L[i]);
        R[i] = juce::jlimit (-2.0f, 2.0f, R[i]);
    }
    float pl = 0.0f, pr = 0.0f;
    for (int i = 0; i < numSamples; ++i) { pl = juce::jmax (pl, std::abs (L[i])); pr = juce::jmax (pr, std::abs (R[i])); }
    if (pl > peakL.load()) peakL.store (pl);
    if (pr > peakR.load()) peakR.store (pr);
    voiceCount = engine.activeVoices();
}

//==============================================================================================
juce::AudioProcessorEditor* S94Processor::createEditor() { return new S94Editor (*this); }

void S94Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    for (int s = 0; s < kSlots; ++s)
    {
        state.setProperty ("inst" + juce::String (s), instId[s], nullptr);
        state.setProperty ("art" + juce::String (s), engine.getArtic (s), nullptr);
        state.setProperty ("preset" + juce::String (s), presetName[s], nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void S94Processor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto vt = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (vt);
    for (int s = 0; s < kSlots; ++s)
    {
        presetName[s] = vt.getProperty ("preset" + juce::String (s), "INIT").toString();
        loadInstrument (s, vt.getProperty ("inst" + juce::String (s), "").toString(), (int) vt.getProperty ("art" + juce::String (s), 0));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new S94Processor(); }
