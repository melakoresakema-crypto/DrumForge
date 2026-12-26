#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

// A deliberately rough synthetic kit: quiet, boxy, with a ringing snare
static juce::AudioBuffer<float> makeLoop (double sr, double seconds)
{
    juce::AudioBuffer<float> out (2, (int) (sr * seconds));
    juce::Random r (1);
    const int beat = (int) (sr * 60.0 / 140.0);
    double kickPhase = 0;
    float lpL = 0, lpR = 0;
    for (int i = 0; i < out.getNumSamples(); ++i)
    {
        const double t = (i % beat) / sr, h = (i % (beat / 2)) / sr;
        const bool snare = (i / beat) % 2 == 1;
        kickPhase = (i % beat) == 0 ? 0 : kickPhase + juce::MathConstants<double>::twoPi * (50 + 90 * std::exp (-t * 30)) / sr;
        const float noise = r.nextFloat() * 2 - 1, noise2 = r.nextFloat() * 2 - 1;
        float x = 0;
        if (! snare) x += (float) (std::sin (kickPhase) * std::exp (-t * 14)) * 0.22f;
        else x += (float) (noise * std::exp (-t * 22) * 0.14
                         + std::sin (juce::MathConstants<double>::twoPi * 195 * t) * std::exp (-t * 18) * 0.1
                         + std::sin (juce::MathConstants<double>::twoPi * 430 * t) * std::exp (-t * 6) * 0.08);
        lpL += 0.4f * (noise - lpL); lpR += 0.4f * (noise2 - lpR);
        const float hat = (float) std::exp (-h * 40) * 0.05f;
        out.setSample (0, i, x + (noise - lpL) * hat);
        out.setSample (1, i, x + (noise2 - lpR) * hat);
    }
    return out;
}

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); failures += ! ok; }

static juce::AudioBuffer<float> run (DrumForgeProcessor& p, const juce::AudioBuffer<float>& in, int block)
{
    juce::AudioBuffer<float> out;
    out.makeCopyOf (in);
    juce::MidiBuffer midi;
    for (int s = 0; s < out.getNumSamples(); s += block)
    {
        juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, s, juce::jmin (block, out.getNumSamples() - s));
        p.processBlock (part, midi);
    }
    return out;
}

static df::Analysis analyse (const juce::AudioBuffer<float>& b, double sr)
{
    df::Learner l;
    l.prepare (sr);
    for (int i = 0; i < b.getNumSamples(); ++i) l.push (b.getSample (0, i), b.getSample (1, i));
    return l.result();
}

static float error (const df::Analysis& a, int style)
{
    float e = 0;
    for (int i = 0; i < df::kBands; ++i) e += std::abs (a.bands[(size_t) i] - df::kNeutral[i] - df::kStyles[style].target[i]);
    return e / df::kBands;
}

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n== %.0f Hz\n", sr);
        DrumForgeProcessor p;
        p.setRateAndBufferSizeDetails (sr, 512);
        p.prepareToPlay (sr, 512);
        const auto loop = makeLoop (sr, 14.0);

        p.learnRequest = 1;
        run (p, loop, 512);
        const auto profile = p.getProfile();
        check (profile.drums.valid && p.engine.mode == df::Engine::idle, "learn completes");
        std::printf ("peak %.1f  ring %.0f Hz (-%.1f)  latency %d\n", profile.drums.peakDb,
                     profile.drums.ringHz, profile.drums.ringCutDb, p.getLatencySamples());

        for (int s = 0; s < df::kNumStyles; ++s)
        {
            p.applyStyle (s);
            const auto out = run (p, loop, 479); // odd block size on purpose
            const auto a = analyse (out, sr);
            const float peak = juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()));
            std::printf ("%-18s peak %6.1f  rms %6.1f  tone error %.1f -> %.1f dB\n", df::kStyles[s].name,
                         peak, a.rmsDb, error (profile.drums, s), error (a, s));
            check (finite (out) && peak < -3.5f && peak > -9.0f && error (a, s) < error (profile.drums, s), "output sane and closer to target");
        }

        // state survives a save/load
        juce::MemoryBlock state;
        p.getStateInformation (state);
        DrumForgeProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getProfile().drums.valid && q.getSettings().style == p.getSettings().style, "state restores");

        // compare mode returns the delayed, level matched original
        p.apvts.getParameter ("compare")->setValueNotifyingHost (1.0f);
        check (finite (run (p, loop, 2048)), "compare and oversized blocks");

        if (sr == 48000.0 && argc > 1)
        {
            p.apvts.getParameter ("compare")->setValueNotifyingHost (0.0f);
            p.applyStyle (0);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            auto image = ed->createComponentSnapshot (ed->getLocalBounds());
            const juce::File file { juce::String (argv[1]) };
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
    std::printf ("\n%d failures\n", failures);
    return failures > 0;
}
