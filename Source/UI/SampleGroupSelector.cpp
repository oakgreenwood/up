#include "SampleGroupSelector.h"
#include <algorithm>
#include <utility>

namespace
{
constexpr int columns = 3;
constexpr int pageSize = columns * 3;
constexpr int cellGap = 12;
const juce::Colour idle(0xff8e8b8b), active(0xffca7a7a);

class CircleButton final : public juce::Button
{
public:
    explicit CircleButton(const juce::String& name) : Button(name) {}
    void paintButton(juce::Graphics& g, bool, bool) override
    {
        auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        g.setColour(juce::Colour(0xffa5a4a4));
        g.fillEllipse(bounds);
        g.setColour(juce::Colours::black);
        g.drawEllipse(bounds, getToggleState() ? 2.0f : 1.0f);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText(getName(), getLocalBounds(), juce::Justification::centred);
    }
};
}

class SampleGroupSelector::Cell final : public juce::Component
{
public:
    Cell(SampleGroupSelector& parent, int slot, int number) : owner(parent), sampleNumber(number)
    {
        for (auto* button : { &lp, &ed, &rp })
        {
            addChildComponent(*button);
            button->addMouseListener(this, false);
        }
        lp.setTooltip("Open live play area");
        ed.setTooltip("Edit sample");
        rp.setTooltip("Replace sample");
        lp.onClick = [this]
        {
            if (owner.onLivePlay)
                owner.onLivePlay(directionalGroup >= 0 ? directionalGroup : firstPitchGroup);
        };
        ed.onClick = [this]
        {
            if (owner.onEdit)
                owner.onEdit(editGroup);
        };
        rp.onClick = [this, slot]
        {
            if (owner.onReplace)
                owner.onReplace(slot);
        };
    }
    ~Cell() override
    {
        for (auto* button : { &lp, &ed, &rp })
            button->removeMouseListener(this);
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds();
        g.fillAll(juce::Colour(0xffd9d9d9));
        const auto textColour = actionsVisible ? juce::Colours::black : playing ? active : idle;
        g.setColour(playing ? active : textColour);
        g.drawRect(bounds, 1);
        g.setColour(textColour);
        g.setFont(juce::Font(juce::FontOptions(13.0f)));
        if (!actionsVisible)
            g.drawFittedText(notes, bounds.reduced(10).withHeight(44),
                             juce::Justification::topLeft, 3);
        g.setFont(juce::Font(juce::FontOptions(18.0f)));
        g.drawText(juce::String(sampleNumber), bounds.withTrimmedTop(juce::jmax(0, getHeight() - 32)),
                   juce::Justification::centred);
    }
    void resized() override
    {
        constexpr int diameter = 30, gap = 8;
        const int left = (getWidth() - diameter * 3 - gap * 2) / 2;
        lp.setBounds(left, 8, diameter, diameter);
        ed.setBounds(left + diameter + gap, 8, diameter, diameter);
        rp.setBounds(left + (diameter + gap) * 2, 8, diameter, diameter);
    }
    void mouseEnter(const juce::MouseEvent& event) override { updatePointerSelection(event); }
    void mouseMove(const juce::MouseEvent& event) override { updatePointerSelection(event); }
    void mouseExit(const juce::MouseEvent&) override { updateActions(); }
    void updatePointerSelection(const juce::MouseEvent& event)
    {
        // Page changes and button visibility can generate mouse events under
        // a stationary pointer. Keep keyboard selection until the mouse moves.
        const bool stationary = owner.keyboardSelectionPointer && event.source.isMouse()
            && event.source.getScreenPosition().roundToInt() == *owner.keyboardSelectionPointer;
        if (!stationary)
        {
            owner.keyboardSelectionPointer.reset();
            if (owner.selectedCell != nullptr && owner.selectedCell != this)
                owner.setSelectedCell(nullptr);
        }
        updateActions();
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.eventComponent != this || !event.mods.isLeftButtonDown())
            return;

        owner.grabKeyboardFocus();
        owner.keyboardSelectionPointer.reset();
        owner.setSelectedCell(this);
        if (owner.onAuditionPress && !auditionNotes.empty())
        {
            heldAudition = owner.onAuditionPress(auditionNotes[nextAudition]);
            if (heldAudition != 0)
                nextAudition = (nextAudition + 1) % auditionNotes.size();
        }
    }
    void mouseUp(const juce::MouseEvent& event) override
    {
        if (event.eventComponent == this)
            releaseAudition();
    }
    void visibilityChanged() override
    {
        if (!isShowing())
            releaseAudition();
    }
    void releaseAudition()
    {
        const auto hold = std::exchange(heldAudition, 0);
        if (hold != 0 && owner.onAuditionRelease)
            owner.onAuditionRelease(hold);
    }
    void audition()
    {
        if (owner.onAudition && !auditionNotes.empty() && owner.onAudition(auditionNotes[nextAudition]))
            nextAudition = (nextAudition + 1) % auditionNotes.size();
    }
    void updateActions()
    {
        const bool showActions = owner.selectedCell != nullptr ? owner.selectedCell == this : isMouseOver(true);
        if (showActions == actionsVisible)
            return;
        actionsVisible = showActions;
        for (auto* button : { &lp, &ed, &rp })
            button->setVisible(actionsVisible);
        repaint();
    }
    SampleGroupSelector& owner;
    int sampleNumber, editGroup = -1, firstPitchGroup = -1, directionalGroup = -1;
    std::vector<int> groups;
    std::vector<int> auditionNotes;
    size_t nextAudition = 0;
    uint32_t heldAudition = 0;
    juce::String notes;
    bool playing = false, actionsVisible = false;
    CircleButton lp { "LP" }, ed { "ED" }, rp { "RP" };
};

class SampleGroupSelector::PageButton final : public juce::Button
{
public:
    explicit PageButton(int page) : Button("Sample page " + juce::String(page + 1)) {}
    void paintButton(juce::Graphics& g, bool, bool) override
    {
        g.setColour(playing ? active : getToggleState() ? juce::Colour(0xff696868)
                                                       : juce::Colour(0xffb2b2b2));
        g.fillRect(0, getHeight() / 2 - 2, getWidth(), 4);
    }
    bool playing = false;
};

SampleGroupSelector::SampleGroupSelector()
{
    setWantsKeyboardFocus(true);
}
SampleGroupSelector::~SampleGroupSelector() = default;

void SampleGroupSelector::setSamples(
    const std::vector<PercussionSampleLibrary::NumberedSample>& samples)
{
    selectedCell = nullptr;
    keyboardSelectionPointer.reset();
    cells.clear();
    pages.clear();
    groupPlaying.clear();
    for (int i = 0; i < static_cast<int>(samples.size()); ++i)
    {
        cells.push_back(std::make_unique<Cell>(*this, i, samples[static_cast<size_t>(i)].number));
        addAndMakeVisible(*cells.back());
    }
    const int count = (static_cast<int>(cells.size()) + pageSize - 1) / pageSize;
    for (int i = 0; i < count; ++i)
    {
        auto button = std::make_unique<PageButton>(i);
        button->onClick = [this, i] { selectPage(i); };
        addAndMakeVisible(*button);
        pages.push_back(std::move(button));
    }
    selectPage(0);
}

void SampleGroupSelector::updateMidiNotes(const std::vector<PercussionSampleLibrary::MappedSampleGroup>& groups)
{
    groupPlaying.assign(groups.size(), false);
    for (auto& cell : cells)
        cell->groups.clear();
    for (int i = 0; i < static_cast<int>(groups.size()); ++i)
        cells[static_cast<size_t>(groups[static_cast<size_t>(i)].slot)]->groups.push_back(i);

    for (auto& cell : cells)
    {
        cell->notes.clear();
        cell->auditionNotes.clear();
        cell->nextAudition = 0;
        cell->directionalGroup = -1;
        cell->firstPitchGroup = cell->groups.empty() ? -1 : cell->groups.front();
        cell->editGroup = cell->firstPitchGroup;
        const auto appendNote = [&cell] (int note)
        {
            if (cell->notes.isNotEmpty())
                cell->notes += " / ";
            cell->notes += juce::MidiMessage::getMidiNoteName(note, true, true, 3);
            cell->auditionNotes.push_back(note);
        };
        for (int index : cell->groups)
        {
            const auto& group = groups[static_cast<size_t>(index)];
            appendNote(group.midiNote);
            if (group.isDirectional())
            {
                appendNote(group.downMidiNote);
                if (cell->directionalGroup < 0)
                    cell->directionalGroup = index;
            }
        }
        cell->repaint();
    }
    refreshActivity();
}

void SampleGroupSelector::selectPage(int page)
{
    setSelectedCell(nullptr);
    selectedPage = page;
    for (int i = 0; i < static_cast<int>(cells.size()); ++i)
        cells[static_cast<size_t>(i)]->setVisible(i / pageSize == page);
    for (int i = 0; i < static_cast<int>(pages.size()); ++i)
        pages[static_cast<size_t>(i)]->setToggleState(i == page, juce::dontSendNotification);
    resized();
}

void SampleGroupSelector::setSelectedCell(Cell* cell)
{
    if (cell == nullptr)
        keyboardSelectionPointer.reset();
    if (selectedCell == cell)
        return;
    selectedCell = cell;
    for (auto& pad : cells)
        pad->updateActions();
}

bool SampleGroupSelector::keyPressed(const juce::KeyPress& key)
{
    if (!isShowing() || cells.empty() || key.getModifiers().isAnyModifierKeyDown())
        return false;

    const int code = key.getKeyCode();
    int offset = 0;
    if (code == juce::KeyPress::leftKey)
        offset = -1;
    else if (code == juce::KeyPress::rightKey)
        offset = 1;
    else if (code == juce::KeyPress::upKey)
        offset = -columns;
    else if (code == juce::KeyPress::downKey)
        offset = columns;
    else
        return false;

    const auto current = std::find_if(cells.begin(), cells.end(), [this] (const auto& cell)
    {
        return selectedCell != nullptr ? cell.get() == selectedCell
                                       : cell->isVisible() && cell->isMouseOver(true);
    });
    const int next = current == cells.end() ? selectedPage * pageSize
                                            : static_cast<int>(current - cells.begin()) + offset;
    if (next < 0 || next >= static_cast<int>(cells.size()))
        return true;

    grabKeyboardFocus();
    const int page = next / pageSize;
    if (page != selectedPage)
        selectPage(page);
    keyboardSelectionPointer = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
    auto& cell = *cells[static_cast<size_t>(next)];
    setSelectedCell(&cell);
    cell.audition();
    return true;
}

void SampleGroupSelector::setGroupPlaying(int groupIndex, bool playing)
{
    if (groupIndex < 0 || groupIndex >= static_cast<int>(groupPlaying.size())
        || groupPlaying[static_cast<size_t>(groupIndex)] == playing)
        return;
    groupPlaying[static_cast<size_t>(groupIndex)] = playing;
    for (auto& cell : cells)
        if (playing && std::find(cell->groups.begin(), cell->groups.end(), groupIndex) != cell->groups.end())
        {
            cell->editGroup = groupIndex;
        }
    refreshActivity();
}

void SampleGroupSelector::refreshActivity()
{
    for (auto& cell : cells)
    {
        const bool playing = std::any_of(cell->groups.begin(), cell->groups.end(),
            [this] (int group) { return groupPlaying[static_cast<size_t>(group)]; });
        if (cell->playing != playing)
        {
            cell->playing = playing;
            cell->repaint();
        }
    }
    for (int page = 0; page < static_cast<int>(pages.size()); ++page)
    {
        bool playing = false;
        for (int i = page * pageSize; i < juce::jmin((page + 1) * pageSize, static_cast<int>(cells.size())); ++i)
            playing = playing || cells[static_cast<size_t>(i)]->playing;
        auto& button = *pages[static_cast<size_t>(page)];
        if (button.playing != playing)
        {
            button.playing = playing;
            button.repaint();
        }
    }
}

void SampleGroupSelector::setShakeGroup(int groupIndex)
{
    for (auto& cell : cells)
        cell->lp.setToggleState(groupIndex >= 0
            && std::find(cell->groups.begin(), cell->groups.end(), groupIndex) != cell->groups.end(),
            juce::dontSendNotification);
}

void SampleGroupSelector::resized()
{
    const int gridHeight = juce::jmax(0, getHeight() - 28);
    for (int i = 0; i < static_cast<int>(cells.size()); ++i)
    {
        const int slot = i % pageSize, col = slot % columns, row = slot / columns;
        const int left = col * (getWidth() + cellGap) / columns;
        const int top = row * (gridHeight + cellGap) / 3;
        const int right = (col + 1) * (getWidth() + cellGap) / columns - cellGap;
        const int bottom = (row + 1) * (gridHeight + cellGap) / 3 - cellGap;
        cells[static_cast<size_t>(i)]->setBounds(left, top, juce::jmax(0, right - left), juce::jmax(0, bottom - top));
    }
    constexpr int lineWidth = 32, pageGap = 15;
    const int total = static_cast<int>(pages.size()) * (lineWidth + pageGap) - pageGap;
    for (int i = 0; i < static_cast<int>(pages.size()); ++i)
        pages[static_cast<size_t>(i)]->setBounds((getWidth() - total) / 2 + i * (lineWidth + pageGap),
                                                getHeight() - 20, lineWidth, 20);
}

class SampleReplacementPicker::Cell final : public juce::Button
{
public:
    Cell(SampleReplacementPicker& owner, int index, const juce::String& name)
        : Button(name), picker(owner), sampleIndex(index)
    {
        setTooltip(name);
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        Button::mouseDown(event);
        if (event.mods.isLeftButtonDown() && isDown() && picker.onPreviewPress)
            heldPreview = picker.onPreviewPress(sampleIndex);
    }

    void mouseUp(const juce::MouseEvent& event) override
    {
        const auto hold = std::exchange(heldPreview, 0);
        if (hold != 0 && picker.onPreviewRelease)
            picker.onPreviewRelease(hold);
        previewedOnPress = hold != 0;
        const juce::Component::SafePointer<Cell> safeThis(this);
        Button::mouseUp(event);
        if (safeThis != nullptr)
            safeThis->previewedOnPress = false;
    }

    void clicked() override { picker.choose(sampleIndex, previewedOnPress); }

    void paintButton(juce::Graphics& g, bool, bool) override
    {
        auto bounds = getLocalBounds();
        const bool selected = getToggleState();
        g.setColour(juce::Colour(0xff707070));
        g.drawRect(bounds);

        if (selected)
        {
            auto iconArea = bounds.removeFromRight(34);
            g.setColour(juce::Colours::black);
            g.drawRect(getLocalBounds(), 2);
            g.fillRect(iconArea.getX(), 0, 1, iconArea.getHeight());

            const auto centre = iconArea.getCentre().toFloat();
            juce::Path arrows;
            arrows.startNewSubPath(centre.x - 8.0f, centre.y - 2.0f);
            arrows.cubicTo(centre.x - 6.0f, centre.y - 10.0f, centre.x + 4.0f, centre.y - 10.0f,
                           centre.x + 8.0f, centre.y - 2.0f);
            arrows.startNewSubPath(centre.x + 8.0f, centre.y + 2.0f);
            arrows.cubicTo(centre.x + 6.0f, centre.y + 10.0f, centre.x - 4.0f, centre.y + 10.0f,
                           centre.x - 8.0f, centre.y + 2.0f);
            arrows.startNewSubPath(centre.x + 8.0f, centre.y - 8.0f);
            arrows.lineTo(centre.x + 8.0f, centre.y - 2.0f);
            arrows.lineTo(centre.x + 2.0f, centre.y - 2.0f);
            arrows.startNewSubPath(centre.x - 8.0f, centre.y + 8.0f);
            arrows.lineTo(centre.x - 8.0f, centre.y + 2.0f);
            arrows.lineTo(centre.x - 2.0f, centre.y + 2.0f);
            g.strokePath(arrows, juce::PathStrokeType(1.8f));
        }

        g.setColour(playing ? active : selected ? juce::Colours::black : juce::Colour(0xff707070));
        g.setFont(juce::Font(juce::FontOptions(17.0f, juce::Font::bold)));
        g.drawText(getName(), bounds.reduced(8, 0), juce::Justification::centred, true);
    }

    bool playing = false;

private:
    SampleReplacementPicker& picker;
    int sampleIndex;
    uint32_t heldPreview = 0;
    bool previewedOnPress = false;
};

class SampleReplacementPicker::ToolbarButton final : public juce::Button
{
public:
    enum class Icon { search, filter, close };

    ToolbarButton(const juce::String& name, Icon kind) : Button(name), icon(kind)
    {
        setTooltip(name);
    }

    void paintButton(juce::Graphics& g, bool, bool) override
    {
        auto bounds = getLocalBounds();
        g.setColour(juce::Colours::black);
        if (icon != Icon::close)
            g.drawRect(bounds, 2);

        if (icon == Icon::search)
        {
            auto iconArea = bounds.removeFromRight(bounds.getHeight() + 8);
            const auto centre = iconArea.getCentre().toFloat();
            g.drawEllipse(centre.x - 9.0f, centre.y - 9.0f, 13.0f, 13.0f, 2.0f);
            g.drawLine(centre.x + 2.0f, centre.y + 2.0f, centre.x + 10.0f, centre.y + 10.0f, 2.0f);
            g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
            g.drawText("SEARCH", bounds.withTrimmedLeft(16), juce::Justification::centredLeft);
        }
        else if (icon == Icon::filter)
        {
            const auto centre = bounds.getCentre().toFloat();
            juce::Path funnel;
            funnel.startNewSubPath(centre.x - 11.0f, centre.y - 11.0f);
            funnel.lineTo(centre.x + 11.0f, centre.y - 11.0f);
            funnel.lineTo(centre.x + 3.0f, centre.y + 1.0f);
            funnel.lineTo(centre.x + 3.0f, centre.y + 11.0f);
            funnel.lineTo(centre.x - 3.0f, centre.y + 11.0f);
            funnel.lineTo(centre.x - 3.0f, centre.y + 1.0f);
            funnel.closeSubPath();
            g.fillPath(funnel);
        }
        else
        {
            const auto centre = bounds.getCentre().toFloat();
            g.setColour(juce::Colour(0xff707070));
            g.drawLine(centre.x - 15.0f, centre.y - 15.0f, centre.x + 15.0f, centre.y + 15.0f, 3.0f);
            g.drawLine(centre.x + 15.0f, centre.y - 15.0f, centre.x - 15.0f, centre.y + 15.0f, 3.0f);
        }
    }

private:
    Icon icon;
};

SampleReplacementPicker::SampleReplacementPicker()
    : search(std::make_unique<ToolbarButton>("Search samples", ToolbarButton::Icon::search)),
      filter(std::make_unique<ToolbarButton>("Filter samples", ToolbarButton::Icon::filter)),
      close(std::make_unique<ToolbarButton>("Close sample picker", ToolbarButton::Icon::close))
{
    setName("Replace sample");
    setOpaque(true);
    setWantsKeyboardFocus(true);
    viewport.setViewedComponent(&grid, false);
    viewport.setScrollBarsShown(true, false);
    viewport.setScrollBarThickness(12);
    viewport.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId,
                                              juce::Colours::black.withAlpha(0.27f));
    addAndMakeVisible(viewport);
    for (auto* button : { search.get(), filter.get(), close.get() })
        addAndMakeVisible(*button);
    close->onClick = [this] { if (onClose) onClose(); };
}

SampleReplacementPicker::~SampleReplacementPicker() = default;

void SampleReplacementPicker::setSamples(const juce::StringArray& names)
{
    selected = -1;
    cells.clear();
    for (int i = 0; i < names.size(); ++i)
    {
        auto cell = std::make_unique<Cell>(*this, i, names[i]);
        grid.addAndMakeVisible(*cell);
        cells.push_back(std::move(cell));
    }
    layoutCells();
}

void SampleReplacementPicker::choose(int index, bool previewedOnPress)
{
    if (selected == index)
    {
        if (onConfirm)
            onConfirm(index);
        return;
    }

    if (selected >= 0)
        cells[static_cast<size_t>(selected)]->setToggleState(false, juce::dontSendNotification);
    selected = index;
    cells[static_cast<size_t>(selected)]->setToggleState(true, juce::dontSendNotification);
    if (!previewedOnPress && onPreview)
        onPreview(index);
}

void SampleReplacementPicker::resetSelection()
{
    if (selected >= 0)
        cells[static_cast<size_t>(selected)]->setToggleState(false, juce::dontSendNotification);
    selected = -1;
    viewport.setViewPosition(0, 0);
}

void SampleReplacementPicker::setSamplePlaying(int index, bool playing)
{
    auto& cell = *cells[static_cast<size_t>(index)];
    if (std::exchange(cell.playing, playing) != playing)
        cell.repaint();
}

void SampleReplacementPicker::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xffd9d9d9));
}

void SampleReplacementPicker::resized()
{
    auto bounds = getLocalBounds().reduced(14, 16);
    auto toolbar = bounds.removeFromTop(46);
    close->setBounds(toolbar.removeFromRight(46));
    search->setBounds(toolbar.removeFromLeft(toolbar.getWidth() * 57 / 100));
    toolbar.removeFromLeft(14);
    filter->setBounds(toolbar.removeFromLeft(66));
    bounds.removeFromTop(24);
    viewport.setBounds(bounds);
    layoutCells();
}

void SampleReplacementPicker::layoutCells()
{
    constexpr int rowHeight = 45;
    const int count = static_cast<int>(cells.size());
    const int height = (count + columns - 1) / columns * rowHeight;
    const int width = juce::jmax(0, viewport.getWidth() - (height > viewport.getHeight()
        ? viewport.getScrollBarThickness() + 8 : 0));
    grid.setSize(width, height);
    for (int i = 0; i < count; ++i)
    {
        const int col = i % columns;
        const int left = col * width / columns;
        cells[static_cast<size_t>(i)]->setBounds(left, i / columns * rowHeight,
                                                (col + 1) * width / columns - left, rowHeight);
    }
}

bool SampleReplacementPicker::keyPressed(const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::escapeKey && onClose)
    {
        onClose();
        return true;
    }
    return false;
}
