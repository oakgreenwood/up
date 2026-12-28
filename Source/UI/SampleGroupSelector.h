#pragma once

#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include <juce_gui_basics/juce_gui_basics.h>
#include "SampleLibrary/PercussionSampleLibrary.h"

// Message-thread sample grid. Pitch slots and direction pairs share a numbered cell.
class SampleGroupSelector final : public juce::Component
{
public:
    SampleGroupSelector();
    ~SampleGroupSelector() override;
    void setSamples(const std::vector<PercussionSampleLibrary::NumberedSample>& samples);
    void updateMidiNotes(const std::vector<PercussionSampleLibrary::MappedSampleGroup>& groups);
    void setGroupPlaying(int groupIndex, bool playing);
    void setShakeGroup(int groupIndex);
    std::function<void(int)> onEdit;
    std::function<void(int)> onReplace;
    std::function<void(int)> onLivePlay;
    std::function<bool(int)> onAudition;
    std::function<uint32_t(int)> onAuditionPress;
    std::function<void(uint32_t)> onAuditionRelease;
    bool keyPressed(const juce::KeyPress&) override;
    void resized() override;

private:
    class Cell;
    class PageButton;
    void selectPage(int page);
    void setSelectedCell(Cell*);
    void refreshActivity();
    std::vector<std::unique_ptr<Cell>> cells;
    std::vector<std::unique_ptr<PageButton>> pages;
    std::vector<bool> groupPlaying;
    Cell* selectedCell = nullptr;
    std::optional<juce::Point<int>> keyboardSelectionPointer;
    int selectedPage = 0;
};

class SampleReplacementPicker final : public juce::Component
{
public:
    SampleReplacementPicker();
    ~SampleReplacementPicker() override;
    void setSamples(const juce::StringArray& names);
    void resetSelection();
    void setSamplePlaying(int index, bool playing);
    std::function<void(int)> onPreview;
    std::function<uint32_t(int)> onPreviewPress;
    std::function<void(uint32_t)> onPreviewRelease;
    std::function<void(int)> onConfirm;
    std::function<void()> onClose;
    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    class Cell;
    class ToolbarButton;
    void choose(int index, bool previewedOnPress);
    void layoutCells();

    juce::Component grid;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<Cell>> cells;
    std::unique_ptr<ToolbarButton> search, filter, close;
    int selected = -1;
};
