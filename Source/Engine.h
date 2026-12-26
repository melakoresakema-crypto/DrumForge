#pragma once
#include <juce_dsp/juce_dsp.h>

namespace df
{
constexpr int kBands = 8;
constexpr int kSections = kBands + 4; // high-pass, 8 bands, ring notch, low shelf, high shelf
inline constexpr float kEdges[kBands + 1] = { 30, 60, 120, 250, 600, 2000, 5000, 10000, 18000 };
inline constexpr float kFreqs[kBands]     = { 55, 85, 170, 390, 1100, 3200, 7000, 11000 };
// Band balance of a generic modern metal drum bus (dB relative to the average band)
inline constexpr float kNeutral[kBands]   = { 6, 10, 5, 0, -3, -4, -5, -9 };

// These are hand-tuned interpretations of each sound, not measurements of any record.
struct Style
{
    const char* name;
    float target[kBands];                                       // offset from kNeutral
    float match, punch, glue, smash, grit, clip, room, width;   // knob positions
    float tight, harsh, attackMs, releaseMs, roomSize;          // hidden voicing
};

inline const Style kStyles[] = {
    { "Currents style",     { -1, 1, 0, -2.5f, 0, 2, 1, 0 },        75, 55, 50, 30, 25, 55, 12, 110, .50f, .60f, 20, 90, .30f },
    { "Architects style",   { 0, 1, 1.5f, -1, 1, 1, 0, -1 },        70, 45, 55, 45, 35, 45, 30, 120, .20f, .50f, 12, 130, .55f },
    { "Bad Omens style",    { 2.5f, 1, 0, -2, -1, -.5f, .5f, 1.5f },70, 40, 45, 25, 15, 40, 28, 125, .35f, .75f, 25, 140, .65f },
    { "Northlane style",    { 2, 1.5f, -1, -2.5f, -.5f, 1, 1.5f, 1 },80, 60, 55, 35, 55, 65, 8, 115, .70f, .60f, 15, 70, .22f },
    { "Spiritbox style",    { 1.5f, 1, 0, -2, 0, 1, 0, .5f },       75, 50, 50, 30, 30, 55, 20, 120, .40f, .65f, 18, 100, .45f },
    { "Periphery style",    { -1, 0, 0, -1.5f, 1.5f, 2, .5f, 0 },   70, 65, 35, 15, 15, 30, 15, 110, .45f, .40f, 30, 90, .35f },
    { "Neutral modern",     { 0, 0, 0, 0, 0, 0, 0, 0 },             60, 30, 30, 10, 10, 20, 8, 100, .20f, .40f, 25, 120, .30f },
};
constexpr int kNumStyles = (int) (sizeof (kStyles) / sizeof (kStyles[0]));

struct Analysis
{
    bool valid = false;
    float peakDb = -6, rmsDb = -18, lowPeakDb = -12, harshDb = -24, ringHz = 0, ringCutDb = 0;
    std::array<float, kBands> bands {};
};

struct Settings
{
    int style = 0;
    float match = 75, punch = 55, glue = 50, smash = 30, grit = 25, clip = 55,
          room = 12, width = 110, low = 0, high = 0, output = 0;
    bool compare = false;
};

using Biquad = std::array<float, 6>;

inline double responseDb (const Biquad& c, double f, double sr)
{
    const auto z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / sr);
    const auto num = (double) c[0] + (double) c[1] * z + (double) c[2] * z * z;
    const auto den = (double) c[3] + (double) c[4] * z + (double) c[5] * z * z;
    return 20.0 * std::log10 (std::abs (num / den) + 1e-12);
}

struct EqDesign
{
    std::array<Biquad, kSections> sections {};
    std::array<float, kBands> moves {}; // achieved gain at each band centre
    float ringCutDb = 0, trimDb = 0;

    double magnitudeDb (double f, double sr) const
    {
        double db = 0;
        for (auto& s : sections) db += responseDb (s, f, sr);
        return db;
    }
};

inline EqDesign designEq (const Analysis& a, const Analysis& ref, const Settings& s, double sr)
{
    using C = juce::dsp::IIR::ArrayCoefficients<float>;
    EqDesign d;
    const auto& style = kStyles[juce::jlimit (0, kNumStyles - 1, s.style)];
    const float amount = s.match / 100.0f;

    std::array<float, kBands> want {}, gain {};
    if (a.valid)
        for (int i = 0; i < kBands; ++i)
        {
            const float target = ref.valid ? ref.bands[(size_t) i] : kNeutral[i] + style.target[i];
            const float diff = (target - a.bands[(size_t) i]) * 0.75f;
            want[(size_t) i] = amount * juce::jlimit (-7.0f, i == 0 ? 4.0f : 6.0f, diff);
        }

    auto band = [sr] (int i, float db) -> Biquad
    {
        const float g = juce::Decibels::decibelsToGain (db);
        const float f = juce::jmin (kFreqs[i], (float) sr * 0.45f);
        if (i == 0)          return C::makeLowShelf (sr, f, 0.707f, g);
        if (i == kBands - 1) return C::makeHighShelf (sr, f, 0.707f, g);
        return C::makePeakFilter (sr, f, i == 4 ? 0.8f : 1.1f, g);
    };
    auto probe = [] (int i) { return i == 0 ? 42.0 : i == kBands - 1 ? 14000.0 : (double) kFreqs[i]; };

    // Neighbouring filters overlap, so iterate until the combined curve hits the wanted moves
    gain = want;
    for (int pass = 0; pass < 10; ++pass)
        for (int i = 0; i < kBands; ++i)
        {
            double total = 0;
            for (int j = 0; j < kBands; ++j) total += responseDb (band (j, gain[(size_t) j]), probe (i), sr);
            gain[(size_t) i] = juce::jlimit (-10.0f, 9.0f, gain[(size_t) i] + 0.6f * (want[(size_t) i] - (float) total));
        }

    d.sections[0] = C::makeHighPass (sr, 28.0f, 0.707f);
    for (int i = 0; i < kBands; ++i) d.sections[(size_t) i + 1] = band (i, gain[(size_t) i]);

    d.ringCutDb = a.valid ? a.ringCutDb * amount : 0.0f;
    d.sections[9]  = C::makePeakFilter (sr, a.ringHz > 20 ? a.ringHz : 400.0f, 6.0f,
                                        juce::Decibels::decibelsToGain (-d.ringCutDb));
    d.sections[10] = C::makeLowShelf (sr, 100.0f, 0.707f, juce::Decibels::decibelsToGain (s.low));
    d.sections[11] = C::makeHighShelf (sr, 6000.0f, 0.707f, juce::Decibels::decibelsToGain (s.high));

    double before = 0, after = 0;
    for (int i = 0; i < kBands; ++i)
    {
        d.moves[(size_t) i] = (float) d.magnitudeDb (probe (i), sr);
        const double p = std::pow (10.0, a.bands[(size_t) i] / 10.0);
        double m = 0;
        for (int j = 1; j <= kBands; ++j) m += responseDb (d.sections[(size_t) j], probe (i), sr);
        before += p;
        after  += p * std::pow (10.0, m / 10.0);
    }
    // keep overall level (and so the compressor thresholds) steady after EQ
    d.trimDb = a.valid ? juce::jlimit (-8.0f, 8.0f, (float) (-10.0 * std::log10 (after / before))) : 0.0f;
    return d;
}

//==============================================================================
class Learner
{
public:
    void prepare (double rate)
    {
        sr = rate;
        juce::dsp::ProcessSpec spec { rate, 512, 1 };
        low.prepare (spec);
        low.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        low.setCutoffFrequency (120.0f);
        harsh.prepare (spec);
        harsh.setType (juce::dsp::StateVariableTPTFilterType::bandpass);
        harsh.setCutoffFrequency (4500.0f);
        harsh.setResonance (1.0f);
        start();
    }

    void start()
    {
        low.reset(); harsh.reset();
        power.fill (0.0);
        fill = frames = 0;
        energy = harshEnergy = frameEnergy = frameHarsh = 0;
        peak = lowPeak = framePeak = frameLow = 0;
    }

    int needed() const    { return (int) (10.0 * sr / N); }  // 10 s of actual drums
    int minimum() const   { return (int) (2.0 * sr / N); }
    float progress() const { return (float) frames / (float) needed(); }
    bool full() const     { return frames >= needed(); }
    bool usable() const   { return frames >= minimum(); }

    void push (float left, float right)
    {
        if (full()) return;
        const float x = 0.5f * (left + right);
        frame[(size_t) fill] = x;
        const float l = low.processSample (0, x), h = harsh.processSample (0, x);
        frameEnergy += x * x;
        frameHarsh  += h * h;
        framePeak = juce::jmax (framePeak, std::abs (left), std::abs (right));
        frameLow  = juce::jmax (frameLow, std::abs (l));
        if (++fill == N) commit();
    }

    Analysis result()
    {
        Analysis a;
        if (! usable()) return a;
        auto db = [] (double v) { return (float) (10.0 * std::log10 (v + 1e-20)); };
        const double count = (double) frames * N;
        a.valid = true;
        a.peakDb = juce::Decibels::gainToDecibels (peak);
        a.lowPeakDb = juce::Decibels::gainToDecibels (lowPeak);
        a.rmsDb = db (energy / count);
        a.harshDb = db (harshEnergy / count);

        const double hz = sr / N;
        float mean = 0;
        for (int b = 0; b < kBands; ++b)
        {
            double sum = 0;
            for (int k = (int) (kEdges[b] / hz); k < juce::jmin ((int) (kEdges[b + 1] / hz), N / 2); ++k)
                sum += power[(size_t) k];
            a.bands[(size_t) b] = db (sum);
            mean += a.bands[(size_t) b] / kBands;
        }
        for (auto& b : a.bands) b -= mean;

        // Narrow ringing: the bin that sticks out furthest above its neighbourhood
        double best = 0;
        int bestBin = 0;
        for (int k = (int) (220 / hz); k <= (int) (900 / hz); ++k)
        {
            double sum = 0;
            int n = 0;
            for (int j = (int) (k * 0.79); j <= (int) (k * 1.26) + 1; ++j)
                if (std::abs (j - k) > 2) { sum += power[(size_t) j]; ++n; }
            const double ratio = power[(size_t) k] / (sum / juce::jmax (1, n) + 1e-20);
            if (ratio > best) { best = ratio; bestBin = k; }
        }
        const float excess = db (best);
        if (excess > 9.0f)
        {
            a.ringHz = (float) (bestBin * hz);
            a.ringCutDb = juce::jmin (4.0f, (excess - 9.0f) * 0.5f);
        }
        return a;
    }

private:
    static constexpr int order = 12, N = 1 << order;

    void commit()
    {
        if (frameEnergy / N > 1.0e-5) // skip silence (below -50 dBFS)
        {
            for (int i = 0; i < N; ++i)
                data[(size_t) i] = frame[(size_t) i]
                    * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / N));
            std::fill (data.begin() + N, data.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (data.data());
            for (int k = 0; k < N / 2; ++k) power[(size_t) k] += (double) data[(size_t) k] * data[(size_t) k];
            energy += frameEnergy;
            harshEnergy += frameHarsh;
            peak = juce::jmax (peak, framePeak);
            lowPeak = juce::jmax (lowPeak, frameLow);
            ++frames;
        }
        fill = 0;
        frameEnergy = frameHarsh = 0;
        framePeak = frameLow = 0;
    }

    double sr = 48000;
    juce::dsp::FFT fft { order };
    juce::dsp::StateVariableTPTFilter<float> low, harsh;
    std::array<float, N> frame {};
    std::array<float, 2 * N> data {};
    std::array<double, N / 2> power {};
    int fill = 0, frames = 0;
    double energy = 0, harshEnergy = 0, frameEnergy = 0, frameHarsh = 0;
    float peak = 0, lowPeak = 0, framePeak = 0, frameLow = 0;
};

//==============================================================================
struct Env
{
    float a = 0, r = 0, v = 0;
    void set (double sr, float attackMs, float releaseMs)
    {
        a = (float) std::exp (-1.0 / (0.001 * attackMs * sr));
        r = (float) std::exp (-1.0 / (0.001 * releaseMs * sr));
    }
    float operator() (float x) { v = x + (x > v ? a : r) * (v - x); return v; }
};

inline float gainReduction (float levelDb, float thresholdDb, float ratio)
{
    constexpr float knee = 6.0f;
    const float over = levelDb - thresholdDb, slope = 1.0f - 1.0f / ratio;
    if (over <= -knee / 2) return 0.0f;
    if (over < knee / 2)   return slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
    return slope * over;
}

//==============================================================================
class Engine
{
public:
    enum Mode { idle = 0, learnDrums = 1, learnReference = 2 };

    Analysis drums, reference;    // owned by the audio thread
    bool profileChanged = false;  // set when a learn pass finishes
    int version = 0;              // bump after replacing drums/reference
    std::atomic<int> mode { idle };
    std::atomic<float> progress { 0 }, compMeter { 0 }, clipMeter { 0 };

    void prepare (double rate, int maxBlock, int numChannels)
    {
        sr = rate;
        channels = juce::jlimit (1, 2, numChannels);
        blockSize = juce::jmax (16, maxBlock);
        const juce::dsp::ProcessSpec spec { sr, (juce::uint32) blockSize, (juce::uint32) channels };

        for (auto& f : eq) { *f.state = Biquad { 1, 0, 0, 1, 0, 0 }; f.prepare (spec); }
        split.prepare (spec);
        split.setCutoffFrequency (120.0f);
        using T = juce::dsp::StateVariableTPTFilterType;
        auto setup = [&spec] (auto& f, T type, float hz) { f.prepare (spec); f.setType (type); f.setCutoffFrequency (hz); };
        setup (harshBand, T::bandpass, 4500.0f);
        harshBand.setResonance (1.0f);
        setup (sidechain, T::highpass, 90.0f);
        setup (sideHp, T::highpass, 120.0f);
        setup (roomHp, T::highpass, 250.0f);
        setup (roomLp, T::lowpass, 7000.0f);

        over = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) channels, (size_t) 2,
                  juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        over->initProcessing ((size_t) blockSize);
        latencySamples = (int) std::round (over->getLatencyInSamples());
        dryDelay.prepare (spec);
        dryDelay.setMaximumDelayInSamples (latencySamples + 1);
        dryDelay.setDelay ((float) latencySamples);
        dry.setSize (channels, blockSize);
        roomBuffer.setSize (channels, blockSize);
        reverb.prepare (spec);

        learner.prepare (sr);
        fast.set (sr, 0.3f, 60);   slow.set (sr, 18, 60);
        shortTail.set (sr, 1, 60); longTail.set (sr, 1, 300);
        transientSmooth.set (sr, 0.5f, 5);
        harshEnv.set (sr, 4, 70);
        lowEnv.set (sr, 15, 100);
        smashEnv.set (sr, 1, 90);
        for (auto* e : { &fast, &slow, &shortTail, &longTail, &harshEnv, &lowEnv, &busEnv, &smashEnv }) e->v = 0;
        transientSmooth.v = 24.0f;
        dryPower = wetPower = 1.0e-6f;
        inGain.reset (sr, 0.05);
        outGain.reset (sr, 0.05);
        mode = idle;
        dirty = true;
    }

    int latency() const { return latencySamples; }

    void startLearn (Mode m) { learner.start(); progress = 0; mode = m; }

    void stopLearn() // finish early if enough was heard, otherwise cancel
    {
        if (mode != idle && learner.usable()) finishLearn();
        mode = idle;
    }

    void process (juce::AudioBuffer<float>& buffer, const Settings& s)
    {
        for (int start = 0; start < buffer.getNumSamples(); start += blockSize)
        {
            juce::AudioBuffer<float> part (buffer.getArrayOfWritePointers(), channels, start,
                                           juce::jmin (blockSize, buffer.getNumSamples() - start));
            processBlock (part, s);
        }
    }

private:
    void finishLearn()
    {
        auto a = learner.result();
        (mode == learnReference ? reference : drums) = a;
        profileChanged = true;
        ++version;
        mode = idle;
    }

    void update (const Settings& s)
    {
        if (! dirty && s.style == last.style && juce::exactlyEqual (s.match, last.match)
             && juce::exactlyEqual (s.low, last.low) && juce::exactlyEqual (s.high, last.high) && version == lastVersion)
            return;
        design = designEq (drums, reference, s, sr);
        for (int i = 0; i < kSections; ++i) *eq[(size_t) i].state = design.sections[(size_t) i];
        last = s;
        lastVersion = version;
        dirty = false;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, const Settings& s)
    {
        const int n = buffer.getNumSamples();
        auto* L = buffer.getWritePointer (0);
        auto* R = channels > 1 ? buffer.getWritePointer (1) : L;

        if (mode != idle)
        {
            for (int i = 0; i < n; ++i) learner.push (L[i], R[i]);
            progress = learner.progress();
            if (learner.full()) finishLearn();
        }

        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < n; ++i)
            {
                dryDelay.pushSample (ch, buffer.getSample (ch, i));
                dry.setSample (ch, i, dryDelay.popSample (ch));
            }

        update (s);
        const auto& style = kStyles[juce::jlimit (0, kNumStyles - 1, s.style)];
        const auto db = [] (float g) { return juce::Decibels::gainToDecibels (g, -100.0f); };
        const auto lin = [] (float d) { return juce::Decibels::decibelsToGain (d, -100.0f); };

        // normalise the loudest hit to -6 dBFS so every threshold below is predictable
        const float autoGain = drums.valid ? juce::jlimit (-24.0f, 24.0f, -6.0f - drums.peakDb) : 0.0f;
        inGain.setTargetValue (lin (autoGain + design.trimDb));
        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.getNextValue();
            for (int ch = 0; ch < channels; ++ch) buffer.getWritePointer (ch)[i] *= g;
        }

        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> context (block);
        for (auto& f : eq) f.process (context);

        const float harshThresh = drums.valid ? drums.harshDb + autoGain
                                  + 0.5f * (design.moves[5] + design.moves[6]) + 3.0f : -20.0f;
        const float lowThresh = drums.valid ? drums.lowPeakDb + autoGain + design.moves[1] - 5.0f : -12.0f;
        const float punchDb = s.punch * 0.07f, tightDb = style.tight * 6.0f;
        const float busThresh = -8.0f - s.glue * 0.12f, busMakeup = s.glue * 0.03f;
        const float lowRatio = 1.0f + 3.0f * juce::jmin (1.0f, s.glue / 50.0f);
        const float smashMix = s.smash * 0.005f;
        busEnv.set (sr, style.attackMs, style.releaseMs);
        float maxComp = 0;

        for (int i = 0; i < n; ++i)
        {
            float x[2] = { L[i], R[i] };

            // tame cymbal harshness only when it gets loud
            float bp[2] = {}, bpPower = 0;
            for (int ch = 0; ch < channels; ++ch)
            {
                bp[ch] = harshBand.processSample (ch, x[ch]);
                bpPower = juce::jmax (bpPower, bp[ch] * bp[ch]);
            }
            const float harshGr = juce::jmin (8.0f, gainReduction (0.5f * db (harshEnv (bpPower)), harshThresh, 3.0f)) * style.harsh;
            const float harshCut = 1.0f - lin (-harshGr);
            for (int ch = 0; ch < channels; ++ch) x[ch] -= harshCut * bp[ch];

            // transient shaper: push the attack, shorten the tail
            const float level = juce::jmax (std::abs (x[0]), std::abs (x[1]));
            const float f = fast (level), sl = slow (level), st = shortTail (level), lt = longTail (level);
            float shape = 0;
            if (lt > 0.003f)
                shape = punchDb * juce::jlimit (0.0f, 1.0f, (db (f) - db (sl)) / 12.0f)
                      - tightDb * juce::jlimit (0.0f, 1.0f, (db (lt) - db (st)) / 12.0f);
            // offset keeps the smoother's input positive
            const float shapeGain = lin (transientSmooth (shape + 24.0f) - 24.0f);

            // low band compression keeps the kick even
            float lows[2] = {}, highs[2] = {}, lowLevel = 0;
            for (int ch = 0; ch < channels; ++ch)
            {
                split.processSample (ch, x[ch] * shapeGain, lows[ch], highs[ch]);
                lowLevel = juce::jmax (lowLevel, std::abs (lows[ch]));
            }
            const float lowGr = gainReduction (db (lowEnv (lowLevel)), lowThresh, lowRatio);
            const float lowGain = lin (-lowGr);

            // glue compressor + parallel smash
            float detect = 0, smashDetect = 0;
            for (int ch = 0; ch < channels; ++ch)
            {
                x[ch] = lows[ch] * lowGain + highs[ch];
                detect = juce::jmax (detect, std::abs (sidechain.processSample (ch, x[ch])));
                smashDetect = juce::jmax (smashDetect, std::abs (x[ch]));
            }
            const float busGr = gainReduction (db (busEnv (detect)), busThresh, 4.0f);
            const float smashGr = gainReduction (db (smashEnv (smashDetect)), -28.0f, 10.0f);
            const float g = lin (busMakeup - busGr) + smashMix * lin (14.0f - smashGr);
            maxComp = juce::jmax (maxComp, busGr);

            L[i] = x[0] * g;
            if (channels > 1) R[i] = x[1] * g;
        }

        // saturation and soft clipping at 4x to limit aliasing
        const float drive = s.grit * 0.035f, satScale = drive > 0.01f ? 0.5f / std::tanh (drive * 0.5f) : 1.0f;
        const float clipDb = s.clip * 0.08f, ceiling = lin (-6.0f - clipDb), knee = 0.7f * ceiling;
        const float makeup = lin (clipDb);
        float maxClip = 0;
        auto up = over->processSamplesUp (block);
        for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
        {
            auto* d = up.getChannelPointer (ch);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                float v = d[i];
                if (drive > 0.01f) v = satScale * std::tanh (drive * v);
                const float a = std::abs (v);
                if (clipDb > 0.05f && a > knee)
                {
                    const float c = knee + (ceiling - knee) * std::tanh ((a - knee) / (ceiling - knee));
                    maxClip = juce::jmax (maxClip, a / c);
                    v = std::copysign (c, v);
                }
                d[i] = v * makeup;
            }
        }
        over->processSamplesDown (block);

        // band-limiting lets clipped peaks grow back, so round off the overshoot
        if (clipDb > 0.05f)
        {
            const float top = lin (-5.0f), start = lin (-7.0f);
            for (int ch = 0; ch < channels; ++ch)
            {
                auto* d = buffer.getWritePointer (ch);
                for (int i = 0; i < n; ++i)
                    if (const float a = std::abs (d[i]); a > start)
                        d[i] = std::copysign (start + (top - start) * std::tanh ((a - start) / (top - start)), d[i]);
            }
        }

        // width with mono low end, then room ambience
        if (channels > 1)
            for (int i = 0; i < n; ++i)
            {
                const float mid = 0.5f * (L[i] + R[i]);
                const float side = sideHp.processSample (0, 0.5f * (L[i] - R[i])) * s.width / 100.0f;
                L[i] = mid + side;
                R[i] = mid - side;
            }

        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = style.roomSize; rp.damping = 0.5f; rp.wetLevel = 0.33f; rp.dryLevel = 0; rp.width = 1;
        reverb.setParameters (rp);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < n; ++i)
                roomBuffer.setSample (ch, i, roomLp.processSample (ch, roomHp.processSample (ch, buffer.getSample (ch, i))));
        juce::dsp::AudioBlock<float> roomBlock (roomBuffer.getArrayOfWritePointers(), (size_t) channels, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> roomContext (roomBlock);
        reverb.process (roomContext);
        for (int ch = 0; ch < channels; ++ch)
            buffer.addFrom (ch, 0, roomBuffer, ch, 0, n, s.room * 0.004f);

        outGain.setTargetValue (lin (s.output));
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.getNextValue();
            for (int ch = 0; ch < channels; ++ch) buffer.getWritePointer (ch)[i] *= g;
        }

        // level-matched compare: hear the original at the processed loudness
        const float dp = std::pow (dry.getRMSLevel (0, 0, n), 2.0f), wp = std::pow (buffer.getRMSLevel (0, 0, n), 2.0f);
        if (dp > 1.0e-6f)
        {
            const float c = (float) std::exp (-n / (1.5 * sr));
            dryPower = dp + c * (dryPower - dp);
            wetPower = wp + c * (wetPower - wp);
        }
        if (s.compare)
        {
            const float match = juce::jmin (16.0f, std::sqrt (wetPower / dryPower));
            for (int ch = 0; ch < channels; ++ch) buffer.copyFrom (ch, 0, dry.getReadPointer (ch), n, match);
        }

        compMeter = maxComp;
        clipMeter = db (juce::jmax (1.0f, maxClip));
    }

    using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    using Svf = juce::dsp::StateVariableTPTFilter<float>;

    double sr = 48000;
    int channels = 2, blockSize = 512, latencySamples = 0, lastVersion = -1;
    bool dirty = true;
    Settings last;
    EqDesign design;
    std::array<Filter, kSections> eq;
    juce::dsp::LinkwitzRileyFilter<float> split;
    Svf harshBand, sidechain, sideHp, roomHp, roomLp;
    std::unique_ptr<juce::dsp::Oversampling<float>> over;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryDelay;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> dry, roomBuffer;
    juce::SmoothedValue<float> inGain { 1.0f }, outGain { 1.0f };
    Env fast, slow, shortTail, longTail, transientSmooth, harshEnv, lowEnv, busEnv, smashEnv;
    float dryPower = 1.0e-6f, wetPower = 1.0e-6f;
    Learner learner;
};
} // namespace df
