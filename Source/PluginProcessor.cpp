#include "PluginProcessor.h"
#include "PluginEditor.h"

DrumForgeProcessor::DrumForgeProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DrumForge", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumForgeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::StringArray names;
    for (auto& s : df::kStyles) names.add (s.name);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "style", 1 }, "Style", names, 0));

    auto add = [&layout] (const char* id, const char* name, float lo, float hi, float def, const char* unit)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), def,
            juce::AudioParameterFloatAttributes().withLabel (unit)));
    };
    const auto& d = df::kStyles[0];
    add ("match", "Tone match", 0, 100, d.match, "%");
    add ("low", "Low", -6, 6, 0, "dB");
    add ("high", "High", -6, 6, 0, "dB");
    add ("punch", "Punch", 0, 100, d.punch, "%");
    add ("glue", "Glue", 0, 100, d.glue, "%");
    add ("smash", "Smash", 0, 100, d.smash, "%");
    add ("grit", "Grit", 0, 100, d.grit, "%");
    add ("clip", "Clip", 0, 100, d.clip, "%");
    add ("room", "Room", 0, 100, d.room, "%");
    add ("width", "Width", 0, 200, d.width, "%");
    add ("output", "Output", -12, 12, 0, "dB");
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "compare", 1 }, "Compare with original", false));
    return layout;
}

df::Settings DrumForgeProcessor::getSettings() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    df::Settings s;
    s.style = (int) v ("style");
    s.match = v ("match"); s.low = v ("low");     s.high = v ("high");
    s.punch = v ("punch"); s.glue = v ("glue");   s.smash = v ("smash");
    s.grit = v ("grit");   s.clip = v ("clip");   s.room = v ("room");
    s.width = v ("width"); s.output = v ("output");
    s.compare = v ("compare") > 0.5f;
    return s;
}

void DrumForgeProcessor::applyStyle (int index)
{
    const auto& s = df::kStyles[juce::jlimit (0, df::kNumStyles - 1, index)];
    auto set = [this] (const char* id, float value)
    {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    };
    set ("style", (float) index);
    set ("match", s.match); set ("punch", s.punch); set ("glue", s.glue);
    set ("smash", s.smash); set ("grit", s.grit);   set ("clip", s.clip);
    set ("room", s.room);   set ("width", s.width); set ("low", 0); set ("high", 0);
}

void DrumForgeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    const juce::SpinLock::ScopedLockType sl (lock);
    engine.drums = shared.drums;
    engine.reference = shared.reference;
    ++engine.version;
    setLatencySamples (engine.latency());
}

bool DrumForgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void DrumForgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (sharedDirty)
    {
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (sl.isLocked())
        {
            engine.drums = shared.drums;
            engine.reference = shared.reference;
            ++engine.version;
            sharedDirty = false;
        }
    }

    const int request = learnRequest.exchange (0);
    if (request == 1) engine.startLearn (df::Engine::learnDrums);
    if (request == 2) engine.startLearn (df::Engine::learnReference);
    if (request == 3) engine.stopLearn();

    engine.process (buffer, getSettings());

    if (engine.profileChanged)
    {
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (sl.isLocked())
        {
            shared = { engine.drums, engine.reference };
            engine.profileChanged = false;
        }
    }
}

Profile DrumForgeProcessor::getProfile() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    return shared;
}

void DrumForgeProcessor::clearReference()
{
    const juce::SpinLock::ScopedLockType sl (lock);
    shared.reference = {};
    sharedDirty = true;
}

static juce::ValueTree toTree (const df::Analysis& a, const juce::Identifier& type)
{
    juce::ValueTree t (type);
    t.setProperty ("valid", a.valid, nullptr);
    t.setProperty ("peak", a.peakDb, nullptr);
    t.setProperty ("rms", a.rmsDb, nullptr);
    t.setProperty ("lowPeak", a.lowPeakDb, nullptr);
    t.setProperty ("harsh", a.harshDb, nullptr);
    t.setProperty ("ringHz", a.ringHz, nullptr);
    t.setProperty ("ringCut", a.ringCutDb, nullptr);
    for (int i = 0; i < df::kBands; ++i)
        t.setProperty ("band" + juce::String (i), a.bands[(size_t) i], nullptr);
    return t;
}

static df::Analysis fromTree (const juce::ValueTree& t)
{
    df::Analysis a;
    if (! t.isValid()) return a;
    a.valid = (bool) t["valid"];
    a.peakDb = t["peak"];       a.rmsDb = t["rms"];
    a.lowPeakDb = t["lowPeak"]; a.harshDb = t["harsh"];
    a.ringHz = t["ringHz"];     a.ringCutDb = t["ringCut"];
    for (int i = 0; i < df::kBands; ++i)
        a.bands[(size_t) i] = t["band" + juce::String (i)];
    return a;
}

void DrumForgeProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto state = apvts.copyState();
    for (auto* name : { "drums", "reference" })
        state.removeChild (state.getChildWithName (name), nullptr);
    const auto profile = getProfile();
    state.appendChild (toTree (profile.drums, "drums"), nullptr);
    state.appendChild (toTree (profile.reference, "reference"), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, data);
}

void DrumForgeProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml (*xml);
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        shared = { fromTree (state.getChildWithName ("drums")), fromTree (state.getChildWithName ("reference")) };
        sharedDirty = true;
    }
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* DrumForgeProcessor::createEditor() { return new DrumForgeEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrumForgeProcessor(); }
