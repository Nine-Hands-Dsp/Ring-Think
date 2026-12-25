#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <vector>
#include "NineHandsPresets.h"

enum ModeBits { kRM = 1, kUB = 2, kLB = 4, kPS = 8, kPH = 16 };
enum class MidiTarget { None = 0, PresetFsw = 1, Bypass = 2 };

struct PresetData
{
    float blend = 0.6f, wave = 0.25f, filter = 0.8f, fine = 0.5f, coarse = 0.8f;   // = factory "Ring Mod"
    int modes = kRM;
    float tunedHz = 0.0f;
};

class RingProcessor : public juce::AudioProcessor,
                      private juce::AudioProcessorValueTreeState::Listener,
                      private juce::Timer
{
public:
    RingProcessor();
    ~RingProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Ring Think"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Host-visible factory programs (the preset menu of the DAW)
    int getNumPrograms() override { return 10; }      // 9 preset slots + the factory Phaser sound
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override { return factoryNames[juce::jlimit (0, 9, index)]; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- presets ----
    static const char* const factoryNames[10];
    static PresetData factoryPreset (int index0to9);   // 0-8 = preset slots 1-9, 9 = Phaser
    int  getCurrentSlot() const { return currentSlot; }
    void loadPreset (int slot0to9);          // 0 = unload (live knobs)
    void loadFactorySound (int index0to9);   // applies a factory sound without touching the 9 user slots
    void saveUserPreset (int slot1to9);
    void restoreFactoryPreset (int slot1to9);
    void restoreAllFactory();
    bool isPresetDirty() const;
    bool isSlotFactory (int slot1to9) const;   // le preset n'a pas ete reenregistre : on peut afficher son nom d'usine
    void requestNextPreset();
    juce::String presetLine() const;           // texte de la barre de presets

    // presets du dossier choisi (NineHandsPresets.h), en plus des 9 presets de la pedale
    NineHandsPresets::Library presets { JucePlugin_Name, [this] (juce::XmlElement& x) { writePreset (x); }, [this] (const juce::XmlElement& x) { readPreset (x); },
                                        [this] { setExtra (extraFolder); }, [] (NineHandsPresets::Library& l) { l.importSlots (l.appData().getChildFile ("Ring Think").getChildFile ("UserPresets.xml")); } };
    bool isFolderPreset() const { return extra == extraFolder; }        // dernier preset charge = un preset du dossier
    int  getFactorySound() const { return extra >= 0 && extra < 10 ? extra : -1; }      // son d'usine charge par le menu
    std::atomic<int> presetCounter { 0 };      // +1 a chaque preset charge : la fenetre affiche son nom tout de suite
    void cycleModes();
    int  getModes() const;
    juce::uint32 lastSaveMs = 0;

    // ---- tune / midi ----
    bool  isTuning() const { return tuning.load(); }
    bool  isTunedActive() const { return tunedActive.load(); }
    float getTunedHz() const { return tunedHz.load(); }
    void startMidiLearn (MidiTarget t) { learnTarget = t == MidiTarget::PresetFsw ? lPresetFsw : (t == MidiTarget::Bypass ? lBypass : -1); }
    void cancelMidiLearn() { learnTarget = -1; }
    bool isBypassLatching() const { return bypassLatching.load(); }
    void setBypassLatching (bool b) { bypassLatching = b; }
    std::atomic<int> uiScaleIdx { -1 };       // taille choisie au menu de cette instance (-1 = taille par defaut), 0..2 = 60 / 75 / 100 %
    MidiTarget getLearnTarget() const
    {
        const int lt = learnTarget.load();
        return lt == lPresetFsw ? MidiTarget::PresetFsw : (lt == lBypass ? MidiTarget::Bypass : MidiTarget::None);
    }
    void clearMidi (MidiTarget t);
    juce::String getMidiDescription (MidiTarget t) const;

    // v2.4 MIDI Learn : toutes les commandes de la facade (clic droit sur la commande)
    // les 5 potards et les 5 boutons de mode sont aussi l'ordre de la file anti-gel (pendingValue / pendingSet)
    enum LearnType { learnContinuous, learnToggle, learnSelector, learnFootswitch };
    struct LearnDef { const char* id; const char* name; int defaultCC; int type; int positions; };
    enum { lPresetKnob = 10, lPresetFsw = 11, lBypass = 12, lExpr = 13 };
    static constexpr int numLearn = 14;
    static bool isFootswitchLearn (int i) { return i == lPresetFsw || i == lBypass; }

    // sorties : 0 = stereo comme la pedale (effet a gauche / sec a droite, bandes separees en UB / LB), 1 = deux voies identiques
    std::atomic<int> stereoMode { 0 };
    // pedale d'expression (MIDI Learn) : active, sens inverse par defaut
    std::atomic<bool> exprOn { false }, exprInvert { true };
    float getExprPosition() const { return exprShown.load(); }   // 0..1 apres inversion (affichage)
    void resetExprTravel() { exprMin = 127; exprMax = 0; }

    // lois des commandes (partagees avec la ligne d'etat)
    static float carrierHz (float coarse, float fine) { return juce::jlimit (0.05f, 4000.0f, 0.1f * std::pow (23900.0f, coarse) * (1.0f + (fine - 0.5f) * 0.66f)); }
    static float filterHz (float f)  { return 20.0f * std::pow (1000.0f, f); }
    static bool  filterOff (float f) { return f >= 0.985f; }
    static float psRateHz (float f)  { return f > 0.02f ? 0.1f * std::pow (5000.0f, (f - 0.02f) / 0.98f) : 0.0f; }
    static float psSemis (float coarse, float fine, bool modOn) { return std::round ((coarse - 0.5f) * 48.0f) + (modOn ? 0.0f : (fine - 0.5f) * 2.0f); }
    static float phaserRateHz (float f) { return 0.05f * std::pow (200.0f, f); }
    static float phaserCenterHz (float c) { return 200.0f * std::pow (20.0f, c); }
    static bool  fineExprZone (float fine) { return fine <= 0.02f; }
    static juce::String waveName (float w)
    {
        if (w < 0.125f) return "Square";
        if (w < 0.375f) return "Sine";
        if (w < 0.5f)   return "Ramp Down";
        if (w < 0.75f)  return "Ramp Up";
        return "Triangle";
    }
    static const LearnDef& learnDef (int i);
    std::atomic<int> ccMap[numLearn];            // numero de CC de chaque commande, -1 = non assigne
    std::atomic<int> learnTarget { -1 };         // commande en attente d'un CC (-1 = pas de learn)
    std::atomic<int> lastLearned { -1 };         // derniere commande apprise (lue et remise a -1 par la fenetre)
    void resetMidiMap();
    void clearLearn (int i);
    juce::String learnAssignText (int i) const;  // "CC n", "Note n" ou "none"

    void setParamValue (const juce::String& id, float value);

    juce::AudioProcessorValueTreeState apvts;

private:
    struct AP {
        float a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float process (float x) { float y = a2 * (x + y2) - x2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    };
    // passe-bas 2 poles (TPT) : trois en serie = 36 dB/octave (Butterworth 6e ordre)
    struct SVF {
        float ic1 = 0, ic2 = 0;
        float lp (float x, float g, float a1)
        {
            const float a2 = g * a1, a3 = g * a2;
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            return v2;
        }
    };
    struct Chan {
        AP p1[4], p2[4];
        float z1 = 0;
        SVF f[3], fa[3];      // filtre de la sortie principale, filtre de la bande opposee (sorties separees)
    };
    void resetDsp();

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;   // 60 Hz, message thread: does every host call queued by the audio thread
    bool handleMidi (juce::MidiBuffer&);   // returns true if a PRESET/TUNE press arrived in this block
    float detectPitch();
    void applyPresetData (const PresetData&);
    PresetData captureCurrent() const;
    static juce::File getPresetFile();
    void loadUserPresetsFromDisk();
    void writeUserPresetsToDisk();
    void writePreset (juce::XmlElement&) const;
    void readPreset (const juce::XmlElement&);
    void setExtra (int e);                     // son charge hors des 9 presets de la pedale

    Chan chans[2];
    double sr = 44100.0;
    float carrierPhase = 0.f, lfoPhase = 0.f;
    // pitch shifter: two crossfaded read taps, window locked to a multiple of the played note's period
    float psPh[2] = { 0.f, 0.5f }, psW[2] = { 1920.f, 1920.f };
    float psTargetW = 1920.f;
    int psHold = 0;
    std::vector<float> psBuf[2];
    int psMask = 0, psPos = 0, psWin = 1024;

    juce::SmoothedValue<float> freqSm, blendSm, cutSm, psBaseSm, depthSm, activeSm;

    static constexpr int tuneSize = 4096;
    std::vector<float> tuneBuf, tuneWork, yinD;
    int tuneWrite = 0, tuneCounter = 0;

    std::atomic<float> *pBlend, *pWave, *pFilter, *pFine, *pCoarse, *pRM, *pUB, *pLB, *pPS, *pPH, *pActive, *pFsw, *pPreset;

    bool prevDown = false;
    double holdSamples = 0.0;
    std::atomic<bool> tuning { false }, tunedActive { false };
    std::atomic<float> tunedHz { 0.f };
    float tunedCoarse = 0.f, tunedFine = 0.f;

    std::atomic<bool> midiPresetDown { false }, midiBypassHeld { false }, bypassLatching { false };
    float phS[2][6] = {};
    float phFb[2] = { 0.f, 0.f };
    float phLfoPhase = 0.f;
    // footswitches : CC dans ccMap[lPresetFsw] / ccMap[lBypass], ou note MIDI
    std::atomic<int> notePreset { -1 }, noteBypass { -1 };

    // anti-gel : valeurs envoyees par le MIDI (thread audio), transmises a l'hote par le timer
    static constexpr int numQueued = 10;
    std::atomic<float> pendingValue[numQueued];
    std::atomic<bool>  pendingSet[numQueued];
    std::atomic<float>* queuedPtr[numQueued] {};
    float eff (int q) const   // valeur en file (MIDI pas encore transmis) sinon valeur du parametre
    {
        return pendingSet[q].load (std::memory_order_acquire) ? pendingValue[q].load (std::memory_order_relaxed)
                                                               : queuedPtr[q]->load (std::memory_order_relaxed);
    }

    // pedale d'expression : rampe sur l'intervalle entre deux CC, puis lissage a 2 poles ; course apprise
    std::atomic<float>* pExpr = nullptr;
    std::atomic<float> pendingExprValue { 0.0f }, exprShown { 0.0f };
    std::atomic<bool> pendingExprSet { false }, pendingExprLearned { false };
    std::atomic<int> exprMin { 127 }, exprMax { 0 };
    float exprCur = 0.f, exprTarget = 0.f, exprStep = 0.f, exprS1 = 0.f, exprS2 = 0.f, exprK = 0.01f;
    int exprRemain = 0;
    juce::int64 sampleClock = 0, lastExprCC = -1, lastExprMidi = -1000000;
    void exprRampTo (float target, int samples);

    static constexpr int numWaveRms = 65;
    static float waveRms[numWaveRms];   // valeur efficace de chaque position de WAVE (meme niveau pour toutes les formes)
    bool idle = true;          // effet coupe (bypass termine) : memoires remises a zero au retour
    std::atomic<bool> pendingNext { false }, pendingToggle { false };
    std::atomic<int> pendingPreset { -1 }, pendingProgram { -1 };
    int currentSlot = 0, currentProgram = 0;
    juce::uint32 programLockStart = 0;
    PresetData userPresets[9];
    static constexpr int extraFolder = 100;
    int extra = -1;                            // -1 = preset de la pedale ou potards libres, 0..9 = son d'usine, 100 = preset du dossier
    PresetData extraRef;                       // ses reglages, pour savoir s'il a ete modifie

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RingProcessor)
};
