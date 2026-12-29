#include "PluginProcessor.h"
#include "PluginEditor.h"

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

static std::unique_ptr<juce::AudioParameterFloat> makeParam (const juce::String& id, const juce::String& name,
                                                             juce::NormalisableRange<float> range, float def,
                                                             const juce::String& suffix, int decimals)
{
    auto attrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [suffix, decimals] (float v, int) { return juce::String (v, decimals) + suffix; });
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def, attrs);
}

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

Layout AshgraveMixProcessor::createLayout()
{
    Layout l;
    l.add (makeParam ("match", "Match", { 0.0f, 100.0f }, 70.0f, "%", 0));
    const char* bandNames[] = { "Sub", "Low", "Low Mid", "Mid", "Presence", "Air" };
    for (int b = 0; b < ashgrave::kBands; ++b)
        l.add (makeParam ("trim" + juce::String (b), juce::String (bandNames[b]) + " Trim", { -12.0f, 12.0f }, 0.0f, " dB", 1));
    l.add (makeParam ("thr", "Threshold", { -40.0f, 0.0f }, -16.0f, " dB", 1));
    l.add (makeParam ("ratio", "Ratio", skewed (1.0f, 10.0f, 3.0f), 2.5f, " : 1", 1));
    l.add (makeParam ("attack", "Attack", skewed (0.5f, 100.0f, 15.0f), 15.0f, " ms", 1));
    l.add (makeParam ("release", "Release", skewed (20.0f, 1000.0f, 200.0f), 150.0f, " ms", 0));
    l.add (makeParam ("drive", "Drive", { 0.0f, 100.0f }, 20.0f, "%", 0));
    l.add (makeParam ("satmix", "Saturation Mix", { 0.0f, 100.0f }, 30.0f, "%", 0));
    l.add (makeParam ("width", "Stereo Width", { 0.0f, 200.0f }, 100.0f, "%", 0));
    l.add (makeParam ("ceiling", "Ceiling", { -6.0f, 0.0f }, -1.0f, " dB", 1));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

AshgraveMixProcessor::AshgraveMixProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AshgraveMix", createLayout())
{
    match = apvts.getRawParameterValue ("match");
    for (int b = 0; b < ashgrave::kBands; ++b)
        trim[(size_t) b] = apvts.getRawParameterValue ("trim" + juce::String (b));
    thr = apvts.getRawParameterValue ("thr");         ratio = apvts.getRawParameterValue ("ratio");
    attack = apvts.getRawParameterValue ("attack");   release = apvts.getRawParameterValue ("release");
    drive = apvts.getRawParameterValue ("drive");     satMix = apvts.getRawParameterValue ("satmix");
    width = apvts.getRawParameterValue ("width");     ceiling = apvts.getRawParameterValue ("ceiling");
    bypass = apvts.getRawParameterValue ("bypass");
    bypassParam = apvts.getParameter ("bypass");
    applyFactoryPreset (0);
}

bool AshgraveMixProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void AshgraveMixProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2)
        return;

    ashgrave::Settings s;
    s.match = match->load() * 0.01f;
    for (int b = 0; b < ashgrave::kBands; ++b)
        s.trim[(size_t) b] = trim[(size_t) b]->load();
    s.thresholdDb = thr->load();   s.ratio = ratio->load();
    s.attackMs = attack->load();   s.releaseMs = release->load();
    s.drive = drive->load() * 0.01f;
    s.satMix = satMix->load() * 0.01f;
    s.width = width->load() * 0.01f;
    s.ceilingDb = ceiling->load();
    s.bypass = bypass->load() > 0.5f;
    s.learn = learning.load();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples(), s);
}

juce::AudioProcessorEditor* AshgraveMixProcessor::createEditor() { return new AshgraveMixEditor (*this); }

//==============================================================================
void AshgraveMixProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void AshgraveMixProcessor::applyFactoryPreset (int index)
{
    const auto& p = ashgrave::kPresets[(size_t) juce::jlimit (0, (int) ashgrave::kPresets.size() - 1, index)];
    engine.setTarget (p.target);
    for (int b = 0; b < ashgrave::kBands; ++b)
        setParam ("trim" + juce::String (b), 0.0f);
    setParam ("thr", p.thresholdDb);   setParam ("ratio", p.ratio);
    setParam ("attack", p.attackMs);   setParam ("release", p.releaseMs);
    setParam ("drive", p.drive);       setParam ("satmix", p.satMix);
    setParam ("width", p.width);
    presetName = p.name;
    presetGroup = p.group;
}

juce::File AshgraveMixProcessor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("AshgraveMix").getChildFile ("Presets");
}

juce::StringArray AshgraveMixProcessor::userPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : presetFolder().findChildFiles (juce::File::findFiles, false, "*.xml"))
        names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

bool AshgraveMixProcessor::saveUserPreset (const juce::String& name)
{
    const auto legal = juce::File::createLegalFileName (name.trim());
    if (legal.isEmpty() || ! presetFolder().createDirectory())
        return false;
    presetName = legal;
    presetGroup = "USER";
    if (auto xml = createStateXml())
        return xml->writeTo (presetFolder().getChildFile (legal + ".xml"));
    return false;
}

void AshgraveMixProcessor::loadUserPreset (const juce::String& name)
{
    const bool wasBypassed = bypass->load() > 0.5f;
    if (auto xml = juce::parseXML (presetFolder().getChildFile (name + ".xml")))
    {
        applyStateXml (*xml);
        setParam ("bypass", wasBypassed ? 1.0f : 0.0f);
        presetName = name;
        presetGroup = "USER";
    }
}

std::unique_ptr<juce::XmlElement> AshgraveMixProcessor::createStateXml()
{
    auto state = apvts.copyState();
    const auto target = engine.getTarget();
    for (int b = 0; b < ashgrave::kBands; ++b)
        state.setProperty ("target" + juce::String (b), target[(size_t) b], nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetGroup", presetGroup, nullptr);
    return state.createXml();
}

void AshgraveMixProcessor::applyStateXml (const juce::XmlElement& xml)
{
    auto tree = juce::ValueTree::fromXml (xml);
    if (! tree.isValid() || ! tree.hasType (apvts.state.getType()))
        return;
    if (tree.hasProperty ("target0"))
    {
        ashgrave::BandArray target {};
        for (int b = 0; b < ashgrave::kBands; ++b)
            target[(size_t) b] = (float) tree.getProperty ("target" + juce::String (b), 0.0f);
        engine.setTarget (target);
    }
    presetName = tree.getProperty ("presetName", presetName).toString();
    presetGroup = tree.getProperty ("presetGroup", presetGroup).toString();
    apvts.replaceState (tree);
}

void AshgraveMixProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = createStateXml())
        copyXmlToBinary (*xml, dest);
}

void AshgraveMixProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        applyStateXml (*xml);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AshgraveMixProcessor(); }
