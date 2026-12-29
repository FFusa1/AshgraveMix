#include "PluginEditor.h"

namespace col
{
const juce::Colour bg { 0xff0d0e10 }, panel { 0xff15171a }, line { 0xff2a2d32 }, cell { 0xff1d2024 },
                   text { 0xffeceef1 }, dim { 0xff9aa0a8 }, mid { 0xffb9bec6 }, ember { 0xffff5a36 },
                   grid { 0xff22252a }, grey { 0xff8a9099 };
}

static juce::Font font (float size, bool bold = false, float spacing = 0.0f)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (spacing);
}

//==============================================================================
KnobSlider::KnobSlider (const juce::String& labelText) : label (labelText)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
}

void KnobSlider::paint (juce::Graphics& g)
{
    const auto w = (float) getWidth();
    const juce::Rectangle<float> knob ((w - 56.0f) * 0.5f, 0.0f, 56.0f, 56.0f);
    g.setColour (juce::Colour (0xff23262b));
    g.fillEllipse (knob);
    g.setColour (juce::Colour (0xff3a3e45));
    g.drawEllipse (knob.reduced (1.0f), 2.0f);

    const auto angle = juce::jmap ((float) valueToProportionOfLength (getValue()), -2.356f, 2.356f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -24.0f, 3.0f, 18.0f, 1.5f);
    g.setColour (col::ember);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (knob.getCentreX(), knob.getCentreY()));

    g.setColour (col::dim);
    g.setFont (font (11.0f, false, 0.08f));
    g.drawText (label, 0, 62, getWidth(), 14, juce::Justification::centred);
    g.setColour (col::text);
    g.setFont (font (13.0f, true));
    g.drawText (getTextFromValue (getValue()), 0, 80, getWidth(), 16, juce::Justification::centred);
}

BandSlider::BandSlider()
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
}

void BandSlider::paint (juce::Graphics& g)
{
    g.setColour (col::cell);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    g.setColour (col::dim);
    g.setFont (font (11.0f, false, 0.08f));
    g.drawText (name, 10, 8, getWidth() - 20, 13, juce::Justification::left);
    g.setColour (col::mid);
    g.setFont (font (12.0f));
    g.drawText (freq, 10, 23, getWidth() - 20, 14, juce::Justification::left);
    const float db = appliedDb ? appliedDb() : 0.0f;
    g.setColour (col::text);
    g.setFont (font (16.0f, true));
    g.drawText ((db >= 0.05f ? "+" : "") + juce::String (db, 1) + " dB", 10, 40, getWidth() - 20, 20, juce::Justification::left);
}

//==============================================================================
AshgraveMixEditor::AshgraveMixEditor (AshgraveMixProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    presetList.setModel (this);
    presetList.setRowHeight (40);
    presetList.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (presetList);
    rebuildRows();

    for (auto* b : { &prevButton, &nextButton, &bypassButton, &saveButton, &learnButton })
    {
        styleButton (*b);
        addAndMakeVisible (*b);
    }
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { askForPresetName(); };
    bypassButton.setClickingTogglesState (true);
    bypassAttachment = std::make_unique<ButtonAttachment> (proc.apvts, "bypass", bypassButton);
    learnButton.setClickingTogglesState (true);
    learnButton.onClick = [this] { proc.learning.store (learnButton.getToggleState()); };

    matchSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    matchSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    matchSlider.setColour (juce::Slider::trackColourId, col::ember);
    matchSlider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff26292e));
    matchSlider.setColour (juce::Slider::thumbColourId, col::text);
    addAndMakeVisible (matchSlider);
    sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.apvts, "match", matchSlider));

    const char* names[] = { "SUB", "LOW", "LOW MID", "MID", "PRESENCE", "AIR" };
    const char* freqs[] = { "60 Hz", "120 Hz", "400 Hz", "1.5 kHz", "4 kHz", "10 kHz" };
    for (int b = 0; b < ashgrave::kBands; ++b)
    {
        auto& band = bands[(size_t) b];
        band.name = names[b];
        band.freq = freqs[b];
        band.appliedDb = [this, b] { return proc.engine.uiApplied[(size_t) b].load(); };
        addAndMakeVisible (band);
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.apvts, "trim" + juce::String (b), band));
    }

    const std::pair<KnobSlider*, const char*> knobs[] = {
        { &thr, "thr" }, { &ratio, "ratio" }, { &attack, "attack" }, { &release, "release" },
        { &drive, "drive" }, { &satMix, "satmix" }, { &width, "width" }, { &ceiling, "ceiling" } };
    for (const auto& k : knobs)
    {
        addAndMakeVisible (*k.first);
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.apvts, k.second, *k.first));
    }

    seenLearnCount = proc.engine.learnCount.load();
    setSize (1120, 720);
    startTimerHz (20);
}

AshgraveMixEditor::~AshgraveMixEditor()
{
    stopTimer();
    proc.learning.store (false);
    presetList.setModel (nullptr);
}

void AshgraveMixEditor::styleButton (juce::TextButton& b)
{
    b.setColour (juce::TextButton::buttonColourId, col::cell);
    b.setColour (juce::TextButton::buttonOnColourId, col::ember);
    b.setColour (juce::TextButton::textColourOffId, col::text);
    b.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
}

void AshgraveMixEditor::resized()
{
    prevButton.setBounds (278, 10, 44, 44);
    nextButton.setBounds (658, 10, 44, 44);
    matchSlider.setBounds (822, 20, 146, 24);
    bypassButton.setBounds (1022, 10, 82, 44);

    presetList.setBounds (24, 88, 216, 548);
    saveButton.setBounds (28, 648, 208, 44);
    learnButton.setBounds (350, 88, 170, 28);

    for (int b = 0; b < ashgrave::kBands; ++b)
        bands[(size_t) b].setBounds (280 + b * 136, 336, 128, 68);

    int x = 274;
    for (auto* k : { &thr, &ratio, &attack, &release }) { k->setBounds (x, 484, 84, 100); x += 84; }
    drive.setBounds (647, 484, 84, 100);
    satMix.setBounds (731, 484, 84, 100);
    width.setBounds (858, 484, 84, 100);
    ceiling.setBounds (995, 596, 84, 100);
}

//==============================================================================
void AshgraveMixEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);

    // header
    g.setColour (col::panel);
    g.fillRect (0, 0, getWidth(), 64);
    g.setColour (col::line);
    g.fillRect (0, 63, getWidth(), 1);
    const auto titleFont = font (26.0f, true, 0.12f);
    g.setFont (titleFont);
    g.setColour (col::text);
    g.drawText ("ASHGRAVE", 20, 0, 200, 64, juce::Justification::centredLeft);
    const int ashWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (titleFont, "ASHGRAVE"));
    g.setColour (col::ember);
    g.drawText ("MIX", 20 + ashWidth, 0, 100, 64, juce::Justification::centredLeft);

    g.setColour (col::bg);
    g.fillRoundedRectangle (330.0f, 10.0f, 320.0f, 44.0f, 6.0f);
    g.setColour (juce::Colour (0xff33373d));
    g.drawRoundedRectangle (330.5f, 10.5f, 319.0f, 43.0f, 6.0f, 1.0f);
    g.setColour (col::dim);
    g.setFont (font (11.0f, false, 0.12f));
    g.drawText (proc.presetGroup, 346, 15, 290, 14, juce::Justification::left);
    g.setColour (col::text);
    g.setFont (font (17.0f, true, 0.04f));
    g.drawText (proc.presetName, 346, 29, 290, 20, juce::Justification::left);

    g.setColour (col::dim);
    g.setFont (font (11.0f, false, 0.12f));
    g.drawText ("MATCH", 760, 0, 60, 64, juce::Justification::centredLeft);
    g.setColour (col::text);
    g.setFont (font (13.0f, true));
    g.drawText (matchSlider.getTextFromValue (matchSlider.getValue()), 972, 0, 46, 64, juce::Justification::centredLeft);

    // panels
    const juce::Rectangle<float> panels[] = { { 16, 80, 232, 624 }, { 264, 80, 840, 340 }, { 264, 436, 356, 268 },
                                              { 632, 436, 198, 268 }, { 842, 436, 116, 268 }, { 970, 436, 134, 268 } };
    for (const auto& r : panels)
    {
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    }

    // section titles
    g.setFont (font (15.0f, true, 0.14f));
    g.setColour (col::text);
    g.drawText ("TONE", 280, 90, 60, 24, juce::Justification::centredLeft);
    const std::pair<const char*, int> titles[] = { { "COMPRESSOR", 280 }, { "SATURATION", 648 }, { "WIDTH", 858 } };
    for (const auto& t : titles)
    {
        g.setColour (col::ember);
        g.fillEllipse ((float) t.second, 458.0f, 8.0f, 8.0f);
        g.setColour (col::text);
        g.drawText (t.first, t.second + 16, 450, 160, 24, juce::Justification::centredLeft);
    }
    g.drawText ("OUTPUT", 986, 450, 110, 24, juce::Justification::centredLeft);

    // legend
    g.setFont (font (12.0f));
    g.setColour (col::grey);   g.fillRect (890, 101, 14, 3);
    g.setColour (col::ember);  g.fillRect (990, 101, 14, 3);
    g.setColour (col::mid);
    g.drawText ("Your signal", 910, 92, 76, 20, juce::Justification::centredLeft);
    g.drawText ("Preset target", 1010, 92, 84, 20, juce::Justification::centredLeft);

    drawGraph (g, { 280.0f, 126.0f, 808.0f, 200.0f });

    // output meters
    const float peaks[] = { proc.engine.uiPeakL.load(), proc.engine.uiPeakR.load() };
    for (int ch = 0; ch < 2; ++ch)
    {
        const juce::Rectangle<float> slot (1017.0f + (float) ch * 24.0f, 484.0f, 16.0f, 104.0f);
        g.setColour (col::bg);
        g.fillRoundedRectangle (slot, 3.0f);
        const float db = juce::Decibels::gainToDecibels (peaks[ch], -60.0f);
        const float amount = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -0.5f ? col::ember : juce::Colour (0xffc7cbd1));
        g.fillRoundedRectangle (slot.withTop (slot.getBottom() - slot.getHeight() * amount), 3.0f);
    }
}

void AshgraveMixEditor::drawGraph (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (col::bg);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (col::grid);
    for (int i = 1; i < 4; ++i)
        g.fillRect (area.getX(), area.getY() + area.getHeight() * (float) i / 4.0f, area.getWidth(), 1.0f);
    for (int i = 1; i < ashgrave::kBands; ++i)
        g.fillRect (area.getX() + area.getWidth() * (float) i / (float) ashgrave::kBands, area.getY(), 1.0f, area.getHeight());

    auto makePath = [&area] (const std::array<std::atomic<float>, ashgrave::kBands>& values)
    {
        auto yFor = [&area] (float db) { return area.getY() + juce::jlimit (0.03f, 0.97f, (15.0f - db) / 30.0f) * area.getHeight(); };
        const float step = area.getWidth() / (float) ashgrave::kBands;
        juce::Path path;
        float px = area.getX(), py = yFor (values[0].load());
        path.startNewSubPath (px, py);
        for (int b = 0; b <= ashgrave::kBands; ++b)
        {
            const bool last = b == ashgrave::kBands;
            const float x = last ? area.getRight() : area.getX() + step * ((float) b + 0.5f);
            const float y = yFor (values[(size_t) (last ? b - 1 : b)].load());
            const float dx = (x - px) * 0.5f;
            path.cubicTo (px + dx, py, x - dx, y, x, y);
            px = x; py = y;
        }
        return path;
    };

    const auto measured = makePath (proc.engine.uiMeasured);
    auto filled = measured;
    filled.lineTo (area.getRight(), area.getBottom());
    filled.lineTo (area.getX(), area.getBottom());
    filled.closeSubPath();
    g.setColour (col::grey.withAlpha (0.14f));
    g.fillPath (filled);
    g.setColour (col::grey);
    g.strokePath (measured, juce::PathStrokeType (2.0f));
    g.setColour (col::ember);
    g.strokePath (makePath (proc.engine.uiTarget), juce::PathStrokeType (2.5f));
}

//==============================================================================
void AshgraveMixEditor::timerCallback()
{
    const int learned = proc.engine.learnCount.load();
    if (learned != seenLearnCount)
    {
        seenLearnCount = learned;
        proc.presetName = "Learned from song";
        proc.presetGroup = "USER (NOT SAVED)";
        presetList.repaint();
    }
    learnButton.setButtonText (learnButton.getToggleState() ? "LEARNING - CLICK TO STOP" : "LEARN FROM SONG");
    repaint();
}

void AshgraveMixEditor::rebuildRows()
{
    rows.clear();
    juce::String group;
    for (int i = 0; i < (int) ashgrave::kPresets.size(); ++i)
    {
        const auto& p = ashgrave::kPresets[(size_t) i];
        if (group != p.group)
        {
            group = p.group;
            rows.push_back ({ true, group, -1 });
        }
        rows.push_back ({ false, p.name, i });
    }
    const auto user = proc.userPresetNames();
    if (! user.isEmpty())
        rows.push_back ({ true, "USER", -1 });
    for (const auto& name : user)
        rows.push_back ({ false, name, -1 });
    presetList.updateContent();
    presetList.repaint();
}

void AshgraveMixEditor::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (row < 0 || row >= (int) rows.size())
        return;
    const auto& r = rows[(size_t) row];
    if (r.header)
    {
        g.setColour (col::dim);
        g.setFont (font (11.0f, false, 0.12f));
        g.drawText (r.text, 8, h - 20, w - 16, 16, juce::Justification::left);
        return;
    }
    const bool current = r.text == proc.presetName;
    if (current)
    {
        const auto box = juce::Rectangle<float> (0.0f, 2.0f, (float) w, (float) h - 4.0f);
        g.setColour (juce::Colour (0xff2a1a16));
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (col::ember);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
    }
    g.setColour (current ? juce::Colours::white : juce::Colour (0xffc9cdd3));
    g.setFont (font (13.0f, current));
    g.drawText (r.text, 12, 0, w - 20, h, juce::Justification::centredLeft);
}

void AshgraveMixEditor::selectRow (int row)
{
    if (row < 0 || row >= (int) rows.size() || rows[(size_t) row].header)
        return;
    const auto& r = rows[(size_t) row];
    if (r.factoryIndex >= 0)
        proc.applyFactoryPreset (r.factoryIndex);
    else
        proc.loadUserPreset (r.text);
    presetList.repaint();
}

void AshgraveMixEditor::listBoxItemClicked (int row, const juce::MouseEvent&) { selectRow (row); }

void AshgraveMixEditor::stepPreset (int delta)
{
    std::vector<int> selectable;
    int current = -1;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (! rows[(size_t) i].header)
        {
            if (rows[(size_t) i].text == proc.presetName)
                current = (int) selectable.size();
            selectable.push_back (i);
        }
    if (selectable.empty())
        return;
    const int count = (int) selectable.size();
    const int next = current < 0 ? 0 : (current + delta + count) % count;
    selectRow (selectable[(size_t) next]);
}

void AshgraveMixEditor::askForPresetName()
{
    auto* window = new juce::AlertWindow ("Save preset", "Name your preset:", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", "My preset");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<AshgraveMixEditor> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
    {
        if (result == 1 && safe != nullptr)
        {
            safe->proc.saveUserPreset (window->getTextEditorContents ("name"));
            safe->rebuildRows();
        }
    }), true);
}
