#include "RobovoxLookAndFeel.h"

#include <array>
#include <cmath>

namespace robovox::ui {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::Graphics;
using juce::Path;
using juce::Point;
using juce::Rectangle;

namespace {
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

Point<float> polar(Point<float> c, float radius, float angle) {
    return c.getPointOnCircumference(radius, angle);
}

// Skin 0 — Kling-Klang Precision Silver (Opus 5.5): machined champagne-silver plate, engraved ink, crystal red optics.
const SkinPalette kSilver{
    "KLING-KLANG PRECISION SILVER",
    false, false, false, false,
    1.0f,
    Colour(0xffcbc7be), Colour(0xffb2ada3),
    Colour(0xc8ffffff), Colour(0x66000000),
    Colour(0xff111215), Colour(0xff35373c), Colour(0xff64666b),
    Colour(0xfff1eee7), Colour(0xff9b968c), Colour(0x8c000000),
    Colour(0xffe3241b), Colour(0xffe3241b), Colour(0xffe3241b),
    Colour(0xffff2d1c),
    Colour(0xff0a0b0c), Colour(0xff17191b), Colour(0x9effffff),
    Colour(0xffff2d1c), Colour(0x14ff2d1c),
    Colour(0xffffa21c), Colour(0xff3a2708), Colour(0xffff2d1c), Colour(0xff3b0f0b),
    Colour(0xff9ca0a6), Colour(0xffeef0f2), Colour(0xffff2d1c),
    Colour(0xffff6a2a), Colour(0xff0e0f10),
    Colour(0xffdcd6ca), Colour(0xff6c675d), Colour(0xff2a2824), Colour(0xfffaf8f3), Colour(0xff958f84),
    Colour(0xff121316), Colour(0xffff2d1c), Colour(0xffff2d1c), Colour(0xd01d4ed8), Colour(0xc8e3241b),
    Colour(0xfff3f0ea), Colour(0xff69645a),
    {{Colour(0xffff2d1c), Colour(0xffff2d1c), Colour(0xffff2d1c)}},
    TextRenderStyle{Colour(0xa6ffffff), 0.8f}};

// Skin 1 — Obsidian Instrument Amber (Opus 5.5): anodized black chassis, amber phosphor glass, recessed (shadow-above) text.
const SkinPalette kObsidian{
    "OBSIDIAN INSTRUMENT AMBER",
    true, false, false, false,
    0.42f,
    Colour(0xff1c1d21), Colour(0xff111215),
    Colour(0x2effffff), Colour(0xd9000000),
    Colour(0xffefe4cd), Colour(0xffbcae92), Colour(0xff857a68),
    Colour(0xff3c3d43), Colour(0xff141518), Colour(0xe6000000),
    Colour(0xffffa31a), Colour(0xffffa31a), Colour(0xffffa31a),
    Colour(0xffffb02e),
    Colour(0xff120b04), Colour(0xff25180a), Colour(0x24ffffff),
    Colour(0xffffb02e), Colour(0x16ffb02e),
    Colour(0xffffb02e), Colour(0xff2e1d07), Colour(0xffff5a1f), Colour(0xff331207),
    Colour(0xffc29a5c), Colour(0xffffe6bb), Colour(0xffffb02e),
    Colour(0xffffb02e), Colour(0xff120b04),
    Colour(0xff45464d), Colour(0xff08080a), Colour(0xff000000), Colour(0xff55565e), Colour(0xff111215),
    Colour(0xffffd27a), Colour(0xffffa31a), Colour(0xffffa31a), Colour(0xc8fff1d6), Colour(0xd0ffa31a),
    Colour(0xff5a5b62), Colour(0xff0b0b0d),
    {{Colour(0xffffa31a), Colour(0xffffa31a), Colour(0xffffa31a)}},
    TextRenderStyle{Colour(0xe0000000), -0.9f}};

// Skin 2 — Titanium Lab Satin (Gemini 4 CARBON): aerospace brushed titanium, section-coded rings, polarity footnotes.
const SkinPalette kTitanium{
    "TITANIUM LAB SATIN",
    false, false, true, true,
    0.92f,
    Colour(0xffc7ced7), Colour(0xffaeb7c2),
    Colour(0xccf4f7fb), Colour(0x70262b33),
    Colour(0xff14171c), Colour(0xff353b45), Colour(0xff545d6a),
    Colour(0xffe7ecf2), Colour(0xff9aa3b0), Colour(0x88101318),
    Colour(0xffff3624), Colour(0xffe62415), Colour(0xffff5722),
    Colour(0xffff2d1c),
    Colour(0xff0b0d11), Colour(0xff151921), Colour(0x99ffffff),
    Colour(0xffff2d1c), Colour(0x14ff2d1c),
    Colour(0xffffa21c), Colour(0xff3a2708), Colour(0xffff2d1c), Colour(0xff3b0f0b),
    Colour(0xff9aa3af), Colour(0xffeef4fa), Colour(0xffff5722),
    Colour(0xffff7b36), Colour(0xff0b0d11),
    Colour(0xffc8cfd8), Colour(0xff69717c), Colour(0xff23272e), Colour(0xfff0f4f8), Colour(0xffa4acb7),
    Colour(0xff14171c), Colour(0xffff3322), Colour(0xffff3322), Colour(0xd00284c7), Colour(0xd0ea580c),
    Colour(0xffeef2f6), Colour(0xff646c78),
    {{Colour(0xffff3322), Colour(0xffff7b1c), Colour(0xff0891b2)}},
    TextRenderStyle{Colour(0xb0ffffff), 0.8f}};

// Skin 3 — Forged Carbon Cyber (Gemini 4 CARBON): 45-degree forged carbon weave, cyan/emerald/amber optical rings & cyber OLED.
const SkinPalette kCarbon{
    "FORGED CARBON CYBER",
    true, true, true, true,
    0.35f,
    Colour(0xff15181e), Colour(0xff0f1116),
    Colour(0x4894a3b8), Colour(0xd0040507),
    Colour(0xffedf3fa), Colour(0xff9ba9bb), Colour(0xff77879c),
    Colour(0xff2a303b), Colour(0xff181c23), Colour(0xc005070a),
    Colour(0xff06b6d4), Colour(0xff10b981), Colour(0xfff59e0b),
    Colour(0xff10b981),
    Colour(0xff06080c), Colour(0xff0d121a), Colour(0x6622d3ee),
    Colour(0xff38e8ff), Colour(0x1822d3ee),
    Colour(0xff10b981), Colour(0xff08281d), Colour(0xfff59e0b), Colour(0xff2e2107),
    Colour(0xff95a5b8), Colour(0xffe6f7ff), Colour(0xff22d3ee),
    Colour(0xff38e8ff), Colour(0xff06090e),
    Colour(0xff313844), Colour(0xff0e1015), Colour(0xff040507), Colour(0xff363e4b), Colour(0xff191d24),
    Colour(0xffe6f7ff), Colour(0xff22d3ee), Colour(0xff22d3ee), Colour(0xd8facc15), Colour(0xd8f59e0b),
    Colour(0xff3b4351), Colour(0xff12151b),
    {{Colour(0xff22d3ee), Colour(0xff10b981), Colour(0xfff59e0b)}},
    TextRenderStyle{Colour(0xe8000000), -0.9f}};

void drawCarbonTwillRow(Graphics& g, Rectangle<float> area, float y, int rowIdx) {
    constexpr float kPitch = 8.0f;
    const float xStart = area.getX() - static_cast<float>((rowIdx * 2) % 8);
    int colIdx = 0;
    for (float x = xStart; x < area.getRight(); x += kPitch) {
        const bool weft = ((rowIdx + colIdx) & 1) == 0;
        const float w = std::min(kPitch * 0.52f, area.getRight() - x);
        const float xClamped = std::max(x, area.getX());
        const float wClamped = std::min(x + w, area.getRight()) - xClamped;
        if (wClamped > 0.2f) {
            g.setColour(weft ? Colours::white.withAlpha(0.032f) : Colours::black.withAlpha(0.14f));
            g.fillRect(xClamped, y, wClamped, 1.4f);
        }
        ++colIdx;
    }
}

float channelToLinear(float c) {
    return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

float relativeLuminance(Colour c) {
    return 0.2126f * channelToLinear(c.getFloatRed()) + 0.7152f * channelToLinear(c.getFloatGreen()) +
           0.0722f * channelToLinear(c.getFloatBlue());
}
}  // namespace

const SkinPalette& skinPalette(int skin) {
    switch (juce::jlimit(0, kNumSkins - 1, skin)) {
        case 1: return kObsidian;
        case 2: return kTitanium;
        case 3: return kCarbon;
        default: return kSilver;
    }
}

float contrastRatio(Colour a, Colour b) {
    const float la = relativeLuminance(a), lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

const SkinPalette& paletteFor(const juce::Component& c) {
    if (auto* lnf = dynamic_cast<RobovoxLookAndFeel*>(&c.getLookAndFeel())) return lnf->palette();
    return skinPalette(0);
}

juce::Font labelFont(float height, float tracking) {
    return juce::Font(juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), height, juce::Font::bold)
                          .withKerningFactor(tracking)
                          .withHorizontalScale(0.88f));
}

void drawBrushedMetal(Graphics& g, Rectangle<float> area, Colour base, int seed, float grain) {
    g.setGradientFill(juce::ColourGradient(base.brighter(0.18f), area.getX(), area.getY(), base.darker(0.12f),
                                           area.getX(), area.getBottom(), false));
    g.fillRect(area);

    juce::Random rng(seed);
    for (float y = area.getY(); y < area.getBottom(); y += 1.0f) {
        const bool light = rng.nextBool();
        const float alpha = rng.nextFloat() * (light ? 0.10f : 0.07f) * grain;
        g.setColour((light ? Colours::white : Colours::black).withAlpha(alpha));
        const float start = area.getX() + rng.nextFloat() * area.getWidth() * 0.3f;
        const float length = area.getWidth() * (0.5f + 0.5f * rng.nextFloat());
        g.fillRect(start, y, std::min(length, area.getRight() - start), 0.6f);
    }

    // Soft diagonal sheen across the plate.
    juce::ColourGradient sheen(Colours::white.withAlpha(0.0f), area.getX(), area.getBottom(),
                               Colours::white.withAlpha(0.0f), area.getRight(), area.getY(), false);
    sheen.addColour(0.45, Colours::white.withAlpha(0.10f * grain));
    sheen.addColour(0.55, Colours::white.withAlpha(0.02f * grain));
    g.setGradientFill(sheen);
    g.fillRect(area);
}

void drawForgedCarbon(Graphics& g, Rectangle<float> area, Colour base, int seed) {
    juce::ColourGradient grad(base.brighter(0.06f), area.getX(), area.getY(),
                              base.darker(0.28f), area.getX(), area.getBottom(), false);
    grad.addColour(0.45, base);
    g.setGradientFill(grad);
    g.fillRect(area);

    juce::Random rng(seed);
    for (int i = 0; i < 26; ++i) {
        const float cx = area.getX() + rng.nextFloat() * area.getWidth();
        const float cy = area.getY() + rng.nextFloat() * area.getHeight();
        const float rw = 26.0f + rng.nextFloat() * 68.0f;
        const float rh = 12.0f + rng.nextFloat() * 30.0f;
        Path facet;
        facet.startNewSubPath(cx - rw * 0.5f, cy - rh * 0.2f);
        facet.lineTo(cx + rw * 0.15f, cy - rh * 0.5f);
        facet.lineTo(cx + rw * 0.55f, cy + rh * 0.1f);
        facet.lineTo(cx - rw * 0.1f, cy + rh * 0.48f);
        facet.closeSubPath();
        const bool glint = (i % 2) == 0;
        g.setColour((glint ? Colour(0xff334155) : Colours::black).withAlpha(glint ? 0.055f : 0.07f));
        g.fillPath(facet);
    }

    Graphics::ScopedSaveState clipState(g);
    g.reduceClipRegion(area.toNearestInt());
    int rowIdx = 0;
    for (float y = area.getY(); y < area.getBottom(); y += 2.0f) {
        drawCarbonTwillRow(g, area, y, rowIdx);
        ++rowIdx;
    }

    juce::ColourGradient sheen(Colour(0xff38bdf8).withAlpha(0.0f), area.getX(), area.getBottom(),
                               Colour(0xff38bdf8).withAlpha(0.0f), area.getRight(), area.getY(), false);
    sheen.addColour(0.48, Colour(0xffbae6fd).withAlpha(0.045f));
    sheen.addColour(0.62, Colours::white.withAlpha(0.02f));
    g.setGradientFill(sheen);
    g.fillRect(area);
}

void drawScrew(Graphics& g, const SkinPalette& pal, Point<float> centre, float radius, float slotAngle) {
    const auto disc = Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre);
    g.setColour(Colours::black.withAlpha(0.35f));
    g.fillEllipse(disc.translated(0.0f, 1.2f).expanded(0.8f));
    g.setGradientFill(juce::ColourGradient(pal.screwLight, disc.getX(), disc.getY(), pal.screwDark,
                                           disc.getRight(), disc.getBottom(), false));
    g.fillEllipse(disc);
    g.setColour(Colours::black.withAlpha(0.45f));
    g.drawEllipse(disc, 0.8f);

    Path slot;
    slot.addRoundedRectangle(-radius * 0.8f, -radius * 0.14f, radius * 1.6f, radius * 0.28f, radius * 0.1f);
    const auto rotate = juce::AffineTransform::rotation(slotAngle).translated(centre);
    g.setColour(Colours::black.withAlpha(0.75f));
    g.fillPath(slot, rotate);
    g.setColour(pal.bevelLight);
    g.strokePath(slot, juce::PathStrokeType(0.5f), rotate.translated(0.0f, 0.6f));
}

void drawRecessedPanel(Graphics& g, const SkinPalette& pal, Rectangle<float> area, float corner) {
    // Machined bezel: light lip below, dark bevel above.
    g.setColour(pal.bevelLight);
    g.drawRoundedRectangle(area.translated(0.0f, 1.0f).expanded(1.0f), corner + 1.0f, 1.0f);
    g.setColour(Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(area.expanded(1.5f), corner + 1.5f);

    g.setGradientFill(juce::ColourGradient(pal.glassTop, area.getX(), area.getY(), pal.glass, area.getX(),
                                           area.getBottom(), false));
    g.fillRoundedRectangle(area, corner);

    // Inner shadow along the top edge sells the recess.
    juce::ColourGradient shade(Colours::black.withAlpha(0.6f), area.getX(), area.getY(), Colours::black.withAlpha(0.0f),
                               area.getX(), area.getY() + 10.0f, false);
    g.setGradientFill(shade);
    g.fillRoundedRectangle(area.withHeight(10.0f), corner);

    // Crystal glass rim: one hairline reflection along the bottom inner edge.
    g.setColour(pal.glassRim.withMultipliedAlpha(0.35f));
    g.fillRect(area.getX() + corner, area.getBottom() - 1.0f, area.getWidth() - 2.0f * corner, 0.6f);
}

void drawLed(Graphics& g, Point<float> centre, float radius, Colour on, float brightness) {
    brightness = juce::jlimit(0.0f, 1.0f, brightness);
    const auto lens = Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(centre);
    if (brightness > 0.02f) {
        juce::ColourGradient glow(on.withAlpha(0.55f * brightness), centre.x, centre.y, on.withAlpha(0.0f),
                                  centre.x + radius * 3.2f, centre.y, true);
        g.setGradientFill(glow);
        g.fillEllipse(lens.expanded(radius * 2.2f));
    }
    g.setColour(Colours::black.withAlpha(0.8f));
    g.fillEllipse(lens.expanded(1.4f));
    const Colour body = on.darker(2.4f).interpolatedWith(on, brightness);
    g.setGradientFill(juce::ColourGradient(body.brighter(0.6f * brightness + 0.1f), centre.x - radius * 0.4f,
                                           centre.y - radius * 0.5f, body.darker(0.4f), centre.x + radius,
                                           centre.y + radius, true));
    g.fillEllipse(lens);
    g.setColour(Colours::white.withAlpha(0.25f + 0.45f * brightness));
    g.fillEllipse(Rectangle<float>(radius * 0.8f, radius * 0.5f).withCentre(centre.translated(-radius * 0.25f, -radius * 0.45f)));
}

void drawEngravedText(Graphics& g, const SkinPalette& pal, const juce::String& text, Rectangle<float> area,
                      const juce::Font& font, juce::Justification just) {
    drawEngravedText(g, pal, text, area, font, just, pal.ink);
}

void drawEngravedText(Graphics& g, const SkinPalette& pal, const juce::String& text, Rectangle<float> area,
                      const juce::Font& font, juce::Justification just, Colour colour) {
    g.setFont(font);
    g.setColour(pal.text.companion.withMultipliedAlpha(colour.getFloatAlpha()));
    g.drawText(text, area.translated(0.0f, pal.text.offsetY), just, false);
    g.setColour(colour);
    g.drawText(text, area, just, false);
}

void drawKeyCap(Graphics& g, const SkinPalette& pal, Rectangle<float> bounds, float corner, bool lit, bool highlighted,
                bool down) {
    g.setColour(Colours::black.withAlpha(0.65f));
    g.fillRoundedRectangle(bounds, corner + 1.0f);
    g.setColour(pal.bevelLight);
    g.drawRoundedRectangle(bounds.translated(0.0f, 1.0f), corner + 1.0f, 0.8f);

    auto cap = bounds.reduced(1.6f).translated(0.0f, down ? 0.8f : 0.0f);
    const float lift = (highlighted ? 0.18f : 0.0f) + (lit ? 0.06f : 0.0f);
    g.setGradientFill(juce::ColourGradient(pal.capTop.brighter(lift), cap.getX(), cap.getY(), pal.capBottom,
                                           cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle(cap, corner);
    // Micro-bevel: one bright hairline on the top edge, dark edge around.
    g.setColour(pal.bevelLight);
    g.fillRect(cap.getX() + corner, cap.getY() + 0.6f, cap.getWidth() - 2.0f * corner, 0.7f);
    g.setColour(pal.capEdge);
    g.drawRoundedRectangle(cap, corner, 0.8f);
}

RobovoxLookAndFeel::RobovoxLookAndFeel() {
    applySkinColours();
}

void RobovoxLookAndFeel::setSkin(int skin) {
    skin_ = juce::jlimit(0, kNumSkins - 1, skin);
    applySkinColours();
}

void RobovoxLookAndFeel::applySkinColours() {
    const auto& pal = palette();
    setColour(juce::Slider::textBoxTextColourId, pal.lcdText);
    setColour(juce::Slider::textBoxBackgroundColourId, pal.lcdBack);
    setColour(juce::Slider::textBoxOutlineColourId, Colours::black.withAlpha(0.7f));
    setColour(juce::Slider::textBoxHighlightColourId, pal.accent.withAlpha(0.4f));
    setColour(juce::Label::textWhenEditingColourId, pal.lcdText);
    setColour(juce::TextEditor::textColourId, pal.lcdText);
    setColour(juce::TextEditor::backgroundColourId, pal.lcdBack);
    setColour(juce::TextEditor::highlightColourId, pal.accent.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, pal.accent);
    setColour(juce::PopupMenu::backgroundColourId, pal.darkChassis ? Colour(0xff17181b) : Colour(0xffeceae4));
    setColour(juce::PopupMenu::textColourId, pal.darkChassis ? pal.ink : pal.ink);
    setColour(juce::PopupMenu::headerTextColourId, pal.darkChassis ? pal.accent : pal.stripe.darker(0.2f));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, pal.accent.withAlpha(0.85f));
    setColour(juce::PopupMenu::highlightedTextColourId, pal.darkChassis ? Colours::black : Colours::white);
}

juce::Font RobovoxLookAndFeel::getLabelFont(juce::Label&) { return labelFont(12.0f, 0.08f); }

juce::Label* RobovoxLookAndFeel::createSliderTextBox(juce::Slider& slider) {
    auto* label = LookAndFeel_V4::createSliderTextBox(slider);
    label->setFont(labelFont(12.0f, 0.08f));
    label->setJustificationType(juce::Justification::centred);
    return label;
}

void RobovoxLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int width, int height, float sliderPos,
                                          float startAngle, float endAngle, juce::Slider& slider) {
    const auto area = Rectangle<int>(x, y, width, height).toFloat();
    const float outer = std::min(area.getWidth(), area.getHeight()) * 0.5f - 1.0f;
    const auto c = area.getCentre();
    const float span = endAngle - startAngle;
    const float angle = startAngle + sliderPos * span;
    const auto& props = slider.getProperties();
    const bool bipolar = props.getWithDefault("bipolar", false);
    // Bipolar knobs draw the arc from the zero position (e.g. 0 dB on a -24..+12 range).
    const auto zero = static_cast<float>(slider.valueToProportionOfLength(0.0));
    const float arcFrom = bipolar ? startAngle + juce::jlimit(0.0f, 1.0f, zero) * span : startAngle;

    const auto& pal = palette();
    const int grp = juce::jlimit(0, 2, static_cast<int>(props.getWithDefault("group", 0)));
    const Colour activeArc = pal.useGroupAccents ? pal.groupAccents[static_cast<std::size_t>(grp)] : pal.arc;
    const Colour activeGlow = pal.useGroupAccents ? activeArc : pal.pointerGlow;

    drawTickRing(g, c, outer, startAngle, endAngle);
    const float cliffFrom = static_cast<float>(static_cast<double>(props.getWithDefault("cliffFrom", -1.0)));
    const float cliffTo = static_cast<float>(static_cast<double>(props.getWithDefault("cliffTo", -1.0)));
    if (cliffFrom >= 0.0f && cliffTo >= cliffFrom) {
        drawCliffHatch(g, c, outer - 7.0f, startAngle + cliffFrom * span, startAngle + cliffTo * span);
    }
    drawValueArc(g, c, outer - 7.0f, arcFrom, angle, startAngle, endAngle, activeArc);
    drawKnobBody(g, c, outer - 12.0f);
    const float ghost = static_cast<float>(static_cast<double>(props.getWithDefault("ghost", -1.0)));
    if (ghost >= 0.0f && std::abs(ghost - sliderPos) > 0.004f) {
        drawGhostNeedle(g, c, outer - 3.0f, startAngle + ghost * span);
    }
    drawPointer(g, c, outer - 12.0f, angle, activeGlow);
}

void RobovoxLookAndFeel::drawTickRing(Graphics& g, Point<float> c, float radius, float startAngle, float endAngle) const {
    constexpr int kTicks = 11;
    const auto& pal = palette();
    for (int i = 0; i < kTicks; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kTicks - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const bool major = i == 0 || i == kTicks / 2 || i == kTicks - 1;
        g.setColour(pal.ink.withAlpha(major ? 0.95f : 0.6f));
        g.drawLine(juce::Line<float>(polar(c, radius - (major ? 4.0f : 2.5f), a), polar(c, radius, a)),
                   major ? 1.6f : 1.0f);
    }
}

void RobovoxLookAndFeel::drawCliffHatch(Graphics& g, Point<float> c, float radius, float fromAngle, float toAngle) const {
    // Narrow morph boundaries get a minimum visual width of ~9 degrees so the cliff is readable.
    constexpr float kMinSpan = 0.16f;
    const float mid = 0.5f * (fromAngle + toAngle);
    const float half = std::max(0.5f * (toAngle - fromAngle), 0.5f * kMinSpan);
    const float a0 = mid - half, a1 = mid + half;
    const auto& pal = palette();
    Path band;
    band.addCentredArc(c.x, c.y, radius + 3.2f, radius + 3.2f, 0.0f, a0, a1, true);
    band.addCentredArc(c.x, c.y, radius - 3.2f, radius - 3.2f, 0.0f, a1, a0, false);
    band.closeSubPath();
    g.setColour(pal.hatch.withMultipliedAlpha(0.18f));
    g.fillPath(band);
    juce::Graphics::ScopedSaveState save(g);
    g.reduceClipRegion(band);
    g.setColour(pal.hatch);
    const auto box = band.getBounds();
    for (float d = -box.getHeight(); d < box.getWidth(); d += 2.6f) {
        g.drawLine(box.getX() + d, box.getBottom(), box.getX() + d + box.getHeight(), box.getY(), 0.8f);
    }
}

void RobovoxLookAndFeel::drawValueArc(Graphics& g, Point<float> c, float radius, float fromAngle, float toAngle,
                                      float startAngle, float endAngle, Colour arcColour) const {
    const auto& pal = palette();
    Path track;
    track.addCentredArc(c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour(Colours::black.withAlpha(pal.darkChassis ? 0.8f : 0.55f));
    g.strokePath(track, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (std::abs(toAngle - fromAngle) < 0.001f) return;
    Path value;
    value.addCentredArc(c.x, c.y, radius, radius, 0.0f, std::min(fromAngle, toAngle), std::max(fromAngle, toAngle), true);
    g.setColour(arcColour.withAlpha(0.35f));
    g.strokePath(value, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(arcColour);
    g.strokePath(value, juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void RobovoxLookAndFeel::drawKnobBody(Graphics& g, Point<float> c, float radius) const {
    const auto& pal = palette();
    const auto skirt = Rectangle<float>(radius * 2.0f, radius * 2.0f).withCentre(c);
    g.setColour(Colours::black.withAlpha(0.45f));
    g.fillEllipse(skirt.translated(0.0f, 2.5f).expanded(1.0f));

    // Precision knurled skirt: fine alternating flutes.
    g.setGradientFill(juce::ColourGradient(pal.skirtLight, skirt.getX(), skirt.getY(), pal.skirtDark,
                                           skirt.getRight(), skirt.getBottom(), false));
    g.fillEllipse(skirt);
    constexpr int kKnurls = 72;
    for (int i = 0; i < kKnurls; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kKnurls);
        const bool dark = i % 2 == 0;
        g.setColour(dark ? pal.knurl.withAlpha(0.32f) : Colours::white.withAlpha(pal.darkChassis ? 0.07f : 0.24f));
        g.drawLine(juce::Line<float>(polar(c, radius * 0.84f, a), polar(c, radius - 0.4f, a)), 0.8f);
    }
    g.setColour(Colours::black.withAlpha(0.7f));
    g.drawEllipse(skirt, 1.0f);

    // Chamfer ring between skirt and cap.
    const float capR = radius * 0.78f;
    const auto chamfer = Rectangle<float>((capR + 1.4f) * 2.0f, (capR + 1.4f) * 2.0f).withCentre(c);
    g.setGradientFill(juce::ColourGradient(pal.bevelLight, chamfer.getX(), chamfer.getY(), Colours::black.withAlpha(0.5f),
                                           chamfer.getX(), chamfer.getBottom(), false));
    g.fillEllipse(chamfer);

    // Machined cap with concentric tooling rings and a specular hot-spot.
    const auto cap = Rectangle<float>(capR * 2.0f, capR * 2.0f).withCentre(c);
    g.setGradientFill(juce::ColourGradient(pal.capLight, cap.getX(), cap.getY(), pal.capDark, cap.getRight(),
                                           cap.getBottom(), false));
    g.fillEllipse(cap);
    for (float r = capR - 1.2f; r > 2.0f; r -= 1.3f) {
        g.setColour((static_cast<int>(r * 2.0f) % 2 == 0 ? Colours::white : Colours::black).withAlpha(0.05f));
        g.drawEllipse(Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(c), 0.6f);
    }
    juce::ColourGradient spec(Colours::white.withAlpha(pal.darkChassis ? 0.16f : 0.6f), c.x - capR * 0.35f,
                              c.y - capR * 0.45f, Colours::white.withAlpha(0.0f), c.x + capR * 0.3f, c.y + capR * 0.3f, true);
    g.setGradientFill(spec);
    g.fillEllipse(cap);
    g.setColour(pal.bevelLight);
    g.drawEllipse(cap.reduced(0.5f), 0.8f);
}

void RobovoxLookAndFeel::drawGhostNeedle(Graphics& g, Point<float> c, float radius, float angle) const {
    const auto& pal = palette();
    // Dashed factory-position needle across the ring plus a small outward chevron.
    Path line;
    line.startNewSubPath(polar(c, radius * 0.48f, angle));
    line.lineTo(polar(c, radius + 1.0f, angle));
    Path dashed;
    const std::array<float, 2> dashes{{2.2f, 1.6f}};
    juce::PathStrokeType(1.3f).createDashedStroke(dashed, line, dashes.data(), static_cast<int>(dashes.size()));
    g.setColour(pal.ghost);
    g.fillPath(dashed);
    Path chevron;
    chevron.addTriangle(polar(c, radius + 4.6f, angle - 0.075f), polar(c, radius + 4.6f, angle + 0.075f),
                        polar(c, radius + 1.2f, angle));
    g.fillPath(chevron);
}

void RobovoxLookAndFeel::drawPointer(Graphics& g, Point<float> c, float radius, float angle, Colour glowColour) const {
    const auto& pal = palette();
    const auto inner = polar(c, radius * 0.22f, angle);
    const auto tip = polar(c, radius * 0.96f, angle);
    if (pal.darkChassis) {
        // Glowing pointer optics: soft halo, then a bright core line.
        g.setColour(glowColour.withAlpha(0.32f));
        g.drawLine(juce::Line<float>(polar(c, radius * 0.4f, angle), tip), 5.0f);
        g.setColour(Colours::black.withAlpha(0.9f));
        g.drawLine(juce::Line<float>(inner, tip), 3.0f);
        g.setColour(pal.pointerCore);
        g.drawLine(juce::Line<float>(polar(c, radius * 0.45f, angle), tip), 1.6f);
        return;
    }
    g.setColour(pal.pointerCore);
    g.drawLine(juce::Line<float>(inner, tip), 3.4f);
    g.setColour(glowColour);
    g.drawLine(juce::Line<float>(polar(c, radius * 0.5f, angle), tip), 1.6f);
}

}  // namespace robovox::ui
