// ROBOVOX-64 — code-drawn rack look with four switchable skins (Opus 5.5 + Gemini 4 CARBON Editions):
//   Skin 0 "Kling-Klang Precision Silver"  : machined champagne-silver studio rack, engraved ink, crystal LEDs.
//   Skin 1 "Obsidian Instrument Amber"     : anodized obsidian chassis, amber phosphor glass, recessed text.
//   Skin 2 "Titanium Lab Satin"            : aerospace brushed titanium, section-coded rings, polarity footnotes.
//   Skin 3 "Forged Carbon Cyber"           : 45-degree forged carbon-weave chassis, cyber OLED & optical rings.
#pragma once

#include <array>

#include <juce_gui_basics/juce_gui_basics.h>

namespace robovox::ui {

// Skin-independent semantic colours (engine LEDs keep their identity on every skin).
namespace colours {
inline const juce::Colour metalLight{0xffe3e5e8};
inline const juce::Colour metalMid{0xffbfc3c8};
inline const juce::Colour metalDark{0xff8b9096};
inline const juce::Colour ink{0xff1c1d20};
inline const juce::Colour inkSoft{0xff4a4d52};
inline const juce::Colour panel{0xff0e0f10};
inline const juce::Colour red{0xffff2d1c};
inline const juce::Colour redOff{0xff3b0f0b};
inline const juce::Colour amber{0xffffa21c};
inline const juce::Colour amberOff{0xff3a2708};
inline const juce::Colour lcdText{0xffff6a2a};
inline const juce::Colour turquoise{0xff22d3ee};   // Moog Talkbox cyan-blue
inline const juce::Colour cyan{0xff06b6d4};        // Freeze / FM indicator
inline const juce::Colour cyanOff{0x2806b6d4};     // Inactive cyan
inline const juce::Colour ruby{0xffe11d48};        // Retro / Speech chip LED
inline const juce::Colour ymoGold{0xfffacc15};     // YMO / KORG PS-3100
inline const juce::Colour talkerGreen{0xff34d399}; // DigiTech Talker LPC-24
inline const juce::Colour eiffelBlue{0xff3b82f6};  // EuroVocalist TD-PSOLA
}  // namespace colours

// How silkscreen / engraved text is rendered: a 1-px companion stroke offset vertically.
// Silver plate: light highlight BELOW the glyph (engraved).  Obsidian: dark shadow ABOVE (recessed, inverted).
struct TextRenderStyle {
    juce::Colour companion;
    float offsetY = 0.8f;
};

struct SkinPalette {
    const char* name;
    bool darkChassis;
    bool carbonWeave;            // true = forged diagonal carbon weave, false = brushed metal
    bool useGroupAccents;        // true = section-coded knob arcs & group brackets
    bool showPolarityFootnotes;  // true = subtle polarity footnotes under knobs
    float grain;                 // brushed-metal grain strength (1 = silver reference)
    juce::Colour plate, ear;     // faceplate / rack ears
    juce::Colour bevelLight, bevelDark;
    juce::Colour ink, inkSoft, inkDim;
    juce::Colour capTop, capBottom, capEdge;
    juce::Colour stripe, stripeMid, stripeRight;  // signature stripe (solid or 3-stop optical pipe)
    juce::Colour powerLed;
    juce::Colour glass, glassTop, glassRim;
    juce::Colour segmentOn, segmentOff;
    juce::Colour barOn, barOff, barPeak, barPeakOff;
    juce::Colour caption, glassText, accent;
    juce::Colour lcdText, lcdBack;
    juce::Colour skirtLight, skirtDark, knurl, capLight, capDark;
    juce::Colour pointerCore, pointerGlow, arc, ghost, hatch;
    juce::Colour screwLight, screwDark;
    std::array<juce::Colour, 3> groupAccents;
    TextRenderStyle text;
};

inline constexpr int kNumSkins = 4;
const SkinPalette& skinPalette(int skin);
// WCAG 2.x relative-luminance contrast ratio in [1, 21].
float contrastRatio(juce::Colour a, juce::Colour b);

// Bold condensed uppercase label font (JUCE default sans, tracked out).
juce::Font labelFont(float height, float tracking = 0.12f);

void drawBrushedMetal(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour base, int seed, float grain = 1.0f);
void drawForgedCarbon(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour base, int seed);
void drawScrew(juce::Graphics& g, const SkinPalette& pal, juce::Point<float> centre, float radius, float slotAngle);
void drawRecessedPanel(juce::Graphics& g, const SkinPalette& pal, juce::Rectangle<float> area, float corner);
void drawLed(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour on, float brightness);
void drawEngravedText(juce::Graphics& g, const SkinPalette& pal, const juce::String& text, juce::Rectangle<float> area,
                      const juce::Font& font, juce::Justification just);
void drawEngravedText(juce::Graphics& g, const SkinPalette& pal, const juce::String& text, juce::Rectangle<float> area,
                      const juce::Font& font, juce::Justification just, juce::Colour colour);
// Raised machined key-cap used by every hardware push button.
void drawKeyCap(juce::Graphics& g, const SkinPalette& pal, juce::Rectangle<float> bounds, float corner, bool lit,
                bool highlighted, bool down);

class RobovoxLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    RobovoxLookAndFeel();

    void setSkin(int skin);
    int skin() const noexcept { return skin_; }
    const SkinPalette& palette() const noexcept { return skinPalette(skin_); }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                          float startAngle, float endAngle, juce::Slider& slider) override;
    juce::Label* createSliderTextBox(juce::Slider& slider) override;
    juce::Font getLabelFont(juce::Label& label) override;

private:
    void applySkinColours();
    void drawTickRing(juce::Graphics& g, juce::Point<float> c, float radius, float startAngle, float endAngle) const;
    void drawCliffHatch(juce::Graphics& g, juce::Point<float> c, float radius, float fromAngle, float toAngle) const;
    void drawValueArc(juce::Graphics& g, juce::Point<float> c, float radius, float fromAngle, float toAngle,
                      float startAngle, float endAngle, juce::Colour arcColour) const;
    void drawKnobBody(juce::Graphics& g, juce::Point<float> c, float radius) const;
    void drawGhostNeedle(juce::Graphics& g, juce::Point<float> c, float radius, float angle) const;
    void drawPointer(juce::Graphics& g, juce::Point<float> c, float radius, float angle, juce::Colour glowColour) const;

    int skin_ = 0;
};

// Palette of whatever RobovoxLookAndFeel a component paints with (skin 0 if none).
const SkinPalette& paletteFor(const juce::Component& c);

}  // namespace robovox::ui
