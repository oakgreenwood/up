#include "GroovePanel.h"
#include "BinaryData.h"
#include <algorithm>
#include <map>
#include <tuple>

namespace
{
std::unique_ptr<juce::Drawable> icon(const char* resource)
{
    int bytes = 0;
    const auto* data = BinaryData::getNamedResource(resource, bytes);
    jassert(data != nullptr);
    return data ? juce::Drawable::createFromImageData(data, static_cast<size_t>(bytes)) : nullptr;
}

void setIcon(juce::DrawableButton& button, const char* resource)
{
    auto image = icon(resource);
    button.setImages(image.get());
    button.setTooltip(button.getName());
}
}

namespace
{
const juce::Colour recordColour(0xffca7a7a);

void drawPlaybackPosition(juce::Graphics& g, juce::Rectangle<float> bounds, double position)
{
    if (position < 0 || bounds.isEmpty()) return;
    const float x = bounds.getX() + float(position) * (bounds.getWidth() - 1);
    g.setColour(juce::Colour(0xff737171));
    g.fillRect(x, bounds.getY() + 1, 1.0f, bounds.getHeight() - 2);
}

void drawIcon(juce::Graphics& g, const juce::Drawable* drawable, juce::Rectangle<int> bounds)
{
    if (drawable != nullptr)
        drawable->drawWithin(g, bounds.toFloat(), juce::RectanglePlacement::centred, 1.0f);
}

class PresetMenuLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit PresetMenuLookAndFeel(juce::String lastName) : lastPresetName(std::move(lastName)) {}

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
    {
        g.fillAll(juce::Colour(0xffa5a4a4));
        g.setColour(juce::Colours::black);
        g.drawRect(0, 0, width, height);
    }

    int getPopupMenuBorderSize() override { return 1; }

    void getIdealPopupMenuItemSize(const juce::String& title, bool separator, int,
                                   int& width, int& height) override
    {
        width = 179;
        height = separator ? 1 : (title == "Save as..." || title == "Init preset" ? 25 : 21 + bottomPadding(title));
    }

    void drawPopupMenuItemWithOptions(juce::Graphics& g, const juce::Rectangle<int>& area,
                                      bool highlighted, const juce::PopupMenu::Item& item,
                                      const juce::PopupMenu::Options&) override
    {
        if (item.isSeparator)
        {
            if (divider != nullptr) divider->drawAt(g, -1.0f, 0.0f, 1.0f);
            return;
        }
        const auto row = area.withTrimmedBottom(bottomPadding(item.text));
        if (highlighted)
        {
            g.setColour(juce::Colour(0xffb7b6b6));
            g.fillRect(row);
        }
        g.setColour(highlighted || item.isTicked || item.itemID <= 2
            ? juce::Colours::black : juce::Colour(0xff5e5e5e));
        g.setFont(juce::FontOptions("Inter", "Semi Bold", 11.0f).withPointHeight(11.0f));
        g.drawText(item.text, row.reduced(8, 0), juce::Justification::centredLeft, true);
    }

private:
    int bottomPadding(const juce::String& title) const { return title == lastPresetName ? 3 : 0; }

    const juce::String lastPresetName;
    std::unique_ptr<juce::Drawable> divider = icon("presetDivider_svg");
};
}

GrooveHeader::GrooveHeader()
    : woodpeckerBack(icon("WoodpeckerBackv3_png")), woodpeckerHit(icon("WoodpeckerHitv3_png")),
      ring(icon("recordRing_svg")), dice(icon("headerDice_png")),
      settings(icon("headerSettings_svg"))
{
    record.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(record);
    record.onClick = [this] { if (onRecord) onRecord(); };
    for (auto* button : {&presetName, &previous, &next})
    {
        button->setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(*button);
    }
    setIcon(previous, "presetPrev_svg");
    setIcon(next, "presetNext_svg");
    presetName.onClick = [this] { if (onPresetMenu) onPresetMenu(); };
    previous.onClick = [this] { if (onPresetStep) onPresetStep(-1); };
    next.onClick = [this] { if (onPresetStep) onPresetStep(1); };
    setPresetName({});
    bpm.setRange(GroovePattern::minimumBpm, GroovePattern::maximumBpm, 1);
    bpm.setMouseDragSensitivity(GroovePattern::maximumBpm - GroovePattern::minimumBpm);
    bpm.setTextValueSuffix(" bpm");
    bpm.valueFromTextFunction = [this](const juce::String& text)
    {
        return text.isNotEmpty() && text.length() <= 3 && text.containsOnly("0123456789")
            ? double(text.getIntValue()) : bpm.getValue();
    };
    bpm.onValueChange = [this] { if (onBpmChange) onBpmChange(int(bpm.getValue())); };
    bpmInput.setEditable(true, false, false);
    bpmInput.onDoubleClick = [this] { if (onBpmSync) onBpmSync(); };
    bpmInput.setFont(juce::FontOptions("Inter", "Semi Bold", 14.0f).withPointHeight(14.0f));
    bpmInput.setBorderSize({});
    addAndMakeVisible(bpmInput);
    setBpm(120.0);
}

void GrooveHeader::setPresetName(const juce::String& name)
{
    const auto title = name.isEmpty() ? juce::String("Init preset") : name;
    presetName.setButtonText(title);
    presetName.setTooltip(title);
    repaint(presetName.getBounds());
}

void GrooveHeader::showPresetMenu(const juce::StringArray& names, const juce::String& current,
                                  std::function<void(int)> selected)
{
    auto theme = std::make_shared<PresetMenuLookAndFeel>(names[names.size() - 1]);
    juce::PopupMenu menu;
    menu.setLookAndFeel(theme.get());
    menu.addItem(1, "Save as...");
    menu.addSeparator();
    menu.addItem(2, "Init preset", true, current.isEmpty());
    if (!names.isEmpty()) menu.addSeparator();
    for (int i = 0; i < names.size(); ++i)
        menu.addItem(i + 3, names[i], true, names[i] == current);
    const auto options = juce::PopupMenu::Options().withTargetComponent(presetName)
        .withTargetScreenArea(localAreaToGlobal(presetName.getBounds().withWidth(181)))
        .withParentComponent(getParentComponent()).withMinimumWidth(181).withMaximumNumColumns(1)
        .withPreferredPopupDirection(juce::PopupMenu::Options::PopupDirection::downwards);
    menu.showMenuAsync(options, [theme, callback = std::move(selected)] (int result)
    {
        if (result != 0) callback(result);
    });
}

void GrooveHeader::setBpm(double value)
{
    bpm.setValue(value, juce::dontSendNotification);
    bpmInput.refreshDisplay();
}

void GrooveHeader::update(GrooveView view, double tick, uint32_t clickGeneration)
{
    const bool changed = mode != view;
    mode = view;
    tickPhase = tick;
    const bool recording = mode == GrooveView::recording;
    const auto nowMs = juce::Time::getMillisecondCounterHiRes();
    if (!recording)
        hitUntilMs = 0;
    else if (clickGeneration != lastClickGeneration)
        hitUntilMs = nowMs + 75.0;
    lastClickGeneration = clickGeneration;
    showingHit = nowMs < hitUntilMs;
    bpmInput.setEnabled(!recording);
    const juce::String title = recording ? "STOP" : "REC";
    if (record.getButtonText() != title) record.setButtonText(title);
    if (changed || recording) repaint();
}

void GrooveHeader::resized()
{
    record.setBounds(proportionOfWidth(302.0f / 831), 0, 84, 32);
    constexpr int groupWidth = 106;
    constexpr int recordGap = 18;
    const int groupX = record.getX() - recordGap - groupWidth;
    woodpeckerBounds = {groupX, 0, 42, 42};
    bpmInput.setBounds(groupX + 31, 1, 75, 28);
    const int presetX = proportionOfWidth(489.0f / 831);
    presetName.setBounds(presetX, 1, 147, 28);
    previous.setBounds(presetX + 146, 1, 18, 28);
    next.setBounds(presetX + 163, 1, 18, 28);
}

void GrooveHeader::paint(juce::Graphics& g)
{
    g.setColour(juce::Colours::black);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawText("STREET PERCUSSION", 0, 0, 146, 15, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff8e8b8b));
    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.drawText("by cllb x shroom.noise", 0, 20, 118, 12, juce::Justification::centredLeft);
    const int recordX = record.getX();
    g.setColour(juce::Colours::black);
    g.drawRect(bpmInput.getBounds());
    const juce::Rectangle<int> circle(recordX, 5, 20, 20);
    drawIcon(g, ring.get(), circle);
    g.setColour(recordColour);
    if (mode == GrooveView::recording)
    {
        const float inset = float(1.5 - 1.5 * std::cos(juce::MathConstants<double>::twoPi * tickPhase));
        g.fillEllipse(circle.toFloat().reduced(inset));
    }
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    g.drawText(record.getButtonText(), recordX + 25, 4, 55, 22, juce::Justification::centredLeft);
    g.setColour(juce::Colours::black);
    g.drawRect(presetName.getBounds());
    g.drawText(presetName.getButtonText(), presetName.getBounds().reduced(10, 0),
               juce::Justification::centredLeft, true);
    drawIcon(g, dice.get(), {getWidth() - 62, 3, 27, 26});
    drawIcon(g, settings.get(), {getWidth() - 19, 6, 19, 20});
}

void GrooveHeader::paintOverChildren(juce::Graphics& g)
{
    drawIcon(g, showingHit ? woodpeckerHit.get() : woodpeckerBack.get(), woodpeckerBounds);
}

GroovePreview::GroovePreview(const GroovePattern& pattern,
                             const std::vector<PercussionSampleLibrary::MappedSampleGroup>& groups)
{
    length = pattern.loopLength();
    beatsPerBar = pattern.numerator * 4.0 / pattern.denominator;
    using Lane = std::tuple<int, int, int>;
    std::array<int, 128> downForAccent, slotForPitch;
    downForAccent.fill(-1);
    slotForPitch.fill(-1);
    for (const auto& group : groups)
    {
        slotForPitch[size_t(group.midiNote)] = group.slot;
        if (group.isDirectional())
        {
            slotForPitch[size_t(group.downMidiNote)] = slotForPitch[size_t(group.accentMidiNote)] = group.slot;
            downForAccent[size_t(group.accentMidiNote)] = group.downMidiNote;
        }
    }
    const auto laneFor = [&](const GroovePattern::Note& note) -> Lane
    {
        const auto pitch = size_t(note.pitch);
        const int slot = note.slot >= 0 ? note.slot : slotForPitch[pitch];
        const int down = downForAccent[pitch];
        return {slot, note.channel, -(down >= 0 ? down : note.pitch)};
    };
    std::map<Lane, int> used;
    for (const auto& n : pattern.notes)
        used.emplace(laneFor(n), 0);
    for (auto& entry : used)
        entry.second = lanes++;
    notes.reserve(pattern.notes.size());
    for (const auto& n : pattern.notes)
        notes.push_back({n.start, n.end, used.at(laneFor(n)), n.recorded});
}

void GroovePreview::draw(juce::Graphics& g, juce::Rectangle<float> bounds, bool recording) const
{
    g.setColour(juce::Colour(0xffd9d9d9));
    g.fillRect(bounds);
    const auto inner = bounds.reduced(1.0f);
    const auto bar = float(inner.getWidth() * beatsPerBar / length);
    g.setColour(juce::Colour(0x4da09c9c));
    if (bar >= 1.0f)
        for (float x = inner.getX() + bar; x < inner.getRight(); x += bar * 2)
            g.fillRect(x, inner.getY(), juce::jmin(bar, inner.getRight() - x), inner.getHeight());
    g.setColour(juce::Colour(0xff9c9b9b));
    const float laneHeight = inner.getHeight() / juce::jmax(1, lanes);
    const float h = juce::jlimit(1.0f, 3.0f, laneHeight * 0.8f);
    for (const auto& note : notes)
    {
        g.setColour(recording && note.recorded ? recordColour : juce::Colour(0xff9c9b9b));
        const float x = inner.getX() + float(note.start / length) * inner.getWidth();
        const float w = juce::jmax(1.0f, float((note.end - note.start) / length) * inner.getWidth());
        g.fillRect(juce::Rectangle<float>(x, inner.getY() + laneHeight * (note.lane + 0.5f) - h / 2,
                                          w, h).getIntersection(inner));
    }
    g.setColour(juce::Colour(0xffb8b8b8));
    g.drawRect(bounds, 1.0f);
}

void GroovePanel::CardButton::paintButton(juce::Graphics& g, bool, bool down)
{
    const bool left = getButtonText() == "GROOVES";
    g.setColour(findColour(juce::TextButton::textColourOffId).withMultipliedAlpha(down ? 0.65f : 1.0f));
    g.setFont(juce::FontOptions(left ? 14.0f : 12.0f, juce::Font::bold));
    g.drawText(getButtonText(), getLocalBounds(), left ? juce::Justification::centredLeft
                                                      : juce::Justification::centredRight);
}

GroovePanel::GroovePanel()
    : arrow(icon("barsArrow_svg")), disabledArrow(icon("barsDisabled_svg")), cursor(icon("grooveCursor_svg")),
      setupChevron(icon("setupChevron_svg")), chevron(icon("chevron_svg"))
{
    numerator.setRange(1, 99, 1);
    denominatorPower.setRange(0, 6, 1);
    denominatorPower.textFromValueFunction = [](double value) { return juce::String(1 << int(value)); };
    const auto validNumber = [](const juce::String& text)
    {
        return text.isNotEmpty() && text.length() <= 2 && text.containsOnly("0123456789");
    };
    numerator.valueFromTextFunction = [this, validNumber](const juce::String& text)
    {
        const int value = text.getIntValue();
        return validNumber(text) && value >= 1 && value <= 99 ? double(value) : numerator.getValue();
    };
    denominatorPower.valueFromTextFunction = [this, validNumber](const juce::String& text)
    {
        const int value = text.getIntValue();
        return validNumber(text) && value > 0 && value <= 64 && juce::isPowerOfTwo(value)
            ? double(juce::findHighestSetBit(value)) : denominatorPower.getValue();
    };
    for (auto* field : {&topNumber, &bottomNumber})
    {
        addChildComponent(*field);
        field->setFont(juce::FontOptions(11.0f, juce::Font::bold));
        field->setBorderSize({});
    }
    const auto changeTiming = [this]
    {
        if (showTiming && mode == GrooveView::normal && onTiming)
            onTiming(barCount, int(numerator.getValue()), 1 << int(denominatorPower.getValue()));
    };
    numerator.onValueChange = denominatorPower.onValueChange = changeTiming;
    bars.setColour(juce::DrawableButton::backgroundColourId, juce::Colours::transparentBlack);
    addChildComponent(bars);
    bars.onClick = [this, changeTiming]
    {
        juce::PopupMenu menu;
        for (const int count : {2, 4, 8})
            menu.addItem(count, juce::String(count) + " BARS", true, count == barCount);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&bars),
            [safe = juce::Component::SafePointer<GroovePanel>(this), changeTiming](int choice)
            {
                if (safe && choice && choice != safe->barCount && safe->showTiming && safe->mode == GrooveView::normal)
                {
                    safe->barCount = choice;
                    changeTiming();
                }
            });
    };
    revert.onClick = [this] { if (onRevert) onRevert(); };
    for (auto* button : { &browse, &create, &revert })
    {
        button->setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        button->setColour(juce::TextButton::textColourOffId,
                          button == &browse ? juce::Colours::black : juce::Colour(0xff737171));
        addAndMakeVisible(*button);
    }
    addAndMakeVisible(name);
    name.onTextChange = [this] { if (onRename) onRename(name.getText()); };
    addChildComponent(pause);
    pause.setTooltip("Pause groove");
    pause.onClick = [this] { if (onPlay) onPlay(); };
    name.setColour(juce::Label::textColourId, juce::Colours::black);
    setIcon(play, "groovePlay_svg");
    setIcon(save, "grooveSave_svg");
    setIcon(drag, "dragMidi_svg");
    addAndMakeVisible(play);
    addAndMakeVisible(drag);
    addChildComponent(save);
    browse.onClick = [this] { if (onBrowse) onBrowse(); };
    create.onClick = [this] { if (onNew) onNew(); };
    save.onClick = [this] { if (onSave) onSave(); };
    play.onClick = [this] { if (onPlay) onPlay(); };
    drag.drag = [this] { if (onDrag) onDrag(drag); };
    display({}, {}, (4 << 8) | 4);
}

void GroovePanel::DragButton::mouseDown(const juce::MouseEvent& e)
{
    started = false;
    DrawableButton::mouseDown(e);
}

void GroovePanel::DragButton::mouseDrag(const juce::MouseEvent& e)
{
    DrawableButton::mouseDrag(e);
    if (!started && e.getDistanceFromDragStart() >= 4 && drag)
    {
        started = true;
        drag();
    }
}

void GroovePanel::display(const GroovePattern& pattern,
                          const std::vector<PercussionSampleLibrary::MappedSampleGroup>& groups,
                          int projectMeter)
{
    name.setEditable(pattern.name.isNotEmpty(), false);
    if (name.getText() != pattern.name) name.setText(pattern.name, juce::dontSendNotification);
    const auto empty = GroovePattern::emptyForMeter(projectMeter);
    const auto& displayed = pattern.isUnselected() ? empty : pattern;
    preview = GroovePreview(displayed, groups);
    const bool layoutChanged = showTiming != pattern.canConfigureTiming();
    showTiming = pattern.canConfigureTiming();
    dirty = pattern.dirty;
    barCount = displayed.bars > 0 ? displayed.bars : juce::roundToInt(preview.length / preview.beatsPerBar);
    numerator.setValue(displayed.numerator, juce::dontSendNotification);
    denominatorPower.setValue(juce::findHighestSetBit(displayed.denominator), juce::dontSendNotification);
    topNumber.refreshDisplay();
    bottomNumber.refreshDisplay();
    updateControls();
    if (layoutChanged) resized();
    repaint();
}

void GroovePanel::setPlaying(bool active)
{
    playing = active;
    updateControls();
}

void GroovePanel::setMode(GrooveView view)
{
    if (mode == view) return;
    mode = view;
    updateControls();
    resized();
    repaint();
}

void GroovePanel::setPosition(double fraction)
{
    if (position == fraction) return;
    position = fraction;
    repaint(previewArea);
}

void GroovePanel::updateControls()
{
    const bool running = mode == GrooveView::recording;
    play.setVisible(!showTiming && !playing);
    pause.setVisible(!showTiming && playing);
    name.setVisible(!showTiming);
    drag.setVisible(!showTiming);
    save.setVisible(!running && dirty && !preview.notes.empty());
    name.setEnabled(!running);
    drag.setEnabled(!running && !preview.notes.empty());
    play.setEnabled(!running && onPlay && !preview.notes.empty());
    create.setVisible(!running);
    revert.setVisible(running);
    for (juce::Component* field : std::array<juce::Component*, 3>{&bars, &topNumber, &bottomNumber})
    {
        field->setVisible(showTiming);
        field->setEnabled(!running);
    }
}

void GroovePanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop(proportionOfHeight(0.24f));
    browse.setBounds(header.removeFromLeft(juce::jmin(84, header.getWidth() / 2)));
    create.setBounds(header.removeFromRight(juce::jmin(62, header.getWidth())));
    revert.setBounds(create.getBounds());
    card = area;
    area = area.reduced(juce::jmax(3, area.getWidth() / 32), juce::jmax(2, area.getHeight() / 12));
    auto top = area.removeFromTop(area.getHeight() / 2);
    const int iconWidth = juce::jmin(top.getHeight(), area.getWidth() / 7);
    if (showTiming)
    {
        save.setBounds(top.removeFromRight(iconWidth).reduced(4));
        bars.setBounds(top.getX(), top.getCentreY() - 11, 62, 23);
        meterBox = {bars.getRight() + 16, bars.getY(), 41, 22};
        topNumber.setBounds(meterBox.reduced(1).removeFromLeft(16));
        bottomNumber.setBounds(meterBox.reduced(1).removeFromRight(16));
        previewArea = area.reduced(3, area.getHeight() / 7);
        return;
    }
    play.setBounds(top.removeFromLeft(iconWidth).reduced(2));
    pause.setBounds(play.getBounds());
    save.setBounds(top.removeFromRight(iconWidth).reduced(4));
    name.setBounds(top);
    drag.setBounds(area.removeFromLeft(iconWidth).reduced(2));
    previewArea = area.reduced(4, area.getHeight() / 7);
}

void GroovePanel::paint(juce::Graphics& g)
{
    g.setColour(juce::Colours::black);
    g.drawRect(card);
    const auto* browseArrow = showTiming ? setupChevron.get() : chevron.get();
    if (browseArrow)
        browseArrow->drawWithin(g, {float(browse.getRight() - 8), float(browse.getBounds().getCentreY() - 4), 5, 8},
                            juce::RectanglePlacement::centred, 1.0f);
    const bool running = mode == GrooveView::recording;
    if (showTiming)
    {
        g.setColour(running ? juce::Colour(0xff8e8b8b) : juce::Colours::black);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(juce::String(barCount) + (barCount == 1 ? " BAR" : " BARS"),
                   bars.getBounds(), juce::Justification::centredLeft);
        {
            juce::Graphics::ScopedSaveState scoped(g);
            const juce::Rectangle<int> bounds(bars.getX() + 43, bars.getBounds().getCentreY() - 2, 7, 5);
            const auto centre = bounds.toFloat().getCentre();
            g.addTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::pi, centre.x, centre.y));
            drawIcon(g, running ? disabledArrow.get() : arrow.get(), bounds);
        }
        g.drawRect(meterBox.toFloat(), 0.7f);
        g.drawText("/", meterBox, juce::Justification::centred);
    }
    preview.draw(g, previewArea.toFloat(), running);
    if (!running && playing) drawPlaybackPosition(g, previewArea.toFloat(), position);
    if (running && position >= 0 && cursor)
    {
        juce::Graphics::ScopedSaveState scoped(g);
        g.addTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::halfPi)
            .translated(float(previewArea.getX() + position * previewArea.getWidth()), float(previewArea.getY() + 1)));
        cursor->drawWithin(g, {0, 0, float(previewArea.getHeight() - 2), 1}, juce::RectanglePlacement::stretchToFit, 1);
    }
}

GrooveBrowser::GrooveBrowser()
    : close(getLookAndFeel().createDocumentWindowButton(juce::DocumentWindow::closeButton)),
      searchIcon(icon("search_svg")), playIcon(icon("groovePlay_svg"))
{
    addAndMakeVisible(*close);
    close->setName("Close grooves");
    close->onClick = [this] { if (onClose) onClose(); };
    search.setName("Search grooves");
    search.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    search.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    search.setColour(juce::TextEditor::textColourId, juce::Colours::black);
    search.onTextChange = [this] { filterRows(); };
    addAndMakeVisible(search);
    setIcon(filter, "filter_svg");
    filter.onClick = [this]
    {
        filtersOpen = !filtersOpen;
        resized();
        repaint();
    };
    bpm.setRange(4, 1000, 1);
    bpm.setMinAndMaxValues(4, 1000, juce::dontSendNotification);
    beat.setRange(0, 1, 1);
    bpm.onValueChange = beat.onValueChange = [this] { filterRows(); };
    for (auto* label : { &bpmLabel, &beatLabel })
    {
        label->setColour(juce::Label::textColourId, juce::Colours::black);
        addChildComponent(*label);
    }
    for (auto* slider : { &bpm, &beat })
    {
        slider->setColour(juce::Slider::thumbColourId, juce::Colours::black);
        slider->setColour(juce::Slider::trackColourId, juce::Colours::black);
        slider->setColour(juce::Slider::backgroundColourId, juce::Colour(0xff8e8b8b));
        addChildComponent(*slider);
    }
    addAndMakeVisible(filter);
    list.setModel(this);
    list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(list);
}

void GrooveBrowser::setRows(std::vector<Row> entries, juce::String active)
{
    const auto previous = meters[int(beat.getValue())];
    rows = std::move(entries);
    meters.clear();
    for (const auto& row : rows) meters.addIfNotAlreadyThere(row.meter);
    meters.sortNatural();
    meters.insert(0, "Any");
    beat.setRange(0, juce::jmax(1, meters.size() - 1), 1);
    beat.setValue(juce::jmax(0, meters.indexOf(previous)), juce::dontSendNotification);
    beat.setEnabled(meters.size() > 1);
    const double oldMax = bpm.getMaximum(), oldMin = bpm.getMinimum();
    double minimum = 60, maximum = 180;
    for (const auto& row : rows)
    {
        minimum = juce::jmin(minimum, std::floor(row.bpm));
        maximum = juce::jmax(maximum, std::ceil(row.bpm));
    }
    const auto low = bpm.getMinValue() == oldMin ? minimum : bpm.getMinValue();
    const auto high = bpm.getMaxValue() == oldMax ? maximum : bpm.getMaxValue();
    bpm.setRange(minimum, maximum, 1);
    bpm.setMinAndMaxValues(low, high, juce::dontSendNotification);
    activeId = std::move(active);
    filterRows();
}

void GrooveBrowser::filterRows()
{
    const auto query = search.getText().trim();
    const auto meter = meters[int(beat.getValue())];
    bpmLabel.setText("BPM   " + juce::String(int(bpm.getMinValue())) + " – " + juce::String(int(bpm.getMaxValue())),
                     juce::dontSendNotification);
    beatLabel.setText("BEAT   " + meter, juce::dontSendNotification);
    visible.clear();
    for (size_t i = 0; i < rows.size(); ++i)
        if ((query.isEmpty() || rows[i].name.containsIgnoreCase(query))
            && juce::roundToInt(rows[i].bpm) >= bpm.getMinValue() && juce::roundToInt(rows[i].bpm) <= bpm.getMaxValue()
            && (beat.getValue() == 0 || rows[i].meter == meter))
            visible.push_back(i);
    list.deselectAllRows();
    list.updateContent();
    list.repaint();
}

void GrooveBrowser::setPosition(double fraction)
{
    if (position == fraction) return;
    position = fraction;
    list.repaint();
}

int GrooveBrowser::getNumRows() { return static_cast<int>(visible.size()); }

void GrooveBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
    const auto& item = rows[visible[size_t(row)]];
    auto area = juce::Rectangle<int>(width, height);
    const auto active = item.id == activeId || selected;
    g.setColour(active ? juce::Colours::black : juce::Colour(0xff868484));
    auto playArea = area.removeFromLeft(height);
    if (playingId.isNotEmpty() && playingId == item.id)
        g.drawText(juce::String::fromUTF8("Ⅱ"), playArea, juce::Justification::centred);
    else if (playIcon)
        playIcon->drawWithin(g, playArea.withSizeKeepingCentre(16, 16).toFloat(),
                             juce::RectanglePlacement::centred, active ? 1.0f : 0.4f);
    g.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold)));
    const auto previewBounds = area.removeFromRight(area.getWidth() * 44 / 100);
    auto tempo = area.removeFromRight(area.getWidth() / 3);
    g.drawFittedText(item.name, area.reduced(2, 0), juce::Justification::centredLeft, 1);
    if (item.bpm > 0.0)
        g.drawText(juce::String(juce::roundToInt(item.bpm)) + "bpm", tempo, juce::Justification::centredLeft);
    const auto bounds = previewBounds.reduced(4, height / 4).toFloat();
    item.preview.draw(g, bounds);
    if (playingId.isNotEmpty() && item.id == playingId)
        drawPlaybackPosition(g, bounds, position);
}

void GrooveBrowser::listBoxItemClicked(int row, const juce::MouseEvent& event)
{
    if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
    if (std::abs(event.x - list.getRowHeight() / 2) <= 12
        && std::abs(event.y - list.getRowHeight() / 2) <= 12)
    {
        if (onPlay) onPlay(rows[visible[size_t(row)]].id);
    }
    else
        returnKeyPressed(row);
}

void GrooveBrowser::returnKeyPressed(int row)
{
    if (onSelect && juce::isPositiveAndBelow(row, getNumRows()))
        onSelect(rows[visible[size_t(row)]].id);
}

void GrooveBrowser::resized()
{
    auto area = getLocalBounds().reduced(juce::jmax(4, getWidth() / 40));
    auto header = area.removeFromTop(juce::jlimit(24, 36, proportionOfHeight(0.075f)));
    close->setBounds(header.removeFromRight(header.getHeight()));
    searchBounds = header.removeFromLeft(header.getWidth() * 6 / 10);
    search.setBounds(searchBounds.withTrimmedRight(22).reduced(1));
    header.removeFromLeft(8);
    filter.setBounds(header.removeFromLeft(header.getHeight() + 8));
    bpm.setVisible(filtersOpen);
    beat.setVisible(filtersOpen);
    bpmLabel.setVisible(filtersOpen);
    beatLabel.setVisible(filtersOpen);
    filterBounds = {};
    if (filtersOpen)
    {
        area.removeFromTop(4);
        filterBounds = area.removeFromTop(64);
        auto controls = filterBounds.reduced(4, 2);
        const auto row = [&controls](juce::Label& label, juce::Slider& slider)
        {
            auto bounds = controls.removeFromTop(30);
            label.setBounds(bounds.removeFromLeft(bounds.getWidth() * 2 / 5));
            slider.setBounds(bounds);
        };
        row(bpmLabel, bpm);
        row(beatLabel, beat);
    }
    area.removeFromTop(6);
    list.setBounds(area);
    list.setRowHeight(juce::jlimit(28, 52, area.getHeight() / 7));
}

void GrooveBrowser::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xffd9d9d9));
    g.setColour(juce::Colours::black);
    if (!filterBounds.isEmpty())
    {
        g.setColour(juce::Colour(0xffa5a5a4));
        g.fillRect(filterBounds);
        g.setColour(juce::Colours::black);
        g.drawRect(filterBounds);
    }
    g.drawRect(searchBounds);
    g.drawRect(filter.getBounds());
    if (searchIcon)
        searchIcon->drawWithin(g, searchBounds.withTrimmedLeft(searchBounds.getWidth() - 20)
                               .withSizeKeepingCentre(10, 10).toFloat(), juce::RectanglePlacement::centred, 1.0f);
}
