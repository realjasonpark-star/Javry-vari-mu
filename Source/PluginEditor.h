#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Vari-Mu" - dark-navy brushed-steel 2U rack faceplate with
    two warm back-lit ivory VU meters, a charcoal centre control plate, the silver
    Lobster "Jasonpark" logo, the drawn portrait emblem (left, under the L meter)
    and the "JasonPark" signature (right, under the R meter)
    (native design grid 1408 x 704 = 2:1, default window 704 x 352, resizable
    with a locked 2.0 aspect ratio between 480 x 240 and 2112 x 1056).

    Every drawing primitive and hit-test works in the logical 1408 x 704 design
    coordinates; a single AffineTransform scales them to the current window
    size, so the UI stays pixel-sharp at any scale.

    Resources/panel_bg.png holds all the static photo-real hardware at its
    native 1408 x 704 resolution (retouched from the dark-navy 2U photo):
      - two analog VU meter faces (back-lit ivory dial, 0..16 dB gain-reduction
        scale: 0 at +58 deg / right, 16 at -58 deg / left, ticks every 0.5 dB,
        brown 12..16 dB zone, "Javry" script, "GAIN REDUCTION dB", "VU", glass
        frame and the pivot hub dome at the bottom edge);
      - the charcoal control plate with every printed legend, the knurled knob
        bodies (pointers erased) and the empty toggle slot recesses / LED sockets;
      - the header prints (silver "Jasonpark" + "VARI-MU LIMITER COMPRESSOR"),
        the portrait emblem and the signature silkscreens.

    Everything live is drawn here on top of that photo:
      - two analog VU needles (VU-ballistic gain reduction from the DSP,
        pivot 238 / 1169.5, 291, angle = 58 deg - GR * 7.25 deg, 0 dB right);
      - ten knob pointers (8 continuous knobs -135..+135 deg, 2 five-step
        RECOVERY switches with detents at 0.2 / 0.4 / 0.6 / 4 / 8 s);
      - seven chrome-ball toggles + soft LEDs (COMPRESS|LIMIT, L-R|M-S, LINK,
        AUTO GAIN (ISO 226), HP SC (100 Hz), STD|T-BAR, BYPASS);
      - live value read-outs under every knob.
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
    /** Chrome-ball toggle + soft LED: the slot recess and LED socket are in the
        background photo; this draws the ball (left = off, right = on) and the LED. */
    class ToggleLever final : public juce::Button
    {
    public:
        ToggleLever (const juce::String& name, juce::Colour ledColour, float slotLocalY);
        void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;

    private:
        juce::Colour led;
        float slotY;          // lever row, local design px from the top of the box

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToggleLever)
    };

    //==============================================================================
    struct KnobDef  { const char* id; float cx; float cy; bool discrete; int row; };
    struct ToggleDef{ const char* id; float x; float slotY; float ledY; juce::uint32 ledArgb; };

    void timerCallback() override;
    void repaintDesign (float x, float y, float w, float h);
    void paintNeedle (juce::Graphics&, int ch, float grDb) const;
    void paintGlassGloss (juce::Graphics&) const;
    void paintValueTexts (juce::Graphics&) const;
    static float glossAlpha (float u) noexcept;
    static juce::String formatValue (const KnobDef& k, float v);

    float designScale() const noexcept { return (float) getWidth() / (float) kDesignWidth; }

    //==============================================================================
    // Design grid (1408 x 704 = the 2U faceplate, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 1408;
    static constexpr int   kDesignHeight  = 704;
    static constexpr int   kDefaultWidth  = 704;          // 0.5x of the design grid
    static constexpr int   kDefaultHeight = 352;

    // ---- analog VU meters (gain reduction 0 .. 16 dB: 0 at +58 deg, 16 at -58 deg) ----
    static constexpr float kPivotX[2]   = { 238.0f, 1169.5f };
    static constexpr float kPivotY      = 291.0f;
    static constexpr float kMeterX0[2]  = { 54.0f, 985.0f };
    static constexpr float kMeterX1[2]  = { 422.0f, 1354.0f };
    static constexpr float kMeterY0     = 112.0f;
    static constexpr float kMeterY1     = 294.5f;
    static constexpr float kDialHalfDeg = 58.0f;
    static constexpr float kNeedleLen   = 139.5f;
    static constexpr float kNeedleBase  = 2.2f;
    static constexpr float kNeedleTip   = 0.7f;

    static float meterAngleDeg (float grDb) noexcept
    {
        return kDialHalfDeg
               - juce::jlimit (0.0f, 16.0f, grDb) * (2.0f * kDialHalfDeg / 16.0f);
    }

    // ---- ten knobs: 5 columns x 2 rows on the charcoal control plate -------------------
    static constexpr float kKnobBox     = 56.0f;
    static constexpr float kPtrR0       = 2.6f;
    static constexpr float kPtrR1       = 20.6f;
    static constexpr float kPtrW        = 3.2f;
    static constexpr float kValueY[2]   = { 224.0f, 439.5f };
    static constexpr float kValueFontH  = 11.2f;

    static constexpr KnobDef kKnobs[10] = {
        { JavryVariMuAudioProcessor::paramRecoveryL,  509.8f, 178.2f, true  , 0 },
        { JavryVariMuAudioProcessor::paramOutputL,    607.2f, 177.2f, false , 0 },
        { JavryVariMuAudioProcessor::paramDualInput,  704.2f, 179.2f, false , 0 },
        { JavryVariMuAudioProcessor::paramOutputR,    801.2f, 177.8f, false , 0 },
        { JavryVariMuAudioProcessor::paramRecoveryR,  898.5f, 178.2f, true  , 0 },
        { JavryVariMuAudioProcessor::paramThresholdL, 509.5f, 397.5f, false , 1 },
        { JavryVariMuAudioProcessor::paramAttackL,    606.2f, 396.8f, false , 1 },
        { JavryVariMuAudioProcessor::paramMix,        703.5f, 397.8f, false , 1 },
        { JavryVariMuAudioProcessor::paramAttackR,    801.2f, 395.8f, false , 1 },
        { JavryVariMuAudioProcessor::paramThresholdR, 898.2f, 396.8f, false , 1 }
    };

    // ---- seven toggles (slot centres / LED centres measured from the photo) ------------
    static constexpr float kToggleBoxW      = 52.0f;
    static constexpr float kToggleLedTop    = 14.0f;   // LED centre, design px from box top
    static constexpr float kToggleBoxBottom = 13.0f;   // box bottom, design px below slot centre
    static constexpr float kBallR           = 6.8f;
    static constexpr float kBallDx          = 16.5f;   // ball offset from slot centre (off / on)
    static constexpr float kBallDy          = 0.6f;    // ball sits slightly above slot centre

    static constexpr ToggleDef kToggles[7] = {
        { JavryVariMuAudioProcessor::paramLimit,    560.0f, 283.5f, 257.0f, 0xffffb248u },  // LIMIT      amber
        { JavryVariMuAudioProcessor::paramMidSide,  849.0f, 283.5f, 257.0f, 0xffc9b6ffu },  // M-S        lavender
        { JavryVariMuAudioProcessor::paramLink,     560.0f, 516.5f, 487.0f, 0xff7df0c0u },  // LINK       mint
        { JavryVariMuAudioProcessor::paramAutoGain, 705.5f, 516.5f, 487.0f, 0xff8fe8ffu },  // AUTO GAIN  ice cyan
        { JavryVariMuAudioProcessor::paramHpSc,     849.0f, 516.5f, 487.0f, 0xffffc76bu },  // HP SC      amber
        { JavryVariMuAudioProcessor::paramTbar,     560.0f, 590.0f, 561.5f, 0xffffa06eu },  // T-BAR      orange
        { JavryVariMuAudioProcessor::paramBypass,   849.0f, 590.0f, 561.5f, 0xffff5c4au }   // BYPASS     red
    };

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
    std::array<float, 10> knobVals {};
    std::array<float, 10> knobValsPainted {};
    bool firstTick = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryVariMuAudioProcessorEditor)
};
