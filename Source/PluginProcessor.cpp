#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
JavryVariMuAudioProcessor::createParameterLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttributes = AudioParameterFloatAttributes()
                            .withLabel ("dB")
                            .withStringFromValueFunction (
                                [] (float value, int)
                                {
                                    const float rounded = std::round (value * 10.0f) / 10.0f;
                                    return (rounded > 0.0f ? "+" : "") + String (rounded, 1) + " dB";
                                });

    auto msAttributes = AudioParameterFloatAttributes()
                            .withLabel ("ms")
                            .withStringFromValueFunction (
                                [] (float value, int)
                                {
                                    return String (std::round (value)) + " ms";
                                });

    auto pctAttributes = AudioParameterFloatAttributes()
                             .withLabel ("%")
                             .withStringFromValueFunction (
                                 [] (float value, int)
                                 {
                                     return String (std::round (value)) + " %";
                                 });

    // ---- continuous controls -----------------------------------------------------
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramDualInput, 1 }, "Dual Input",
        NormalisableRange<float> (0.0f, 12.0f, 0.1f), 0.0f, dbAttributes));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramThresholdL, 1 }, "Threshold L / Mid",
        NormalisableRange<float> (-40.0f, 6.0f, 0.1f), -20.0f, dbAttributes));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramThresholdR, 1 }, "Threshold R / Side",
        NormalisableRange<float> (-40.0f, 6.0f, 0.1f), -20.0f, dbAttributes));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramAttackL, 1 }, "Attack L / Mid",
        NormalisableRange<float> (25.0f, 70.0f, 0.5f), 40.0f, msAttributes));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramAttackR, 1 }, "Attack R / Side",
        NormalisableRange<float> (25.0f, 70.0f, 0.5f), 40.0f, msAttributes));

    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { paramRecoveryL, 1 }, "Recovery L / Mid",
        StringArray { "0.2 s", "0.4 s", "0.6 s", "4 s", "8 s" }, 2));
    layout.add (std::make_unique<AudioParameterChoice> (
        ParameterID { paramRecoveryR, 1 }, "Recovery R / Side",
        StringArray { "0.2 s", "0.4 s", "0.6 s", "4 s", "8 s" }, 2));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramOutputL, 1 }, "Output L / Mid",
        NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f, dbAttributes));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramOutputR, 1 }, "Output R / Side",
        NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f, dbAttributes));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { paramMix, 1 }, "Dry / Wet",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pctAttributes));

    // ---- switches ------------------------------------------------------------------
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramLimit, 1 },    "Limit (COMPRESS / LIMIT)", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramMidSide, 1 },  "M-S (L-R / M-S)", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramLink, 1 },     "Stereo Link", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramAutoGain, 1 }, "Auto Gain (ISO 226)", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramHpSc, 1 },     "HP SC 100 Hz", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramTbar, 1 },     "T-BAR (6BA6 x4)", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramBypass, 1 },   "Bypass", false));

    return layout;
}

//==============================================================================
JavryVariMuAudioProcessor::JavryVariMuAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    dualInputParam  = apvts.getRawParameterValue (paramDualInput);
    thresholdLParam = apvts.getRawParameterValue (paramThresholdL);
    thresholdRParam = apvts.getRawParameterValue (paramThresholdR);
    attackLParam    = apvts.getRawParameterValue (paramAttackL);
    attackRParam    = apvts.getRawParameterValue (paramAttackR);
    recoveryLParam  = apvts.getRawParameterValue (paramRecoveryL);
    recoveryRParam  = apvts.getRawParameterValue (paramRecoveryR);
    outputLParam    = apvts.getRawParameterValue (paramOutputL);
    outputRParam    = apvts.getRawParameterValue (paramOutputR);
    mixParam        = apvts.getRawParameterValue (paramMix);
    limitParam      = apvts.getRawParameterValue (paramLimit);
    midSideParam    = apvts.getRawParameterValue (paramMidSide);
    hpScParam       = apvts.getRawParameterValue (paramHpSc);
    linkParam       = apvts.getRawParameterValue (paramLink);
    bypassParam     = apvts.getRawParameterValue (paramBypass);
    tbarParam       = apvts.getRawParameterValue (paramTbar);
    autoGainParam   = apvts.getRawParameterValue (paramAutoGain);
}

JavryVariMuAudioProcessor::~JavryVariMuAudioProcessor() = default;

//==============================================================================
const juce::String JavryVariMuAudioProcessor::getName() const
{
    return "Javry Vari-Mu";
}

bool JavryVariMuAudioProcessor::acceptsMidi() const            { return false; }
bool JavryVariMuAudioProcessor::producesMidi() const           { return false; }
bool JavryVariMuAudioProcessor::isMidiEffect() const           { return false; }
double JavryVariMuAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int JavryVariMuAudioProcessor::getNumPrograms()                            { return 1; }
int JavryVariMuAudioProcessor::getCurrentProgram()                         { return 0; }
void JavryVariMuAudioProcessor::setCurrentProgram (int)                    {}
const juce::String JavryVariMuAudioProcessor::getProgramName (int)         { return {}; }
void JavryVariMuAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void JavryVariMuAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double sr = (sampleRate > 0.0) ? sampleRate : 48000.0;
    currentSampleRate.store (sr, std::memory_order_relaxed);

    // Designs the half-band FIR, the GR tables, the side-chain HPF, the ISO 226
    // weighting filters and sizes all scratch buffers (never allocates later).
    dsp.prepare (sr);

    // Exact oversampling chain latency for the DAW delay compensation
    // (224 / 192 / 128 / 0 host samples at 8x / 4x / 2x / 1x).
    setLatencySamples (dsp.getLatencySamples());

    juce::ignoreUnused (samplesPerBlock);
    prepared = true;
}

void JavryVariMuAudioProcessor::releaseResources()
{
    prepared = false;
}

bool JavryVariMuAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainInput  = layouts.getMainInputChannelSet();
    const auto& mainOutput = layouts.getMainOutputChannelSet();

    if (mainInput != mainOutput)
        return false;

    return mainOutput == juce::AudioChannelSet::mono()
        || mainOutput == juce::AudioChannelSet::stereo();
}

//==============================================================================
void JavryVariMuAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), maxChannels);

    // Any output channels without a matching input stay silent.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || numChannels <= 0 || ! prepared)
        return;

    jvm::Parameters p;
    p.dualInputDb = (double) dualInputParam->load (std::memory_order_relaxed);
    p.thresholdL  = (double) thresholdLParam->load (std::memory_order_relaxed);
    p.thresholdR  = (double) thresholdRParam->load (std::memory_order_relaxed);
    p.attackL     = (double) attackLParam->load (std::memory_order_relaxed);
    p.attackR     = (double) attackRParam->load (std::memory_order_relaxed);
    p.recoveryL   = (int) std::lround ((double) recoveryLParam->load (std::memory_order_relaxed));
    p.recoveryR   = (int) std::lround ((double) recoveryRParam->load (std::memory_order_relaxed));
    p.outputL     = (double) outputLParam->load (std::memory_order_relaxed);
    p.outputR     = (double) outputRParam->load (std::memory_order_relaxed);
    p.mix         = (double) mixParam->load (std::memory_order_relaxed) * 0.01;
    p.limit       = limitParam->load (std::memory_order_relaxed) > 0.5f;
    p.midSide     = midSideParam->load (std::memory_order_relaxed) > 0.5f;
    p.hpSidechain = hpScParam->load (std::memory_order_relaxed) > 0.5f;
    p.link        = linkParam->load (std::memory_order_relaxed) > 0.5f;
    p.bypass      = bypassParam->load (std::memory_order_relaxed) > 0.5f;
    p.tbar        = tbarParam->load (std::memory_order_relaxed) > 0.5f;
    p.autoGain    = autoGainParam->load (std::memory_order_relaxed) > 0.5f;

    dsp.setParameters (p);

    float* channelData[maxChannels] { nullptr, nullptr };
    for (int ch = 0; ch < numChannels; ++ch)
        channelData[ch] = buffer.getWritePointer (ch);

    dsp.processBlock (channelData, numChannels, numSamples);
}

//==============================================================================
juce::AudioProcessorEditor* JavryVariMuAudioProcessor::createEditor()
{
    return new JavryVariMuAudioProcessorEditor (*this);
}

bool JavryVariMuAudioProcessor::hasEditor() const
{
    return true;
}

//==============================================================================
void JavryVariMuAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    if (xml != nullptr)
        copyXmlToBinary (*xml, destData);
}

void JavryVariMuAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));

    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    if (tree.isValid())
        apvts.replaceState (tree);
}

//==============================================================================
// Plugin factory used by the VST3 wrapper (and the Standalone target if built).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new JavryVariMuAudioProcessor();
}
