#pragma once

#include <array>
#include <memory>

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

//==============================================================================
/**
    The editor: "Javry Vari-Mu" v1.2 - spacious 830 x 352 M-S mastering faceplate
    (native design grid 1660 x 704, default window 830 x 352 - the same 830 px width as
    Javry Opto v1.2 - resizable with a locked 1660:704 aspect ratio between 566 x 240 and
    2490 x 1056).  The v1.1 layout simply moved to the centre (old centre 704 -> 830):
    every element keeps its size and relative spacing on the widened chassis.

    Every drawing primitive and hit-test works in the logical 1660 x 704 design
    coordinates; a single AffineTransform scales them to the current window
    size, so the UI stays pixel-sharp at any scale.

    Resources/panel_bg.png holds all the static photo-real hardware at its
    native 1660 x 704 resolution (tools/build_panel_v12.py, the spacious 830 layout):
      - silver Lobster "Jasonpark" (58 px, x1.18) + "VARI-MU M-S COMPRESSOR" (centre 830);
      - two 70 % warm back-lit ivory VU gain-reduction dials (0..16 dB, 0 at
        +58 deg / right, 16 at -58 deg / left) + silver "Mid" / "Side" labels;
      - expanded charcoal plate (736 x 582, x 462..1198) with the ten CNC satin-titanium
        knobs (body only - pointers erased), printed legends / ticks / step
        labels, empty toggle slot recesses and LED sockets, 4 corner screws;
      - dark-navy brushed-steel chassis 1408 -> 1660 widened without stretch (spliced
        centre band behind the plate, rack-ear slots kept at both outer ends).

    Everything live is drawn here on top of that photo:
      - two VU needles: left = Mid GR (dB), right = Side GR (dB); pure gain
        reduction (0.000 dB = needle resting at 0 dB on the right);
      - ten engraved silver knob pointers (continuous 270 deg sweep, RECOVERY
        5-step detents at 0.2 / 0.4 / 0.6 / 4 / 8 s);
      - four chrome-ball toggles + soft LEDs (LINK, HP SC - 100 Hz,
        STD / T-BAR, BYPASS);
      - live 18 px value read-outs under every knob.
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
    /** Rotary knob: the CNC satin-titanium body is in the background photo; this
        draws the engraved silver pointer at the value angle (continuous 270 deg
        sweep, or the 5 detented positions of the RECOVERY switch). */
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
    /** Chrome-ball toggle + soft LED: the slot recess is in the background photo;
        this draws the ball (left = off, right = on) and the LED. */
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
    // Design grid (1660 x 704 = the v1.2 spacious faceplate, identical to panel_bg.png)
    static constexpr int   kDesignWidth   = 1660;
    static constexpr int   kDesignHeight  = 704;
    static constexpr int   kDefaultWidth  = 830;          // 0.5x of the design grid
    static constexpr int   kDefaultHeight = 352;

    // ---- 70 % VU meters (GR 0 .. 16 dB: 0 at +58 deg, 16 at -58 deg) ---------------------
    //      left meter = Mid GR, right meter = Side GR (geometry mirrors tools/build_panel_v12.py)
    static constexpr float kPivotX[2]      = { 303.05f, 1357.30f };
    static constexpr float kPivotY         = 369.65f;
    static constexpr float kMeterGlassX0[2] = { 174.25f, 1228.15f };
    static constexpr float kMeterGlassX1[2] = { 431.85f, 1486.45f };
    static constexpr float kMeterGlassY0    = 244.35f;
    static constexpr float kMeterGlassY1    = 372.10f;
    static constexpr float kMeterTileX0[2]  = { 153.25f, 1212.75f };
    static constexpr float kMeterTileY0     = 230.0f;
    static constexpr float kMeterTileW[2]   = { 293.5f, 294.5f };
    static constexpr float kMeterTileH      = 234.0f;

    static constexpr float kDialHalfDeg = 58.0f;
    static constexpr float kNeedleLen   = 97.86f;   // (143 - 3.2) * 0.70
    static constexpr float kNeedleBase  = 1.505f;   // 2.15 * 0.70
    static constexpr float kNeedleTip   = 0.385f;   // 0.55 * 0.70

    static float meterAngleDeg (float grDb) noexcept
    {
        return kDialHalfDeg
               - juce::jlimit (0.0f, 16.0f, grDb) * (2.0f * kDialHalfDeg / 16.0f);
    }

    // ---- ten CNC knobs: 5 columns x 2 rows on the expanded centre plate -----------------
    static constexpr float kKnobBox     = 96.0f;
    static constexpr float kKnobR       = 46.0f;
    static constexpr float kPtrR0       = 3.6f;
    static constexpr float kPtrR1       = 40.25f;   // 0.875 * 46
    static constexpr float kPtrW        = 4.2f;
    static constexpr float kValueY[2]   = { 320.0f, 566.0f };
    static constexpr float kValueFontH  = 18.0f;

    static constexpr KnobDef kKnobs[10] = {
        { JavryVariMuAudioProcessor::paramRecoveryL,  554.0f, 228.0f, true  , 0 },   // MID RECOVERY
        { JavryVariMuAudioProcessor::paramOutputL,    692.0f, 228.0f, false , 0 },   // MID OUTPUT
        { JavryVariMuAudioProcessor::paramDualInput,  830.0f, 228.0f, false , 0 },   // DUAL INPUT
        { JavryVariMuAudioProcessor::paramOutputR,    968.0f, 228.0f, false , 0 },   // SIDE OUTPUT
        { JavryVariMuAudioProcessor::paramRecoveryR,  1106.0f, 228.0f, true  , 0 },  // SIDE RECOVERY
        { JavryVariMuAudioProcessor::paramThresholdL, 554.0f, 472.0f, false , 1 },   // MID THRESHOLD
        { JavryVariMuAudioProcessor::paramAttackL,    692.0f, 472.0f, false , 1 },   // MID ATTACK
        { JavryVariMuAudioProcessor::paramMix,        830.0f, 472.0f, false , 1 },   // DRY / WET
        { JavryVariMuAudioProcessor::paramAttackR,    968.0f, 472.0f, false , 1 },   // SIDE ATTACK
        { JavryVariMuAudioProcessor::paramThresholdR, 1106.0f, 472.0f, false , 1 }  // SIDE THRESHOLD
    };

    // ---- four toggles (single row: LINK | HP SC - 100 Hz | STD / T-BAR | BYPASS) --------
    static constexpr float kToggleBoxW      = 84.0f;
    static constexpr float kToggleLedTop    = 14.0f;   // LED centre, design px from box top
    static constexpr float kToggleBoxBottom = 13.0f;   // box bottom, design px below slot centre
    static constexpr float kBallR           = 9.5f;
    static constexpr float kBallDx          = 23.0f;   // ball offset from slot centre (off / on)
    static constexpr float kBallDy          = 0.8f;    // ball sits slightly above slot centre
    static constexpr float kLedR            = 8.2f;
    static constexpr float kLedGlowR        = 17.0f;

    static constexpr ToggleDef kToggles[4] = {
        { JavryVariMuAudioProcessor::paramLink,   575.0f, 644.0f, 601.0f, 0xff7df0c0u },  // LINK    mint
        { JavryVariMuAudioProcessor::paramHpSc,   745.0f, 644.0f, 601.0f, 0xffffc76bu },  // HP SC   amber
        { JavryVariMuAudioProcessor::paramTbar,   915.0f, 644.0f, 601.0f, 0xffffa06eu },  // T-BAR   orange
        { JavryVariMuAudioProcessor::paramBypass, 1085.0f, 644.0f, 601.0f, 0xffff5c4au }  // BYPASS  red
    };

    //==============================================================================
    JavryVariMuAudioProcessor& processorRef;
    juce::Image backgroundImage;

    std::array<std::unique_ptr<KnobSlider>, 10> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 10> knobAttachments;
    std::array<std::unique_ptr<ToggleLever>, 4> toggles;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 4> toggleAttachments;
    std::unique_ptr<juce::ComponentBoundsConstrainer> aspectConstrainer;

    // cached live state (updated at 60 Hz)
    std::array<float, 2> needleDb { 0.0f, 0.0f };
    std::array<float, 2> needlePainted { -1.0f, -1.0f };
    std::array<float, 10> knobVals {};
    std::array<float, 10> knobValsPainted {};
    bool firstTick = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JavryVariMuAudioProcessorEditor)
};
