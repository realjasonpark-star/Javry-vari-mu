#pragma once

#include <atomic>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JavryVariMuDsp.h"

//==============================================================================
/**
    Javry Vari-Mu v1.1.0 - dedicated M-S mastering variable-bias (vari-mu)
    tube compressor (VST3).

    A 2U dark-navy brushed-steel rack faceplate: two 70 % warm back-lit ivory
    VU gain-reduction meters (0..16 dB, 0 at right, 12..16 brown zone; left
    meter = Mid GR, right meter = Side GR), an expanded charcoal centre plate
    with ten satin-titanium CNC knobs (MID RECOVERY, MID OUTPUT, DUAL INPUT,
    SIDE OUTPUT, SIDE RECOVERY / MID THRESHOLD, MID ATTACK, DRY / WET,
    SIDE ATTACK, SIDE THRESHOLD) and one row of four metal toggles (LINK,
    HP SC - 100 Hz, STD / T-BAR, BYPASS) each with a soft LED.

    Signal flow (fixed, no mode switches):
      input L/R -> M-S encode (Mid = (L+R)/2 -> Left path, Side = (L-R)/2 ->
      Right path) -> independent (LINK off) or stereo-linked (LINK on) vari-mu
      compression (COMPRESS always) -> M-S decode (L = M+S, R = M-S) -> output.

    DSP (all in JavryVariMuDsp.h, juce-free, 64-bit double precision):
      variable-bias soft-plus tube gain cell driven by a 12AL5 feedback
      side-chain detector (2 ms fast RMS + 6 ms level smoothing), 8x linear-phase
      half-band FIR oversampling, nickel stacked-core transformer flux +
      hysteresis + HF loss on input and output, Javry Class-A 6-harmonic glue
      shaper, 2.5 Hz DC blocker, 100 Hz 2nd-order HP SC, DRY/WET, hard-wire
      BYPASS.  (COMPRESS only; AUTO GAIN removed in v1.1.)

    Parameters (APVTS ids):
      dualInput, thresholdL (Mid Threshold), thresholdR (Side Threshold),
      attackL (Mid Attack), attackR (Side Attack), recoveryL (Mid Recovery),
      recoveryR (Side Recovery), outputL (Mid Output), outputR (Side Output),
      mix (Dry / Wet), hpSidechain (HP SC - 100 Hz), link, tbar (STD / T-BAR),
      bypass
*/
class JavryVariMuAudioProcessor final : public juce::AudioProcessor
{
public:
    //==============================================================================
    JavryVariMuAudioProcessor();
    ~JavryVariMuAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Parameter ids (L = Mid path, R = Side path)
    static constexpr const char* paramDualInput  = "dualInput";
    static constexpr const char* paramThresholdL = "thresholdL";   // Mid Threshold
    static constexpr const char* paramThresholdR = "thresholdR";   // Side Threshold
    static constexpr const char* paramAttackL    = "attackL";      // Mid Attack
    static constexpr const char* paramAttackR    = "attackR";      // Side Attack
    static constexpr const char* paramRecoveryL  = "recoveryL";    // Mid Recovery
    static constexpr const char* paramRecoveryR  = "recoveryR";    // Side Recovery
    static constexpr const char* paramOutputL    = "outputL";      // Mid Output
    static constexpr const char* paramOutputR    = "outputR";      // Side Output
    static constexpr const char* paramMix        = "mix";          // Dry / Wet
    static constexpr const char* paramHpSc       = "hpSidechain";  // HP SC - 100 Hz
    static constexpr const char* paramLink       = "link";         // LINK
    static constexpr const char* paramBypass     = "bypass";       // BYPASS
    static constexpr const char* paramTbar       = "tbar";         // STD / T-BAR

    static constexpr int maxChannels = jvm::JavryVariMuDsp::kMaxChannels;

    /** Holds every parameter (automation + presets through the DAW state). */
    juce::AudioProcessorValueTreeState apvts;

    //==============================================================================
    // Live information for the editor (safe to call from the message thread)
    // ch 0 = Mid gain reduction (left VU meter), ch 1 = Side gain reduction (right VU)
    float  getMeterGrDb (int ch)      const noexcept { return dsp.getMeterGrDb (ch); }
    float  getGainReductionDb (int ch) const noexcept { return dsp.getGainReductionDb (ch); }
    int    getOversamplingFactor()    const noexcept { return dsp.getOversamplingFactor(); }
    double getInternalSampleRate()    const noexcept { return dsp.getInternalSampleRate(); }
    int    getLatencySamplesDsp()     const noexcept { return dsp.getLatencySamples(); }
    bool   isDspPrepared()            const noexcept { return dsp.isPrepared(); }
    double getCurrentSampleRate()     const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }

private:
    //==============================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    std::atomic<float>* dualInputParam  = nullptr;
    std::atomic<float>* thresholdLParam = nullptr;
    std::atomic<float>* thresholdRParam = nullptr;
    std::atomic<float>* attackLParam    = nullptr;
    std::atomic<float>* attackRParam    = nullptr;
    std::atomic<float>* recoveryLParam  = nullptr;
    std::atomic<float>* recoveryRParam  = nullptr;
    std::atomic<float>* outputLParam    = nullptr;
    std::atomic<float>* outputRParam    = nullptr;
    std::atomic<float>* mixParam        = nullptr;
    std::atomic<float>* hpScParam       = nullptr;
    std::atomic<float>* linkParam       = nullptr;
    std::atomic<float>* bypassParam     = nullptr;
    std::atomic<float>* tbarParam       = nullptr;

    std::atomic<double> currentSampleRate { 48000.0 };
    bool prepared = false;

    jvm::JavryVariMuDsp dsp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryVariMuAudioProcessor)
};
