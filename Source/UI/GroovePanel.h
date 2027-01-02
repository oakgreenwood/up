#pragma once

#include "../Midi/GrooveSession.h"
#include "NumericValueInput.h"
#include "../SampleLibrary/PercussionSampleLibrary.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

class GrooveHeader final : public juce::Component
{
public:
    GrooveHeader();
    void setBpm(double bpm);
    void setPresetName(const juce::String&);
    void showPresetMenu(const juce::StringArray& names, const juce::String& current,
                        std::function<void(int)> selected);
    void update(GrooveView, double tick, uint32_t clickGeneration);
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    std::function<void()> onRecord;
    std::function<void(int)> onBpmChange;
    std::function<void()> onBpmSync;
    std::function<void()> onPresetMenu;
    std::function<void(int)> onPresetStep;
private:
    juce::DrawableButton record { "REC", juce::DrawableButton::ImageRaw };
    juce::DrawableButton presetName { "Init preset", juce::DrawableButton::ImageRaw };
    juce::DrawableButton previous { "Previous preset", juce::DrawableButton::ImageRaw };
    juce::DrawableButton next { "Next preset", juce::DrawableButton::ImageRaw };
    juce::Slider bpm;
    NumericValueInput bpmInput {bpm, "Groove BPM", NumericValueInput::Validation::tempo, " bpm"};
    std::unique_ptr<juce::Drawable> woodpeckerBack, woodpeckerHit, ring, dice, settings;
    juce::Rectangle<int> woodpeckerBounds;
    GrooveView mode = GrooveView::normal;
    double tickPhase = 0;
    double hitUntilMs = 0;
    uint32_t lastClickGeneration = 0;
    bool showingHit = false;
};

struct GroovePreview
{
    struct Note { double start, end; int lane; bool recorded; };
    std::vector<Note> notes;
    int lanes = 0;
    double length = 1.0;
    double beatsPerBar = 0.0;

    GroovePreview() = default;
    GroovePreview(const GroovePattern&, const std::vector<PercussionSampleLibrary::MappedSampleGroup>&);
    void draw(juce::Graphics&, juce::Rectangle<float>, bool recording = false) const;
};

class GroovePanel final : public juce::Component
{
public:
    GroovePanel();
    void display(const GroovePattern&, const std::vector<PercussionSampleLibrary::MappedSampleGroup>&,
                 int projectMeter);
    void paint(juce::Graphics&) override;
    void resized() override;

    void setPlaying(bool);
    void setMode(GrooveView);
    void setPosition(double fraction);
    std::function<void(int bars, int numerator, int denominator)> onTiming;
    std::function<void()> onRevert;
    std::function<void(const juce::String&)> onRename;
    std::function<void()> onBrowse, onNew, onSave, onPlay;
    std::function<void(juce::Component&)> onDrag;

private:
    struct DragButton final : juce::DrawableButton
    {
        DragButton() : DrawableButton("Drag MIDI", ImageFitted) {}
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        bool started = false;
        std::function<void()> drag;
    };

    GrooveView mode = GrooveView::normal;
    bool playing = false, dirty = false, showTiming = false;
    int barCount = GroovePattern::defaultBars;
    double position = -1;
    juce::Slider numerator, denominatorPower;
    NumericValueInput topNumber {numerator, "Time signature numerator", NumericValueInput::Validation::meterNumber};
    NumericValueInput bottomNumber {denominatorPower, "Time signature denominator", NumericValueInput::Validation::meterNumber};
    juce::DrawableButton bars {"Pattern bars", juce::DrawableButton::ImageRaw};
    struct CardButton : juce::TextButton
    {
        using juce::TextButton::TextButton;
        void paintButton(juce::Graphics&, bool, bool) override;
    };
    CardButton revert {"REVERT"};
    std::unique_ptr<juce::Drawable> arrow, disabledArrow, cursor, setupChevron;
    juce::Rectangle<int> meterBox;
    void updateControls();
    CardButton browse { "GROOVES" }, create { "NEW +" };
    juce::DrawableButton play { "Play groove", juce::DrawableButton::ImageFitted };
    juce::DrawableButton save { "Save groove", juce::DrawableButton::ImageFitted };
    DragButton drag;
    juce::TextButton pause { juce::String::fromUTF8("Ⅱ") };
    juce::Label name;
    GroovePreview preview;
    std::unique_ptr<juce::Drawable> chevron;
    juce::Rectangle<int> card, previewArea;
};

class GrooveBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    struct Row { juce::String id, name; double bpm; juce::String meter; GroovePreview preview; };
    GrooveBrowser();
    void setRows(std::vector<Row>, juce::String active);
    void paint(juce::Graphics&) override;
    void resized() override;
    void setPosition(double);
    void setPlaying(const juce::String& id) { playingId = id; position = -1; list.repaint(); }
    std::function<void()> onClose;
    std::function<void(const juce::String&)> onSelect, onPlay;

private:
    void filterRows();
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked(int, const juce::MouseEvent&) override;
    void returnKeyPressed(int) override;

    std::vector<Row> rows;
    std::vector<size_t> visible;
    double position = -1;
    juce::String activeId, playingId;
    juce::Slider bpm { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox };
    juce::Slider beat { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label bpmLabel, beatLabel;
    juce::StringArray meters;
    bool filtersOpen = false;
    juce::ListBox list;
    juce::TextEditor search;
    juce::DrawableButton filter { "Filter", juce::DrawableButton::ImageFitted };
    std::unique_ptr<juce::Button> close;
    std::unique_ptr<juce::Drawable> searchIcon, playIcon;
    juce::Rectangle<int> searchBounds, filterBounds;
};
