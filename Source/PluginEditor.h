#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Vari-Mu" - 2U brushed-lilac (lavender) rack faceplate
    (native design grid 1408 x 704 = 2:1, default window 704 x 352, resizable
    with a locked 2.0 aspect ratio between 480 x 240 and 2112 x 1056).

    Every drawing primitive and hit-test works in the logical 1408 x 704 design
    coordinates; a single AffineTransform scales them to the current window
    size, so the UI stays pixel-sharp at any scale.

    Resources/panel_bg.png holds all the static photo-real hardware at its
    native 1408 x 704 resolution: brushed lilac aluminium chassis, rack slots,
    chassis screws, the embossed "Jasonpark" / "VARI-MU LIMITER COMPRESSOR" /
    "FeelGhood Music" prints, both analog VU meters (bezel, ivory backlit
    dial, 0..12 dB + red 12..16 dB gain-reduction scale, "Javry" script, "VU",
    pivot hub), the deep plum control plate with all printed legends, the
    knurled knob bodies and the toggle slot recesses / LED sockets.

    Everything live is drawn here on top of that photo:
      - two analog VU needles (VU-ballistic gain reduction from the DSP,
        pivot 236/1172,404, angle = 50 deg - GR * 6.25 deg, 0 dB at the right);
      - ten knob pointers (8 continuous knobs -135..+135 deg, 2 five-step
        RECOVERY switches with detents at 0.2 / 0.4 / 0.6 / 4 / 8 s);
      - seven metal toggle bats + soft LEDs (COMPRESS|LIMIT, L-R|M-S, LINK,
        AUTO GAIN (ISO 226), HP SC (100 Hz), STD|T-BAR, BYPASS);
      - live value read-outs under every knob and the two channel LEDs.
*/
class JavryVariMuAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit JavryVariMuAudioProcessorEditor (JavryVariMuAudioProcessor&);
    ~JavryVariMuAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    //==============================================================================
    /** Rotary knob: the knurled body is in the background photo; this draws the
        ivory pointer at the value angle (continuous 270 deg sweep, or the 5
        detented positions of the RECOVERY switch). */
    class KnobSlider final : public juce::Slider
    {
    public:
        explicit KnobSlider (bool discreteKnob);
        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override {}
        void mouseExit  (const juce::MouseEvent&) override {}
        void mouseMove  (const juce::MouseEvent&) override {}

    private:
        bool discrete = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobSlider)
    };

    //==============================================================================
    /** Metal toggle bat + soft LED: the slot recess is in the background photo. */
    class ToggleLever final : public juce::Button
    {
    public:
        ToggleLever (const juce::String& name, juce::Colour ledColour);
        void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    private:
        juce::Colour led;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToggleLever)
    };

    //==============================================================================
    struct KnobDef  { const char* id; int col; int row; bool discrete; };
    struct ToggleDef{ const char* id; float x; float y; juce::uint32 ledArgb; };

    void timerCallback() override;
    void repaintDesign (float x, float y, float w, float h);
    void paintNeedle (juce::Graphics&, int ch, float grDb) const;
    void paintChannelLed (juce::Graphics&, int ch, float brightness) const;
    void paintValueTexts (juce::Graphics&) const;
    static juce::String formatValue (const KnobDef& k, float v);

    float designScale() const noexcept { return (float) getWidth() / (float) kDesignWidth; }

    //==============================================================================
    // Design grid (1408 x 704 = the 2U faceplate, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 1408;
    static constexpr int   kDesignHeight  = 704;
    static constexpr int   kDefaultWidth  = 704;          // 0.5x of the design grid
    static constexpr int   kDefaultHeight = 352;

    // ---- analog VU meters (gain reduction 0 .. 16 dB: 0 at +50 deg, 16 at -50 deg) ----
    static constexpr float kPivotX[2]   = { 236.0f, 1172.0f };
    static constexpr float kPivotY      = 404.0f;
    static constexpr float kMeterX0[2]  = { 26.0f, 962.0f };
    static constexpr float kMeterY0     = 92.0f;
    static constexpr float kMeterY1     = 428.0f;
    static constexpr float kMeterX1[2]  = { 446.0f, 1382.0f };
    static constexpr float kNeedleLen   = 230.0f;
    static constexpr float kNeedleBase  = 2.3f;
    static constexpr float kNeedleTip   = 0.9f;

    static float meterAngleDeg (float grDb) noexcept
    {
        return 50.0f - juce::jlimit (0.0f, 16.0f, grDb) * (100.0f / 16.0f);
    }

    // ---- ten knobs: 5 columns x 2 rows on the plum control plate -----------------------
    static constexpr float kCols[5]     = { 512.0f, 608.0f, 704.0f, 800.0f, 896.0f };
    static constexpr float kRowY[2]     = { 180.0f, 396.0f };
    static constexpr float kKnobBox     = 56.0f;
    static constexpr float kPtrR0       = 3.0f;
    static constexpr float kPtrR1       = 19.5f;
    static constexpr float kPtrW        = 3.2f;
    static constexpr float kValueY[2]   = { 224.0f, 440.0f };
    static constexpr float kValueFontH  = 10.2f;

    static constexpr KnobDef kKnobs[10] = {
        { JavryVariMuAudioProcessor::paramRecoveryL, 0, 0, true  },
        { JavryVariMuAudioProcessor::paramOutputL,   1, 0, false },
        { JavryVariMuAudioProcessor::paramDualInput, 2, 0, false },
        { JavryVariMuAudioProcessor::paramOutputR,   3, 0, false },
        { JavryVariMuAudioProcessor::paramRecoveryR, 4, 0, true  },
        { JavryVariMuAudioProcessor::paramThresholdL, 0, 1, false },
        { JavryVariMuAudioProcessor::paramAttackL,   1, 1, false },
        { JavryVariMuAudioProcessor::paramMix,       2, 1, false },
        { JavryVariMuAudioProcessor::paramAttackR,   3, 1, false },
        { JavryVariMuAudioProcessor::paramThresholdR, 4, 1, false }
    };

    // ---- seven toggles -----------------------------------------------------------------
    static constexpr float kToggleBoxW = 52.0f;
    static constexpr float kToggleBoxH = 48.0f;
    static constexpr float kLeverDx    = 11.0f;
    static constexpr float kLedDy      = -28.0f;     // relative to the lever row (ty)
    static constexpr float kLedR       = 4.3f;

    static constexpr ToggleDef kToggles[7] = {
        { JavryVariMuAudioProcessor::paramLimit,    560.0f, 284.0f, 0xffffb248u },  // LIMIT      amber
        { JavryVariMuAudioProcessor::paramMidSide,  848.0f, 284.0f, 0xffc9b6ffu },  // M-S        lavender
        { JavryVariMuAudioProcessor::paramLink,     560.0f, 516.0f, 0xff7df0c0u },  // LINK       mint
        { JavryVariMuAudioProcessor::paramAutoGain, 704.0f, 516.0f, 0xff8fe8ffu },  // AUTO GAIN  ice cyan
        { JavryVariMuAudioProcessor::paramHpSc,     848.0f, 516.0f, 0xffffc76bu },  // HP SC      amber
        { JavryVariMuAudioProcessor::paramTbar,     560.0f, 590.0f, 0xffffa06eu },  // T-BAR      orange
        { JavryVariMuAudioProcessor::paramBypass,   848.0f, 590.0f, 0xffff5c4au }   // BYPASS     red
    };

    // ---- channel LEDs under the meters ---------------------------------------------------
    static constexpr float kChanLedX[2] = { 48.0f, 984.0f };
    static constexpr float kChanLedY    = 452.0f;
    static constexpr float kChanLedR    = 4.0f;

    //==============================================================================
    JavryVariMuAudioProcessor& processorRef;
    juce::Image backgroundImage;

    std::array<std::unique_ptr<KnobSlider>, 10> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 10> knobAttachments;
    std::array<std::unique_ptr<ToggleLever>, 7> toggles;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 7> toggleAttachments;
    std::unique_ptr<juce::ComponentBoundsConstrainer> aspectConstrainer;

    // cached live state (updated at 60 Hz)
    std::array<float, 2> needleDb { 0.0f, 0.0f };
    std::array<float, 2> needlePainted { -1.0f, -1.0f };
    std::array<float, 2> chanLed { 0.0f, 0.0f };
    std::array<float, 2> chanLedPainted { -1.0f, -1.0f };
    std::array<float, 10> knobVals {};
    std::array<float, 10> knobValsPainted {};
    bool firstTick = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryVariMuAudioProcessorEditor)
};
