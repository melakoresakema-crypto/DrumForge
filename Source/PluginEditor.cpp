#include "PluginEditor.h"

namespace colours
{
    const juce::Colour shell { 0xff232a33 }, well { 0xff1a2028 }, head { 0xffe9e5da },
                       bronze { 0xffd0a85c }, steel { 0xff8696a7 }, lug { 0xff3a4553 };
}

ForgeLook::ForgeLook()
{
    using namespace colours;
    setColour (juce::Slider::textBoxTextColourId, steel);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, head);
    setColour (juce::ComboBox::backgroundColourId, well);
    setColour (juce::ComboBox::textColourId, head);
    setColour (juce::ComboBox::outlineColourId, lug);
    setColour (juce::PopupMenu::backgroundColourId, well);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lug);
    setColour (juce::TextButton::buttonColourId, lug);
    setColour (juce::TextButton::textColourOffId, head);
    setColour (juce::ToggleButton::textColourId, head);
    setColour (juce::ToggleButton::tickColourId, bronze);
}

// Each knob is drawn as a drum seen from above: hoop, six lugs, head
void ForgeLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, juce::Slider&)
{
    using namespace colours;
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    auto arc = [&] (float to, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, r, r, 0, startAngle, to, true);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (3.0f));
    };
    arc (endAngle, lug);
    arc (angle, bronze);

    const float hoop = r - 6;
    g.setColour (steel);
    for (int i = 0; i < 6; ++i)
    {
        const auto p = c.getPointOnCircumference (hoop, (float) i * juce::MathConstants<float>::pi / 3);
        g.fillEllipse (p.x - 2.5f, p.y - 2.5f, 5, 5);
    }
    g.setColour (head);
    g.fillEllipse (juce::Rectangle<float> (2 * hoop - 6, 2 * hoop - 6).withCentre (c));
    g.setColour (shell);
    g.drawLine ({ c.getPointOnCircumference (3, angle), c.getPointOnCircumference (hoop - 5, angle) }, 2.5f);
}

DrumForgeEditor::DrumForgeEditor (DrumForgeProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&look);

    for (int i = 0; i < df::kNumStyles; ++i) style.addItem (df::kStyles[i].name, i + 1);
    style.setSelectedId (p.getSettings().style + 1, juce::dontSendNotification);
    style.onChange = [this] { processor.applyStyle (style.getSelectedId() - 1); };
    addAndMakeVisible (style);

    learn.onClick = [this] { processor.learnRequest = processor.engine.mode == df::Engine::idle ? 1 : 3; };
    reference.onClick = [this]
    {
        if (processor.engine.mode != df::Engine::idle)        processor.learnRequest = 3;
        else if (processor.getProfile().reference.valid)      processor.clearReference();
        else                                                  processor.learnRequest = 2;
    };
    addAndMakeVisible (learn);
    addAndMakeVisible (reference);
    learn.setColour (juce::TextButton::buttonColourId, colours::bronze);
    learn.setColour (juce::TextButton::textColourOffId, colours::well);

    const char* ids[]   = { "match", "low", "high", "punch", "glue", "smash", "grit", "clip", "room", "width", "output" };
    const char* names[] = { "Tone match", "Low", "High", "Punch", "Glue", "Smash", "Grit", "Clip", "Room", "Width", "Output" };
    for (int i = 0; i < kKnobs; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        addAndMakeVisible (k);
        k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, ids[i], k));
        k.setTextValueSuffix (juce::String (" ") + p.apvts.getParameter (ids[i])->getLabel());
        labels[(size_t) i].setText (names[i], juce::dontSendNotification);
        labels[(size_t) i].setJustificationType (juce::Justification::centred);
        addAndMakeVisible (labels[(size_t) i]);
    }
    addAndMakeVisible (compare);
    compareAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "compare", compare);

    setSize (900, 540);
    timerCallback();
    startTimerHz (20);
}

DrumForgeEditor::~DrumForgeEditor() { setLookAndFeel (nullptr); }

void DrumForgeEditor::timerCallback()
{
    const int mode = processor.engine.mode;
    const auto percent = juce::String (juce::roundToInt (processor.engine.progress * 100)) + "%";
    const bool hasRef = processor.getProfile().reference.valid;
    learn.setButtonText (mode == df::Engine::learnDrums ? "Listening " + percent : juce::String ("Learn my drums"));
    reference.setButtonText (mode == df::Engine::learnReference ? "Listening " + percent
                             : juce::String (hasRef ? "Forget reference" : "Learn a reference"));
    learn.setEnabled (mode != df::Engine::learnReference);
    reference.setEnabled (mode != df::Engine::learnDrums);
    style.setSelectedId (processor.getSettings().style + 1, juce::dontSendNotification);
    repaint();
}

void DrumForgeEditor::drawCurve (juce::Graphics& g, juce::Rectangle<float> area)
{
    using namespace colours;
    g.setColour (well);
    g.fillRoundedRectangle (area, 6);
    auto plot = area.reduced (10, 16);

    auto xFor = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 25.0) / std::log (800.0)); };
    auto yFor = [&] (double db) { return plot.getCentreY() - (float) juce::jlimit (-12.0, 12.0, db) / 12.0f * plot.getHeight() / 2; };

    g.setFont (12.0f);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour (lug.withAlpha (0.6f));
        g.drawVerticalLine ((int) xFor (f), plot.getY(), plot.getBottom());
        g.setColour (steel);
        g.drawText (f < 1000 ? juce::String ((int) f) : juce::String ((int) f / 1000) + "k",
                    (int) xFor (f) + 3, (int) plot.getBottom() - 12, 36, 14, juce::Justification::left);
    }
    for (int db : { -9, -6, -3, 0, 3, 6, 9 })
    {
        g.setColour (lug.withAlpha (db == 0 ? 1.0f : 0.4f));
        g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
        g.setColour (steel);
        g.drawText (juce::String (db > 0 ? "+" : "") + juce::String (db), (int) plot.getX(), (int) yFor (db) - 13, 30, 12, juce::Justification::left);
    }

    const auto profile = processor.getProfile();
    const double sr = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
    const auto design = df::designEq (profile.drums, profile.reference, processor.getSettings(), sr);

    juce::Path line;
    for (int i = 0; i <= 300; ++i)
    {
        const double f = 25.0 * std::pow (800.0, i / 300.0);
        const juce::Point<float> point (xFor (f), yFor (design.magnitudeDb (juce::jmin (f, sr * 0.49), sr)));
        if (i == 0) line.startNewSubPath (point); else line.lineTo (point);
    }
    juce::Path fill (line);
    fill.lineTo (plot.getRight(), yFor (0));
    fill.lineTo (plot.getX(), yFor (0));
    fill.closeSubPath();
    g.setColour (bronze.withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (bronze);
    g.strokePath (line, juce::PathStrokeType (2.5f));
}

juce::StringArray DrumForgeEditor::describe (const Profile& p, const df::EqDesign& d) const
{
    if (! p.drums.valid)
        return { "Loop the loudest part of your song,", "solo the drum bus, then press", "Learn my drums and hit play.",
                 "", "It listens for 10 seconds.", "Press again to stop early." };

    juce::StringArray lines;
    const float gain = juce::jlimit (-24.0f, 24.0f, -6.0f - p.drums.peakDb);
    lines.add ("Input " + juce::String (gain >= 0 ? "raised " : "lowered ") + juce::String (std::abs (gain), 1) + " dB");

    std::array<int, df::kBands> order { 0, 1, 2, 3, 4, 5, 6, 7 };
    std::sort (order.begin(), order.end(), [&d] (int a, int b) { return std::abs (d.moves[(size_t) a]) > std::abs (d.moves[(size_t) b]); });
    const char* what[] = { "sub", "kick weight", "body", "boxiness", "mids", "attack", "cymbals", "air" };
    for (int i = 0; i < 4; ++i)
    {
        const int b = order[(size_t) i];
        const float db = d.moves[(size_t) b];
        if (std::abs (db) >= 0.5f)
            lines.add (juce::String (db > 0 ? "Boosted " : "Cut ") + what[b] + " " + juce::String (std::abs (db), 1) + " dB");
    }
    if (d.ringCutDb >= 0.5f)
        lines.add ("Notched a ring at " + juce::String (juce::roundToInt (p.drums.ringHz)) + " Hz");
    lines.add (p.reference.valid ? "Matching your reference" : "Matching the style target");
    return lines;
}

void DrumForgeEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    g.fillAll (shell);
    g.setColour (head);
    g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
    g.drawText ("DrumForge", 20, 12, 220, 34, juce::Justification::left);

    drawCurve (g, { 20, 60, 610, 270 });

    const auto profile = processor.getProfile();
    const double sr = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
    const auto design = df::designEq (profile.drums, profile.reference, processor.getSettings(), sr);
    g.setColour (head);
    g.setFont (14.0f);
    int y = 150;
    for (auto& text : describe (profile, design))
    {
        g.drawText (text, 646, y, 240, 18, juce::Justification::left);
        y += 20;
    }

    auto meter = [&g] (const char* name, float db, int top)
    {
        g.setColour (steel);
        g.setFont (13.0f);
        g.drawText (name, 20, top, 100, 14, juce::Justification::left);
        g.setColour (well);
        g.fillRect (120, top + 3, 440, 8);
        g.setColour (bronze);
        g.fillRect (120.0f, top + 3.0f, 440.0f * juce::jlimit (0.0f, 1.0f, db / 12.0f), 8.0f);
        g.setColour (steel);
        g.drawText (juce::String (db, 1) + " dB", 570, top, 60, 14, juce::Justification::right);
    };
    meter ("Compression", processor.engine.compMeter, 340);
    meter ("Clipping", processor.engine.clipMeter, 358);
}

void DrumForgeEditor::resized()
{
    style.setBounds (646, 16, 234, 28);
    learn.setBounds (646, 60, 234, 44);
    reference.setBounds (646, 112, 234, 28);
    for (int i = 0; i < kKnobs; ++i)
    {
        const int x = 10 + i * 80;
        labels[(size_t) i].setBounds (x, 390, 80, 20);
        knobs[(size_t) i].setBounds (x, 410, 80, 90);
    }
    compare.setBounds (20, 506, 340, 24);
}
