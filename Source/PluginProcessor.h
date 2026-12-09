#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Core/Engine.h"

class S94Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int kSlots = 2;
    enum LoadState { Empty = 0, Loading = 1, Ready = 2, Failed = 3 };

    S94Processor();
    ~S94Processor() override;

    // ---- juce::AudioProcessor -----------------------------------------------------------
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sample Player '94"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- library / instruments ------------------------------------------------------------
    const s94::Library& getLibrary() const { return library; }
    juce::File getSamplesFolder() const { const juce::ScopedLock sl (folderLock); return samplesFolder; }
    bool samplesFolderFound() const { return getSamplesFolder() != juce::File(); }
    juce::String getLibraryStatus() const { return libraryStatus; }
    juce::StringArray getSearchedLocations() const { return searched; }
    juce::File getExpectedFolder() const { return expectedFolder; }      // where Samples94 is expected (next to the plug-in)
    juce::File getPluginFile() const { return pluginFile; }
    bool retryLocateLibrary();                                           // message thread: look again, reload instruments
    float takePeak (int channel) { return (channel == 0 ? peakL : peakR).exchange (0.0f); }

    void loadInstrument (int slot, const juce::String& instrumentId, int articulation = 0);
    juce::String getInstrumentId (int slot) const { return instId[slot]; }
    const s94::Instrument* getInstrument (int slot) const { return library.find (instId[slot].toStdString()); }
    LoadState getLoadState (int slot) const { return (LoadState) loadState[slot].load(); }
    int getLoadMissing (int slot) const { return loadMissing[slot].load(); }
    void setArticulation (int slot, int idx);
    int getArticulation (int slot) const { return engine.getArtic (slot); }
    int getActiveVoices() const { return voiceCount.load(); }
    int getMidiActivity() const { return midiActivity.exchange (0); }

    juce::String getPresetName (int slot) const { return presetName[slot]; }
    void setPresetName (int slot, const juce::String& n) { presetName[slot] = n; }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String pid (int slot, const char* name) { return "i" + juce::String (slot + 1) + "_" + name; }

private:
    class Loader;
    void timerCallback() override;
    void locateLibrary();
    void postLoaded (int slot, std::shared_ptr<s94::LoadedInstrument> li, int serial);
    juce::File findSamplesFolder (juce::StringArray& tried) const;
    void computeExpectedFolder();

    s94::Library library;
    mutable juce::CriticalSection folderLock;
    juce::File samplesFolder, expectedFolder, pluginFile;
    juce::String libraryStatus;
    juce::StringArray searched;

    s94::Engine engine;
    juce::SpinLock swapLock;
    std::shared_ptr<s94::LoadedInstrument> pending[kSlots];
    std::atomic<bool> pendingFlag[kSlots] { { false }, { false } };
    std::atomic<int> loadState[kSlots] { { 0 }, { 0 } };
    std::atomic<int> loadMissing[kSlots] { { 0 }, { 0 } };
    std::atomic<int> requestSerial[kSlots] { { 0 }, { 0 } };
    std::atomic<int> wantedArtic[kSlots] { { 0 }, { 0 } };
    juce::String instId[kSlots];
    juce::String presetName[kSlots] { "INIT", "INIT" };
    std::atomic<int> voiceCount { 0 };
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    mutable std::atomic<int> midiActivity { 0 };
    double hostRate = 44100.0;
    std::unique_ptr<Loader> loader;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (S94Processor)
};
