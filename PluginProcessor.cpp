#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
    const double hA1[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
    const double hA2[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };

    float polyBlep (float t, float dt)
    {
        if (t < dt)         { t /= dt;               return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt)  { t = (t - 1.0f) / dt;   return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    // Five waveforms crossfaded by one knob: square > sine > ramp down | ramp up > triangle
    float morphWave (float ph, float dt, float w)
    {
        dt = juce::jlimit (0.00001f, 0.49f, dt);
        const float twoPi = juce::MathConstants<float>::twoPi;
        const float sine = std::sin (twoPi * ph);
        if (w < 0.25f)
        {
            float sq = ph < 0.5f ? 1.0f : -1.0f;
            float ph2 = ph + 0.5f; ph2 -= std::floor (ph2);
            sq += polyBlep (ph, dt) - polyBlep (ph2, dt);
            const float t = w * 4.0f;
            return sq * (1.0f - t) + sine * t;
        }
        if (w < 0.5f)
        {
            const float rd = 1.0f - 2.0f * ph + polyBlep (ph, dt);
            const float t = (w - 0.25f) * 4.0f;
            return sine * (1.0f - t) + rd * t;
        }
        const float ru = 2.0f * ph - 1.0f - polyBlep (ph, dt);
        const float tri = 4.0f * std::abs (ph - 0.5f) - 1.0f;
        const float t = (w - 0.5f) * 2.0f;
        return ru * (1.0f - t) + tri * t;
    }
}

const char* const RingProcessor::factoryNames[10] = {
    "Ring Mod", "Tremolo", "Ring Vibe", "Detune", "Chorus", "Vibrato", "Sub Octave", "Octave Up", "Rotary Thing", "Phaser" };

PresetData RingProcessor::factoryPreset (int i)
{
    //                       blend  wave   filter fine   coarse modes
    static const PresetData t[10] = {
        { 0.60f, 0.25f, 0.80f, 0.50f, 0.80f, kRM, 0.0f },   // Ring Mod
        { 0.50f, 0.25f, 1.00f, 0.50f, 0.38f, kRM, 0.0f },   // Tremolo
        { 0.50f, 0.50f, 1.00f, 0.50f, 0.35f, kLB, 0.0f },   // Ring Vibe
        { 0.50f, 0.25f, 0.00f, 0.60f, 0.50f, kPS, 0.0f },   // Detune
        { 0.50f, 0.25f, 0.30f, 0.15f, 0.50f, kPS, 0.0f },   // Chorus
        { 1.00f, 0.25f, 0.50f, 0.25f, 0.50f, kPS, 0.0f },   // Vibrato
        { 0.60f, 0.25f, 0.00f, 0.50f, 0.25f, kPS, 0.0f },   // Sub Octave (-12 st)
        { 0.50f, 0.25f, 0.00f, 0.50f, 0.75f, kPS, 0.0f },   // Octave Up (+12 st)
        { 0.70f, 0.25f, 0.50f, 0.35f, 0.50f, kPS, 0.0f },   // Rotary Thing
        { 0.50f, 0.25f, 0.45f, 0.50f, 0.50f, kPH, 0.0f } }; // Phaser (6-stage all-pass sweep) - host program 10
    return t[juce::jlimit (0, 9, i)];
}

const RingProcessor::LearnDef& RingProcessor::learnDef (int i)
{
    // aucun CC par defaut (les footswitches n'avaient pas de numero avant le learn : inchanges)
    static const LearnDef defs[numLearn] =
    {
        { "blend",     "Blend",                 -1, learnContinuous, 0 },
        { "wave",      "Wave",                  -1, learnContinuous, 0 },
        { "filter",    "Filter / Rate",         -1, learnContinuous, 0 },
        { "fine",      "Fine / Depth",          -1, learnContinuous, 0 },
        { "coarse",    "Coarse",                -1, learnContinuous, 0 },
        { "rm",        "RM Button",             -1, learnToggle,     2 },   // >= 64 : on
        { "ub",        "UB Button",             -1, learnToggle,     2 },
        { "lb",        "LB Button",             -1, learnToggle,     2 },
        { "ps",        "Pitch-Shift Switch",    -1, learnToggle,     2 },
        { "ph",        "Phaser Switch",         -1, learnToggle,     2 },
        { "preset",    "Preset Knob",           -1, learnSelector,  10 },   // 0 = live knobs, 1-9 = presets
        { "presetfsw", "Preset / Tune",         -1, learnFootswitch, 0 },
        { "active",    "Bypass",                -1, learnFootswitch, 0 },
        { "expr",      "Expression Pedal",      -1, learnContinuous, 0 },
    };
    return defs[juce::jlimit (0, numLearn - 1, i)];
}

void RingProcessor::resetMidiMap()
{
    learnTarget = -1;
    for (int i = 0; i < numLearn; ++i) ccMap[i].store (learnDef (i).defaultCC);
    notePreset = -1; noteBypass = -1; midiPresetDown = false;
}

void RingProcessor::clearLearn (int i)
{
    if (i < 0 || i >= numLearn) return;
    ccMap[i].store (-1);
    if (i == lPresetFsw) { notePreset = -1; midiPresetDown = false; }
    if (i == lBypass)    noteBypass = -1;
    if (learnTarget.load() == i) learnTarget = -1;
}

juce::String RingProcessor::learnAssignText (int i) const
{
    const int cc = ccMap[juce::jlimit (0, numLearn - 1, i)].load();
    if (cc >= 0) return "CC " + juce::String (cc);
    const int note = i == lPresetFsw ? notePreset.load() : (i == lBypass ? noteBypass.load() : -1);
    if (note >= 0) return "Note " + juce::String (note);
    return "none";
}

juce::AudioProcessorValueTreeState::ParameterLayout RingProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto f = [&p] (const char* id, const char* name, float def) {
        auto attr = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
        if (String (id) == "wave")
            attr = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return RingProcessor::waveName (v); });
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, attr));
    };
    f ("blend", "Blend", 0.6f);          // defaults = factory "Ring Mod" sound
    f ("wave", "Wave", 0.25f);
    f ("filter", "Filter / Rate", 0.8f);
    f ("fine", "Fine / Depth", 0.5f);
    f ("coarse", "Coarse", 0.8f);
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "rm", 1 }, "Mode RM", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "ub", 1 }, "Mode UB", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "lb", 1 }, "Mode LB", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "ps", 1 }, "Mode Pitch Shift", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "ph", 1 }, "Mode Phaser", false));
    p.push_back (std::make_unique<AudioParameterInt>  (ParameterID { "preset", 1 }, "Preset", 0, 9, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "active", 1 }, "Effect On (Bypass Switch)", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "presetfsw", 1 }, "Preset / Tune Footswitch", false));
    f ("expr", "Expression Pedal", 0.0f);   // position de la pedale (0 = talon, 1 = pointe), avant inversion
    return { p.begin(), p.end() };
}

float RingProcessor::waveRms[RingProcessor::numWaveRms] = {};

RingProcessor::RingProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pBlend = apvts.getRawParameterValue ("blend");   pWave = apvts.getRawParameterValue ("wave");
    pFilter = apvts.getRawParameterValue ("filter"); pFine = apvts.getRawParameterValue ("fine");
    pCoarse = apvts.getRawParameterValue ("coarse"); pRM = apvts.getRawParameterValue ("rm");
    pUB = apvts.getRawParameterValue ("ub");         pLB = apvts.getRawParameterValue ("lb");
    pPS = apvts.getRawParameterValue ("ps");         pPH = apvts.getRawParameterValue ("ph");
    pActive = apvts.getRawParameterValue ("active");
    pFsw = apvts.getRawParameterValue ("presetfsw"); pPreset = apvts.getRawParameterValue ("preset");
    pExpr = apvts.getRawParameterValue ("expr");
    for (int i = 0; i < numQueued; ++i)
    {
        queuedPtr[i] = apvts.getRawParameterValue (learnDef (i).id);
        pendingValue[i].store (0.0f); pendingSet[i].store (false);
    }
    resetMidiMap();
    if (waveRms[0] == 0.0f)
        for (int k = 0; k < numWaveRms; ++k)
        {
            const float w = (float) k / (float) (numWaveRms - 1);
            double acc = 0.0;
            for (int i = 0; i < 2048; ++i) { const float v = morphWave ((float) i / 2048.0f, 1.0f / 2048.0f, w); acc += (double) v * v; }
            waveRms[k] = (float) std::sqrt (acc / 2048.0);
        }

    programLockStart = juce::Time::getMillisecondCounter();
    for (int i = 0; i < 9; ++i) userPresets[i] = factoryPreset (i);
    loadUserPresetsFromDisk();
    apvts.addParameterListener ("preset", this);
    startTimerHz (60);   // anti-gel v2: no host call is ever made from the audio thread
}

RingProcessor::~RingProcessor()
{
    stopTimer();
    apvts.removeParameterListener ("preset", this);
}

bool RingProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    // mono > mono, stereo > stereo, et mono > stereo comme la pedale (une entree, deux sorties)
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out == juce::AudioChannelSet::stereo()) return in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono();
    return out == juce::AudioChannelSet::mono() && in == juce::AudioChannelSet::mono();
}

void RingProcessor::resetDsp()
{
    for (auto& c : chans)
    {
        c = Chan();
        for (int k = 0; k < 4; ++k) { c.p1[k].a2 = (float) (hA1[k] * hA1[k]); c.p2[k].a2 = (float) (hA2[k] * hA2[k]); }
    }
    for (auto& row : phS) for (auto& v : row) v = 0.f;
    phFb[0] = phFb[1] = 0.f;
    for (auto& b : psBuf) std::fill (b.begin(), b.end(), 0.0f);
    psPh[0] = 0.0f; psPh[1] = 0.5f; psW[0] = psW[1] = psTargetW = (float) psWin; psHold = 0;
}

void RingProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    phLfoPhase = 0.f;
    midiPresetDown = false; midiBypassHeld = false; prevDown = false; holdSamples = 0.0; tuning = false;
    psWin = juce::jmax (256, (int) (0.04 * sr));
    // window up to psWin + 2 periods of the lowest tracked note (30 Hz : 7 cordes en G et plus bas)
    const int size = juce::nextPowerOfTwo (psWin + 2 * (int) (sr / 30.0) + 64);
    for (auto& b : psBuf) b.assign ((size_t) size, 0.0f);
    psMask = size - 1; psPos = 0;
    resetDsp();
    idle = false;

    tuneBuf.assign ((size_t) tuneSize, 0.0f);
    tuneWork.assign ((size_t) tuneSize, 0.0f);
    yinD.assign ((size_t) 3100, 0.0f);
    tuneWrite = 0; tuneCounter = 0;

    freqSm.reset (sr, 0.03);  freqSm.setCurrentAndTargetValue (std::log (10.0f));   // lissage en octaves : pas de marches dans le grave
    blendSm.reset (sr, 0.02); blendSm.setCurrentAndTargetValue (pBlend->load());
    cutSm.reset (sr, 0.02);   cutSm.setCurrentAndTargetValue (20000.0f);
    psBaseSm.reset (sr, 0.03); psBaseSm.setCurrentAndTargetValue (0.0f);
    depthSm.reset (sr, 0.03);  depthSm.setCurrentAndTargetValue (0.0f);
    activeSm.reset (sr, 0.01); activeSm.setCurrentAndTargetValue (pActive->load() > 0.5f ? 1.0f : 0.0f);

    exprK = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 25.0f / (float) sr);
    exprCur = exprTarget = exprS1 = exprS2 = pExpr->load();
    exprRemain = 0; exprStep = 0.f; sampleClock = 0; lastExprCC = -1; lastExprMidi = -1000000;
}

void RingProcessor::exprRampTo (float target, int samples)
{
    exprTarget = target;
    exprRemain = juce::jmax (1, samples);
    exprStep = (exprTarget - exprCur) / (float) exprRemain;
}

int RingProcessor::getModes() const
{
    return (pRM->load() > 0.5f ? kRM : 0) | (pUB->load() > 0.5f ? kUB : 0)
         | (pLB->load() > 0.5f ? kLB : 0) | (pPS->load() > 0.5f ? kPS : 0) | (pPH->load() > 0.5f ? kPH : 0);
}

// ------------------------------------------------------------------ MIDI
bool RingProcessor::handleMidi (juce::MidiBuffer& midi)
{
    bool pressed = false;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();

        // MIDI Learn : le premier CC recu (ou une note pour les footswitches) est affecte a la commande visee
        const int lt = learnTarget.load();
        if (lt >= 0 && lt < numLearn)
        {
            const bool isFs = lt == lPresetFsw || lt == lBypass;
            if (m.isController() && m.getControllerNumber() < 120)
            {
                const int cc = m.getControllerNumber();
                for (int j = 0; j < numLearn; ++j)
                    if (j != lt && ccMap[j].load() == cc) ccMap[j].store (-1);   // numero deja pris : l'autre commande est desassignee
                ccMap[lt].store (cc);
                if (lt == lPresetFsw) notePreset = -1;
                if (lt == lBypass)    { noteBypass = -1; midiBypassHeld = m.getControllerValue() >= 64; }
                if (lt == lExpr)      { exprOn = true; exprMin = 127; exprMax = 0; }   // pedale apprise : active, course reapprise
                lastLearned.store (lt);
                learnTarget.store (-1);
                continue;
            }
            if (isFs && m.isNoteOn())
            {
                const int note = m.getNoteNumber();
                if (lt == lPresetFsw) { notePreset = note; if (noteBypass.load() == note) noteBypass = -1; }
                else                  { noteBypass = note; if (notePreset.load() == note) notePreset = -1; }
                ccMap[lt].store (-1);
                lastLearned.store (lt);
                learnTarget.store (-1);
                continue;
            }
        }

        if (m.isController() && m.getControllerNumber() < 120)
        {
            const int c = m.getControllerNumber();
            const int v = m.getControllerValue();
            const bool on = v >= 64;
            for (int j = 0; j < numLearn; ++j)
            {
                if (ccMap[j].load (std::memory_order_relaxed) != c) continue;
                if (j < 5)                                       // potards : 0-127 -> 0-1 (lissage du moteur)
                {
                    pendingValue[j].store ((float) v / 127.0f, std::memory_order_relaxed);
                    pendingSet[j].store (true, std::memory_order_release);
                }
                else if (j < 10)                                 // boutons de mode : >= 64 = on
                {
                    pendingValue[j].store (on ? 1.0f : 0.0f, std::memory_order_relaxed);
                    pendingSet[j].store (true, std::memory_order_release);
                }
                else if (j == lPresetKnob)                       // 10 positions : live knobs, presets 1 a 9
                {
                    pendingPreset = juce::jmin (9, v * 10 / 128);
                }
                else if (j == lPresetFsw) { midiPresetDown = on; if (on) pressed = true; }
                else if (j == lBypass)
                {
                    const bool edge = bypassLatching.load() ? (on != midiBypassHeld.load()) : (on && ! midiBypassHeld.load());
                    if (edge) { pendingToggle = true; }
                    midiBypassHeld = on;
                }
                else if (j == lExpr)                             // pedale d'expression : course apprise, zones mortes, rampe
                {
                    int mn = exprMin.load(), mx = exprMax.load();
                    if (v < mn) { mn = v; exprMin.store (v); }
                    if (v > mx) { mx = v; exprMax.store (v); }
                    float pos = (mx - mn >= 24) ? (float) (v - mn) / (float) (mx - mn) : (float) v / 127.0f;
                    pos = juce::jlimit (0.0f, 1.0f, (pos - 0.02f) / 0.96f);
                    const juce::int64 at = sampleClock + meta.samplePosition;
                    const int gap = lastExprCC < 0 ? 64 : (int) juce::jlimit<juce::int64> (32, (juce::int64) (0.06 * sr), at - lastExprCC);
                    lastExprCC = at; lastExprMidi = at;
                    exprRampTo (pos, gap);
                    pendingExprValue.store (pos); pendingExprSet.store (true);
                }
            }
        }
        else if (m.isNoteOn())
        {
            if (m.getNoteNumber() == notePreset.load()) { midiPresetDown = true; pressed = true; }
            if (m.getNoteNumber() == noteBypass.load()) { pendingToggle = true; }
        }
        else if (m.isNoteOff())
        {
            if (m.getNoteNumber() == notePreset.load()) midiPresetDown = false;
        }
    }
    return pressed;
}

void RingProcessor::clearMidi (MidiTarget t)
{
    clearLearn (t == MidiTarget::PresetFsw ? lPresetFsw : lBypass);
}

juce::String RingProcessor::getMidiDescription (MidiTarget t) const
{
    const auto d = learnAssignText (t == MidiTarget::PresetFsw ? lPresetFsw : lBypass);
    return d == "none" ? juce::String() : d;
}

// ------------------------------------------------------------------ pitch detection (YIN)
float RingProcessor::detectPitch()
{
    const int N = tuneSize, W = 1024;
    const int tauMax = juce::jmin ((int) (sr / 30.0), 3000, N - W - 1);
    const int tauMin = juce::jmax (2, (int) (sr / 1500.0));
    if (tauMax <= tauMin + 2) return 0.0f;

    for (int i = 0; i < N; ++i) tuneWork[(size_t) i] = tuneBuf[(size_t) ((tuneWrite - N + i) & (N - 1))];
    const float* x = tuneWork.data() + (N - W - tauMax);

    double energy = 0.0;
    for (int j = 0; j < W; ++j) energy += (double) x[tauMax + j] * x[tauMax + j];
    if (std::sqrt (energy / W) < 0.003) return 0.0f;

    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double sum = 0.0;
        const float* a = x + tauMax;      // newest window
        const float* b = x + tauMax - tau;
        for (int j = 0; j < W; ++j) { const float d = a[j] - b[j]; sum += (double) d * d; }
        yinD[(size_t) tau] = (float) sum;
    }
    // cumulative mean normalised difference
    double running = 0.0;
    std::vector<float>& d = yinD;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        running += d[(size_t) tau];
        d[(size_t) tau] = running > 0.0 ? (float) (d[(size_t) tau] * tau / running) : 1.0f;
    }
    int best = -1;
    for (int tau = tauMin; tau < tauMax; ++tau)
    {
        if (d[(size_t) tau] < 0.15f)
        {
            while (tau + 1 < tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
            best = tau; break;
        }
    }
    if (best < 0) return 0.0f;
    float t = (float) best;
    if (best > 1 && best < tauMax)
    {
        const float s0 = d[(size_t) best - 1], s1 = d[(size_t) best], s2 = d[(size_t) best + 1];
        const float den = 2.0f * (2.0f * s1 - s2 - s0);
        if (std::abs (den) > 1e-9f) t += (s2 - s0) / den;
    }
    const float f0 = (float) sr / t;
    return (f0 >= 30.0f && f0 <= 1500.0f) ? f0 : 0.0f;
}

// ------------------------------------------------------------------ audio
void RingProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buf.getNumSamples();
    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels();
    for (int c = nIn; c < nOut; ++c) buf.clear (c, 0, n);
    if (nIn == 1 && nOut >= 2 && buf.getNumChannels() >= 2) buf.copyFrom (1, 0, buf, 0, 0, n);   // une entree, deux sorties
    const int nCh = juce::jmin (buf.getNumChannels(), 2);

    const bool midiPressed = handleMidi (midi);

    // PRESET/TUNE footswitch: short press = next preset, hold >= 1 s = continuous tune
    // (prevDown = "switch currently held"). A tap whose press AND release land in the same audio
    // block is still detected, because the press event itself is reported by handleMidi().
    const bool downNow = pFsw->load() > 0.5f || midiPresetDown.load();
    if (! prevDown && (downNow || midiPressed)) { prevDown = true; holdSamples = 0.0; tuning = false; }
    if (prevDown)
    {
        if (downNow)
        {
            holdSamples += n;
            if (! tuning.load() && holdSamples >= sr) tuning = true;
        }
        else
        {
            if (! tuning.load()) { pendingNext = true; }
            prevDown = false; holdSamples = 0.0; tuning = false;
        }
    }

    // pedale d'expression pilotee par l'automation du DAW (pas de MIDI recu depuis 0,25 s)
    if (sampleClock - lastExprMidi > (juce::int64) (0.25 * sr))
    {
        const float pv = pExpr->load (std::memory_order_relaxed);
        if (std::abs (pv - exprTarget) > 1.0e-4f) exprRampTo (pv, n);
    }

    const bool active = pActive->load() > 0.5f;
    activeSm.setTargetValue (active ? 1.0f : 0.0f);
    if (! active && ! activeSm.isSmoothing())
    {
        // effet coupe : on avance la pedale d'expression, et les memoires seront remises a zero au retour (pas de vieux son)
        for (int s = 0; s < n; ++s) { if (exprRemain > 0 && --exprRemain == 0) exprCur = exprTarget; else if (exprRemain > 0) exprCur += exprStep; }
        exprS1 = exprS2 = exprCur;
        idle = true;
        sampleClock += n;
        return;
    }
    if (idle) { resetDsp(); idle = false; }

    // potards : valeur MIDI encore en file prise tout de suite (sans attendre le timer), puis lissage habituel
    const float blend = eff (0), wave = eff (1), filter = eff (2);
    const float fine = eff (3), coarse = eff (4);
    const int modes = getModes();
    const bool rm = (modes & kRM) != 0, ub = (modes & kUB) != 0, lb = (modes & kLB) != 0, ps = (modes & kPS) != 0;
    const bool ph = (modes & kPH) != 0;
    const bool ssb = ub || lb, ringAny = rm || ssb;

    // sorties comme la pedale : effet a gauche et sec a droite ; en UB ou LB seul, bande haute / basse separees
    const bool split = stereoMode.load() == 0 && nCh == 2;
    const bool ssbSplit = split && ssb && ! rm && (ub != lb);

    // pedale d'expression : FINE a fond a gauche en RM / UB / LB (COARSE = course) ; en PS, talon = sans decalage
    const bool eOn = exprOn.load();
    const bool exprRing = eOn && ringAny && fineExprZone (fine);
    const bool exprPs = eOn && ps;
    const bool inv = exprInvert.load();

    if (tunedActive.load() && (std::abs (coarse - tunedCoarse) > 1e-3f || std::abs (fine - tunedFine) > 1e-3f))
        tunedActive = false;

    const float fHz = tunedActive.load() ? tunedHz.load() : carrierHz (coarse, fine);
    freqSm.setTargetValue (std::log (juce::jlimit (0.05f, 4000.0f, fHz)));
    blendSm.setTargetValue (blend);
    cutSm.setTargetValue (juce::jmin (filterHz (filter), (float) (0.45 * sr)));
    const bool lpfOn = ! filterOff (filter);

    const float lfoRate = ps ? psRateHz (filter) : 0.0f;
    const bool modOn = lfoRate > 0.0f;
    const float toeSemis = psSemis (coarse, fine, modOn);
    psBaseSm.setTargetValue (toeSemis);
    depthSm.setTargetValue (modOn ? fine * 1.5f : 0.0f);

    const float phRate = phaserRateHz (filter);                        // 0.05 .. 10 Hz
    const float phCenter = phaserCenterHz (coarse);                    // 200 Hz .. 4 kHz
    const float phDepth = fine;                                         // 0 .. +/-2 octaves

    float w2 = 0.0f, w3 = 0.0f;
    if (wave < 0.5f) w2 = (0.5f - wave) * 2.0f; else w3 = (wave - 0.5f) * 2.0f;
    const float hNorm = 1.0f / (1.0f + 0.5f * (w2 + w3));

    // meme niveau quelle que soit la forme d'onde (reference : sinus), d'apres la valeur efficace mesuree de chaque melange
    const float wi = juce::jlimit (0.0f, 1.0f, wave) * (float) (numWaveRms - 1);
    const int w0 = juce::jmin ((int) wi, numWaveRms - 2);
    const float rmsW = waveRms[w0] + (waveRms[w0 + 1] - waveRms[w0]) * (wi - (float) w0);
    const float rmGain = 0.7071f / juce::jmax (0.2f, rmsW);

    float* ch[2] = { buf.getWritePointer (0), nCh > 1 ? buf.getWritePointer (1) : nullptr };
    const float twoPi = juce::MathConstants<float>::twoPi;
    const float fs = (float) sr;
    const float logMin = std::log (0.1f), logSpan = std::log (23900.0f);
    static const float kQ[3] = { 1.9319f, 1.4142f, 0.5176f };          // 1/Q des trois cellules (Butterworth 6e ordre)

    for (int s = 0; s < n; ++s)
    {
        // pedale d'expression : rampe puis lissage a 2 poles
        if (exprRemain > 0) { if (--exprRemain == 0) exprCur = exprTarget; else exprCur += exprStep; }
        exprS1 += exprK * (exprCur - exprS1);
        exprS2 += exprK * (exprS1 - exprS2);
        const float e = inv ? 1.0f - exprS2 : exprS2;

        const float logF = freqSm.getNextValue();
        const float f = std::exp (exprRing ? logMin + coarse * e * logSpan : logF);
        const float b = blendSm.getNextValue();
        const float fc = cutSm.getNextValue();
        const float gT = std::tan (juce::MathConstants<float>::pi * fc / fs);
        float a1[3];
        for (int k = 0; k < 3; ++k) a1[k] = 1.0f / (1.0f + gT * (gT + kQ[k]));
        const float act = activeSm.getNextValue();
        const float baseSm = psBaseSm.getNextValue();
        const float baseS = exprPs ? toeSemis * e : baseSm;
        const float dep = depthSm.getNextValue();

        const float xin[2] = { ch[0][s], nCh > 1 ? ch[1][s] : 0.0f };
        const float monoIn = nCh > 1 ? 0.5f * (xin[0] + xin[1]) : xin[0];
        tuneBuf[(size_t) (tuneWrite & (tuneSize - 1))] = monoIn;
        ++tuneWrite;

        const float dt = f / fs;
        carrierPhase += dt; carrierPhase -= std::floor (carrierPhase);
        lfoPhase += lfoRate / fs; lfoPhase -= std::floor (lfoPhase);

        const float rmCar = rm ? morphWave (carrierPhase, dt, wave) * rmGain : 0.0f;
        float cH = 0.0f, sH = 0.0f;
        if (ssb)
        {
            const float a = twoPi * carrierPhase;
            cH = (std::cos (a) + w2 * std::cos (2.0f * a) + w3 * std::cos (3.0f * a)) * hNorm;
            sH = (std::sin (a) + w2 * std::sin (2.0f * a) + w3 * std::sin (3.0f * a)) * hNorm;
        }

        float aPh = 0.0f;
        if (ph)
        {
            phLfoPhase += phRate / fs; phLfoPhase -= std::floor (phLfoPhase);
            const float l = morphWave (phLfoPhase, phRate / fs, wave);
            const float fcp = juce::jlimit (40.0f, 0.45f * fs, phCenter * std::pow (2.0f, 2.0f * phDepth * l));
            const float tn = std::tan (juce::MathConstants<float>::pi * fcp / fs);
            aPh = (tn - 1.0f) / (tn + 1.0f);
        }

        float g1 = 0.0f, g2 = 0.0f, d1 = 2.0f, d2 = 2.0f;
        if (ps)
        {
            const float lfoV = modOn ? morphWave (lfoPhase, lfoRate / fs, wave) : 0.0f;
            const float ratio = std::pow (2.0f, (baseS + dep * lfoV) / 12.0f);
            const float slip = 1.0f - ratio;
            float d[2], gg[2];
            for (int k = 0; k < 2; ++k)
            {
                psPh[k] += slip / psW[k];
                const bool wrapped = psPh[k] >= 1.0f || psPh[k] < 0.0f;
                if (wrapped)
                {
                    // this tap is silent here: take the new window, and re-lock it half a cycle
                    // away from the other tap so both read whole periods apart (no phase cancelling)
                    psPh[k] -= std::floor (psPh[k]);
                    psW[k] = psTargetW;
                    float o = psPh[1 - k] + 0.5f; o -= std::floor (o);
                    float er = psPh[k] - o; er -= std::floor (er + 0.5f);
                    if (std::abs (er) < 0.15f) psPh[k] = o;
                }
                d[k]  = 2.0f + psPh[k] * psW[k];
                gg[k] = 0.5f - 0.5f * std::cos (twoPi * psPh[k]);
            }
            const float norm = 1.0f / juce::jmax (0.3f, gg[0] + gg[1]);
            d1 = d[0]; d2 = d[1]; g1 = gg[0] * norm; g2 = gg[1] * norm;
        }

        const int nProc = split ? 1 : nCh;
        float wetOut[2] = { 0.0f, 0.0f }, altOut = 0.0f;
        for (int c = 0; c < nProc; ++c)
        {
            auto& st = chans[c];
            const float x = split ? monoIn : xin[c];

            float ringSum = 0.0f, alt = 0.0f; int nRing = 0;
            if (rm) { ringSum += x * rmCar; ++nRing; }
            if (ssb)
            {
                float a = x, q = x;
                for (int k = 0; k < 4; ++k) { a = st.p1[k].process (a); q = st.p2[k].process (q); }
                const float i = st.z1; st.z1 = a;
                const float up = i * cH + q * sH, lo = i * cH - q * sH;   // 3.3.0 : UB / LB remis dans le bon sens
                if (ub) { ringSum += up; ++nRing; }
                if (lb) { ringSum += lo; ++nRing; }
                if (ssbSplit) alt = ub ? lo : up;                 // l'autre bande, pour la sortie droite
            }
            float ring = nRing > 0 ? ringSum / (float) nRing : 0.0f;
            if (ringAny && lpfOn)
            {
                for (int k = 0; k < 3; ++k) ring = st.f[k].lp (ring, gT, a1[k]);
                if (ssbSplit) for (int k = 0; k < 3; ++k) alt = st.fa[k].lp (alt, gT, a1[k]);
            }

            float psOut = 0.0f;
            auto& pb = psBuf[c];
            pb[(size_t) psPos] = x;
            if (ps)
            {
                auto rd = [&] (float delay) {
                    const float rp = (float) psPos - delay;
                    const int i0 = (int) std::floor (rp);
                    const float fr = rp - (float) i0;
                    const float va = pb[(size_t) (i0 & psMask)], vb = pb[(size_t) ((i0 + 1) & psMask)];
                    return va + fr * (vb - va);
                };
                psOut = rd (d1) * g1 + rd (d2) * g2;
            }

            float phOut = 0.0f;
            if (ph)
            {
                float v = x + 0.4f * phFb[c];
                for (int k = 0; k < 6; ++k)
                {
                    const float y = aPh * v + phS[c][k];
                    phS[c][k] = v - aPh * y;
                    v = y;
                }
                phFb[c] = v; phOut = v;
            }

            const int count = (ringAny ? 1 : 0) + (ps ? 1 : 0) + (ph ? 1 : 0);
            wetOut[c] = count == 0 ? x : (ring + psOut + phOut) / std::sqrt ((float) count);
            if (c == 0) altOut = alt;
        }
        if (split) psBuf[1][(size_t) psPos] = xin[1];

        if (! split)
        {
            for (int c = 0; c < nCh; ++c)
            {
                const float processed = xin[c] * (1.0f - b) + wetOut[c] * b;
                ch[c][s] = xin[c] + (processed - xin[c]) * act;
            }
        }
        else
        {
            const float pL = xin[0] * (1.0f - b) + wetOut[0] * b;
            const float pR = ssbSplit ? xin[1] * (1.0f - b) + altOut * b : xin[1];
            ch[0][s] = xin[0] + (pL - xin[0]) * act;
            ch[1][s] = xin[1] + (pR - xin[1]) * act;
        }
        psPos = (psPos + 1) & psMask;
    }
    exprShown.store (inv ? 1.0f - exprS2 : exprS2, std::memory_order_relaxed);
    sampleClock += n;

    // pitch tracking: locks the pitch-shifter window to the played note (clean sub / octave up),
    // and feeds the continuous tuning of the ring-modulator carrier
    const bool ringTune = tuning.load() && (modes & (kRM | kUB | kLB)) != 0;
    if (ps || ringTune)
    {
        tuneCounter += n;
        if (tuneCounter >= 1024)
        {
            const int elapsed = tuneCounter;
            tuneCounter = 0;
            const float f0 = detectPitch();
            if (ps)
            {
                if (f0 > 0.0f)
                {
                    const float T = (float) sr / f0;
                    const float m = std::ceil ((float) psWin / (2.0f * T));
                    psTargetW = juce::jlimit ((float) psWin, (float) (psMask - 8), 2.0f * m * T);
                    psHold = (int) (0.3 * sr);
                }
                else if (psHold > 0)
                {
                    psHold -= elapsed;
                    if (psHold <= 0) psTargetW = (float) psWin;   // chords / silence: fixed window
                }
            }
            if (ringTune && f0 > 0.0f)
            {
                tunedHz = f0; tunedActive = true;
                tunedCoarse = coarse; tunedFine = fine;
            }
        }
    }
}

// ------------------------------------------------------------------ presets
void RingProcessor::setParamValue (const juce::String& id, float v)
{
    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

PresetData RingProcessor::captureCurrent() const
{
    PresetData d;
    d.blend = pBlend->load(); d.wave = pWave->load(); d.filter = pFilter->load();
    d.fine = pFine->load();   d.coarse = pCoarse->load(); d.modes = getModes();
    d.tunedHz = tunedActive.load() ? tunedHz.load() : 0.0f;
    return d;
}

void RingProcessor::applyPresetData (const PresetData& p)
{
    setParamValue ("blend", p.blend);  setParamValue ("wave", p.wave);   setParamValue ("filter", p.filter);
    setParamValue ("fine", p.fine);    setParamValue ("coarse", p.coarse);
    setParamValue ("rm", (p.modes & kRM) ? 1.0f : 0.0f); setParamValue ("ub", (p.modes & kUB) ? 1.0f : 0.0f);
    setParamValue ("lb", (p.modes & kLB) ? 1.0f : 0.0f); setParamValue ("ps", (p.modes & kPS) ? 1.0f : 0.0f);
    setParamValue ("ph", (p.modes & kPH) ? 1.0f : 0.0f);
    tunedCoarse = p.coarse; tunedFine = p.fine;
    tunedHz = p.tunedHz;
    tunedActive = p.tunedHz > 0.0f;
}

void RingProcessor::loadPreset (int slot)
{
    slot = juce::jlimit (0, 9, slot);
    currentSlot = slot;
    setParamValue ("preset", (float) slot);
    if (slot > 0) applyPresetData (userPresets[slot - 1]);
    extra = -1; ++presetCounter;
}

void RingProcessor::setExtra (int e)
{
    currentSlot = 0; setParamValue ("preset", 0.0f);
    extra = e; extraRef = captureCurrent(); ++presetCounter;
}

// presets du dossier : reglages de la pedale (ni bypass, ni footswitch, ni numero de preset) et accordage
void RingProcessor::writePreset (juce::XmlElement& x) const
{
    NineHandsPresets::writeParameters (*this, x, { "active", "presetfsw", "preset", "expr" });
    x.setAttribute ("tunedHz", (double) (tunedActive.load() ? tunedHz.load() : 0.0f));
}

void RingProcessor::readPreset (const juce::XmlElement& x)
{
    NineHandsPresets::readParameters (*this, x, { "active", "presetfsw", "preset", "expr" });
    tunedCoarse = pCoarse->load(); tunedFine = pFine->load();
    tunedHz = (float) x.getDoubleAttribute ("tunedHz", 0.0);
    tunedActive = tunedHz.load() > 0.0f;
}

juce::String RingProcessor::presetLine() const
{
    const bool edited = isPresetDirty();
    if (extra == extraFolder) return presets.line (edited ? NineHandsPresets::editedIndex : NineHandsPresets::userIndex, 0, [] (int) { return juce::String(); });
    if (extra >= 0) return juce::String (factoryNames[extra]) + (edited ? " *" : "");
    if (currentSlot < 1) return "Live knobs";
    return juce::String (currentSlot) + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
             + (isSlotFactory (currentSlot) ? juce::String (factoryNames[currentSlot - 1]) : "Preset " + juce::String (currentSlot)) + (edited ? " *" : "");
}

void RingProcessor::requestNextPreset()
{
    loadPreset (currentSlot >= 9 ? 0 : currentSlot + 1);   // after preset 9: live knobs, then preset 1 again
}

bool RingProcessor::isPresetDirty() const
{
    if (currentSlot < 1 && extra < 0) return false;
    const auto& p = extra >= 0 ? extraRef : userPresets[currentSlot - 1];
    const auto c = captureCurrent();
    auto d = [] (float a, float b) { return std::abs (a - b) > 0.002f; };
    return d (c.blend, p.blend) || d (c.wave, p.wave) || d (c.filter, p.filter)
        || d (c.fine, p.fine) || d (c.coarse, p.coarse) || c.modes != p.modes;
}

bool RingProcessor::isSlotFactory (int slot) const
{
    if (slot < 1 || slot > 9) return false;
    const auto& p = userPresets[slot - 1];
    const auto f = factoryPreset (slot - 1);
    auto d = [] (float a, float b) { return std::abs (a - b) > 0.002f; };
    return ! (d (p.blend, f.blend) || d (p.wave, f.wave) || d (p.filter, f.filter) || d (p.fine, f.fine) || d (p.coarse, f.coarse) || p.modes != f.modes);
}

void RingProcessor::saveUserPreset (int slot)
{
    if (slot < 1 || slot > 9) return;
    userPresets[slot - 1] = captureCurrent();
    writeUserPresetsToDisk();
    lastSaveMs = juce::Time::getMillisecondCounter();
    ++presetCounter;
}

void RingProcessor::restoreFactoryPreset (int slot)
{
    if (slot < 1 || slot > 9) return;
    userPresets[slot - 1] = factoryPreset (slot - 1);
    writeUserPresetsToDisk();
    if (currentSlot == slot) applyPresetData (userPresets[slot - 1]);
}

void RingProcessor::restoreAllFactory()
{
    for (int i = 0; i < 9; ++i) userPresets[i] = factoryPreset (i);
    writeUserPresetsToDisk();
    if (currentSlot > 0) applyPresetData (userPresets[currentSlot - 1]);
}

void RingProcessor::cycleModes()
{
    static const int order[] = { kRM, kUB, kLB, kRM | kUB, kUB | kLB, kRM | kLB, kRM | kUB | kLB, kPS, kPH };
    const int cur = getModes();
    int next = order[0];
    for (int i = 0; i < 9; ++i) if (order[i] == cur) { next = order[(i + 1) % 9]; break; }
    setParamValue ("rm", (next & kRM) ? 1.0f : 0.0f); setParamValue ("ub", (next & kUB) ? 1.0f : 0.0f);
    setParamValue ("lb", (next & kLB) ? 1.0f : 0.0f); setParamValue ("ps", (next & kPS) ? 1.0f : 0.0f);
    setParamValue ("ph", (next & kPH) ? 1.0f : 0.0f);
}

juce::File RingProcessor::getPresetFile()
{
    // dossier de la marque (Nine Hands DSP/Ring Think) ; les presets de l'ancien dossier sont repris une fois
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    auto dir = base.getChildFile ("Nine Hands DSP").getChildFile ("Ring Think");
    dir.createDirectory();
    auto f = dir.getChildFile ("user_presets.xml");
    const auto old = base.getChildFile ("WigaRingThink").getChildFile ("user_presets.xml");
    if (! f.existsAsFile() && old.existsAsFile()) old.copyFileTo (f);
    return f;
}

void RingProcessor::loadUserPresetsFromDisk()
{
    auto f = getPresetFile();
    if (! f.existsAsFile()) return;
    if (auto xml = juce::parseXML (f))
        for (auto* e : xml->getChildIterator())
        {
            const int slot = e->getIntAttribute ("slot", 0);
            if (slot < 1 || slot > 9) continue;
            auto& p = userPresets[slot - 1];
            p.blend = (float) e->getDoubleAttribute ("blend", p.blend);
            p.wave = (float) e->getDoubleAttribute ("wave", p.wave);
            p.filter = (float) e->getDoubleAttribute ("filter", p.filter);
            p.fine = (float) e->getDoubleAttribute ("fine", p.fine);
            p.coarse = (float) e->getDoubleAttribute ("coarse", p.coarse);
            p.modes = e->getIntAttribute ("modes", p.modes);
            p.tunedHz = (float) e->getDoubleAttribute ("tunedHz", 0.0);
        }
}

void RingProcessor::writeUserPresetsToDisk()
{
    juce::XmlElement root ("PRESETS");
    for (int i = 0; i < 9; ++i)
    {
        auto* e = root.createNewChildElement ("P");
        const auto& p = userPresets[i];
        e->setAttribute ("slot", i + 1);
        e->setAttribute ("blend", (double) p.blend); e->setAttribute ("wave", (double) p.wave);
        e->setAttribute ("filter", (double) p.filter); e->setAttribute ("fine", (double) p.fine);
        e->setAttribute ("coarse", (double) p.coarse); e->setAttribute ("modes", p.modes);
        e->setAttribute ("tunedHz", (double) p.tunedHz);
    }
    getPresetFile().replaceWithText (root.toString());
}

void RingProcessor::parameterChanged (const juce::String& id, float v)
{
    if (id == "preset") { pendingPreset = (int) std::lround (v); }
}

void RingProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index > 9) return;
    // some hosts re-send a program number while a project is being restored: never let that overwrite the saved sound
    if (juce::Time::getMillisecondCounter() - programLockStart < 2500) return;
    currentProgram = index;
    pendingProgram = index;
}

void RingProcessor::loadFactorySound (int index)
{
    if (index < 0 || index > 9) return;
    currentProgram = index;
    pendingProgram = index;
}

void RingProcessor::timerCallback()
{
    // anti-gel : valeurs MIDI des potards et boutons transmises a l'hote ici (thread de messages)
    for (int i = 0; i < numQueued; ++i)
        if (pendingSet[i].exchange (false, std::memory_order_acquire))
            if (auto* prm = apvts.getParameter (learnDef (i).id))
                prm->setValueNotifyingHost (prm->convertTo0to1 (pendingValue[i].load (std::memory_order_relaxed)));
    if (pendingExprSet.exchange (false))
        if (auto* prm = apvts.getParameter ("expr"))
            prm->setValueNotifyingHost (pendingExprValue.load());
    if (pendingToggle.exchange (false))
        setParamValue ("active", pActive->load() > 0.5f ? 0.0f : 1.0f);
    if (pendingNext.exchange (false))
        requestNextPreset();
    const int prog = pendingProgram.exchange (-1);
    if (prog >= 0)
    {
        applyPresetData (factoryPreset (prog));
        setExtra (prog);
    }
    const int v = pendingPreset.exchange (-1);
    if (v >= 0 && v != currentSlot) loadPreset (v);
}

// ------------------------------------------------------------------ state
juce::AudioProcessorEditor* RingProcessor::createEditor() { return new RingEditor (*this); }

void RingProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    apvts.state.setProperty ("ccPreset", ccMap[lPresetFsw].load(), nullptr);      // anciennes cles (projets < 2.4)
    apvts.state.setProperty ("notePreset", notePreset.load(), nullptr);
    apvts.state.setProperty ("ccBypass", ccMap[lBypass].load(), nullptr);
    for (int i = 0; i < numLearn; ++i)
        apvts.state.setProperty (juce::String ("cc_") + learnDef (i).id, ccMap[i].load(), nullptr);
    apvts.state.setProperty ("noteBypass", noteBypass.load(), nullptr);
    apvts.state.setProperty ("tunedHz", (double) tunedHz.load(), nullptr);
    apvts.state.setProperty ("tunedActive", tunedActive.load(), nullptr);
    apvts.state.setProperty ("extraPreset", extra, nullptr);
    apvts.state.setProperty ("extraEdited", extra >= 0 && isPresetDirty(), nullptr);
    presets.store (apvts.state);
    apvts.state.setProperty ("bypassLatching", bypassLatching.load(), nullptr);
    apvts.state.setProperty ("stereoMode", stereoMode.load(), nullptr);
    apvts.state.setProperty ("exprOn", exprOn.load(), nullptr);
    apvts.state.setProperty ("exprInvert", exprInvert.load(), nullptr);
    apvts.state.setProperty ("exprMin", exprMin.load(), nullptr);
    apvts.state.setProperty ("exprMax", exprMax.load(), nullptr);
    if (auto xml = apvts.copyState().createXml()) { ownSize.save (*xml); copyXmlToBinary (*xml, dest); }
}

void RingProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            ownSize.load (*xml);
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            // assignations MIDI Learn (-1 = non assigne ; projet < 2.4 : seulement ccPreset / ccBypass)
            learnTarget = -1;
            for (int i = 0; i < numLearn; ++i)
            {
                const juce::var legacy = i == lPresetFsw ? apvts.state.getProperty ("ccPreset", -1)
                                       : i == lBypass    ? apvts.state.getProperty ("ccBypass", -1)
                                                         : juce::var (learnDef (i).defaultCC);
                ccMap[i].store (juce::jlimit (-1, 127, (int) apvts.state.getProperty (juce::String ("cc_") + learnDef (i).id, legacy)));
            }
            notePreset = (int) apvts.state.getProperty ("notePreset", -1);
            noteBypass = (int) apvts.state.getProperty ("noteBypass", -1);
            tunedHz = (float) (double) apvts.state.getProperty ("tunedHz", 0.0);
            tunedActive = (bool) apvts.state.getProperty ("tunedActive", false);
            tunedCoarse = pCoarse->load(); tunedFine = pFine->load();
            currentSlot = (int) std::lround (pPreset->load());
            programLockStart = juce::Time::getMillisecondCounter();
            bypassLatching = (bool) apvts.state.getProperty ("bypassLatching", false);
            // projets d'avant 3.3.0 : on garde leur son (deux voies identiques)
            stereoMode = juce::jlimit (0, 1, (int) apvts.state.getProperty ("stereoMode", 1));
            exprOn = (bool) apvts.state.getProperty ("exprOn", false);
            exprInvert = (bool) apvts.state.getProperty ("exprInvert", true);
            exprMin = juce::jlimit (0, 127, (int) apvts.state.getProperty ("exprMin", 127));
            exprMax = juce::jlimit (0, 127, (int) apvts.state.getProperty ("exprMax", 0));
            midiPresetDown = false; midiBypassHeld = false; tuning = false;
            setParamValue ("presetfsw", 0.0f);                // never restore a stuck footswitch
            extra = juce::jlimit (-1, extraFolder, (int) apvts.state.getProperty ("extraPreset", -1));
            if (currentSlot > 0 || (extra > 9 && extra != extraFolder)) extra = -1;
            presets.restore (apvts.state, isFolderPreset() ? NineHandsPresets::userIndex : 0);
            extraRef = captureCurrent();
            if ((bool) apvts.state.getProperty ("extraEdited", false)) extraRef.blend = -1.0f;      // deja modifie dans le projet
            ++presetCounter;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RingProcessor(); }
