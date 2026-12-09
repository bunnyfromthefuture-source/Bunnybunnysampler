#pragma once
#include "PluginProcessor.h"
#include "UI.h"

class InstrumentPanel;
class MapOverlay;
class FolderWarning;

class S94Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit S94Editor (S94Processor&);
    ~S94Editor() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void showMap (int slot);

    static constexpr int kDesignW = 1100, kDesignH = 800;

private:
    void timerCallback() override;
    void showLibraryInfo();

    S94Processor& proc;
    S94Look look;

    struct Content : public juce::Component { void paint (juce::Graphics&) override; S94Editor* owner = nullptr; } content;
    juce::Image logo;
    LcdButton statusLcd;
    LcdLabel  voicesLcd;
    LevelMeter meter;
    float dispL = 0.0f, dispR = 0.0f;
    std::unique_ptr<InstrumentPanel> panels[2];
    std::unique_ptr<MapOverlay> overlay;
    std::unique_ptr<FolderWarning> warning;
    int midiLed = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (S94Editor)
};
