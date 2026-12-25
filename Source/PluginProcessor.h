#pragma once

#include <atomic>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>

#include "JavryVariMuDsp.h"

//==============================================================================
/**
    Javry Vari-Mu - stereo variable-bias (vari-mu) tube limiter / compressor (VST3).

    A 2U dark-navy brushed-steel rack faceplate in the spirit of the classic
    6386 / 5670 / 6BA6 remote-cut-off tube stereo limiters: two large warm
    back-lit ivory VU meters (gain-reduction scale 0..16 dB, 0 at right, 12..16
    brown zone; the needle reads VU-ballistic gain reduction only), a charcoal
    control plate with ten knurled knobs (RECOVERY, OUTPUT, DUAL INPUT, OUTPUT,
    RECOVERY / THRESHOLD, ATTACK, DRY/WET, ATTACK, THRESHOLD) and seven metal
    toggles (COMPRESS|LIMIT, L-R|M-S, LINK, AUTO GAIN (ISO 226), HP SC (100 Hz),
    STD|T-BAR, BYPASS) each with a soft LED.

    DSP (all in JavryVariMuDsp.h, juce-free, 64-bit double precision):
      variable-bias soft-plus tube gain cell driven by a 12AL5 feedback
      side-chain detector (2 ms fast RMS + 6 ms level smoothing), 8x linear-phase
      half-band FIR oversampling, nickel stacked-core transformer flux +
      hysteresis on input and output, Javry Class-A 6-harmonic glue shaper
      (H2 > H3 > H4 > H5 > H6), 2.5 Hz DC blocker, 100 Hz 2nd-order HP SC,
      ISO 226 equal-loudness AUTO GAIN, M-S matrix, DRY/WET, hard-wire BYPASS.

    Parameters (APVTS ids):
      dualInput, thresholdL, thresholdR, attackL, attackR, recoveryL, recoveryR,
      outputL, outputR, mix, limit, midSide, hpSidechain, link, bypass, tbar,
      autoGain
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
    // Parameter ids
    static constexpr const char* paramDualInput  = "dualInput";
    static constexpr const char* paramThresholdL = "thresholdL";
    static constexpr const char* paramThresholdR = "thresholdR";
    static constexpr const char* paramAttackL    = "attackL";
    static constexpr const char* paramAttackR    = "attackR";
    static constexpr const char* paramRecoveryL  = "recoveryL";
    static constexpr const char* paramRecoveryR  = "recoveryR";
    static constexpr const char* paramOutputL    = "outputL";
    static constexpr const char* paramOutputR    = "outputR";
    static constexpr const char* paramMix        = "mix";
    static constexpr const char* paramLimit      = "limit";       // COMPRESS | LIMIT
    static constexpr const char* paramMidSide    = "midSide";     // L-R | M-S
    static constexpr const char* paramHpSc       = "hpSidechain"; // HP SC 100 Hz
    static constexpr const char* paramLink       = "link";
    static constexpr const char* paramBypass     = "bypass";
    static constexpr const char* paramTbar       = "tbar";        // STD | T-BAR
    static constexpr const char* paramAutoGain   = "autoGain";    // ISO 226

    static constexpr int maxChannels = jvm::JavryVariMuDsp::kMaxChannels;

    /** Holds every parameter (automation + presets through the DAW state). */
    juce::AudioProcessorValueTreeState apvts;

    //==============================================================================
    // Live information for the editor (safe to call from the message thread)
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
    std::atomic<float>* limitParam      = nullptr;
    std::atomic<float>* midSideParam    = nullptr;
    std::atomic<float>* hpScParam       = nullptr;
    std::atomic<float>* linkParam       = nullptr;
    std::atomic<float>* bypassParam     = nullptr;
    std::atomic<float>* tbarParam       = nullptr;
    std::atomic<float>* autoGainParam   = nullptr;

    std::atomic<double> currentSampleRate { 48000.0 };
    bool prepared = false;

    jvm::JavryVariMuDsp dsp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryVariMuAudioProcessor)
};
