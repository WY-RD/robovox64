#include "PluginEditor.h"

#include <cmath>
#include <vector>

#ifndef ROBOVOX_VERSION_STRING
#define ROBOVOX_VERSION_STRING "1.0.0"
#endif

namespace robovox::ui {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::Graphics;
using juce::Path;
using juce::Rectangle;

namespace {

constexpr const char* kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr float kPi = juce::MathConstants<float>::pi;
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

juce::String utf8(const char* text) { return juce::String(juce::CharPointer_UTF8(text)); }
juce::String bullet() { return utf8("\xe2\x80\xa2"); }
juce::String delta() { return utf8("\xce\x94"); }

// 7-segment encoding, bits: a=1 b=2 c=4 d=8 e=16 f=32 g=64.
int segmentMask(juce::juce_wchar ch) {
    switch (ch) {
        case '0': return 0x3f;
        case '1': return 0x06;
        case '2': return 0x5b;
        case '3': return 0x4f;
        case '4': return 0x66;
        case '5': return 0x6d;
        case '6': return 0x7d;
        case '7': return 0x07;
        case '8': return 0x7f;
        case '9': return 0x6f;
        case 'A': return 0x77;
        case 'B': return 0x7c;
        case 'C': return 0x39;
        case 'D': return 0x5e;
        case 'E': return 0x79;
        case 'F': return 0x71;
        case 'G': return 0x3d;
        case 'H': return 0x76;
        case 'I': return 0x30;
        case 'J': return 0x1e;
        case 'L': return 0x38;
        case 'N': return 0x54;
        case 'O': return 0x3f;
        case 'P': return 0x73;
        case 'R': return 0x50;
        case 'S': return 0x6d;
        case 'T': return 0x78;
        case 'U': return 0x3e;
        case 'Y': return 0x6e;
        case '-': return 0x40;
        default: return 0x00;
    }
}

struct Cell {
    juce::juce_wchar ch = ' ';
    bool sharp = false;
};

std::vector<Cell> toCells(const juce::String& text) {
    std::vector<Cell> cells;
    for (auto ch : text) {
        if (ch == '#' && !cells.empty()) {
            cells.back().sharp = true;
            continue;
        }
        cells.push_back({juce::CharacterFunctions::toUpperCase(ch), false});
    }
    return cells;
}

Path horizontalSegment(float x0, float x1, float y, float t) {
    Path p;
    p.startNewSubPath(x0, y);
    p.lineTo(x0 + t * 0.5f, y - t * 0.5f);
    p.lineTo(x1 - t * 0.5f, y - t * 0.5f);
    p.lineTo(x1, y);
    p.lineTo(x1 - t * 0.5f, y + t * 0.5f);
    p.lineTo(x0 + t * 0.5f, y + t * 0.5f);
    p.closeSubPath();
    return p;
}

Path verticalSegment(float x, float y0, float y1, float t) {
    Path p;
    p.startNewSubPath(x, y0);
    p.lineTo(x + t * 0.5f, y0 + t * 0.5f);
    p.lineTo(x + t * 0.5f, y1 - t * 0.5f);
    p.lineTo(x, y1);
    p.lineTo(x - t * 0.5f, y1 - t * 0.5f);
    p.lineTo(x - t * 0.5f, y0 + t * 0.5f);
    p.closeSubPath();
    return p;
}

std::array<Path, 7> segmentPaths(Rectangle<float> r) {
    const float t = r.getWidth() * 0.19f;
    const float gap = t * 0.18f;
    const float left = r.getX() + t * 0.5f, right = r.getRight() - t * 0.5f;
    const float top = r.getY() + t * 0.5f, mid = r.getCentreY(), bottom = r.getBottom() - t * 0.5f;
    return {horizontalSegment(left + gap, right - gap, top, t),      // a
            verticalSegment(right, top + gap, mid - gap, t),         // b
            verticalSegment(right, mid + gap, bottom - gap, t),      // c
            horizontalSegment(left + gap, right - gap, bottom, t),   // d
            verticalSegment(left, mid + gap, bottom - gap, t),       // e
            verticalSegment(left, top + gap, mid - gap, t),          // f
            horizontalSegment(left + gap, right - gap, mid, t)};     // g
}

void drawSharp(Graphics& g, Rectangle<float> r, Colour colour) {
    g.setColour(colour);
    const float w = r.getWidth();
    g.drawLine(r.getX() + w * 0.35f, r.getY(), r.getX() + w * 0.25f, r.getBottom(), 1.4f);
    g.drawLine(r.getX() + w * 0.75f, r.getY(), r.getX() + w * 0.65f, r.getBottom(), 1.4f);
    g.drawLine(r.getX(), r.getY() + r.getHeight() * 0.35f, r.getRight(), r.getY() + r.getHeight() * 0.3f, 1.4f);
    g.drawLine(r.getX(), r.getY() + r.getHeight() * 0.72f, r.getRight(), r.getY() + r.getHeight() * 0.67f, 1.4f);
}

void drawCell(Graphics& g, const SkinPalette& pal, Rectangle<float> r, const Cell& cell) {
    const auto shear = juce::AffineTransform::translation(0.0f, -r.getBottom())
                           .sheared(-0.09f, 0.0f)
                           .translated(0.0f, r.getBottom());
    const auto paths = segmentPaths(r);
    const int mask = segmentMask(cell.ch);
    for (std::size_t s = 0; s < paths.size(); ++s) {
        const bool lit = (mask >> s) & 1;
        if (lit) {
            g.setColour(pal.segmentOn.withAlpha(0.28f));
            g.strokePath(paths[s], juce::PathStrokeType(3.0f), shear);
        }
        g.setColour(lit ? pal.segmentOn : pal.segmentOff);
        g.fillPath(paths[s], shear);
    }
    if (cell.sharp) {
        const float size = r.getWidth() * 0.42f;
        drawSharp(g, Rectangle<float>(r.getRight() + 1.0f, r.getY() - 1.0f, size, size * 1.1f), pal.segmentOn);
    }
}

juce::String bandLabel(int k) {
    const float hz = robovox::VintageVocoder::bandCenter(k);
    if (hz < 1000.0f) return juce::String(juce::roundToInt(hz));
    return juce::String(hz / 1000.0f, 1) + "K";
}

juce::String resolveCarrierReadout(int modelIndex, const std::array<float, 7>& weights, Colour& ledCol) {
    if (modelIndex == 1) { ledCol = colours::turquoise;   return "LOCK: 3xOSC"; }
    if (modelIndex == 2) { ledCol = colours::ruby;        return "LOCK: CHIP"; }
    if (modelIndex == 3) { ledCol = colours::amber;       return "LOCK: MOOG"; }
    if (modelIndex == 4) { ledCol = colours::cyan;        return "LOCK: DX100"; }
    if (modelIndex == 5) { ledCol = colours::ymoGold;     return "KORG RES"; }
    if (modelIndex == 6) { ledCol = colours::talkerGreen; return "LOCK: TALKER"; }
    if (modelIndex == 7) { ledCol = colours::eiffelBlue;  return "LOCK: VOCAL"; }
    if (weights[6] > 0.35f) { ledCol = colours::eiffelBlue;  return "AUTO: VOCALIST"; }
    if (weights[5] > 0.35f) { ledCol = colours::talkerGreen; return "AUTO: TALKER"; }
    if (weights[4] > 0.35f) { ledCol = colours::ymoGold;     return "AUTO: KORG"; }
    if (weights[3] > 0.35f) { ledCol = colours::cyan;    return "AUTO: DX100"; }
    if (weights[2] > 0.35f) { ledCol = colours::amber;   return "AUTO: MOOG"; }
    if (weights[1] > 0.35f) { ledCol = colours::ruby;    return "AUTO: CHIP"; }
    ledCol = colours::turquoise;
    return "AUTO: 3xOSC";
}

bool presetNeedsMidi(int index) {
    const int clamped = std::clamp(index, 0, robovox::kNumPresets - 1);
    return robovox::kPresets[static_cast<std::size_t>(clamped)].params.mode == robovox::Mode::Manual;
}

Colour presetLedColour(int index) {
    if (index == 15) return colours::eiffelBlue;
    if (index == 14) return colours::talkerGreen;
    if (index == 13) return colours::ymoGold;
    if (index == 11 || index == 12) return colours::cyan;
    if (index == 0 || index == 10) return colours::turquoise;
    if (index == 5 || index == 6 || index == 9) return colours::amber;
    return colours::ruby;
}

const char* carrierLongName(robovox::CarrierModel model) {
    static constexpr std::array<const char*, 8> kNames{{"AUTO MORPH", "3xOSC / VP-330", "SPEECH LSI", "MINIMOOG TB",
                                                        "DX100 4-OP FM", "KORG PS-3100", "TALKER LPC-24",
                                                        "EURO VOCALIST"}};
    const int idx = std::clamp(static_cast<int>(model), 0, 7);
    return kNames[static_cast<std::size_t>(idx)];
}

// Vector microphone glyph (AUTO / voice-only presets).
void drawMicGlyph(Graphics& g, Rectangle<float> r, Colour colour) {
    const float w = r.getWidth(), h = r.getHeight();
    const auto capsule = Rectangle<float>(w * 0.34f, h * 0.56f).withCentre({r.getCentreX(), r.getY() + h * 0.32f});
    g.setColour(colour);
    g.fillRoundedRectangle(capsule, capsule.getWidth() * 0.5f);
    Path cradle;
    cradle.addCentredArc(r.getCentreX(), r.getY() + h * 0.40f, w * 0.30f, h * 0.26f, 0.0f, kPi * 0.5f, kPi * 1.5f, true);
    g.strokePath(cradle, juce::PathStrokeType(1.1f));
    g.drawLine(r.getCentreX(), r.getY() + h * 0.66f, r.getCentreX(), r.getBottom() - h * 0.06f, 1.1f);
    g.drawLine(r.getCentreX() - w * 0.2f, r.getBottom() - h * 0.06f, r.getCentreX() + w * 0.2f, r.getBottom() - h * 0.06f, 1.1f);
}

// Vector piano-keys glyph (MANUAL / needs-MIDI presets).
void drawKeysGlyph(Graphics& g, Rectangle<float> r, Colour colour, float glow = 0.0f, int litKey = -1) {
    constexpr int kWhite = 5;
    const float kw = r.getWidth() / static_cast<float>(kWhite);
    for (int i = 0; i < kWhite; ++i) {
        const auto key = Rectangle<float>(r.getX() + static_cast<float>(i) * kw, r.getY(), kw - 0.8f, r.getHeight());
        g.setColour(i == litKey ? colour.brighter(0.4f).withAlpha(0.55f + 0.45f * glow) : colour.withAlpha(0.85f));
        g.fillRect(key);
    }
    g.setColour(Colours::black.withAlpha(0.9f));
    for (int i : {0, 1, 3}) {
        const float x = r.getX() + (static_cast<float>(i) + 1.0f) * kw - kw * 0.32f;
        g.fillRect(x, r.getY(), kw * 0.56f, r.getHeight() * 0.6f);
    }
}

void drawPill(Graphics& g, Rectangle<float> r, Colour colour, const juce::String& text, float fontSize, bool filled) {
    g.setColour(colour.withAlpha(filled ? 0.85f : 0.16f));
    g.fillRoundedRectangle(r, 2.5f);
    g.setColour(colour.withAlpha(0.85f));
    g.drawRoundedRectangle(r, 2.5f, 0.8f);
    g.setFont(labelFont(fontSize, 0.06f));
    g.setColour(filled ? Colours::black : colour);
    g.drawFittedText(text, r.toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

// ---- Touch-to-Explain --------------------------------------------------------------------------------------

struct Polarity {
    const char* left;
    const char* centre;
    const char* right;
};

constexpr std::array<Polarity, 9> kPolarity{{{"<- HUMAN GLIDE", "MELODIC", "ROBOT MONOTONE ->"},
                                            {"<- SOFT / WIDE", "FOCUSED", "SHARP RINGING ->"},
                                            {"<- CHUNKY STEPS", "STEPPED", "SMOOTH GLIDE ->"},
                                            {"<- DEEP (LARGE)", "NATURAL", "MINI (SMALL) ->"},
                                            {"<- SOFT / MUFFLED", "BALANCED", "CRISP SIBILANTS ->"},
                                            {"<- CLEAN HI-FI", "VINTAGE", "12-BIT GRIT ->"},
                                            {"<- DRY MONO", "ENSEMBLE", "WIDE STEREO ->"},
                                            {"<- DRY VOICE", "BLEND", "FULL ROBOT ->"},
                                            {"<- QUIETER", "0 dB", "LOUDER ->"}}};

constexpr std::array<bool, 9> kBipolarKnob{{false, false, false, true, false, false, false, false, true}};

const Polarity& polarityFor(int knob) {
    return kPolarity[static_cast<std::size_t>(std::clamp(knob, 0, 8))];
}

// A canonical open vowel /a/ envelope used when no voice is present.
float canonicalEnvelope(float band) {
    const auto peak = [band](float centre, float width, float height) {
        const float d = (band - centre) / width;
        return height * std::exp(-d * d);
    };
    return std::clamp(0.12f + peak(4.5f, 1.8f, 0.78f) + peak(8.5f, 1.6f, 0.62f) + peak(12.5f, 1.8f, 0.34f), 0.0f, 1.0f);
}

std::array<float, TelemetryDisplay::kBands> referenceEnvelope(const TelemetryDisplay::State& s) {
    std::array<float, TelemetryDisplay::kBands> env{};
    const float loudest = *std::max_element(s.levels.begin(), s.levels.end());
    for (int k = 0; k < TelemetryDisplay::kBands; ++k) {
        const auto ku = static_cast<std::size_t>(k);
        env[ku] = loudest > 0.12f ? std::max(s.levels[ku], 0.08f) : canonicalEnvelope(static_cast<float>(k));
    }
    return env;
}

float sampleEnvelope(const std::array<float, TelemetryDisplay::kBands>& env, float pos) {
    if (pos <= 0.0f) return env.front() * std::max(0.0f, 1.0f + pos * 0.5f);
    if (pos >= static_cast<float>(TelemetryDisplay::kBands - 1)) return env.back();
    const int i0 = static_cast<int>(pos);
    const float frac = pos - static_cast<float>(i0);
    return env[static_cast<std::size_t>(i0)] * (1.0f - frac) + env[static_cast<std::size_t>(i0 + 1)] * frac;
}

void drawGrid(Graphics& g, const SkinPalette& pal, Rectangle<float> area) {
    g.setColour(pal.caption.withAlpha(0.10f));
    for (int i = 1; i < 4; ++i) {
        const float y = area.getY() + area.getHeight() * static_cast<float>(i) / 4.0f;
        g.fillRect(area.getX(), y, area.getWidth(), 0.6f);
    }
    for (int i = 1; i < 8; ++i) {
        const float x = area.getX() + area.getWidth() * static_cast<float>(i) / 8.0f;
        g.fillRect(x, area.getY(), 0.6f, area.getHeight());
    }
    g.setColour(pal.caption.withAlpha(0.28f));
    g.drawRect(area, 0.6f);
}

void strokeTrace(Graphics& g, const Path& p, Colour colour, bool dashed) {
    if (!dashed) {
        g.setColour(colour.withAlpha(0.25f));
        g.strokePath(p, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(colour);
        g.strokePath(p, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }
    Path out;
    const std::array<float, 2> dashes{{3.0f, 2.4f}};
    juce::PathStrokeType(1.0f).createDashedStroke(out, p, dashes.data(), static_cast<int>(dashes.size()));
    g.setColour(colour);
    g.fillPath(out);
}

float voiceWave(float x) {
    return 0.55f * std::sin(kTwoPi * 2.3f * x) + 0.25f * std::sin(kTwoPi * 5.9f * x + 0.7f) +
           0.15f * std::sin(kTwoPi * 11.3f * x + 1.9f);
}

float contourF0(float x) {
    return 0.28f * std::sin(kTwoPi * 1.3f * x) + 0.12f * std::sin(kTwoPi * 3.7f * x + 1.0f);
}

// Curve explainers: y in [-0.5, 0.5] (positive = up) for x in [0, 1] at knob position `norm`.
float curveRobot(float norm, float x) {
    const float f = contourF0(x);
    const float quant = std::round(f * 8.0f) / 8.0f * (1.0f - 0.85f * norm);
    return f + (quant - f) * norm;
}

float curveEdge(float norm, float x) {
    const float q = 3.0f + 15.0f * norm;
    float best = 0.0f;
    for (float centre : {0.22f, 0.5f, 0.78f}) {
        const float r = std::exp2((x - centre) * 3.2f);
        best = std::max(best, 1.0f / std::sqrt(1.0f + q * q * (r - 1.0f / r) * (r - 1.0f / r)));
    }
    return best * 0.9f - 0.45f;
}

float curveStepRate(float norm, float x) {
    const float steps = 4.0f * std::pow(16.0f, norm);
    const float held = std::floor(x * steps) / steps;
    return 0.30f * std::sin(kTwoPi * 1.5f * held) + 0.12f * std::sin(kTwoPi * 4.1f * held);
}

float curveCrush(float norm, float x) {
    const float levels = std::max(2.0f, std::round(48.0f * std::pow(1.0f - norm, 1.6f) + 2.0f));
    const float rate = 220.0f - 190.0f * norm;
    const float held = std::floor(x * rate) / rate;
    const float v = std::sin(kTwoPi * 2.0f * held);
    return 0.42f * std::round(v * levels) / levels;
}

float curveMix(float norm, float x) {
    const float saw = 2.0f * (x * 6.0f - std::floor(x * 6.0f)) - 1.0f;
    return 0.42f * (voiceWave(x) * (1.0f - norm) + saw * 0.8f * norm);
}

float curveOutput(float norm, float x) {
    const float db = -24.0f + 36.0f * norm;
    const float gain = std::pow(10.0f, db / 20.0f);
    return std::clamp(0.26f * gain * std::sin(kTwoPi * 3.0f * x), -0.48f, 0.48f);
}

using CurveFn = float (*)(float, float);

CurveFn curveFor(int knob) {
    switch (knob) {
        case 0: return curveRobot;
        case 1: return curveEdge;
        case 2: return curveStepRate;
        case 5: return curveCrush;
        case 7: return curveMix;
        case 8: return curveOutput;
        default: return nullptr;
    }
}

Path buildCurve(CurveFn fn, float norm, Rectangle<float> area) {
    Path p;
    constexpr int kPoints = 220;
    for (int i = 0; i <= kPoints; ++i) {
        const float x = static_cast<float>(i) / static_cast<float>(kPoints);
        const float y = area.getCentreY() - fn(norm, x) * area.getHeight();
        const float px = area.getX() + x * area.getWidth();
        if (i == 0) p.startNewSubPath(px, y);
        else p.lineTo(px, y);
    }
    return p;
}

void paintCurveExplainer(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    const CurveFn fn = curveFor(s.explainKnob);
    if (fn == nullptr) return;
    drawGrid(g, pal, area);
    if (s.explainKnob == 8) {
        // 0 dB reference rails.
        g.setColour(pal.caption.withAlpha(0.5f));
        g.fillRect(area.getX(), area.getCentreY() - 0.26f * area.getHeight(), area.getWidth(), 0.7f);
        g.fillRect(area.getX(), area.getCentreY() + 0.26f * area.getHeight(), area.getWidth(), 0.7f);
    }
    if (s.explainGhostNorm >= 0.0f && std::abs(s.explainGhostNorm - s.explainNorm) > 0.004f) {
        strokeTrace(g, buildCurve(fn, s.explainGhostNorm, area), pal.ghost.withAlpha(0.75f), true);
    }
    strokeTrace(g, buildCurve(fn, s.explainNorm, area), pal.segmentOn, false);
}

Path headProfile() {
    // Unit side-view head (facing right), x in [0,1], y in [0,1.2] (neck base at y = 1.2).
    Path p;
    p.startNewSubPath(0.30f, 1.20f);
    p.lineTo(0.24f, 0.96f);
    p.cubicTo(0.06f, 0.82f, 0.04f, 0.46f, 0.18f, 0.30f);
    p.cubicTo(0.28f, 0.10f, 0.46f, 0.02f, 0.62f, 0.05f);
    p.cubicTo(0.78f, 0.09f, 0.84f, 0.24f, 0.82f, 0.38f);
    p.lineTo(0.93f, 0.55f);
    p.lineTo(0.84f, 0.60f);
    p.lineTo(0.87f, 0.69f);
    p.lineTo(0.83f, 0.73f);
    p.lineTo(0.86f, 0.80f);
    p.quadraticTo(0.83f, 0.93f, 0.70f, 0.95f);
    p.lineTo(0.62f, 1.00f);
    p.lineTo(0.66f, 1.20f);
    p.closeSubPath();
    return p;
}

Path vocalTract() {
    Path p;
    p.startNewSubPath(0.82f, 0.715f);
    p.cubicTo(0.70f, 0.70f, 0.56f, 0.64f, 0.50f, 0.74f);
    p.cubicTo(0.46f, 0.84f, 0.47f, 0.98f, 0.46f, 1.14f);
    return p;
}

void paintHead(Graphics& g, const SkinPalette& pal, Rectangle<float> box, float formant) {
    const float tract = std::exp2(-formant / 12.0f);            // vocal-tract length factor
    const float scale = std::sqrt(tract);
    const float unit = box.getHeight() / 1.32f;
    const auto place = [&box, unit](float sc) {
        return juce::AffineTransform::translation(-0.5f, -1.2f)
            .scaled(unit * sc)
            .translated(box.getCentreX(), box.getBottom() - 12.0f);
    };
    const Path head = headProfile();
    Path natural(head);
    natural.applyTransform(place(1.0f));
    strokeTrace(g, natural, pal.caption.withAlpha(0.7f), true);

    Path live(head);
    live.applyTransform(place(scale));
    g.setColour(pal.segmentOn.withAlpha(0.14f));
    g.fillPath(live);
    strokeTrace(g, live, pal.segmentOn, false);
    Path tube = vocalTract();
    tube.applyTransform(place(scale));
    g.setColour(pal.glassText.withAlpha(0.9f));
    g.strokePath(tube, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont(labelFont(8.5f, 0.08f));
    g.setColour(pal.glassText);
    g.drawText("TRACT " + juce::String(tract, 2) + "x", box.withTop(box.getBottom() - 11.0f), juce::Justification::centred, false);
}

void paintEnvelopeShift(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    drawGrid(g, pal, area);
    const auto env = referenceEnvelope(s);
    const float shift = s.explainPlain / 12.0f * 2.54f;          // 16 bands ~ 6.3 octaves
    const float colW = area.getWidth() / static_cast<float>(TelemetryDisplay::kBands);
    Path natural;
    for (int k = 0; k < TelemetryDisplay::kBands; ++k) {
        const float fk = static_cast<float>(k);
        const float live = std::clamp(sampleEnvelope(env, fk - shift), 0.0f, 1.0f);
        const auto bar = Rectangle<float>(area.getX() + fk * colW + 2.0f, area.getBottom() - live * area.getHeight() * 0.92f,
                                          colW - 4.0f, live * area.getHeight() * 0.92f);
        g.setColour(pal.segmentOn.withAlpha(0.22f));
        g.fillRect(bar.expanded(1.2f, 0.0f));
        g.setColour(pal.segmentOn.withAlpha(0.85f));
        g.fillRect(bar);
        const float ny = area.getBottom() - env[static_cast<std::size_t>(k)] * area.getHeight() * 0.92f;
        const float nx = area.getX() + (fk + 0.5f) * colW;
        if (k == 0) natural.startNewSubPath(nx, ny);
        else natural.lineTo(nx, ny);
    }
    strokeTrace(g, natural, pal.glassText.withAlpha(0.8f), true);

    g.setFont(labelFont(8.5f, 0.08f));
    g.setColour(pal.glassText);
    const juce::String arrow = shift >= 0.0f ? "FORMANTS -> " : "<- FORMANTS ";
    g.drawText(arrow + (shift >= 0.0f ? "+" : "") + juce::String(shift, 1) + " BANDS",
               area.reduced(4.0f, 2.0f).withHeight(11.0f), juce::Justification::centredRight, false);
    g.setColour(pal.caption);
    g.drawText("- - NATURAL", area.reduced(4.0f, 2.0f).withHeight(11.0f), juce::Justification::centredLeft, false);
}

void paintVoiceSize(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    auto headBox = area.removeFromLeft(118.0f);
    paintHead(g, pal, headBox, s.explainPlain);
    area.removeFromLeft(8.0f);
    paintEnvelopeShift(g, pal, area, s);
}

void paintClarity(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    drawGrid(g, pal, area);
    const auto env = referenceEnvelope(s);
    const float colW = area.getWidth() / static_cast<float>(TelemetryDisplay::kBands);
    const float sib = 0.25f + 1.0f * s.explainNorm;
    const auto hiZone = Rectangle<float>(area.getX() + 10.0f * colW, area.getY(), 6.0f * colW, area.getHeight());
    g.setColour(colours::talkerGreen.withAlpha(0.08f + 0.12f * s.explainNorm));
    g.fillRect(hiZone);
    for (int k = 0; k < TelemetryDisplay::kBands; ++k) {
        const bool hi = k >= 10;
        const float fk = static_cast<float>(k);
        const float lvl = std::clamp(env[static_cast<std::size_t>(k)] * (hi ? sib : 1.0f) + (hi ? 0.18f * s.explainNorm : 0.0f), 0.02f, 1.0f);
        const auto bar = Rectangle<float>(area.getX() + fk * colW + 2.0f, area.getBottom() - lvl * area.getHeight() * 0.9f,
                                          colW - 4.0f, lvl * area.getHeight() * 0.9f);
        g.setColour(hi ? colours::talkerGreen : pal.segmentOn.withAlpha(0.45f));
        g.fillRect(bar);
    }
    g.setFont(labelFont(8.5f, 0.08f));
    g.setColour(colours::talkerGreen);
    g.drawText("BAND 11-16  SIBILANT CLARITY", hiZone.withHeight(12.0f).translated(-120.0f, 2.0f).withWidth(hiZone.getWidth() + 118.0f),
               juce::Justification::centredRight, false);
    g.setColour(pal.caption);
    g.drawText("BAND 1-10 VOWEL BODY", area.reduced(4.0f, 2.0f).withHeight(12.0f), juce::Justification::centredLeft, false);
}

void paintChorus(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    drawGrid(g, pal, area);
    const float norm = s.explainNorm;
    const auto top = area.withHeight(area.getHeight() * 0.5f);
    const auto bottom = area.withTrimmedTop(area.getHeight() * 0.5f);
    const auto wave = [norm](float x, bool right) {
        const float detune = right ? 1.0f + 0.06f * norm : 1.0f - 0.03f * norm;
        const float phase = right ? 1.7f * norm : -0.6f * norm;
        return 0.36f * std::sin(kTwoPi * 3.0f * x * detune + phase) + 0.08f * std::sin(kTwoPi * 7.0f * x + phase);
    };
    for (int ch = 0; ch < 2; ++ch) {
        const auto lane = ch == 0 ? top : bottom;
        Path p;
        for (int i = 0; i <= 200; ++i) {
            const float x = static_cast<float>(i) / 200.0f;
            const float y = lane.getCentreY() - wave(x, ch == 1) * lane.getHeight();
            if (i == 0) p.startNewSubPath(lane.getX() + x * lane.getWidth(), y);
            else p.lineTo(lane.getX() + x * lane.getWidth(), y);
        }
        strokeTrace(g, p, ch == 0 ? pal.segmentOn : colours::cyan, false);
        g.setFont(labelFont(9.0f, 0.1f));
        g.setColour(ch == 0 ? pal.segmentOn : colours::cyan);
        g.drawText(ch == 0 ? "L" : "R", lane.reduced(4.0f, 2.0f), juce::Justification::topLeft, false);
    }
    g.setFont(labelFont(8.5f, 0.08f));
    g.setColour(pal.glassText);
    g.drawText("STEREO WIDTH " + juce::String(juce::roundToInt(norm * 100.0f)) + "%", area.reduced(4.0f, 2.0f),
               juce::Justification::topRight, false);
}

void paintExplainGraphic(Graphics& g, const SkinPalette& pal, Rectangle<float> area, const TelemetryDisplay::State& s) {
    switch (s.explainKnob) {
        case 3: paintVoiceSize(g, pal, area, s); return;
        case 4: paintClarity(g, pal, area, s); return;
        case 6: paintChorus(g, pal, area, s); return;
        default: paintCurveExplainer(g, pal, area, s); return;
    }
}

void paintBanner(Graphics& g, const SkinPalette& pal, Rectangle<float> r, const TelemetryDisplay::State& s) {
    const auto& pol = polarityFor(s.explainKnob);
    const bool bipolar = kBipolarKnob[static_cast<std::size_t>(std::clamp(s.explainKnob, 0, 8))];
    g.setColour(pal.glassTop.brighter(0.15f));
    g.fillRoundedRectangle(r, 3.0f);
    // Position fill: from centre for bipolar knobs, from the left otherwise.
    const float pos = r.getX() + std::clamp(s.explainNorm, 0.0f, 1.0f) * r.getWidth();
    const float from = bipolar ? r.getCentreX() : r.getX();
    g.setColour(pal.segmentOn.withAlpha(0.22f));
    g.fillRoundedRectangle(Rectangle<float>(std::min(from, pos), r.getY(), std::abs(pos - from), r.getHeight()), 3.0f);
    g.setColour(pal.caption.withAlpha(0.5f));
    g.drawRoundedRectangle(r, 3.0f, 0.7f);

    const auto inner = r.reduced(6.0f, 0.0f);
    g.setFont(labelFont(9.0f, 0.1f));
    g.setColour(pal.glassText);
    g.drawText(pol.left, inner, juce::Justification::centredLeft, false);
    g.drawText(pol.right, inner, juce::Justification::centredRight, false);
    g.setColour(pal.segmentOn);
    g.drawText(pol.centre, inner, juce::Justification::centred, false);
    g.setColour(pal.caption);
    const float cw = juce::GlyphArrangement::getStringWidth(labelFont(9.0f, 0.1f), pol.centre) * 0.88f;  // font is h-scaled
    g.drawText(bullet(), Rectangle<float>(r.getCentreX() - cw * 0.5f - 16.0f, r.getY(), 12.0f, r.getHeight()), juce::Justification::centred, false);
    g.drawText(bullet(), Rectangle<float>(r.getCentreX() + cw * 0.5f + 4.0f, r.getY(), 12.0f, r.getHeight()), juce::Justification::centred, false);

    Path marker;
    marker.addTriangle(pos - 4.0f, r.getBottom() + 5.0f, pos + 4.0f, r.getBottom() + 5.0f, pos, r.getBottom() + 0.5f);
    g.setColour(pal.segmentOn);
    g.fillPath(marker);
    if (s.explainGhostNorm >= 0.0f) {
        const float gx = r.getX() + s.explainGhostNorm * r.getWidth();
        g.setColour(pal.ghost);
        g.fillRect(gx - 0.6f, r.getY() - 2.0f, 1.2f, r.getHeight() + 4.0f);
    }
}

}  // namespace

juce::String noteNameForDisplay(int midiNote) {
    midiNote = juce::jlimit(0, 127, midiNote);
    return juce::String(kNoteNames[midiNote % 12]) + juce::String(midiNote / 12 - 1);
}

int displayCellCount(const juce::String& text) {
    return text.length() - text.retainCharacters("#").length();
}

bool isSevenSegmentRenderable(const juce::String& text) {
    for (auto ch : text) {
        const auto up = juce::CharacterFunctions::toUpperCase(ch);
        if (up != ' ' && up != '#' && segmentMask(up) == 0) return false;
    }
    return true;
}

juce::String midiWaitGuideText() {
    return utf8("MIDI KEY WAIT \xe2\x80\x94 PLAY MIDI KEYS (OR USE AUTO)");
}

juce::String polarityBanner(int knobIndex) {
    const auto& pol = polarityFor(knobIndex);
    const juce::String sep = "  " + bullet() + "  ";
    return juce::String(pol.left) + sep + pol.centre + sep + pol.right;
}

// ---- Buttons ------------------------------------------------------------------------------------------------

ModeButton::ModeButton(const juce::String& name) : juce::Button(name) {
    setClickingTogglesState(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void ModeButton::paintButton(Graphics& g, bool highlighted, bool down) {
    const auto& pal = paletteFor(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
    const bool on = getToggleState();
    drawKeyCap(g, pal, bounds, 3.5f, on, highlighted, down);

    auto cap = bounds.reduced(2.5f).translated(0.0f, down ? 0.8f : 0.0f);
    // Illuminated window strip across the top of the cap.
    const float winH = std::max(6.0f, cap.getHeight() * 0.28f);
    const auto window = cap.removeFromTop(winH).reduced(5.0f, 1.2f);
    g.setColour(Colours::black.withAlpha(0.85f));
    g.fillRoundedRectangle(window, 2.0f);
    const Colour lamp = pal.darkChassis ? pal.accent : colours::red;
    if (on) {
        g.setGradientFill(juce::ColourGradient(lamp.brighter(0.5f), window.getCentreX(), window.getCentreY(),
                                               lamp.darker(0.5f), window.getX(), window.getY(), true));
        g.fillRoundedRectangle(window.reduced(0.8f), 1.6f);
        g.setColour(lamp.withAlpha(0.3f));
        g.drawRoundedRectangle(window.expanded(1.5f), 2.5f, 1.5f);
    } else {
        g.setColour(lamp.darker(2.6f));
        g.fillRoundedRectangle(window.reduced(0.8f), 1.6f);
    }

    const auto label = cap.reduced(6.0f, 0.0f);
    drawLed(g, {label.getX() + 6.0f, label.getCentreY()}, 3.6f, lamp, on ? 1.0f : 0.0f);
    drawEngravedText(g, pal, getName(), label.withTrimmedLeft(15.0f), labelFont(12.5f, 0.14f), juce::Justification::centredLeft);
}

MicroButton::MicroButton(const juce::String& name) : juce::Button(name), caption_(name) {
    setClickingTogglesState(false);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void MicroButton::setCaption(const juce::String& caption) {
    if (caption_ == caption) return;
    caption_ = caption;
    repaint();
}

void MicroButton::paintButton(Graphics& g, bool highlighted, bool down) {
    const auto& pal = paletteFor(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = getToggleState();
    drawKeyCap(g, pal, bounds, 2.5f, on, highlighted, down);
    const auto cap = bounds.reduced(2.0f).translated(0.0f, down ? 0.8f : 0.0f);
    drawLed(g, {cap.getX() + 4.5f, cap.getCentreY()}, 2.2f, pal.darkChassis ? pal.accent : colours::red, on ? 1.0f : 0.0f);
    drawEngravedText(g, pal, caption_, cap.withTrimmedLeft(8.0f), labelFont(8.5f, 0.1f), juce::Justification::centred);
}

void MicroButton::mouseUp(const juce::MouseEvent& e) {
    if (e.mods.isPopupMenu() && onRightClick) {
        onRightClick();
        return;
    }
    juce::Button::mouseUp(e);
}

CharacterSwitch::CharacterSwitch() {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void CharacterSwitch::setRetro(bool isRetro) {
    if (retro_ == isRetro) return;
    retro_ = isRetro;
    repaint();
}

void CharacterSwitch::mouseDown(const juce::MouseEvent& e) {
    const bool clickedRetro = e.position.x >= static_cast<float>(getWidth()) * 0.5f;
    const bool nextState = (clickedRetro == retro_) ? !retro_ : clickedRetro;
    setRetro(nextState);
    if (onCharacterChanged) onCharacterChanged(retro_);
}

void CharacterSwitch::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(2.0f);

    g.setColour(Colours::black.withAlpha(0.65f));
    g.fillRoundedRectangle(bounds, 5.0f);
    g.setColour(pal.bevelLight);
    g.drawRoundedRectangle(bounds.translated(0.0f, 1.0f), 5.0f, 0.8f);

    const auto inner = bounds.reduced(2.5f);
    const float halfW = inner.getWidth() * 0.5f;
    const std::array<Rectangle<float>, 2> halves{{inner.withWidth(halfW - 1.0f), inner.withTrimmedLeft(halfW + 1.0f)}};
    const std::array<const char*, 2> names{{"MODERN", "RETRO"}};
    const std::array<Colour, 2> leds{{Colour(0xff38d9a9), colours::red}};
    for (std::size_t i = 0; i < 2; ++i) {
        const bool lit = (i == 1) == retro_;
        const auto& r = halves[i];
        const float sink = pal.darkChassis ? 0.25f : 0.0f;
        const Colour top = lit ? pal.capTop.brighter(0.1f) : pal.capBottom.darker(sink);
        g.setGradientFill(juce::ColourGradient(top, r.getX(), r.getY(), lit ? pal.capBottom : pal.capBottom.darker(sink + 0.25f),
                                               r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 3.5f);
        g.setColour(pal.capEdge);
        g.drawRoundedRectangle(r, 3.5f, 0.8f);
        const auto label = r.reduced(2.0f, 0.0f);
        drawLed(g, {label.getX() + 5.0f, label.getCentreY()}, 3.0f, leds[i], lit ? 1.0f : 0.0f);
        drawEngravedText(g, pal, names[i], label.withTrimmedLeft(10.5f), labelFont(9.5f, 0.08f),
                         juce::Justification::centredLeft, lit ? pal.ink : pal.inkSoft.withAlpha(pal.darkChassis ? 0.6f : 1.0f));
    }
}

// ---- Carrier selector ---------------------------------------------------------------------------------------

CarrierSelector::CarrierSelector() {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void CarrierSelector::setCarrierModel(int modelIndex) {
    const int clamped = std::clamp(modelIndex, 0, 7);
    if (modelIndex_ == clamped) return;
    modelIndex_ = clamped;
    repaint();
}

void CarrierSelector::setActiveEngineWeights(float osc3x, float chip, float moog, float dx100, float korg, float talker, float vocalist) {
    const std::array<float, 7> next{{osc3x, chip, moog, dx100, korg, talker, vocalist}};
    bool changed = false;
    for (std::size_t i = 0; i < next.size(); ++i) changed = changed || std::abs(next[i] - weights_[i]) > 0.01f;
    if (!changed) return;  // repaint only on visible change (the 30 Hz timer repaints the display alone)
    weights_ = next;
    repaint();
}

void CarrierSelector::setDirectModeBadge(int directMode) {
    const int clamped = std::clamp(directMode, 0, 5);
    if (directMode_ == clamped) return;
    directMode_ = clamped;
    repaint();
}

void CarrierSelector::selectModel(int index) {
    modelIndex_ = std::clamp(index, 0, 7);
    directMode_ = 0;
    repaint();
    if (onCarrierChanged) onCarrierChanged(modelIndex_);
}

void CarrierSelector::stepPrevious() {
    selectModel((modelIndex_ + 7) % 8);
}

void CarrierSelector::stepNext() {
    selectModel((modelIndex_ + 1) % 8);
}

void CarrierSelector::mouseDown(const juce::MouseEvent& e) {
    const float x = e.position.x;
    const float w = static_cast<float>(getWidth());
    constexpr float kBtnW = 18.0f;
    if (x < kBtnW) {
        stepPrevious();
        return;
    }
    if (x > w - kBtnW) {
        stepNext();
        return;
    }
    juce::PopupMenu menu;
    menu.addItem(1, "AUTO (PRESET MORPH)", true, modelIndex_ == 0);
    menu.addItem(2, "3xOSC / VP-330 ENS", true, modelIndex_ == 1);
    menu.addItem(3, "SPEECH LSI (TMS/SC-01)", true, modelIndex_ == 2);
    menu.addItem(4, "MINIMOOG VCO TALKBOX", true, modelIndex_ == 3);
    menu.addItem(5, "YAMAHA DX100 4-OP FM", true, modelIndex_ == 4);
    menu.addItem(6, "KORG RES (PS-3100 KLM-62)", true, modelIndex_ == 5);
    menu.addItem(7, "DIGITECH TALKER (LPC-24)", true, directMode_ == 0 && modelIndex_ == 6);
    menu.addItem(8, "EURO VOCALIST (TD-PSOLA)", true, directMode_ == 0 && modelIndex_ == 7);
    if (onDirectEngineSelected) {
        menu.addSectionHeader("DIRECT & HYBRID ENGINES (v3.0)");
        menu.addItem(9, "EURO DIRECT (0MS HARD-TUNE)", true, directMode_ == 1);
        menu.addItem(10, "SAMPLING GLITCH (CARRIER-LESS)", true, directMode_ == 2);
        menu.addItem(11, "METALLIC DROID (RING + COMB)", true, directMode_ == 3);
        menu.addItem(12, "DUAL HYBRID (CARRIER + PSOLA)", true, directMode_ == 4);
        menu.addItem(13, "KEROTUNE 97 (EARLY AUTOTUNE)", true, directMode_ == 5);
    }

    juce::Component::SafePointer<CarrierSelector> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [safeThis](int result) {
        if (safeThis == nullptr) return;
        if (result >= 1 && result <= 8) {
            safeThis->selectModel(result - 1);
        } else if (result >= 9 && result <= 13 && safeThis->onDirectEngineSelected) {
            safeThis->setDirectModeBadge(result - 8);
            safeThis->onDirectEngineSelected(result - 8);
        }
    });
}

void CarrierSelector::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(1.5f);
    constexpr float kBtnW = 18.0f;

    const auto leftBtn = bounds.withWidth(kBtnW);
    const auto rightBtn = bounds.withTrimmedLeft(bounds.getWidth() - kBtnW);
    const auto screen = bounds.withTrimmedLeft(kBtnW + 2.0f).withTrimmedRight(kBtnW + 2.0f);

    for (const auto& btn : {leftBtn, rightBtn}) drawKeyCap(g, pal, btn, 2.0f, false, false, false);
    drawEngravedText(g, pal, "<", leftBtn, labelFont(10.0f, 0.0f), juce::Justification::centred);
    drawEngravedText(g, pal, ">", rightBtn, labelFont(10.0f, 0.0f), juce::Justification::centred);

    drawRecessedPanel(g, pal, screen, 3.5f);

    Colour ledCol = colours::turquoise;
    juce::String modelStr = resolveCarrierReadout(modelIndex_, weights_, ledCol);
    if (directMode_ == 1) { ledCol = colours::eiffelBlue;  modelStr = "DIRECT: EURO"; }
    else if (directMode_ == 2) { ledCol = colours::cyan;   modelStr = "GLITCH SHRED"; }
    else if (directMode_ == 3) { ledCol = colours::amber;  modelStr = "METAL DROID"; }
    else if (directMode_ == 4) { ledCol = colours::talkerGreen; modelStr = "DUAL HYBRID"; }
    else if (directMode_ == 5) { ledCol = colours::ruby;   modelStr = "KEROTUNE 97"; }

    drawLed(g, {screen.getX() + 7.5f, screen.getY() + 8.5f}, 2.8f, ledCol, 1.0f);
    g.setFont(labelFont(9.5f, 0.08f));
    g.setColour(ledCol.brighter(0.2f));
    g.drawText(modelStr, screen.withTrimmedLeft(15.0f).withTrimmedRight(4.0f).withHeight(14.0f),
               juce::Justification::centredLeft, false);

    const float pillW = (screen.getWidth() - 6.0f) / 7.0f;
    const float pillH = 10.0f;
    const float pillY = screen.getY() + 16.5f;
    const struct Pill {
        const char* name;
        Colour col;
        float wgt;
    } pills[7] = {
        {"3X", colours::turquoise, weights_[0]},
        {"CH", colours::ruby, weights_[1]},
        {"MG", colours::amber, weights_[2]},
        {"FM", colours::cyan, weights_[3]},
        {"KG", colours::ymoGold, weights_[4]},
        {"TK", colours::talkerGreen, weights_[5]},
        {"VL", colours::eiffelBlue, weights_[6]}
    };

    for (int i = 0; i < 7; ++i) {
        const auto pr = Rectangle<float>(screen.getX() + 3.0f + static_cast<float>(i) * pillW, pillY, pillW - 1.2f, pillH);
        const float act = std::clamp(pills[i].wgt, 0.0f, 1.0f);
        g.setColour(pills[i].col.withAlpha(0.12f + 0.38f * act));
        g.fillRoundedRectangle(pr, 1.6f);
        g.setColour(pills[i].col.withAlpha(0.25f + 0.65f * act));
        g.drawRoundedRectangle(pr, 1.6f, 0.6f);
        g.setFont(labelFont(6.2f, 0.0f));
        g.setColour(act > 0.2f ? pills[i].col.brighter(0.3f) : pal.caption.withAlpha(0.6f));
        g.drawText(pills[i].name, pr, juce::Justification::centred, false);
    }
}

// ---- Preset selector ----------------------------------------------------------------------------------------

PresetSelector::PresetSelector() {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void PresetSelector::setUserItems(std::vector<UserItem> items) {
    userItems_ = std::move(items);
    const int total = std::max(robovox::kNumPresets, totalPresets());
    index_ = std::clamp(index_, 0, total - 1);
    repaint();
}

void PresetSelector::setPresetIndex(int index) {
    const int total = std::max(robovox::kNumPresets, totalPresets());
    const int clamped = std::clamp(index, 0, total - 1);
    if (index_ == clamped) return;
    index_ = clamped;
    repaint();
}

void PresetSelector::setModified(bool modified) {
    if (modified_ == modified) return;
    modified_ = modified;
    repaint();
}

void PresetSelector::selectPreset(int index) {
    const int total = std::max(robovox::kNumPresets, totalPresets());
    index_ = std::clamp(index, 0, total - 1);
    modified_ = false;
    repaint();
    if (onPresetSelected) onPresetSelected(index_);
}

void PresetSelector::stepPrevious() {
    const int total = std::max(robovox::kNumPresets, totalPresets());
    selectPreset((index_ + total - 1) % total);
}

void PresetSelector::stepNext() {
    const int total = std::max(robovox::kNumPresets, totalPresets());
    selectPreset((index_ + 1) % total);
}

juce::PopupMenu PresetSelector::buildMenu() const {
    // Program IDs stay index + 1 (0..15) and the list keeps factory order inside each group.
    juce::PopupMenu menu;
    for (const bool midiGroup : {false, true}) {
        menu.addSectionHeader(midiGroup ? "NEEDS MIDI (MANUAL)" : "VOICE ONLY (AUTO)");
        for (int i = 0; i < robovox::kNumPresets; ++i) {
            if (presetNeedsMidi(i) != midiGroup) continue;
            menu.addItem(i + 1, robovox::kPresets[static_cast<std::size_t>(i)].name, true, i == index_);
        }
    }
    if (!userItems_.empty()) {
        menu.addSectionHeader("USER PROFILES (.RVXPROFILE)");
        for (std::size_t u = 0; u < userItems_.size(); ++u) {
            const int progIdx = robovox::kNumPresets + static_cast<int>(u);
            menu.addItem(progIdx + 1, userItems_[u].name, true, progIdx == index_);
        }
    }
    if (onImportRequested || onSaveRequested || onCandidateTreeRequested || onLearnSongRequested) {
        menu.addSeparator();
        if (onLearnSongRequested) menu.addItem(10004, "LEARN FROM SONG / AUDIO...");
        if (onCandidateTreeRequested && index_ >= robovox::kNumPresets) {
            menu.addItem(10003, "OPEN CANDIDATE TREE (4 VARIANTS)");
        }
        if (onImportRequested) menu.addItem(10001, "IMPORT .RVXPROFILE.JSON...");
        if (onSaveRequested) menu.addItem(10002, "SAVE CURRENT AS USER PRESET");
    }
    return menu;
}

void PresetSelector::mouseDown(const juce::MouseEvent& e) {
    const float x = e.position.x;
    const float w = static_cast<float>(getWidth());
    constexpr float kBtnW = 24.0f;
    if (x < kBtnW) {
        stepPrevious();
        return;
    }
    if (x > w - kBtnW) {
        stepNext();
        return;
    }
    if (!e.mods.isPopupMenu() && onCenterClicked) {
        onCenterClicked();
        return;
    }
    juce::Component::SafePointer<PresetSelector> safeThis(this);
    buildMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [safeThis](int result) {
        if (safeThis == nullptr) return;
        if (result == 10001) {
            if (safeThis->onImportRequested) safeThis->onImportRequested();
            return;
        }
        if (result == 10002) {
            if (safeThis->onSaveRequested) safeThis->onSaveRequested();
            return;
        }
        if (result == 10003) {
            if (safeThis->onCandidateTreeRequested) safeThis->onCandidateTreeRequested();
            return;
        }
        if (result == 10004) {
            if (safeThis->onLearnSongRequested) safeThis->onLearnSongRequested();
            return;
        }
        if (result >= 1 && result <= safeThis->totalPresets()) {
            safeThis->selectPreset(result - 1);
        }
    });
}

void PresetSelector::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    const auto bounds = getLocalBounds().toFloat().reduced(1.5f);
    constexpr float kBtnW = 22.0f;

    const auto leftBtn = bounds.withWidth(kBtnW);
    const auto rightBtn = bounds.withTrimmedLeft(bounds.getWidth() - kBtnW);
    const auto screen = bounds.withTrimmedLeft(kBtnW + 3.0f).withTrimmedRight(kBtnW + 3.0f);

    for (const auto& btn : {leftBtn, rightBtn}) drawKeyCap(g, pal, btn, 2.5f, false, false, false);
    drawEngravedText(g, pal, "<", leftBtn, labelFont(11.0f, 0.0f), juce::Justification::centred);
    drawEngravedText(g, pal, ">", rightBtn, labelFont(11.0f, 0.0f), juce::Justification::centred);

    drawRecessedPanel(g, pal, screen, 4.0f);
    const bool isUser = index_ >= robovox::kNumPresets && (index_ - robovox::kNumPresets) < static_cast<int>(userItems_.size());
    const juce::String baseName = isUser ? userItems_[static_cast<std::size_t>(index_ - robovox::kNumPresets)].name
                                         : juce::String(robovox::kPresets[static_cast<std::size_t>(std::clamp(index_, 0, robovox::kNumPresets - 1))].name);
    const bool needsMidi = isUser ? userItems_[static_cast<std::size_t>(index_ - robovox::kNumPresets)].needsMidi
                                  : presetNeedsMidi(index_);
    const Colour ledCol = isUser ? colours::cyan : presetLedColour(index_);
    if (!isUser && index_ == 13) {
        g.setColour(colours::ruby.withAlpha(0.55f));
        g.drawEllipse(screen.getX() + 4.2f, screen.getCentreY() - 4.8f, 9.6f, 9.6f, 0.9f);
    }
    drawLed(g, {screen.getX() + 9.0f, screen.getCentreY()}, 3.2f, ledCol, 1.0f);

    // Preset confidence glyph: microphone = voice only (AUTO), keys = needs MIDI (MANUAL).
    const auto glyphBox = Rectangle<float>(screen.getRight() - 17.0f, screen.getY() + 6.0f, 12.0f, screen.getHeight() - 12.0f);
    const Colour glyphCol = needsMidi ? colours::amber : colours::talkerGreen;
    if (needsMidi) drawKeysGlyph(g, glyphBox.withSizeKeepingCentre(15.0f, 11.0f), glyphCol);
    else drawMicGlyph(g, glyphBox, glyphCol);

    g.setFont(labelFont(10.5f, 0.08f));
    g.setColour(ledCol.brighter(0.25f));
    const juce::String title = baseName + (modified_ ? " *" : "");
    g.drawFittedText(title, screen.withTrimmedLeft(17.0f).withTrimmedRight(20.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.78f);
}

// ---- Cliff-aware knob ---------------------------------------------------------------------------------------

void CliffKnob::setDetents(std::vector<double> values, double width) {
    detents_ = std::move(values);
    detentWidth_ = width;
}

void CliffKnob::mouseDown(const juce::MouseEvent& e) {
    altGesture_ = e.mods.isAltDown() && !e.mods.isPopupMenu();
    if (!altGesture_) {
        juce::Slider::mouseDown(e);
        return;
    }
    if (onAltReset) onAltReset();
}

void CliffKnob::mouseDrag(const juce::MouseEvent& e) {
    if (!altGesture_) juce::Slider::mouseDrag(e);
}

void CliffKnob::mouseUp(const juce::MouseEvent& e) {
    if (!altGesture_) juce::Slider::mouseUp(e);
    altGesture_ = false;
}

double CliffKnob::snapValue(double attemptedValue, DragMode dragMode) {
    if (dragMode == notDragging) return attemptedValue;
    for (const double d : detents_) {
        if (std::abs(attemptedValue - d) < detentWidth_) return d;  // gentle magnetic detent at morph boundaries
    }
    return attemptedValue;
}

// ---- Telemetry display --------------------------------------------------------------------------------------

void TelemetryDisplay::setState(const State& s) {
    state_ = s;
    repaint();
}

void TelemetryDisplay::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    const auto area = getLocalBounds().toFloat();
    drawRecessedPanel(g, pal, area, 6.0f);
    if (state_.overlay == Overlay::Explain) {
        paintExplain(g, area.reduced(10.0f, 6.0f));
        return;
    }
    if (state_.overlay == Overlay::VoiceCalWizard) {
        paintVoiceCalWizard(g, area.reduced(10.0f, 6.0f));
        return;
    }
    if (state_.overlay == Overlay::CandidateTree) {
        paintCandidateTree(g, area.reduced(10.0f, 6.0f));
        return;
    }
    const Rectangle<float> left{12.0f, 6.0f, 262.0f, 132.0f};
    if (state_.overlay == Overlay::MidiWait) paintMidiWait(g, left);
    else if (state_.overlay == Overlay::PresetCard) paintPresetCard(g, left);
    else paintBargraph(g, left);
    g.setColour(pal.glassRim.withMultipliedAlpha(0.3f));
    g.fillRect(286.0f, 12.0f, 1.0f, area.getHeight() - 24.0f);
    paintReadout(g, {298.0f, 6.0f, 214.0f, 94.0f});
    paintStatus(g, {298.0f, 102.0f, 214.0f, 38.0f});
}

namespace {

struct VoiceCalRects {
    Rectangle<float> closeBtn;
    Rectangle<float> recBtn;
    Rectangle<float> loadBtn;
    Rectangle<float> adaptBtn;
    Rectangle<float> clearBtn;
};

VoiceCalRects voiceCalRectsFor(Rectangle<float> area) {
    VoiceCalRects r;
    auto a = area;
    const auto header = a.removeFromTop(16.0f);
    r.closeBtn = Rectangle<float>(header.getRight() - 54.0f, header.getY(), 54.0f, 16.0f);
    const auto footer = a.removeFromBottom(20.0f);
    float x = footer.getX();
    r.recBtn = {x, footer.getY(), 116.0f, 20.0f};
    x += 122.0f;
    r.loadBtn = {x, footer.getY(), 92.0f, 20.0f};
    x += 98.0f;
    r.adaptBtn = {x, footer.getY(), 108.0f, 20.0f};
    x += 114.0f;
    r.clearBtn = {x, footer.getY(), 72.0f, 20.0f};
    return r;
}

}  // namespace

void TelemetryDisplay::mouseDown(const juce::MouseEvent& e) {
    const auto area = getLocalBounds().toFloat().reduced(10.0f, 6.0f);
    if (state_.overlay == Overlay::VoiceCalWizard) {
        const auto rects = voiceCalRectsFor(area);
        if (rects.closeBtn.contains(e.position)) {
            if (onVoiceCalAction) onVoiceCalAction(5);
        } else if (rects.recBtn.contains(e.position)) {
            if (onVoiceCalAction) onVoiceCalAction(1);
        } else if (rects.loadBtn.contains(e.position)) {
            if (onVoiceCalAction) onVoiceCalAction(2);
        } else if (rects.adaptBtn.contains(e.position)) {
            if (state_.voiceCalHasActiveSong && state_.voiceCalStep == 3 && onVoiceCalAction) onVoiceCalAction(3);
        } else if (rects.clearBtn.contains(e.position)) {
            if (onVoiceCalAction) onVoiceCalAction(4);
        }
        return;
    }
    if (state_.overlay != Overlay::CandidateTree) return;
    const auto closeRect = Rectangle<float>(area.getRight() - 56.0f, area.getY(), 56.0f, 16.0f);
    if (closeRect.contains(e.position)) {
        if (onCandidateDismissed) onCandidateDismissed();
        return;
    }
    auto grid = area.withTrimmedTop(20.0f);
    const float cellW = (grid.getWidth() - 6.0f) * 0.5f;
    const float cellH = (grid.getHeight() - 6.0f) * 0.5f;
    const int count = std::min(4, static_cast<int>(state_.candidates.size()));
    for (int i = 0; i < count; ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const auto cell = Rectangle<float>(grid.getX() + static_cast<float>(col) * (cellW + 6.0f),
                                           grid.getY() + static_cast<float>(row) * (cellH + 6.0f), cellW, cellH);
        if (cell.contains(e.position)) {
            if (onCandidateSelected) onCandidateSelected(i);
            return;
        }
    }
}

void TelemetryDisplay::paintBargraph(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    constexpr int kRows = 12;
    constexpr int kRedRows = 3;
    const float colW = area.getWidth() / kBands;
    const float rowH = (area.getHeight() - 28.0f) / kRows;
    const auto graphArea = Rectangle<float>(area.getX(), area.getY() + 14.0f, area.getWidth(), rowH * kRows);

    const bool tbActive = (state_.moogMorph + state_.dx100Morph) > 0.01f;
    const bool korgActive = state_.korgMorph > 0.5f;
    const bool talkerActive = state_.talkerMorph > 0.5f;
    const bool vocalistActive = state_.vocalistMorph > 0.5f;
    const auto headerArea = Rectangle<float>(area.getX(), area.getY(), area.getWidth(), 12.0f);
    g.setFont(labelFont(8.5f, 0.06f));
    if (tbActive) {
        g.setColour(colours::amber);
        g.drawText("BAND 1-11: 1.6M TUBE VCA", headerArea.withTrimmedRight(75.0f), juce::Justification::centredLeft, false);
        g.setColour(colours::cyan);
        g.drawText("12-16: HF SPLIT", headerArea.withTrimmedLeft(headerArea.getWidth() - 72.0f), juce::Justification::centredRight, false);
    } else {
        g.setColour(pal.caption);
        g.drawText("16-BAND FORMANT MATRIX", headerArea, juce::Justification::centredLeft, false);
        const juce::String matrixType = state_.freeze
                                            ? "HOLD: FREEZE"
                                            : (korgActive
                                                   ? "KLM-62 3-RES"
                                                   : (talkerActive ? "LPC-24 NUVO"
                                                                   : (vocalistActive ? "TD-PSOLA IVL"
                                                                                     : (state_.chipMorph > 0.5f ? "LPC S&H" : "TPT-SVF 24dB"))));
        const Colour matrixCol = state_.freeze
                                     ? colours::cyan
                                     : (korgActive ? colours::ymoGold
                                                   : (talkerActive ? colours::talkerGreen
                                                                   : (vocalistActive ? colours::eiffelBlue : pal.caption)));
        g.setColour(matrixCol);
        g.drawText(matrixType, headerArea, juce::Justification::centredRight, false);
    }

    const Colour baseOn = state_.freeze
                              ? colours::cyan
                              : (korgActive ? colours::ymoGold
                                            : (talkerActive ? colours::talkerGreen
                                                            : (vocalistActive ? colours::eiffelBlue : pal.barOn)));
    const Colour topOn = state_.freeze ? colours::cyan.brighter(0.35f) : pal.barPeak;
    for (int k = 0; k < kBands; ++k) {
        const auto ku = static_cast<std::size_t>(k);
        const int litRows = juce::roundToInt(state_.levels[ku] * kRows);
        const int peakRow = juce::roundToInt(state_.peaks[ku] * kRows) - 1;
        for (int row = 0; row < kRows; ++row) {
            const bool red = row >= kRows - kRedRows;
            const bool lit = row < litRows || (row == peakRow && peakRow > 0);
            const Colour on = red ? topOn : baseOn;
            const auto led = Rectangle<float>(graphArea.getX() + static_cast<float>(k) * colW + 1.5f,
                                              graphArea.getBottom() - static_cast<float>(row + 1) * rowH + 1.2f,
                                              colW - 3.0f, rowH - 2.4f);
            if (lit) {
                g.setColour(on.withAlpha(0.25f));
                g.fillRoundedRectangle(led.expanded(1.5f), 2.0f);
            }
            const Colour offCol = state_.freeze ? colours::cyanOff : (red ? pal.barPeakOff : pal.barOff);
            g.setColour(lit ? on : offCol);
            g.fillRoundedRectangle(led, 1.0f);
        }
        if (state_.hasTargetBands) {
            const float tgt = std::clamp(state_.targetLevels[ku], 0.03f, 0.97f);
            const float ty = graphArea.getBottom() - tgt * graphArea.getHeight();
            const float tx = graphArea.getX() + static_cast<float>(k) * colW + 1.0f;
            g.setColour(colours::cyan.withAlpha(0.35f));
            g.fillRect(tx - 0.5f, ty - 2.0f, colW - 1.0f, 4.0f);
            g.setColour(Colours::white.withAlpha(0.92f));
            g.fillRect(tx, ty - 0.8f, colW - 2.0f, 1.6f);
        }
    }

    if (tbActive) {
        const float splitX = area.getX() + 11.0f * colW;
        g.setColour(colours::cyan.withAlpha(0.6f));
        g.drawLine(juce::Line<float>(splitX, graphArea.getY(), splitX, graphArea.getBottom()), 1.0f);
    }

    g.setFont(labelFont(9.5f, 0.06f));
    g.setColour(pal.caption);
    for (int k : {0, 5, 10, 15}) {
        const auto cell = Rectangle<float>(area.getX() + static_cast<float>(k) * colW - 10.0f, graphArea.getBottom() + 3.0f,
                                           colW + 20.0f, 12.0f);
        g.drawText(bandLabel(k), cell, juce::Justification::centred, false);
    }
}

void TelemetryDisplay::paintReadout(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    auto topRow = area.removeFromTop(14.0f);
    g.setFont(labelFont(10.0f, 0.18f));
    g.setColour(state_.overlay == Overlay::MidiWait ? pal.segmentOn : pal.caption);
    g.drawText(state_.caption, topRow.withTrimmedRight(105.0f), juce::Justification::centredLeft, false);

    // A/B and ΔN tweak pill between the caption and the engine badge.
    const auto pill = Rectangle<float>(topRow.getRight() - 136.0f, topRow.getY() + 1.0f, 28.0f, 12.0f);
    if (state_.comparingB) drawPill(g, pill, pal.glassText, "B:FAC", 7.5f, false);
    else if (state_.tweakCount > 0) drawPill(g, pill, pal.segmentOn, delta() + juce::String(state_.tweakCount), 8.5f, false);

    const auto badgeArea = topRow.withTrimmedLeft(topRow.getWidth() - 102.0f);
    if (state_.korgMorph > 0.5f) {
        g.setColour(colours::ruby.withAlpha(0.55f));
        g.drawRoundedRectangle(badgeArea.expanded(1.0f), 3.0f, 0.9f);
    }
    g.setColour(state_.engineColour.withAlpha(0.18f));
    g.fillRoundedRectangle(badgeArea, 2.5f);
    g.setColour(state_.engineColour.withAlpha(0.75f));
    g.drawRoundedRectangle(badgeArea, 2.5f, 0.8f);
    g.setFont(labelFont(9.0f, 0.08f));
    g.setColour(state_.engineColour);
    g.drawText(state_.engineBadge, badgeArea, juce::Justification::centred, false);

    const auto digits = area.removeFromTop(46.0f).withTrimmedTop(2.0f);
    const float slot = digits.getWidth() / kCells;
    auto cells = toCells(state_.readout);
    cells.resize(kCells);
    for (int i = 0; i < kCells; ++i) {
        const auto r = Rectangle<float>(digits.getX() + static_cast<float>(i) * slot + slot * 0.12f, digits.getY(),
                                        slot * 0.66f, digits.getHeight());
        drawCell(g, pal, r, cells[static_cast<std::size_t>(i)]);
    }

    auto tags = area.removeFromTop(14.0f);
    g.setFont(labelFont(9.5f, 0.18f));
    g.setColour(pal.caption);
    g.drawText(state_.leftTag, tags.withTrimmedRight(tags.getWidth() * 0.65f), juce::Justification::centredLeft, false);
    if (state_.midTag.isNotEmpty()) {
        g.setColour(colours::cyan);
        g.drawText(state_.midTag, tags, juce::Justification::centred, false);
    }
    g.setColour(pal.caption);
    g.drawText(state_.rightTag, tags.withTrimmedLeft(tags.getWidth() * 0.65f), juce::Justification::centredRight, false);

    auto bottomRow = area.removeFromTop(16.0f);
    g.setFont(labelFont(10.5f, 0.12f));
    g.setColour(pal.barOn);
    g.drawText(state_.carrier, bottomRow.withTrimmedRight(105.0f), juce::Justification::centredLeft, false);
    g.setFont(labelFont(9.0f, 0.08f));
    g.setColour(pal.caption);
    g.drawFittedText(state_.pathBadge, bottomRow.withTrimmedLeft(bottomRow.getWidth() - 102.0f).toNearestInt(),
                     juce::Justification::centredRight, 1, 0.8f);
}

void TelemetryDisplay::paintStatus(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    const float rowH = area.getHeight() * 0.5f;
    const auto topArea = area.removeFromTop(rowH);
    const auto botArea = area;

    struct StatusItem {
        const char* label;
        Colour colour;
        float level;
    };

    const std::array<StatusItem, 4> topItems{{
        {"VOICED", colours::red, state_.voiced ? 1.0f : 0.0f},
        {"UNVOICED", colours::amber, state_.unvoiced ? 1.0f : 0.0f},
        {"MIDI", colours::red, state_.midi ? 1.0f : 0.0f},
        {"FREEZE", colours::cyan, state_.freeze ? 1.0f : 0.0f}
    }};

    const std::array<StatusItem, 7> botItems{{
        {"3xO", colours::turquoise, state_.osc3xMorph},
        {"CHIP", colours::ruby, state_.chipMorph},
        {"MOOG", colours::amber, state_.moogMorph},
        {"DX100", colours::cyan, state_.dx100Morph},
        {"KORG", colours::ymoGold, state_.korgMorph},
        {"TALK", colours::talkerGreen, state_.talkerMorph},
        {"VOC", colours::eiffelBlue, state_.vocalistMorph}
    }};

    const float topColW = area.getWidth() / 4.0f;
    g.setFont(labelFont(8.0f, 0.05f));
    for (std::size_t i = 0; i < topItems.size(); ++i) {
        const auto tCell = topArea.withWidth(topColW).translated(topColW * static_cast<float>(i), 0.0f);
        drawLed(g, {tCell.getX() + 4.5f, tCell.getCentreY()}, 3.0f, topItems[i].colour, topItems[i].level);
        g.setColour(topItems[i].level > 0.5f ? pal.glassText : pal.caption);
        g.drawText(topItems[i].label, tCell.withTrimmedLeft(10.0f), juce::Justification::centredLeft, false);
    }

    const float botColW = area.getWidth() / 7.0f;
    g.setFont(labelFont(7.0f, 0.03f));
    for (std::size_t i = 0; i < botItems.size(); ++i) {
        const auto bCell = botArea.withWidth(botColW).translated(botColW * static_cast<float>(i), 0.0f);
        drawLed(g, {bCell.getX() + 3.5f, bCell.getCentreY()}, 2.5f, botItems[i].colour, botItems[i].level);
        g.setColour(botItems[i].level > 0.25f ? pal.glassText : pal.caption);
        g.drawFittedText(botItems[i].label, bCell.withTrimmedLeft(7.5f).toNearestInt(),
                         juce::Justification::centredLeft, 1, 0.78f);
    }
}

void TelemetryDisplay::paintExplain(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    const auto& s = state_;
    auto header = area.removeFromTop(15.0f);
    const juce::String name = RobovoxAudioProcessorEditor::knobLabel(s.explainKnob);
    const auto nameFont = labelFont(12.0f, 0.14f);
    g.setFont(nameFont);
    g.setColour(pal.glassText);
    g.drawText(name, header, juce::Justification::centredLeft, false);
    const float nameW = juce::GlyphArrangement::getStringWidth(nameFont, name) + 10.0f;
    g.setFont(labelFont(12.0f, 0.06f));
    g.setColour(pal.segmentOn);
    g.drawText(s.explainValue, header.withTrimmedLeft(nameW), juce::Justification::centredLeft, false);
    if (s.explainGhostNorm >= 0.0f && std::abs(s.explainGhostNorm - s.explainNorm) > 0.004f) {
        g.setFont(labelFont(8.5f, 0.08f));
        g.setColour(pal.ghost);
        g.drawText("PRESET " + s.explainFactory, header.withTrimmedLeft(nameW + 70.0f).withWidth(120.0f),
                   juce::Justification::centredLeft, false);
    }
    const auto right = header.withTrimmedLeft(header.getWidth() - 150.0f);
    if (s.cliffBadge.isNotEmpty()) {
        const float blink = 0.55f + 0.45f * std::sin(kTwoPi * s.pulse);
        drawPill(g, right.reduced(0.0f, 0.5f), colours::ruby.withAlpha(0.7f + 0.3f * blink), s.cliffBadge, 8.5f, true);
    } else {
        g.setFont(labelFont(8.5f, 0.2f));
        g.setColour(pal.caption);
        g.drawText("TOUCH-TO-EXPLAIN", right, juce::Justification::centredRight, false);
    }
    area.removeFromTop(3.0f);
    paintBanner(g, pal, area.removeFromTop(15.0f), s);
    area.removeFromTop(9.0f);
    paintExplainGraphic(g, pal, area, s);
}

void TelemetryDisplay::paintVoiceCalWizard(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    const auto rects = voiceCalRectsFor(area);
    const int step = std::clamp(state_.voiceCalStep, 0, 3);
    const int displayStep = (step <= 1) ? 1 : (step == 2 ? 2 : 3);

    auto header = area.removeFromTop(16.0f);
    g.setFont(labelFont(10.0f, 0.14f));
    g.setColour(colours::cyan);
    g.drawText("MY VOICE CALIBRATION WIZARD", header.withTrimmedRight(130.0f), juce::Justification::centredLeft, false);
    drawPill(g, Rectangle<float>(header.getRight() - 122.0f, header.getY() + 1.0f, 60.0f, 14.0f),
             step == 3 ? colours::talkerGreen : (step == 1 ? colours::ruby : colours::amber),
             "STEP " + juce::String(displayStep) + "/3", 7.8f, step == 3);
    drawPill(g, rects.closeBtn, pal.caption, "CLOSE", 8.0f, false);

    area.removeFromTop(4.0f);
    const auto promptRow = area.removeFromTop(16.0f);
    juce::String prompt;
    Colour promptCol = pal.glassText;
    if (step == 0) {
        prompt = "SPEAK OR SING 'AH - EE - OO - SS' FOR 3 SECONDS";
    } else if (step == 1) {
        const float rem = std::max(0.0f, 3.0f * (1.0f - std::clamp(state_.voiceCalProgress, 0.0f, 1.0f)));
        prompt = "RECORDING 3S... SPEAK OR SING 'AH - EE - OO - SS' (" + juce::String(rem, 1) + "S)";
        promptCol = colours::ruby;
    } else if (step == 2) {
        prompt = "ANALYZING FORMANT / F0 / SIBILANT PROFILE...";
        promptCol = colours::cyan;
    } else {
        prompt = "MY VOICE CALIBRATED  -  ACTIVE FOR ALL SONGS";
        promptCol = colours::talkerGreen;
    }
    g.setFont(labelFont(9.2f, 0.08f));
    g.setColour(promptCol);
    g.drawFittedText(prompt, promptRow.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);

    area.removeFromTop(4.0f);
    // Live input level meter
    auto meterRow = area.removeFromTop(14.0f);
    g.setFont(labelFont(7.8f, 0.08f));
    g.setColour(pal.caption);
    g.drawText("INPUT", meterRow.removeFromLeft(42.0f), juce::Justification::centredLeft, false);
    const auto meterTrack = meterRow.reduced(0.0f, 3.0f);
    g.setColour(pal.barOff);
    g.fillRoundedRectangle(meterTrack, 2.0f);
    const float lvl = std::clamp(state_.voiceCalLevel, 0.0f, 1.0f);
    if (lvl > 0.01f) {
        const Colour lvlCol = lvl > 0.85f ? colours::ruby : (lvl > 0.45f ? colours::talkerGreen : colours::cyan);
        g.setColour(lvlCol);
        g.fillRoundedRectangle(meterTrack.withWidth(meterTrack.getWidth() * lvl), 2.0f);
    }

    area.removeFromTop(4.0f);
    // Countdown / progress bar
    auto progRow = area.removeFromTop(14.0f);
    g.setFont(labelFont(7.8f, 0.08f));
    g.setColour(pal.caption);
    g.drawText(step == 1 ? "3S REC" : "STATUS", progRow.removeFromLeft(42.0f), juce::Justification::centredLeft, false);
    const auto progTrack = progRow.reduced(0.0f, 3.0f);
    g.setColour(pal.barOff);
    g.fillRoundedRectangle(progTrack, 2.0f);
    const float prog = (step == 3) ? 1.0f : std::clamp(state_.voiceCalProgress, 0.0f, 1.0f);
    if (prog > 0.005f) {
        const Colour pCol = (step == 1) ? colours::ruby : (step == 3 ? colours::talkerGreen : colours::cyan);
        g.setColour(pCol);
        g.fillRoundedRectangle(progTrack.withWidth(progTrack.getWidth() * prog), 2.0f);
    }

    area.removeFromTop(6.0f);
    const auto summaryRow = area.removeFromTop(16.0f);
    g.setFont(labelFont(8.5f, 0.06f));
    g.setColour(step == 3 ? colours::talkerGreen : pal.caption);
    const juce::String sumTxt = state_.voiceCalSummary.isNotEmpty()
                                    ? state_.voiceCalSummary
                                    : "NO CALIBRATION YET  -  START 3S REC OR LOAD DRY VOICE WAV";
    g.drawFittedText(sumTxt, summaryRow.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

    drawPill(g, rects.recBtn, step == 1 ? colours::ruby : colours::cyan,
             step == 1 ? "STOP 3S REC" : "START 3S REC", 8.0f, step == 1);
    drawPill(g, rects.loadBtn, pal.glassText, "LOAD WAV", 8.0f, false);
    const bool canAdapt = state_.voiceCalHasActiveSong && step == 3;
    drawPill(g, rects.adaptBtn, canAdapt ? colours::amber : pal.caption.withAlpha(0.45f), "ADAPT SONG", 8.0f, canAdapt);
    const bool canClear = (step == 3) || state_.voiceCalSummary.isNotEmpty();
    drawPill(g, rects.clearBtn, canClear ? colours::ruby : pal.caption.withAlpha(0.45f), "CLEAR", 8.0f, false);
}

void TelemetryDisplay::paintMidiWait(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    const float pulse = 0.5f + 0.5f * std::sin(kTwoPi * state_.pulse);
    const juce::String guide = midiWaitGuideText();
    const int split = guide.indexOf(utf8("\xe2\x80\x94"));
    g.setFont(labelFont(14.0f, 0.12f));
    g.setColour(pal.segmentOn);
    g.drawText(guide.substring(0, split + 1).trim(), area.removeFromTop(18.0f), juce::Justification::centredLeft, false);
    g.setFont(labelFont(10.5f, 0.1f));
    g.setColour(pal.glassText);
    g.drawText(guide.substring(split + 1).trim(), area.removeFromTop(15.0f), juce::Justification::centredLeft, false);
    area.removeFromTop(8.0f);

    // Pulsing two-octave mini keyboard: the C-E-G triad breathes to invite a key press.
    auto kb = area.removeFromTop(64.0f).reduced(2.0f, 0.0f);
    constexpr int kWhite = 14;
    const float kw = kb.getWidth() / static_cast<float>(kWhite);
    g.setColour(pal.segmentOn.withAlpha(0.10f + 0.18f * pulse));
    g.fillRoundedRectangle(kb.expanded(4.0f, 3.0f), 4.0f);
    for (int i = 0; i < kWhite; ++i) {
        const bool triad = i == 0 || i == 2 || i == 4;
        const auto key = Rectangle<float>(kb.getX() + static_cast<float>(i) * kw + 0.6f, kb.getY(), kw - 1.2f, kb.getHeight());
        g.setColour(triad ? pal.segmentOn.withAlpha(0.45f + 0.55f * pulse) : pal.glassText.withAlpha(0.82f));
        g.fillRoundedRectangle(key, 1.5f);
    }
    g.setColour(pal.glass);
    for (int i = 0; i < kWhite - 1; ++i) {
        const int n = i % 7;
        if (n == 2 || n == 6) continue;
        const float x = kb.getX() + (static_cast<float>(i) + 1.0f) * kw - kw * 0.3f;
        g.fillRoundedRectangle(x, kb.getY(), kw * 0.6f, kb.getHeight() * 0.6f, 1.0f);
    }
    area.removeFromTop(6.0f);
    g.setFont(labelFont(8.5f, 0.12f));
    g.setColour(pal.caption);
    g.drawText("AUDIO IN: DETECTED   KEYS HELD: 0   MODE: MANUAL", area.removeFromTop(12.0f),
               juce::Justification::centredLeft, false);
}

void TelemetryDisplay::paintCandidateTree(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    auto header = area.removeFromTop(16.0f);
    g.setFont(labelFont(10.0f, 0.14f));
    g.setColour(colours::cyan);
    g.drawText("CANDIDATE TREE  //  " + state_.candidateProfileName, header.withTrimmedRight(62.0f),
               juce::Justification::centredLeft, false);
    drawPill(g, header.removeFromRight(54.0f), pal.caption, "CLOSE", 8.0f, false);

    area.removeFromTop(4.0f);
    const float cellW = (area.getWidth() - 6.0f) * 0.5f;
    const float cellH = (area.getHeight() - 6.0f) * 0.5f;
    const int count = std::min(4, static_cast<int>(state_.candidates.size()));
    for (int i = 0; i < count; ++i) {
        const auto& c = state_.candidates[static_cast<std::size_t>(i)];
        const int col = i % 2;
        const int row = i / 2;
        auto cell = Rectangle<float>(area.getX() + static_cast<float>(col) * (cellW + 6.0f),
                                     area.getY() + static_cast<float>(row) * (cellH + 6.0f), cellW, cellH);
        const Colour accent = c.selected ? pal.segmentOn : colours::cyan.withAlpha(0.55f);
        g.setColour(accent.withAlpha(c.selected ? 0.16f : 0.06f));
        g.fillRoundedRectangle(cell, 3.5f);
        g.setColour(accent.withAlpha(c.selected ? 0.95f : 0.40f));
        g.drawRoundedRectangle(cell, 3.5f, c.selected ? 1.2f : 0.7f);

        auto inner = cell.reduced(6.0f, 4.0f);
        auto top = inner.removeFromTop(14.0f);
        drawLed(g, {top.getX() + 4.0f, top.getCentreY()}, 2.8f, pal.segmentOn, c.selected ? 1.0f : 0.0f);
        g.setFont(labelFont(9.5f, 0.10f));
        g.setColour(c.selected ? pal.glassText : pal.caption);
        g.drawText(c.label, top.withTrimmedLeft(11.0f).withTrimmedRight(82.0f), juce::Justification::centredLeft, false);
        drawPill(g, top.removeFromRight(80.0f), accent, c.engineName, 7.2f, c.selected);

        auto mid = inner.removeFromTop(12.0f);
        g.setFont(labelFont(7.8f, 0.08f));
        g.setColour(colours::talkerGreen);
        g.drawText("SCALE: " + c.scaleName, mid, juce::Justification::centredLeft, false);

        g.setFont(labelFont(7.5f, 0.04f));
        g.setColour(pal.caption);
        g.drawFittedText(c.rationale.isNotEmpty() ? c.rationale : juce::String("CLICK TO AUDITION"),
                         inner.toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
    }
}

void TelemetryDisplay::paintPresetCard(Graphics& g, Rectangle<float> area) const {
    const auto& pal = paletteFor(*this);
    const int idx = std::max(0, state_.presetIndex);
    const bool isUser = idx >= robovox::kNumPresets;
    const bool needsMidi = isUser ? state_.presetNeedsMidi : presetNeedsMidi(idx);
    const Colour led = isUser ? colours::cyan : presetLedColour(idx);
    const juce::String shortName = state_.presetShortName.isNotEmpty()
                                       ? state_.presetShortName
                                       : juce::String(robovox::kPresets[static_cast<std::size_t>(std::clamp(idx, 0, robovox::kNumPresets - 1))].shortName);
    const juce::String fullName = state_.presetDisplayName.isNotEmpty()
                                      ? state_.presetDisplayName
                                      : juce::String(robovox::kPresets[static_cast<std::size_t>(std::clamp(idx, 0, robovox::kNumPresets - 1))].name);

    auto top = area.removeFromTop(12.0f);
    g.setFont(labelFont(8.5f, 0.2f));
    g.setColour(pal.caption);
    g.drawText(isUser ? "USER PROFILE" : "PRESET CARD", top, juce::Justification::centredLeft, false);
    g.drawText(juce::String(idx + 1) + " / " + juce::String(std::max(robovox::kNumPresets, state_.totalPresets)), top,
               juce::Justification::centredRight, false);

    g.setFont(labelFont(22.0f, 0.06f));
    g.setColour(led.brighter(0.2f));
    g.drawFittedText(shortName, area.removeFromTop(28.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    g.setFont(labelFont(10.0f, 0.08f));
    g.setColour(pal.glassText);
    g.drawFittedText(fullName, area.removeFromTop(14.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    area.removeFromTop(8.0f);

    auto chips = area.removeFromTop(20.0f);
    const auto modeChip = chips.removeFromLeft(104.0f);
    const Colour modeCol = needsMidi ? colours::amber : colours::talkerGreen;
    g.setColour(modeCol.withAlpha(0.16f));
    g.fillRoundedRectangle(modeChip, 3.0f);
    g.setColour(modeCol);
    g.drawRoundedRectangle(modeChip, 3.0f, 0.8f);
    const auto glyph = modeChip.withWidth(18.0f).reduced(3.0f, 3.0f).translated(2.0f, 0.0f);
    if (needsMidi) drawKeysGlyph(g, glyph.withSizeKeepingCentre(13.0f, 11.0f), modeCol);
    else drawMicGlyph(g, glyph, modeCol);
    g.setFont(labelFont(9.0f, 0.08f));
    g.drawText(needsMidi ? "NEEDS MIDI" : "VOICE ONLY", modeChip.withTrimmedLeft(22.0f), juce::Justification::centredLeft, false);
    chips.removeFromLeft(6.0f);
    const bool retro = isUser ? state_.presetIsRetro
                              : (robovox::kPresets[static_cast<std::size_t>(std::clamp(idx, 0, robovox::kNumPresets - 1))].params.character == robovox::Character::Retro);
    const auto car = isUser ? state_.presetCarrier
                            : robovox::kPresets[static_cast<std::size_t>(std::clamp(idx, 0, robovox::kNumPresets - 1))].params.carrier;
    drawPill(g, chips.removeFromLeft(54.0f), retro ? colours::ruby : Colour(0xff38d9a9), retro ? "RETRO" : "MODERN", 8.5f, false);
    chips.removeFromLeft(6.0f);
    drawPill(g, chips, led, carrierLongName(car), 8.0f, false);

    area.removeFromTop(10.0f);
    g.setFont(labelFont(9.0f, 0.1f));
    g.setColour(pal.caption);
    const juce::String hint = needsMidi ? "HOLD MIDI KEYS TO PLAY THE ROBOT PITCH" : "JUST SING OR SPEAK - NO MIDI NEEDED";
    g.drawText(hint, area.removeFromTop(12.0f), juce::Justification::centredLeft, false);
}

// ---- SongProfilerDrawer (v3.1 Ear-First Song-to-Robot Reference Profiling) --------------------------------

SongProfilerDrawer::SongProfilerDrawer() {
    addAndMakeVisible(loadButton_);
    addAndMakeVisible(captureButton_);
    addAndMakeVisible(generateButton_);
    addAndMakeVisible(playRefButton_);

    loadButton_.setTooltip("Load song (.wav/.mp3/.flac/.m4a) | Right-click: My Voice 3s Wizard");
    captureButton_.setTooltip("Capture up to 10s of live DAW input audio | Right-click: My Voice 3s Wizard");
    generateButton_.setTooltip("Generate 4 Robot Twin strands (standard) | Right-click: Bundled ONNX + Deep Fit / Evolve / Ear Nudges");
    playRefButton_.setTooltip("Audition -16 LUFS reference slice | Right-click: Toggle [MIX] / [STEM]");

    loadButton_.onClick = [this] {
        if (onLoadSongRequested) onLoadSongRequested(false);
    };
    loadButton_.onRightClick = [this] { openLoadMenu(); };

    captureButton_.onClick = [this] {
        if (onCaptureToggleRequested) onCaptureToggleRequested();
    };
    captureButton_.onRightClick = [this] { openCaptureMenu(); };
    generateButton_.onClick = [this] {
        if (onGenerateRequested) onGenerateRequested("standard", false, false, {});
    };
    generateButton_.onRightClick = [this] { openGenerateMenu(); };

    playRefButton_.onClick = [this] {
        if (onRefToggleRequested) onRefToggleRequested();
    };
    playRefButton_.onRightClick = [this] {
        if (onRefStemModeToggled) onRefStemModeToggled();
    };
}

void SongProfilerDrawer::openLoadMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "LOAD SONG FILE...");
    menu.addItem(2, "LOAD MY VOICE (3S CAPTURE)");
    menu.addItem(3, "MY VOICE 3S WIZARD");
    juce::Component::SafePointer<SongProfilerDrawer> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&loadButton_), [safeThis](int r) {
        if (safeThis == nullptr || r <= 0) return;
        if (r == 3) {
            if (safeThis->onVoiceWizardRequested) safeThis->onVoiceWizardRequested();
        } else if (safeThis->onLoadSongRequested) {
            safeThis->onLoadSongRequested(r == 2);
        }
    });
}

void SongProfilerDrawer::openCaptureMenu() {
    juce::PopupMenu menu;
    menu.addItem(1, "CAPTURE 10S SONG REFERENCE");
    menu.addItem(2, "MY VOICE 3S WIZARD");
    juce::Component::SafePointer<SongProfilerDrawer> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&captureButton_), [safeThis](int r) {
        if (safeThis == nullptr || r <= 0) return;
        if (r == 1 && safeThis->onCaptureToggleRequested) safeThis->onCaptureToggleRequested();
        else if (r == 2 && safeThis->onVoiceWizardRequested) safeThis->onVoiceWizardRequested();
    });
}

void SongProfilerDrawer::openGenerateMenu() {
    juce::PopupMenu menu;
    menu.addSectionHeader("STRAND EVOLUTION & BUDGET");
    menu.addItem(1, "FRESH STANDARD (4 STRANDS)");
    menu.addItem(2, "BUNDLED ONNX + DEEP FIT");
    menu.addItem(3, "EVOLVE SELECTED STRAND", state_.resultProfileFile.existsAsFile());
    menu.addSeparator();
    menu.addSectionHeader("EAR NUDGES (EVOLVE)");
    const bool canNudge = state_.sourceAudioFile.existsAsFile() || state_.resultProfileFile.existsAsFile();
    menu.addItem(10, "BRIGHTER EDGE", canNudge);
    menu.addItem(11, "DEEPER VOICE SIZE", canNudge);
    menu.addItem(12, "AUTO-CHORD HARMONY", canNudge);
    menu.addItem(13, "FORCE MONO LEAD", canNudge);
    menu.addItem(14, "TIGHTER ROBOT", canNudge);

    juce::Component::SafePointer<SongProfilerDrawer> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&generateButton_), [safeThis](int r) {
        if (safeThis == nullptr || r <= 0 || !safeThis->onGenerateRequested) return;
        if (r == 1) safeThis->onGenerateRequested("standard", false, false, {});
        else if (r == 2) safeThis->onGenerateRequested("deep", true, false, {});
        else if (r == 3) safeThis->onGenerateRequested("standard", false, true, {});
        else if (r == 10) safeThis->onGenerateRequested("standard", false, true, "brighter");
        else if (r == 11) safeThis->onGenerateRequested("standard", false, true, "darker");
        else if (r == 12) safeThis->onGenerateRequested("standard", false, true, "more_chord");
        else if (r == 13) safeThis->onGenerateRequested("standard", false, true, "mono");
        else if (r == 14) safeThis->onGenerateRequested("standard", false, true, "tighter");
    });
}

void SongProfilerDrawer::setProfilerState(const ProfilerUiState& st, bool capturingRef, float captureProg,
                                          bool hasRefSlice, bool refAuditioning, float refPlayhead01, int activeVariant) {
    state_ = st;
    capturing_ = capturingRef;
    captureProg_ = std::clamp(captureProg, 0.0f, 1.0f);
    hasRefSlice_ = hasRefSlice;
    refAuditioning_ = refAuditioning;
    refPlayhead01_ = std::clamp(refPlayhead01, 0.0f, 1.0f);
    activeVariant_ = std::clamp(activeVariant, 0, 3);
    clampViewStart();

    captureButton_.setToggleState(capturing_, juce::dontSendNotification);
    captureButton_.setCaption(capturing_ ? "STOP CAPTURE" : "CAPTURE 10S");
    const bool busy = (st.phase == ProfilerUiState::Phase::Scanning || st.phase == ProfilerUiState::Phase::Fitting);
    generateButton_.setToggleState(busy, juce::dontSendNotification);
    generateButton_.setCaption(busy ? "PROFILING..." : "GENERATE 4 [v]");
    playRefButton_.setToggleState(refAuditioning_, juce::dontSendNotification);
    const bool songLoaded = hasRefSlice_ || state_.sourceAudioFile.existsAsFile() || state_.hasWaveform;
    if (refAuditioning_) {
        playRefButton_.setCaption("STOP [REF]");
    } else if (songLoaded) {
        playRefButton_.setCaption(state_.refStemMode ? "PLAY [STEM]" : "PLAY [MIX]");
    } else {
        playRefButton_.setCaption("NO [REF]");
    }
    repaint();
}

Rectangle<float> SongProfilerDrawer::waveformRect() const noexcept {
    return {192.0f, 22.0f, 336.0f, 122.0f};
}

Rectangle<float> SongProfilerDrawer::waveformSignalRect() const noexcept {
    auto inner = waveformRect().reduced(6.0f, 5.0f);
    inner.removeFromTop(16.0f);  // status row
    inner.removeFromTop(3.0f);   // progress bar
    inner.removeFromTop(3.0f);   // gap
    inner.removeFromTop(14.0f);  // hotspot + zoom pills strip
    inner.removeFromBottom(11.0f);  // time ruler
    return inner;
}

double SongProfilerDrawer::viewSpanSec() const noexcept {
    const double dur = std::max(0.1, state_.durationSec);
    return dur / static_cast<double>(std::max(1, zoomFactor_));
}

double SongProfilerDrawer::viewStartSec() const noexcept {
    const double dur = std::max(0.1, state_.durationSec);
    const double span = viewSpanSec();
    return std::clamp(viewStartSec_, 0.0, std::max(0.0, dur - span));
}

void SongProfilerDrawer::clampViewStart() noexcept {
    const double dur = std::max(0.1, state_.durationSec);
    const double span = dur / static_cast<double>(std::max(1, zoomFactor_));
    viewStartSec_ = std::clamp(viewStartSec_, 0.0, std::max(0.0, dur - span));
}

float SongProfilerDrawer::timeToX(double sec) const noexcept {
    const auto sig = waveformSignalRect();
    const double v0 = viewStartSec();
    const double span = std::max(0.01, viewSpanSec());
    return sig.getX() + static_cast<float>((sec - v0) / span) * sig.getWidth();
}

double SongProfilerDrawer::xToTime(float x) const noexcept {
    const auto sig = waveformSignalRect();
    const double v0 = viewStartSec();
    const double span = std::max(0.01, viewSpanSec());
    const double norm = static_cast<double>((x - sig.getX()) / std::max(1.0f, sig.getWidth()));
    return std::clamp(v0 + norm * span, 0.0, std::max(0.1, state_.durationSec));
}

void SongProfilerDrawer::setZoomFactor(int zoomFactor) {
    const int next = (zoomFactor >= 16) ? 16 : (zoomFactor >= 4 ? 4 : 1);
    if (zoomFactor_ == next) return;
    const double sliceCenter = state_.sliceStartSec + 0.5 * state_.sliceDurationSec;
    zoomFactor_ = next;
    const double span = viewSpanSec();
    viewStartSec_ = sliceCenter - 0.5 * span;
    clampViewStart();
    repaint();
}

Rectangle<float> SongProfilerDrawer::zoomPillRect(int zoomIndex) const noexcept {
    auto inner = waveformRect().reduced(6.0f, 5.0f);
    inner.removeFromTop(22.0f);
    const auto strip = inner.removeFromTop(14.0f);
    const float w = 26.0f;
    const float gap = 3.0f;
    const float startX = strip.getRight() - (3.0f * w + 2.0f * gap);
    return {startX + static_cast<float>(zoomIndex) * (w + gap), strip.getY() + 1.0f, w, 12.0f};
}

Rectangle<float> SongProfilerDrawer::hotspotPillRect(int index) const noexcept {
    auto inner = waveformRect().reduced(6.0f, 5.0f);
    inner.removeFromTop(22.0f);
    const auto strip = inner.removeFromTop(14.0f);
    const float w = 52.0f;
    const float gap = 3.0f;
    return {strip.getX() + static_cast<float>(index) * (w + gap), strip.getY() + 1.0f, w, 12.0f};
}

Rectangle<float> SongProfilerDrawer::selectionRect() const noexcept {
    const auto sig = waveformSignalRect();
    const float sx0 = std::clamp(timeToX(state_.sliceStartSec), sig.getX(), sig.getRight());
    const float sx1 = std::clamp(timeToX(state_.sliceStartSec + state_.sliceDurationSec), sig.getX(), sig.getRight());
    return {sx0, sig.getY(), std::max(6.0f, sx1 - sx0), sig.getHeight()};
}

Rectangle<float> SongProfilerDrawer::backendBadgeRect() const noexcept {
    return {412.0f, 5.0f, 38.0f, 13.0f};
}

Rectangle<float> SongProfilerDrawer::myVoicePillRect() const noexcept {
    return {454.0f, 5.0f, 74.0f, 13.0f};
}

void SongProfilerDrawer::resized() {
    loadButton_.setBounds(46, 22, 132, 26);
    captureButton_.setBounds(46, 54, 132, 26);
    generateButton_.setBounds(46, 86, 132, 26);
    playRefButton_.setBounds(46, 118, 132, 26);
}

void SongProfilerDrawer::mouseDown(const juce::MouseEvent& e) {
    if (myVoicePillRect().contains(e.position)) {
        if (onVoiceWizardRequested) onVoiceWizardRequested();
        return;
    }
    if (waveformRect().contains(e.position)) {
        for (int z = 0; z < 3; ++z) {
            if (zoomPillRect(z).contains(e.position)) {
                static constexpr std::array<int, 3> kZooms{{1, 4, 16}};
                setZoomFactor(kZooms[static_cast<std::size_t>(z)]);
                return;
            }
        }
        const int numHs = std::min(4, static_cast<int>(state_.hotspots.size()));
        for (int h = 0; h < numHs; ++h) {
            if (hotspotPillRect(h).contains(e.position)) {
                const auto& hs = state_.hotspots[static_cast<std::size_t>(h)];
                const double dur = std::max(1.0, state_.durationSec);
                const double newStart = std::clamp(hs.startSec, 0.0, std::max(0.0, dur - 1.0));
                const double newDur = std::clamp(hs.endSec - hs.startSec, 1.0, std::min(10.0, dur - newStart));
                state_.sliceStartSec = newStart;
                state_.sliceDurationSec = newDur;
                if (zoomFactor_ > 1) {
                    viewStartSec_ = (newStart + 0.5 * newDur) - 0.5 * viewSpanSec();
                    clampViewStart();
                }
                repaint();
                if (onSliceChanged) onSliceChanged(newStart, newDur);
                if (onSliceCommit) onSliceCommit(newStart, newDur);
                return;
            }
        }
        const auto sig = waveformSignalRect();
        if (!state_.hasWaveform || !sig.contains(e.position)) return;

        const double dur = std::max(1.0, state_.durationSec);
        const float sx0 = timeToX(state_.sliceStartSec);
        const float sx1 = timeToX(state_.sliceStartSec + state_.sliceDurationSec);
        dragAnchorX_ = e.position.x;
        dragAnchorSec_ = xToTime(e.position.x);
        dragStartSlice_ = state_.sliceStartSec;
        dragEndSlice_ = state_.sliceStartSec + state_.sliceDurationSec;
        dragAnchorViewStart_ = viewStartSec_;

        if (std::abs(e.position.x - sx0) <= 6.0f) {
            dragMode_ = DragMode::ResizeLeft;
        } else if (std::abs(e.position.x - sx1) <= 6.0f) {
            dragMode_ = DragMode::ResizeRight;
        } else if (e.position.x > sx0 + 6.0f && e.position.x < sx1 - 6.0f) {
            dragMode_ = DragMode::MoveSlice;
        } else if (zoomFactor_ > 1) {
            dragMode_ = DragMode::PanView;
        } else {
            dragMode_ = DragMode::MoveSlice;
            const double sliceDur = std::clamp(state_.sliceDurationSec, 1.0, std::min(10.0, dur));
            const double newStart = std::clamp(dragAnchorSec_ - 0.5 * sliceDur, 0.0, std::max(0.0, dur - sliceDur));
            state_.sliceStartSec = newStart;
            state_.sliceDurationSec = sliceDur;
            dragStartSlice_ = newStart;
            dragEndSlice_ = newStart + sliceDur;
            repaint();
            if (onSliceChanged) onSliceChanged(newStart, sliceDur);
        }
        return;
    }

    const Rectangle<float> strandsPanel(540.0f, 22.0f, 176.0f, 122.0f);
    if (strandsPanel.contains(e.position)) {
        const auto inner = strandsPanel.reduced(8.0f, 22.0f);
        if (inner.contains(e.position)) {
            const float rowH = inner.getHeight() / 4.0f;
            const int idx = std::clamp(static_cast<int>((e.position.y - inner.getY()) / rowH), 0, 3);
            const bool evolveStrand = e.mods.isShiftDown() || e.mods.isPopupMenu();
            if (onStrandClicked) onStrandClicked(idx, evolveStrand);
        }
    }
}

void SongProfilerDrawer::mouseDrag(const juce::MouseEvent& e) {
    if (dragMode_ == DragMode::None || !state_.hasWaveform) return;
    const double dur = std::max(1.0, state_.durationSec);
    const double curSec = xToTime(e.position.x);

    if (dragMode_ == DragMode::ResizeLeft) {
        const double maxStart = std::max(0.0, dragEndSlice_ - 1.0);
        const double minStart = std::max(0.0, dragEndSlice_ - 10.0);
        const double newStart = std::clamp(curSec, minStart, maxStart);
        state_.sliceStartSec = newStart;
        state_.sliceDurationSec = std::clamp(dragEndSlice_ - newStart, 1.0, std::min(10.0, dur));
    } else if (dragMode_ == DragMode::ResizeRight) {
        const double minEnd = std::min(dur, dragStartSlice_ + 1.0);
        const double maxEnd = std::min(dur, dragStartSlice_ + 10.0);
        const double newEnd = std::clamp(curSec, minEnd, maxEnd);
        state_.sliceStartSec = dragStartSlice_;
        state_.sliceDurationSec = std::clamp(newEnd - dragStartSlice_, 1.0, std::min(10.0, dur));
    } else if (dragMode_ == DragMode::MoveSlice) {
        const double delta = curSec - dragAnchorSec_;
        const double sliceDur = std::clamp(state_.sliceDurationSec, 1.0, std::min(10.0, dur));
        state_.sliceStartSec = std::clamp(dragStartSlice_ + delta, 0.0, std::max(0.0, dur - sliceDur));
        state_.sliceDurationSec = sliceDur;
    } else if (dragMode_ == DragMode::PanView) {
        const auto sig = waveformSignalRect();
        const double dxSec = static_cast<double>((e.position.x - dragAnchorX_) / std::max(1.0f, sig.getWidth())) * viewSpanSec();
        viewStartSec_ = dragAnchorViewStart_ - dxSec;
        clampViewStart();
        repaint();
        return;
    }

    repaint();
    if (onSliceChanged) onSliceChanged(state_.sliceStartSec, state_.sliceDurationSec);
}

void SongProfilerDrawer::mouseUp(const juce::MouseEvent&) {
    const auto finishedMode = dragMode_;
    dragMode_ = DragMode::None;
    if ((finishedMode == DragMode::ResizeLeft || finishedMode == DragMode::ResizeRight ||
         finishedMode == DragMode::MoveSlice) &&
        state_.hasWaveform && onSliceCommit) {
        onSliceCommit(state_.sliceStartSec, state_.sliceDurationSec);
    }
}

void SongProfilerDrawer::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (!waveformRect().contains(e.position) || !state_.hasWaveform) return;
    if (std::abs(wheel.deltaX) > 0.01f && zoomFactor_ > 1) {
        viewStartSec_ -= static_cast<double>(wheel.deltaX) * viewSpanSec() * 0.25;
        clampViewStart();
        repaint();
        return;
    }
    if (std::abs(wheel.deltaY) > 0.01f) {
        const int nextZoom = (wheel.deltaY > 0.0f) ? (zoomFactor_ == 1 ? 4 : 16) : (zoomFactor_ == 16 ? 4 : 1);
        setZoomFactor(nextZoom);
    }
}

void SongProfilerDrawer::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    drawEngravedText(g, pal, "SONG PROFILER", {46.0f, 6.0f, 132.0f, 12.0f}, labelFont(9.5f, 0.24f),
                     juce::Justification::centredLeft);
    drawEngravedText(g, pal, "REFERENCE WAVEFORM & HOTSPOTS", {192.0f, 6.0f, 216.0f, 12.0f},
                     labelFont(9.5f, 0.24f), juce::Justification::centredLeft);
    const bool isDspOnly = state_.isolationBackend.equalsIgnoreCase("dsp") ||
                           state_.isolationBackend.containsIgnoreCase("coherent");
    const juce::String backendLabel = isDspOnly ? "DSP" : "ONNX";
    drawPill(g, backendBadgeRect(), isDspOnly ? colours::amber : colours::cyan, backendLabel, 7.0f, false);
    drawPill(g, myVoicePillRect(), state_.hasUserVoiceCal ? colours::talkerGreen : colours::amber,
             state_.hasUserVoiceCal ? "VOICE CAL OK" : "MY VOICE", 7.0f, state_.hasUserVoiceCal);
    drawEngravedText(g, pal, "4-STRAND CONVERGENCE", {540.0f, 6.0f, 176.0f, 12.0f}, labelFont(9.5f, 0.24f),
                     juce::Justification::centredLeft);

    const auto wf = waveformRect();
    drawRecessedPanel(g, pal, wf, 5.0f);
    auto wfInner = wf.reduced(6.0f, 5.0f);

    // Top status & progress header inside waveform glass.
    auto statusRow = wfInner.removeFromTop(16.0f);
    g.setFont(labelFont(8.2f, 0.08f));
    const juce::String srcLabel = state_.sourceTitle.isNotEmpty() ? state_.sourceTitle.toUpperCase() : "NO SONG LOADED";
    g.setColour(pal.glassText);
    g.drawFittedText(srcLabel, statusRow.withTrimmedRight(155.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour(state_.phase == ProfilerUiState::Phase::Error ? colours::ruby : colours::cyan);
    g.drawFittedText(state_.statusText, statusRow.withTrimmedLeft(130.0f).toNearestInt(), juce::Justification::centredRight, 1, 0.78f);

    const float prog = capturing_ ? captureProg_ : state_.progress01;
    const auto progTrack = wfInner.removeFromTop(3.0f);
    g.setColour(pal.caption.withAlpha(0.18f));
    g.fillRoundedRectangle(progTrack, 1.5f);
    if (prog > 0.005f) {
        g.setColour(capturing_ ? colours::ruby : colours::cyan);
        g.fillRoundedRectangle(progTrack.withWidth(progTrack.getWidth() * std::clamp(prog, 0.0f, 1.0f)), 1.5f);
    }
    wfInner.removeFromTop(3.0f);

    // Hotspot pills (H1..H4) + Zoom pills ([1X] [4X] [16X]).
    wfInner.removeFromTop(14.0f);
    const int numHs = std::min(4, static_cast<int>(state_.hotspots.size()));
    for (int h = 0; h < numHs; ++h) {
        const auto pill = hotspotPillRect(h);
        const auto& hs = state_.hotspots[static_cast<std::size_t>(h)];
        const bool isNear = std::abs(hs.startSec - state_.sliceStartSec) < 0.35;
        g.setColour(isNear ? colours::amber.withAlpha(0.28f) : pal.caption.withAlpha(0.14f));
        g.fillRoundedRectangle(pill, 2.5f);
        g.setColour(isNear ? colours::amber : pal.caption.withAlpha(0.45f));
        g.drawRoundedRectangle(pill, 2.5f, 0.8f);
        const juce::String tag = "H" + juce::String(h + 1) +
                                 (hs.archetype.isNotEmpty() ? (" " + hs.archetype.substring(0, 4)) : "");
        g.setFont(labelFont(6.8f, 0.05f));
        g.setColour(isNear ? colours::amber : pal.glassText);
        g.drawFittedText(tag, pill.toNearestInt(), juce::Justification::centred, 1, 0.75f);
    }
    static constexpr std::array<int, 3> kZooms{{1, 4, 16}};
    static constexpr std::array<const char*, 3> kZoomLabels{{"1X", "4X", "16X"}};
    for (int z = 0; z < 3; ++z) {
        const auto pill = zoomPillRect(z);
        const bool active = (zoomFactor_ == kZooms[static_cast<std::size_t>(z)]);
        g.setColour(active ? colours::cyan.withAlpha(0.26f) : pal.caption.withAlpha(0.12f));
        g.fillRoundedRectangle(pill, 2.5f);
        g.setColour(active ? colours::cyan : pal.caption.withAlpha(0.35f));
        g.drawRoundedRectangle(pill, 2.5f, 0.8f);
        g.setFont(labelFont(7.0f, 0.06f));
        g.setColour(active ? colours::cyan : pal.glassText);
        g.drawText(kZoomLabels[static_cast<std::size_t>(z)], pill, juce::Justification::centred, false);
    }

    const auto rulerRect = wfInner.removeFromBottom(11.0f);
    drawGrid(g, pal, wfInner);

    if (!state_.hasWaveform) {
        g.setFont(labelFont(9.0f, 0.10f));
        g.setColour(pal.caption.withAlpha(0.85f));
        g.drawFittedText("DROP WAV / MP3 / FLAC / M4A OR CLICK CAPTURE 10S", wfInner.toNearestInt(),
                         juce::Justification::centred, 2, 0.85f);
    } else {
        const double dur = std::max(0.1, state_.durationSec);
        const double v0 = viewStartSec();
        const double v1 = std::min(dur, v0 + viewSpanSec());

        for (std::size_t h = 0; h < state_.hotspots.size(); ++h) {
            const auto& hs = state_.hotspots[h];
            const float x0 = std::clamp(timeToX(hs.startSec), wfInner.getX(), wfInner.getRight());
            const float x1 = std::clamp(timeToX(hs.endSec), wfInner.getX(), wfInner.getRight());
            if (x1 > x0 + 0.5f) {
                const Colour hCol = (h == 0) ? colours::amber : colours::cyan;
                g.setColour(hCol.withAlpha(0.16f));
                g.fillRect(x0, wfInner.getY(), x1 - x0, wfInner.getHeight());
            }
        }

        const int totalBins = state_.waveformPeakCount > 0 ? state_.waveformPeakCount : static_cast<int>(state_.waveformPeaks.size());
        const int iStart = std::clamp(static_cast<int>(std::floor((v0 / dur) * totalBins)), 0, std::max(0, totalBins - 1));
        const int iEnd = std::clamp(static_cast<int>(std::ceil((v1 / dur) * totalBins)), iStart + 1, totalBins);
        const int visBins = std::max(1, iEnd - iStart);
        const float barW = wfInner.getWidth() / static_cast<float>(visBins);
        const float midY = wfInner.getCentreY();
        for (int i = 0; i < visBins; ++i) {
            const int binIdx = std::clamp(iStart + i, 0, totalBins - 1);
            const float rawPeak = (state_.waveformPeakCount > 0)
                                      ? state_.waveformPeaks960[static_cast<std::size_t>(binIdx)]
                                      : state_.waveformPeaks[static_cast<std::size_t>(binIdx)];
            const float amp = std::clamp(rawPeak, 0.02f, 1.0f);
            const float halfH = amp * (wfInner.getHeight() * 0.44f);
            g.setColour(pal.segmentOn.withAlpha(0.82f));
            g.fillRect(wfInner.getX() + static_cast<float>(i) * barW, midY - halfH, std::max(1.0f, barW - 0.35f),
                       halfH * 2.0f);
        }

        const float rawSx0 = timeToX(state_.sliceStartSec);
        const float rawSx1 = timeToX(state_.sliceStartSec + state_.sliceDurationSec);
        const float sx0 = std::clamp(rawSx0, wfInner.getX(), wfInner.getRight());
        const float sx1 = std::clamp(rawSx1, wfInner.getX(), wfInner.getRight());
        if (sx1 >= wfInner.getX() && sx0 <= wfInner.getRight()) {
            const Rectangle<float> sel(sx0, wfInner.getY(), std::max(6.0f, sx1 - sx0), wfInner.getHeight());
            g.setColour(colours::cyan.withAlpha(0.16f));
            g.fillRect(sel);
            g.setColour(colours::cyan);
            g.drawRect(sel, 1.2f);
            // Left & right trim handle grips.
            g.fillRect(sel.getX(), sel.getY(), 3.0f, sel.getHeight());
            g.fillRect(sel.getRight() - 3.0f, sel.getY(), 3.0f, sel.getHeight());
            g.fillRoundedRectangle(sel.getX() - 1.5f, sel.getCentreY() - 7.0f, 6.0f, 14.0f, 1.5f);
            g.fillRoundedRectangle(sel.getRight() - 4.5f, sel.getCentreY() - 7.0f, 6.0f, 14.0f, 1.5f);

            // Live playhead during [PLAY REF].
            if (refAuditioning_ && hasRefSlice_) {
                const float px = sel.getX() + refPlayhead01_ * sel.getWidth();
                g.setColour(colours::amber);
                g.fillRect(px - 0.8f, sel.getY(), 1.6f, sel.getHeight());
            }
        }

        g.setColour(colours::cyan);
        g.setFont(labelFont(7.8f, 0.06f));
        g.drawText(juce::String(state_.sliceDurationSec, 1) + "S @ " + juce::String(state_.sliceStartSec, 1) + "S",
                   wfInner.reduced(4.0f, 2.0f).withHeight(11.0f), juce::Justification::topRight, false);

        // Time ruler ticks (0.0s .. duration).
        g.setFont(labelFont(6.8f, 0.04f));
        g.setColour(pal.caption.withAlpha(0.75f));
        for (int t = 0; t <= 4; ++t) {
            const float frac = static_cast<float>(t) * 0.25f;
            const double sec = v0 + static_cast<double>(frac) * (v1 - v0);
            const float tx = rulerRect.getX() + frac * rulerRect.getWidth();
            g.fillRect(tx, rulerRect.getY(), 1.0f, 3.0f);
            const auto lblRect = Rectangle<float>(std::clamp(tx - 16.0f, rulerRect.getX(), rulerRect.getRight() - 32.0f),
                                                  rulerRect.getY() + 2.0f, 32.0f, 9.0f);
            const auto just = (t == 0) ? juce::Justification::centredLeft
                                       : (t == 4 ? juce::Justification::centredRight : juce::Justification::centred);
            g.drawText(juce::String(sec, 1) + "s", lblRect, just, false);
        }
    }

    // Right panel: 4-Strand Convergence live meters.
    const Rectangle<float> strands(540.0f, 22.0f, 176.0f, 122.0f);
    drawRecessedPanel(g, pal, strands, 5.0f);
    auto sInner = strands.reduced(8.0f, 6.0f);
    g.setFont(labelFont(8.0f, 0.12f));
    g.setColour(pal.caption);
    g.drawText("CANDIDATE MATCH", sInner.removeFromTop(14.0f), juce::Justification::centredLeft, false);

    static constexpr std::array<const char*, 4> kStrandNames{{"CLOSEST", "BALANCED", "HARDWARE", "HYBRID"}};
    const std::array<Colour, 4> kStrandCols{{colours::cyan, colours::talkerGreen, colours::amber, colours::eiffelBlue}};
    const float rowH = sInner.getHeight() / 4.0f;
    for (int i = 0; i < 4; ++i) {
        auto row = sInner.removeFromTop(rowH).reduced(0.0f, 2.5f);
        if (i == activeVariant_ && state_.phase == ProfilerUiState::Phase::Ready) {
            g.setColour(kStrandCols[static_cast<std::size_t>(i)].withAlpha(0.28f));
            g.drawRoundedRectangle(row.expanded(2.0f, 1.0f), 2.5f, 1.0f);
        }
        const float pct = std::clamp(state_.strandMatchPct[static_cast<std::size_t>(i)], 0.0f, 100.0f);
        auto lbl = row.removeFromTop(10.0f);
        g.setFont(labelFont(7.8f, 0.06f));
        g.setColour(pal.glassText);
        g.drawText(kStrandNames[static_cast<std::size_t>(i)], lbl, juce::Justification::centredLeft, false);
        g.setColour(kStrandCols[static_cast<std::size_t>(i)]);
        g.drawText(pct > 0.5f ? (juce::String(juce::roundToInt(pct)) + "%") : "--", lbl,
                   juce::Justification::centredRight, false);
        auto bar = row.reduced(0.0f, 1.5f);
        g.setColour(pal.caption.withAlpha(0.18f));
        g.fillRoundedRectangle(bar, 2.0f);
        if (pct > 0.5f) {
            g.setColour(kStrandCols[static_cast<std::size_t>(i)].withAlpha(0.88f));
            g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * (pct / 100.0f)), 2.0f);
        }
    }
}

// ---- Preset Browser Drawer (v3.3) ---------------------------------------------------------------------------

namespace {

constexpr std::array<SoundCategory, 7> kBrowserCategories{{
    SoundCategory::All, SoundCategory::Favorites, SoundCategory::TalkAndFunk,
    SoundCategory::Chip80s, SoundCategory::ChoirAndSyn, SoundCategory::TuneAndFx, SoundCategory::UserTwin
}};

constexpr float kDrawerLeft = 36.0f;
constexpr float kGridX = 36.0f;
constexpr float kGridY = 34.0f;
constexpr float kGridW = 446.0f;
constexpr float kGridH = 178.0f;
constexpr float kInspX = 490.0f;
constexpr float kInspY = 34.0f;
constexpr float kInspW = 234.0f;
constexpr float kInspH = 178.0f;

}  // namespace

PresetBrowserDrawer::PresetBrowserDrawer() {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    searchBox_.setMultiLine(false);
    searchBox_.setReturnKeyStartsNewLine(false);
    searchBox_.setTextToShowWhenEmpty("SEARCH...", juce::Colour(0xFF7B8794).withAlpha(0.75f));
    searchBox_.setFont(labelFont(9.0f, 0.04f));
    searchBox_.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF0E1318));
    searchBox_.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xFF7B8794).withAlpha(0.45f));
    searchBox_.setColour(juce::TextEditor::focusedOutlineColourId, colours::cyan);
    searchBox_.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    searchBox_.onTextChange = [this] {
        scrollRow_ = 0;
        rebuildFiltered();
        repaint();
    };
    addAndMakeVisible(searchBox_);
}

void PresetBrowserDrawer::setCatalogItems(std::vector<Item> items, int activeProgramIndex) {
    items_ = std::move(items);
    activeProgram_ = activeProgramIndex;
    rebuildFiltered();
    repaint();
}

void PresetBrowserDrawer::setAuditionUiState(bool auditioning, bool dryCompare, bool autoAudition, bool loopAudition,
                                               RobovoxAudioProcessor::AuditionPhrase phrase, float playhead01,
                                               bool hasMyVoice) {
    if (auditioning_ == auditioning && dryCompare_ == dryCompare && autoAudition_ == autoAudition &&
        loopAudition_ == loopAudition && phrase_ == phrase && std::abs(playhead01_ - playhead01) < 0.005f &&
        hasMyVoice_ == hasMyVoice) {
        return;
    }
    auditioning_ = auditioning;
    dryCompare_ = dryCompare;
    autoAudition_ = autoAudition;
    loopAudition_ = loopAudition;
    phrase_ = phrase;
    playhead01_ = playhead01;
    hasMyVoice_ = hasMyVoice;
    repaint();
}

void PresetBrowserDrawer::setCategory(SoundCategory cat) {
    if (category_ == cat) return;
    category_ = cat;
    scrollRow_ = 0;
    rebuildFiltered();
    repaint();
}

void PresetBrowserDrawer::setInputFilter(int filter) {
    const int clamped = ((filter % 3) + 3) % 3;
    if (inputFilter_ == clamped) return;
    inputFilter_ = clamped;
    scrollRow_ = 0;
    rebuildFiltered();
    repaint();
}

void PresetBrowserDrawer::setSearchText(const juce::String& text) {
    searchBox_.setText(text, juce::dontSendNotification);
    scrollRow_ = 0;
    rebuildFiltered();
    repaint();
}

void PresetBrowserDrawer::rebuildFiltered() {
    filtered_.clear();
    const auto q = searchBox_.getText();
    for (int i = 0; i < static_cast<int>(items_.size()); ++i) {
        const auto& it = items_[static_cast<std::size_t>(i)];
        if (metaMatchesFilter(it.meta, category_, inputFilter_, it.favorite, q, it.displayName)) {
            filtered_.push_back(i);
        }
    }
    clampScroll();
}

void PresetBrowserDrawer::clampScroll() noexcept {
    const int totalRows = (static_cast<int>(filtered_.size()) + 1) / 2;
    const int maxScroll = std::max(0, totalRows - 4);
    scrollRow_ = std::clamp(scrollRow_, 0, maxScroll);
}

juce::Rectangle<float> PresetBrowserDrawer::categoryPillRect(int index) const noexcept {
    static constexpr std::array<float, 7> kWidths{{34.0f, 34.0f, 76.0f, 60.0f, 76.0f, 66.0f, 68.0f}};
    float x = kDrawerLeft;
    const int clamped = std::clamp(index, 0, 6);
    for (int i = 0; i < clamped; ++i) x += kWidths[static_cast<std::size_t>(i)] + 3.0f;
    return {x, 7.0f, kWidths[static_cast<std::size_t>(clamped)], 20.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::inputFilterPillRect() const noexcept {
    return {476.0f, 7.0f, 114.0f, 20.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::cardRect(int visibleSlot) const noexcept {
    const int col = visibleSlot % 2;
    const int row = visibleSlot / 2;
    constexpr float cardW = (kGridW - 6.0f) * 0.5f;
    constexpr float cardH = 42.0f;
    return {kGridX + static_cast<float>(col) * (cardW + 6.0f),
            kGridY + static_cast<float>(row) * (cardH + 3.0f),
            cardW, cardH};
}

juce::Rectangle<float> PresetBrowserDrawer::cardStarRect(int visibleSlot) const noexcept {
    const auto r = cardRect(visibleSlot);
    return {r.getRight() - 20.0f, r.getY() + 2.0f, 18.0f, 18.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::transportPlayRect() const noexcept {
    return {kInspX + 6.0f, kInspY + 6.0f, 58.0f, 18.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::transportDryRect() const noexcept {
    return {kInspX + 6.0f, kInspY + 28.0f, 70.0f, 16.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::transportAutoRect() const noexcept {
    return {kInspX + 80.0f, kInspY + 28.0f, 72.0f, 16.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::transportLoopRect() const noexcept {
    return {kInspX + 156.0f, kInspY + 28.0f, 72.0f, 16.0f};
}

juce::Rectangle<float> PresetBrowserDrawer::phrasePillRect(int index) const noexcept {
    const float w = (kInspW - 12.0f - 9.0f) * 0.25f;
    return {kInspX + 6.0f + static_cast<float>(std::clamp(index, 0, 3)) * (w + 3.0f),
            kInspY + 48.0f, w, 16.0f};
}

void PresetBrowserDrawer::resized() {
    searchBox_.setBounds(594, 7, 130, 20);
}

void PresetBrowserDrawer::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (juce::Rectangle<float>(kGridX, kGridY, kGridW, kGridH).contains(e.position)) {
        if (wheel.deltaY > 0.05f) --scrollRow_;
        else if (wheel.deltaY < -0.05f) ++scrollRow_;
        clampScroll();
        repaint();
        return;
    }
    juce::Component::mouseWheelMove(e, wheel);
}

void PresetBrowserDrawer::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.position;
    for (int i = 0; i < 7; ++i) {
        if (categoryPillRect(i).contains(p)) {
            setCategory(kBrowserCategories[static_cast<std::size_t>(i)]);
            return;
        }
    }
    if (inputFilterPillRect().contains(p)) {
        setInputFilter((inputFilter_ + 1) % 3);
        return;
    }
    if (transportPlayRect().contains(p)) {
        if (onPlayStopToggled) onPlayStopToggled();
        return;
    }
    if (transportDryRect().contains(p)) {
        if (onDryWetToggled) onDryWetToggled();
        return;
    }
    if (transportAutoRect().contains(p)) {
        if (onAutoAuditionToggled) onAutoAuditionToggled();
        return;
    }
    if (transportLoopRect().contains(p)) {
        if (onLoopAuditionToggled) onLoopAuditionToggled();
        return;
    }
    for (int i = 0; i < 4; ++i) {
        if (phrasePillRect(i).contains(p)) {
            if (onPhraseSelected) onPhraseSelected(static_cast<RobovoxAudioProcessor::AuditionPhrase>(i));
            return;
        }
    }

    const int startIdx = scrollRow_ * 2;
    for (int slot = 0; slot < 8; ++slot) {
        const int fIdx = startIdx + slot;
        if (fIdx >= static_cast<int>(filtered_.size())) break;
        const int itemIdx = filtered_[static_cast<std::size_t>(fIdx)];
        const auto& item = items_[static_cast<std::size_t>(itemIdx)];
        if (cardStarRect(slot).contains(p)) {
            if (onFavoriteToggled) onFavoriteToggled(item.stableId);
            return;
        }
        if (cardRect(slot).contains(p)) {
            activeProgram_ = item.programIndex;
            if (onPresetClicked) onPresetClicked(item.programIndex);
            repaint();
            return;
        }
    }
}

void PresetBrowserDrawer::paint(Graphics& g) {
    const auto& pal = paletteFor(*this);
    auto drawPill = [&](Rectangle<float> r, const juce::String& text, bool active, Colour accent) {
        drawKeyCap(g, pal, r, 3.0f, active, false, false);
        g.setColour(active ? accent.withAlpha(0.22f) : juce::Colours::transparentBlack);
        g.fillRoundedRectangle(r.reduced(1.0f), 2.5f);
        g.setFont(labelFont(7.8f, 0.08f));
        g.setColour(active ? accent.brighter(0.35f) : pal.inkSoft);
        g.drawFittedText(text, r.toNearestInt(), juce::Justification::centred, 1, 0.78f);
    };

    for (int i = 0; i < 7; ++i) {
        const auto cat = kBrowserCategories[static_cast<std::size_t>(i)];
        drawPill(categoryPillRect(i), categoryLabel(cat), category_ == cat,
                 cat == SoundCategory::Favorites ? colours::amber : colours::cyan);
    }
    static constexpr std::array<const char*, 3> kInLabels{{"IN: ALL", "IN: VOICE", "IN: MIDI"}};
    drawPill(inputFilterPillRect(), kInLabels[static_cast<std::size_t>(inputFilter_)],
             inputFilter_ != 0, inputFilter_ == 2 ? colours::amber : colours::talkerGreen);

    const int startIdx = scrollRow_ * 2;
    if (filtered_.empty()) {
        drawRecessedPanel(g, pal, {kGridX, kGridY, kGridW, kGridH}, 4.0f);
        g.setFont(labelFont(10.0f, 0.08f));
        g.setColour(pal.glassText.withAlpha(0.6f));
        g.drawText("NO MATCHING SOUNDS", juce::Rectangle<float>(kGridX, kGridY, kGridW, kGridH),
                   juce::Justification::centred, false);
    } else {
        for (int slot = 0; slot < 8; ++slot) {
            const int fIdx = startIdx + slot;
            if (fIdx >= static_cast<int>(filtered_.size())) break;
            const auto& item = items_[static_cast<std::size_t>(filtered_[static_cast<std::size_t>(fIdx)])];
            const auto r = cardRect(slot);
            const bool isSelected = (item.programIndex == activeProgram_);
            drawRecessedPanel(g, pal, r, 4.0f);
            if (isSelected) {
                g.setColour(item.ledColour.withAlpha(0.85f));
                g.drawRoundedRectangle(r.reduced(0.8f), 3.6f, 1.4f);
                g.setColour(item.ledColour.withAlpha(0.08f));
                g.fillRoundedRectangle(r.reduced(1.5f), 3.0f);
            }
            drawLed(g, {r.getX() + 10.0f, r.getY() + 13.0f}, 3.0f, item.ledColour, isSelected ? 1.0f : 0.35f);

            g.setFont(labelFont(9.4f, 0.06f));
            g.setColour(isSelected ? item.ledColour.brighter(0.3f) : pal.glassText);
            g.drawFittedText(item.displayName,
                             Rectangle<float>(r.getX() + 18.0f, r.getY() + 4.0f, r.getWidth() - 56.0f, 16.0f).toNearestInt(),
                             juce::Justification::centredLeft, 1, 0.78f);

            const auto glyphBox = Rectangle<float>(r.getRight() - 36.0f, r.getY() + 5.0f, 14.0f, 12.0f);
            if (item.meta.needsMidi) drawKeysGlyph(g, glyphBox, colours::amber);
            else drawMicGlyph(g, glyphBox.withSizeKeepingCentre(10.0f, 11.0f), colours::talkerGreen);

            const auto starR = cardStarRect(slot);
            g.setFont(labelFont(11.0f, 0.0f));
            g.setColour(item.favorite ? colours::amber : pal.glassText.withAlpha(0.32f));
            g.drawText(juce::String::fromUTF8(item.favorite ? "\xe2\x98\x85" : "\xe2\x98\x86"),
                       starR, juce::Justification::centred, false);

            g.setFont(labelFont(7.6f, 0.02f));
            g.setColour(pal.glassText.withAlpha(0.68f));
            g.drawFittedText(item.meta.tagline,
                             Rectangle<float>(r.getX() + 10.0f, r.getY() + 21.0f, r.getWidth() - 18.0f, 16.0f).toNearestInt(),
                             juce::Justification::centredLeft, 1, 0.80f);
        }
    }

    const Rectangle<float> insp(kInspX, kInspY, kInspW, kInspH);
    drawRecessedPanel(g, pal, insp, 5.0f);

    drawPill(transportPlayRect(), auditioning_ ? "STOP" : "PLAY", auditioning_,
             auditioning_ ? colours::ruby : colours::talkerGreen);

    const Rectangle<float> barR(kInspX + 70.0f, kInspY + 11.0f, kInspW - 78.0f, 8.0f);
    g.setColour(pal.caption.withAlpha(0.20f));
    g.fillRoundedRectangle(barR, 3.0f);
    if (auditioning_ && playhead01_ > 0.0f) {
        g.setColour(dryCompare_ ? colours::amber : colours::cyan);
        g.fillRoundedRectangle(barR.withWidth(barR.getWidth() * std::clamp(playhead01_, 0.0f, 1.0f)), 3.0f);
    }

    drawPill(transportDryRect(), dryCompare_ ? "DRY ONLY" : "WET FX", dryCompare_, colours::amber);
    drawPill(transportAutoRect(), autoAudition_ ? "AUTO: ON" : "AUTO: OFF", autoAudition_, colours::cyan);
    drawPill(transportLoopRect(), loopAudition_ ? "LOOP: ON" : "1-SHOT", loopAudition_, colours::talkerGreen);

    static constexpr std::array<const char*, 4> kVoiceTags{{"EN TALK", "JA VOCAL", "MEL SING", "MY 3S"}};
    for (int i = 0; i < 4; ++i) {
        const bool sel = (static_cast<int>(phrase_) == i);
        const auto accent = (i == 3 && !hasMyVoice_) ? juce::Colour(0xFF7B8794) : colours::cyan;
        drawPill(phrasePillRect(i), kVoiceTags[static_cast<std::size_t>(i)], sel, accent);
    }

    const Item* selItem = nullptr;
    for (const auto& it : items_) {
        if (it.programIndex == activeProgram_) {
            selItem = &it;
            break;
        }
    }
    if (selItem != nullptr) {
        const auto& t = selItem->meta.timbre;
        struct BarSpec { const char* name; float val; bool bipolar; Colour col; };
        const std::array<BarSpec, 4> bars{{
            {"ROBOT", t.robot01, false, colours::cyan},
            {"EDGE", t.edge01, false, colours::amber},
            {"SIZE", t.sizeBipolar, true, colours::eiffelBlue},
            {"SPACE", t.space01, false, colours::talkerGreen}
        }};
        float y = kInspY + 70.0f;
        for (const auto& b : bars) {
            g.setFont(labelFont(7.2f, 0.06f));
            g.setColour(pal.glassText.withAlpha(0.75f));
            g.drawText(b.name, Rectangle<float>(kInspX + 8.0f, y, 38.0f, 10.0f), juce::Justification::centredLeft, false);
            const Rectangle<float> track(kInspX + 48.0f, y + 2.0f, kInspW - 58.0f, 6.0f);
            g.setColour(pal.caption.withAlpha(0.18f));
            g.fillRoundedRectangle(track, 2.0f);
            g.setColour(b.col.withAlpha(0.90f));
            if (b.bipolar) {
                const float midX = track.getCentreX();
                const float halfW = track.getWidth() * 0.5f * std::abs(b.val);
                const float fillX = b.val >= 0.0f ? midX : (midX - halfW);
                g.fillRoundedRectangle(Rectangle<float>(fillX, track.getY(), std::max(2.0f, halfW), track.getHeight()), 2.0f);
            } else {
                g.fillRoundedRectangle(track.withWidth(std::max(2.0f, track.getWidth() * b.val)), 2.0f);
            }
            y += 12.0f;
        }

        g.setFont(labelFont(7.6f, 0.04f));
        g.setColour(selItem->ledColour.brighter(0.25f));
        g.drawFittedText(selItem->meta.lineage,
                         Rectangle<float>(kInspX + 8.0f, kInspY + 122.0f, kInspW - 16.0f, 13.0f).toNearestInt(),
                         juce::Justification::centredLeft, 1, 0.80f);

        g.setFont(labelFont(7.4f, 0.02f));
        g.setColour(pal.glassText.withAlpha(0.75f));
        g.drawFittedText(selItem->meta.tip,
                         Rectangle<float>(kInspX + 8.0f, kInspY + 137.0f, kInspW - 16.0f, 34.0f).toNearestInt(),
                         juce::Justification::topLeft, 3, 0.85f);
    }
}

}  // namespace robovox::ui

// ---- Editor -------------------------------------------------------------------------------------------------

namespace {

using KnobField = float robovox::RobovoxParams::*;

struct KnobSpec {
    const char* id;
    const char* label;
    bool bipolar;
    KnobField field;
    float tolerance;  // same tolerances as RobovoxAudioProcessor::isCurrentPresetModified()
    int group;        // 0: ROBOT VOCODER, 1: TEXTURE, 2: OUTPUT
    const char* lowFoot;
    const char* highFoot;
};

constexpr std::array<KnobSpec, 9> kKnobSpecs{{
    {robovox::param::kRobot, "ROBOT", false, &robovox::RobovoxParams::robot, 1.0e-3f, 0, "HUM", "FLAT"},
    {robovox::param::kResonance, "EDGE", false, &robovox::RobovoxParams::resonance, 1.0e-2f, 0, "SOFT", "BITE"},
    {robovox::param::kDatarate, "STEP RATE", false, &robovox::RobovoxParams::datarate, 0.2f, 0, "S&H", "SMTH"},
    {robovox::param::kFormant, "VOICE SIZE", true, &robovox::RobovoxParams::formant, 1.0e-2f, 0, "LRG", "MINI"},
    {robovox::param::kConsonant, "CLARITY", false, &robovox::RobovoxParams::consonant, 1.0e-3f, 1, "DARK", "AIR"},
    {robovox::param::kCrush, "CRUSH", false, &robovox::RobovoxParams::crush, 1.0e-3f, 1, "HIFI", "12B"},
    {robovox::param::kChorus, "CHORUS", false, &robovox::RobovoxParams::chorus, 1.0e-3f, 1, "MONO", "WIDE"},
    {robovox::param::kMix, "MIX", false, &robovox::RobovoxParams::mix, 1.0e-3f, 2, "DRY", "WET"},
    {robovox::param::kOutput, "OUTPUT", true, &robovox::RobovoxParams::output, 1.0e-2f, 2, "-24", "+12"}}};

constexpr int kVoiceSizeKnob = 3;
constexpr int kChorusKnob = 6;

constexpr float kEar = 30.0f;
constexpr float kKnobLeft = 38.0f;
constexpr float kKnobWidth = (722.0f - kKnobLeft) / 9.0f;
constexpr int kKnobTop = 278;

// Implicit morph boundaries of CarrierModel::Auto (RobovoxEngine::computeDigitalLove / dryChip).
struct CliffZone {
    bool active = false;
    float from = 0.0f, to = 0.0f, detentWidth = 0.0f;
};

CliffZone cliffZoneFor(int knob, bool autoCarrier, bool retro) {
    if (!autoCarrier) return {};
    if (knob == kVoiceSizeKnob && !retro) return {true, 0.3f, 0.8f, 0.12f};
    if (knob == kChorusKnob && retro) return {true, 0.0f, 0.01f, 0.006f};
    return {};
}

float knobValueFromParams(const robovox::RobovoxParams& params, int knob) {
    return params.*(kKnobSpecs[static_cast<std::size_t>(knob)].field);
}

bool setDoubleProperty(juce::Component& c, const juce::Identifier& key, double value) {
    auto& props = c.getProperties();
    if (props.contains(key) && std::abs(static_cast<double>(props[key]) - value) < 1.0e-6) return false;
    props.set(key, value);
    return true;
}

double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

juce::File& settingsOverride() {
    static juce::File file;
    return file;
}

juce::PropertiesFile::Options settingsOptions() {
    juce::PropertiesFile::Options o;
    o.applicationName = "ROBOVOX-64";
    o.filenameSuffix = ".settings";
    o.folderName = "Jarvis Lab";
    o.osxLibrarySubFolder = "Application Support";
    o.commonToAllUsers = false;
    o.millisecondsBeforeSaving = 0;
    return o;
}

constexpr const char* kSkinKey = "uiSkin";
constexpr const char* kFavoritesKey = "favoritePresets";

juce::StringArray collectHeldNoteNames(const robovox::RobovoxEngine& engine) {
    juce::StringArray notes;
    for (int note = 0; note < 128; ++note) {
        const std::uint32_t bits = engine.getActiveNotesWord(note >> 5);
        if ((bits >> (note & 31)) & 1u) {
            notes.add(robovox::ui::noteNameForDisplay(note));
        }
    }
    return notes;
}

}  // namespace

juce::String RobovoxAudioProcessorEditor::knobLabel(int index) {
    if (index < 0 || index >= kKnobs) return {};
    return kKnobSpecs[static_cast<std::size_t>(index)].label;
}

void RobovoxAudioProcessorEditor::setSettingsFileOverride(const juce::File& file) {
    settingsOverride() = file;
}

juce::File RobovoxAudioProcessorEditor::settingsFile() {
    return settingsOverride() != juce::File() ? settingsOverride() : settingsOptions().getDefaultFile();
}

RobovoxAudioProcessorEditor::RobovoxAudioProcessorEditor(RobovoxAudioProcessor& p)
    : AudioProcessorEditor(p), processor_(p) {
    settings_ = std::make_unique<juce::PropertiesFile>(settingsFile(), settingsOptions());
    lnf_.setSkin(settings_->getIntValue(kSkinKey, 0));
    skinButton_.setToggleState(lnf_.skin() != 0, juce::dontSendNotification);
    loadFavoritesFromSettings();
    processor_.loadAuditionPhraseOnMessageThread(processor_.auditionPhrase());
    setLookAndFeel(&lnf_);
    auto& apvts = processor_.state();

    addAndMakeVisible(autoButton_);
    addAndMakeVisible(manualButton_);
    autoButton_.onClick = [this] { setMode(0); };
    manualButton_.onClick = [this] { setMode(1); };
    modeAttachment_ = std::make_unique<juce::ParameterAttachment>(
        *apvts.getParameter(robovox::param::kMode), [this](float value) {
            manual_ = value >= 0.5f;
            autoButton_.setToggleState(!manual_, juce::dontSendNotification);
            manualButton_.setToggleState(manual_, juce::dontSendNotification);
        });
    modeAttachment_->sendInitialUpdate();

    addAndMakeVisible(abButton_);
    addAndMakeVisible(skinButton_);
    addAndMakeVisible(previewButton_);
    addAndMakeVisible(soundsButton_);
    abButton_.setTooltip("A/B: compare your tweaks (A) with the preset's factory values (B)");
    skinButton_.setTooltip("SKIN: 0 Silver / 1 Obsidian Amber / 2 Titanium Lab / 3 Forged Carbon Cyber");
    previewButton_.setTooltip("Live Engine Preset Audition [PREVIEW/STOP]");
    soundsButton_.setTooltip("Open/Close 18+ Sound Preset Browser Drawer [SOUNDS]");
    abButton_.onClick = [this] { toggleAB(); };
    skinButton_.onClick = [this] { cycleSkin(); };
    previewButton_.onClick = [this] {
        processor_.setAuditioningPreset(!processor_.isAuditioningPreset(), false);
        pollTelemetry();
    };
    soundsButton_.onClick = [this] { setPresetBrowserOpen(!presetBrowserOpen_); };

    addAndMakeVisible(keyScaleButton_);
    addAndMakeVisible(refButton_);
    addAndMakeVisible(learnButton_);
    keyScaleButton_.setTooltip("Scale Lock, Root Key, and Auto-Chord Harmonizer");
    refButton_.setTooltip("Audition -16 LUFS Reference Song Slice [REF]");
    learnButton_.setTooltip("Open/Close Any-Song Reference Profiler Drawer");
    keyScaleButton_.onClick = [this] { openKeyScaleMenu(); };
    refButton_.onClick = [this] {
        if (processor_.hasReferenceSlice()) {
            processor_.setAuditioningReference(!processor_.isAuditioningReference());
            pollTelemetry();
        } else {
            setProfilerDrawerOpen(true);
        }
    };
    learnButton_.onClick = [this] { setProfilerDrawerOpen(!profilerDrawerOpen_); };

    addChildComponent(presetBrowserDrawer_);
    presetBrowserDrawer_.onPresetClicked = [this](int programIndex) {
        presetSelector_.selectPreset(programIndex);
        if (autoAudition_) {
            processor_.setAuditioningPreset(true, !loopAudition_);
        }
        pollTelemetry();
    };
    presetBrowserDrawer_.onFavoriteToggled = [this](const juce::String& stableId) {
        toggleFavoritePreset(stableId);
        syncPresetBrowserItems();
    };
    presetBrowserDrawer_.onPlayStopToggled = [this] {
        processor_.setAuditioningPreset(!processor_.isAuditioningPreset(), !loopAudition_);
        pollTelemetry();
    };
    presetBrowserDrawer_.onDryWetToggled = [this] {
        processor_.setAuditionDryCompare(!processor_.isAuditionDryCompare());
        pollTelemetry();
    };
    presetBrowserDrawer_.onAutoAuditionToggled = [this] {
        autoAudition_ = !autoAudition_;
        pollTelemetry();
    };
    presetBrowserDrawer_.onLoopAuditionToggled = [this] {
        loopAudition_ = !loopAudition_;
        pollTelemetry();
    };
    presetBrowserDrawer_.onPhraseSelected = [this](RobovoxAudioProcessor::AuditionPhrase ph) {
        processor_.setAuditionPhrase(ph);
        pollTelemetry();
    };

    addChildComponent(profilerDrawer_);
    profilerDrawer_.onLoadSongRequested = [this](bool loadMyVoice3s) {
        if (loadMyVoice3s) {
            openVoiceCalWizard(true);
            startMyVoiceCapture();
        } else {
            openSongFileChooser();
        }
    };
    profilerDrawer_.onVoiceWizardRequested = [this] { openVoiceCalWizard(true); };
    profilerDrawer_.onCaptureToggleRequested = [this] {
        toggleCaptureReference(10.0f, CaptureTarget::SongReference);
    };
    profilerDrawer_.onGenerateRequested = [this](const juce::String& budget, bool deepMl, bool evolveSelected,
                                                 const juce::String& nudge) {
        const auto ps = profilerClient_.stateSnapshot();
        if (ps.sourceAudioFile.existsAsFile()) {
            const juce::File evolveFile = (evolveSelected && ps.resultProfileFile.existsAsFile())
                                              ? ps.resultProfileFile
                                              : juce::File();
            profilerClient_.startProfileGeneration(ps.sourceAudioFile, ps.sliceStartSec, ps.sliceDurationSec,
                                                   ps.sourceAudioFile.getFileNameWithoutExtension().toUpperCase(),
                                                   budget, deepMl, evolveFile, processor_.activeUserVariant(), nudge);
            pollTelemetry();
        } else {
            openSongFileChooser();
        }
    };
    profilerDrawer_.onRefToggleRequested = [this] {
        if (!processor_.hasReferenceSlice()) {
            cueCurrentSliceForAudition(true);
        } else {
            processor_.setAuditioningReference(!processor_.isAuditioningReference());
        }
        pollTelemetry();
    };
    profilerDrawer_.onRefStemModeToggled = [this] {
        const bool nextStem = !profilerClient_.refStemMode();
        profilerClient_.setRefStemMode(nextStem);
        const auto ps = profilerClient_.stateSnapshot();
        if (nextStem) {
            if (ps.resultRefStemFile.existsAsFile()) {
                processor_.loadReferenceSliceFile(ps.resultRefStemFile);
            } else if (ps.sourceAudioFile.existsAsFile()) {
                profilerClient_.startSlicePreview(ps.sourceAudioFile, ps.sliceStartSec, ps.sliceDurationSec);
            }
        } else {
            if (ps.resultRefMixFile.existsAsFile()) {
                processor_.loadReferenceSliceFile(ps.resultRefMixFile);
            } else {
                cueCurrentSliceForAudition(false);
            }
        }
        pollTelemetry();
    };
    profilerDrawer_.onSliceChanged = [this](double startSec, double durSec) {
        profilerClient_.setSliceWindow(startSec, durSec);
    };
    profilerDrawer_.onSliceCommit = [this](double startSec, double durSec) {
        profilerClient_.setSliceWindow(startSec, durSec);
        cueCurrentSliceForAudition(false);
        const auto ps = profilerClient_.stateSnapshot();
        if (ps.sourceAudioFile.existsAsFile()) {
            profilerClient_.startSlicePreview(ps.sourceAudioFile, startSec, durSec);
        }
        pollTelemetry();
    };
    profilerDrawer_.onStrandClicked = [this](int variantIdx, bool evolveThisStrand) {
        if (processor_.selectUserVariant(variantIdx)) {
            comparingB_ = false;
            abButton_.setToggleState(false, juce::dontSendNotification);
            abButton_.setCaption("A/B");
            refreshKnobGuides();
            if (evolveThisStrand) {
                const auto ps = profilerClient_.stateSnapshot();
                if (ps.sourceAudioFile.existsAsFile() && ps.resultProfileFile.existsAsFile()) {
                    profilerClient_.startProfileGeneration(
                        ps.sourceAudioFile, ps.sliceStartSec, ps.sliceDurationSec,
                        ps.sourceAudioFile.getFileNameWithoutExtension().toUpperCase(),
                        "standard", false, ps.resultProfileFile, variantIdx, {});
                }
            }
            pollTelemetry();
        }
    };

    addAndMakeVisible(characterSwitch_);
    characterSwitch_.onCharacterChanged = [this](bool retro) { setCharacter(retro ? 1 : 0); };
    characterAttachment_ = std::make_unique<juce::ParameterAttachment>(
        *apvts.getParameter(robovox::param::kCharacter), [this](float value) {
            characterSwitch_.setRetro(value >= 0.5f);
        });
    characterAttachment_->sendInitialUpdate();

    addAndMakeVisible(carrierSelector_);
    carrierAttachment_ = std::make_unique<juce::ParameterAttachment>(
        *apvts.getParameter(robovox::param::kCarrier), [this](float value) {
            carrierSelector_.setCarrierModel(juce::roundToInt(value));
        });
    carrierAttachment_->sendInitialUpdate();
    carrierSelector_.onCarrierChanged = [this](int model) {
        processor_.setDualEngineConfig({});
        processor_.setVoiceEngine(robovox::VoiceEngineId::LegacyAuto);
        if (carrierAttachment_ != nullptr) {
            carrierAttachment_->setValueAsCompleteGesture(static_cast<float>(model));
        }
        pollTelemetry();
    };
    carrierSelector_.onDirectEngineSelected = [this](int directMode) {
        processor_.setDualEngineConfig({});
        if (directMode == 1) {
            processor_.setVoiceEngine(robovox::VoiceEngineId::EuroVocalistDirect);
        } else if (directMode == 2) {
            processor_.setVoiceEngine(robovox::VoiceEngineId::SamplingGlitch);
        } else if (directMode == 3) {
            processor_.setVoiceEngine(robovox::VoiceEngineId::MetallicDroid);
        } else if (directMode == 4) {
            processor_.setVoiceEngine(robovox::VoiceEngineId::LegacyAuto);
            robovox::DualEngineConfig dc;
            dc.enabled = true;
            dc.secondaryEngine = robovox::VoiceEngineId::EuroVocalistDirect;
            dc.secondaryCarrier = robovox::CarrierModel::EuroVocalist;
            dc.blend = 0.45f;
            processor_.setDualEngineConfig(dc);
        } else if (directMode == 5) {
            processor_.setVoiceEngine(robovox::VoiceEngineId::KeroTune97);
        }
        pollTelemetry();
    };

    addAndMakeVisible(presetSelector_);
    syncPresetSelectorItems();
    presetSelector_.setPresetIndex(processor_.getCurrentProgram());
    presetSelector_.onCenterClicked = [this] { setPresetBrowserOpen(!presetBrowserOpen_); };
    presetSelector_.onPresetSelected = [this](int index) {
        processor_.setCurrentProgram(index);
        candidateTreeOpen_ = false;
        syncPresetBrowserItems();
        pollTelemetry();
    };
    presetSelector_.onCandidateTreeRequested = [this] { showCandidateTree(true); };
    presetSelector_.onLearnSongRequested = [this] {
        setProfilerDrawerOpen(true);
        openSongFileChooser();
    };
    presetSelector_.onImportRequested = [this] {
        fileChooser_ = std::make_unique<juce::FileChooser>("Import ROBOVOX-64 User Profile",
                                                           robovox::UserPresetManager::userPresetsDirectory(),
                                                           "*.rvxprofile.json;*.json");
        auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser_->launchAsync(flags, [this](const juce::FileChooser& fc) {
            const auto chosen = fc.getResult();
            if (chosen.existsAsFile()) handleDroppedProfileFile(chosen);
        });
    };
    presetSelector_.onSaveRequested = [this] {
        juce::String err;
        const juce::String label = "CUSTOM " + juce::String(processor_.userPresets().count() + 1);
        if (processor_.saveCurrentAsUserPreset(label, err) >= 0) {
            syncPresetSelectorItems();
            pollTelemetry();
        }
    };

    for (int i = 0; i < kKnobs; ++i) configureKnob(i);

    addAndMakeVisible(display_);
    display_.onCandidateSelected = [this](int variantIndex) {
        if (processor_.selectUserVariant(variantIndex)) {
            comparingB_ = false;
            abButton_.setToggleState(false, juce::dontSendNotification);
            abButton_.setCaption("A/B");
            refreshKnobGuides();
            pollTelemetry();
        }
    };
    display_.onCandidateDismissed = [this] { showCandidateTree(false); };
    display_.onVoiceCalAction = [this](int action) {
        if (action == 1) {
            toggleCaptureReference(3.0f, CaptureTarget::MyVoiceCalibration);
        } else if (action == 2) {
            openVoiceFileChooser();
        } else if (action == 3) {
            const auto ps = profilerClient_.stateSnapshot();
            if (ps.userVoiceFile.existsAsFile() && ps.resultProfileFile.existsAsFile()) {
                voiceCalAnalyzing_ = true;
                profilerClient_.startVoiceCalibration(ps.userVoiceFile, ps.resultProfileFile);
                pollTelemetry();
            }
        } else if (action == 4) {
            profilerClient_.clearUserVoiceCalibration();
            voiceCalAnalyzing_ = false;
            pollTelemetry();
        } else if (action == 5) {
            openVoiceCalWizard(false);
        }
    };
    lastProgram_ = processor_.getCurrentProgram();
    setSize(kWidth, kHeight);
    refreshKnobGuides();
    pollTelemetry();
    startTimerHz(30);
}

RobovoxAudioProcessorEditor::~RobovoxAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void RobovoxAudioProcessorEditor::configureKnob(int index) {
    auto& apvts = processor_.state();
    auto& knob = knobs_[static_cast<std::size_t>(index)];
    const auto& spec = kKnobSpecs[static_cast<std::size_t>(index)];
    addAndMakeVisible(knob);  // child first so the text box is created with our LookAndFeel
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    knob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 62, 17);
    knob.getProperties().set("bipolar", spec.bipolar);
    knob.getProperties().set("group", spec.group);
    knob.setTitle(spec.label);
    knobAttachments_[static_cast<std::size_t>(index)] =
        std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, spec.id, knob);

    knob.onDragStart = [this, index] {
        dragKnob_ = index;
        if (comparingB_) {  // tweaking while auditioning B adopts B as the new working state
            comparingB_ = false;
            abButton_.setToggleState(false, juce::dontSendNotification);
        }
        pollTelemetry();
    };
    knob.onDragEnd = [this, index] {
        dragKnob_ = -1;
        releasedKnob_ = index;
        releaseMs_ = nowMs();
    };
    knob.onAltReset = [this, index] {
        if (auto* param = processor_.state().getParameter(kKnobSpecs[static_cast<std::size_t>(index)].id)) {
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->getDefaultValue());
            param->endChangeGesture();
        }
        releasedKnob_ = index;
        releaseMs_ = nowMs();
        pollTelemetry();
    };
}

void RobovoxAudioProcessorEditor::setMode(int index) {
    if (modeAttachment_ != nullptr) modeAttachment_->setValueAsCompleteGesture(static_cast<float>(index));
}

void RobovoxAudioProcessorEditor::setCharacter(int index) {
    if (characterAttachment_ != nullptr) characterAttachment_->setValueAsCompleteGesture(static_cast<float>(index));
}

float RobovoxAudioProcessorEditor::knobPlain(int index) const {
    const auto* raw = processor_.state().getRawParameterValue(kKnobSpecs[static_cast<std::size_t>(index)].id);
    return raw != nullptr ? raw->load() : 0.0f;
}

void RobovoxAudioProcessorEditor::setKnobPlain(int index, float plainValue) {
    auto* param = processor_.state().getParameter(kKnobSpecs[static_cast<std::size_t>(index)].id);
    if (param == nullptr) return;
    param->beginChangeGesture();
    param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    param->endChangeGesture();
}

// ---- Skins --------------------------------------------------------------------------------------------------

void RobovoxAudioProcessorEditor::setSkin(int skinIndex) {
    const int clamped = juce::jlimit(0, robovox::ui::kNumSkins - 1, skinIndex);
    lnf_.setSkin(clamped);
    if (settings_ != nullptr) {
        settings_->setValue(kSkinKey, clamped);
        settings_->saveIfNeeded();
    }
    skinButton_.setToggleState(clamped != 0, juce::dontSendNotification);
    sendLookAndFeelChange();
    renderBackground();
    repaint();
}

void RobovoxAudioProcessorEditor::cycleSkin() {
    setSkin((lnf_.skin() + 1) % robovox::ui::kNumSkins);
}

// ---- A/B compare, ΔN ----------------------------------------------------------------------------------------

void RobovoxAudioProcessorEditor::toggleAB() {
    const auto& preset = processor_.activePresetParams();
    if (!comparingB_) {
        for (int i = 0; i < kKnobs; ++i) snapshotA_[static_cast<std::size_t>(i)] = knobPlain(i);
        for (int i = 0; i < kKnobs; ++i) setKnobPlain(i, knobValueFromParams(preset, i));
    } else {
        for (int i = 0; i < kKnobs; ++i) setKnobPlain(i, snapshotA_[static_cast<std::size_t>(i)]);
    }
    comparingB_ = !comparingB_;
    abButton_.setToggleState(comparingB_, juce::dontSendNotification);
    abButton_.setCaption(comparingB_ ? "B" : "A/B");
    refreshKnobGuides();
    pollTelemetry();
}

int RobovoxAudioProcessorEditor::tweakCount() const {
    const auto& preset = processor_.activePresetParams();
    int count = 0;
    for (int i = 0; i < kKnobs; ++i) {
        const auto& spec = kKnobSpecs[static_cast<std::size_t>(i)];
        if (std::abs(knobPlain(i) - knobValueFromParams(preset, i)) > spec.tolerance) ++count;
    }
    const auto& apvts = processor_.state();
    const float mode = apvts.getRawParameterValue(robovox::param::kMode)->load();
    const float character = apvts.getRawParameterValue(robovox::param::kCharacter)->load();
    const float carrier = apvts.getRawParameterValue(robovox::param::kCarrier)->load();
    if ((mode >= 0.5f) != (preset.mode == robovox::Mode::Manual)) ++count;
    if ((character >= 0.5f) != (preset.character == robovox::Character::Retro)) ++count;
    if (juce::roundToInt(carrier) != static_cast<int>(preset.carrier)) ++count;
    return count;
}

// ---- Knob guides: ghost needle, preset double-click value, cliff zones --------------------------------------

void RobovoxAudioProcessorEditor::refreshKnobGuides() {
    const auto& preset = processor_.activePresetParams();
    const auto& apvts = processor_.state();
    const bool autoCarrier = juce::roundToInt(apvts.getRawParameterValue(robovox::param::kCarrier)->load()) == 0;
    const bool retro = apvts.getRawParameterValue(robovox::param::kCharacter)->load() >= 0.5f;
    for (int i = 0; i < kKnobs; ++i) {
        auto& knob = knobs_[static_cast<std::size_t>(i)];
        const double factory = knobValueFromParams(preset, i);
        knob.setDoubleClickReturnValue(true, factory, juce::ModifierKeys());  // Alt+Click handled by CliffKnob
        const auto zone = cliffZoneFor(i, autoCarrier, retro);
        const double cliffFrom = zone.active ? knob.valueToProportionOfLength(zone.from) : -1.0;
        const double cliffTo = zone.active ? knob.valueToProportionOfLength(zone.to) : -1.0;
        bool changed = setDoubleProperty(knob, "ghost", knob.valueToProportionOfLength(factory));
        changed = setDoubleProperty(knob, "cliffFrom", cliffFrom) || changed;
        changed = setDoubleProperty(knob, "cliffTo", cliffTo) || changed;
        knob.setDetents(zone.active ? std::vector<double>{zone.from, zone.to} : std::vector<double>{}, zone.detentWidth);
        if (changed) knob.repaint();
    }
}

void RobovoxAudioProcessorEditor::handleProgramChange(int program) {
    if (lastProgram_ >= 0 && program != lastProgram_) presetCardUntilMs_ = nowMs() + kPresetCardMs;
    lastProgram_ = program;
    comparingB_ = false;
    abButton_.setToggleState(false, juce::dontSendNotification);
    abButton_.setCaption("A/B");
}

// ---- Overlay control ----------------------------------------------------------------------------------------

void RobovoxAudioProcessorEditor::setTouchExplainPreview(int knobIndex) {
    previewKnob_ = (knobIndex >= 0 && knobIndex < kKnobs) ? knobIndex : -1;
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::triggerPresetCardPreview() {
    presetCardUntilMs_ = nowMs() + kPresetCardMs;
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::dismissPresetCard() {
    presetCardUntilMs_ = 0.0;
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::showCandidateTree(bool show) {
    candidateTreeOpen_ = show && (processor_.activeUserProfile() != nullptr);
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::openVoiceCalWizard(bool open) {
    voiceCalWizardOpen_ = open;
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::startMyVoiceCapture() {
    if (processor_.isCapturingReference() && captureTarget_ == CaptureTarget::MyVoiceCalibration) return;
    if (processor_.isCapturingReference()) finishActiveCapture();
    toggleCaptureReference(3.0f, CaptureTarget::MyVoiceCalibration);
}

bool RobovoxAudioProcessorEditor::handleDroppedProfileFile(const juce::File& file) {
    juce::String err;
    const int prog = processor_.importUserProfile(file, err);
    if (prog < 0) return false;
    syncPresetSelectorItems();
    presetSelector_.setPresetIndex(prog);
    candidateTreeOpen_ = true;
    refreshKnobGuides();
    pollTelemetry();
    return true;
}

bool RobovoxAudioProcessorEditor::handleDroppedAudioFile(const juce::File& file) {
    if (!file.existsAsFile()) return false;
    setProfilerDrawerOpen(true);
    profilerClient_.startQuickScan(file);
    pollTelemetry();
    return true;
}

void RobovoxAudioProcessorEditor::setProfilerDrawerOpen(bool open) {
    if (open && presetBrowserOpen_) {
        presetBrowserOpen_ = false;
        soundsButton_.setToggleState(false, juce::dontSendNotification);
        presetBrowserDrawer_.setVisible(false);
    }
    if (profilerDrawerOpen_ == open && getHeight() == (open ? kExpandedHeight : kHeight)) return;
    profilerDrawerOpen_ = open;
    learnButton_.setToggleState(open, juce::dontSendNotification);
    profilerDrawer_.setVisible(open);
    setSize(kWidth, open ? kExpandedHeight : kHeight);
    renderBackground();
    repaint();
}

void RobovoxAudioProcessorEditor::setPresetBrowserOpen(bool open) {
    if (open && profilerDrawerOpen_) {
        profilerDrawerOpen_ = false;
        learnButton_.setToggleState(false, juce::dontSendNotification);
        profilerDrawer_.setVisible(false);
    }
    if (presetBrowserOpen_ == open && getHeight() == (open ? kBrowserExpandedHeight : kHeight)) return;
    presetBrowserOpen_ = open;
    soundsButton_.setToggleState(open, juce::dontSendNotification);
    presetBrowserDrawer_.setVisible(open);
    if (open) syncPresetBrowserItems();
    setSize(kWidth, open ? kBrowserExpandedHeight : kHeight);
    renderBackground();
    repaint();
}

void RobovoxAudioProcessorEditor::loadFavoritesFromSettings() {
    favoriteIds_.clear();
    if (settings_ == nullptr) return;
    const auto raw = settings_->getValue(kFavoritesKey, "");
    if (raw.isNotEmpty()) {
        favoriteIds_.addTokens(raw, ",", "");
        favoriteIds_.removeEmptyStrings();
    }
}

void RobovoxAudioProcessorEditor::saveFavoritesToSettings() {
    if (settings_ == nullptr) return;
    settings_->setValue(kFavoritesKey, favoriteIds_.joinIntoString(","));
    settings_->saveIfNeeded();
}

bool RobovoxAudioProcessorEditor::isFavoritePreset(const juce::String& stableId) const {
    return stableId.isNotEmpty() && favoriteIds_.contains(stableId);
}

void RobovoxAudioProcessorEditor::toggleFavoritePreset(const juce::String& stableId) {
    if (stableId.isEmpty()) return;
    const int idx = favoriteIds_.indexOf(stableId);
    if (idx >= 0) favoriteIds_.remove(idx);
    else favoriteIds_.add(stableId);
    saveFavoritesToSettings();
}

void RobovoxAudioProcessorEditor::syncPresetBrowserItems() {
    std::vector<robovox::ui::PresetBrowserDrawer::Item> items;
    const auto& up = processor_.userPresets();
    items.reserve(static_cast<std::size_t>(robovox::kNumPresets + up.count()));
    for (int i = 0; i < robovox::kNumPresets; ++i) {
        const auto& fp = robovox::kPresets[static_cast<std::size_t>(i)];
        robovox::ui::PresetBrowserDrawer::Item it;
        it.programIndex = i;
        it.stableId = fp.id;
        it.displayName = fp.name;
        it.meta = robovox::ui::factoryPresetMeta(i);
        it.ledColour = robovox::ui::presetLedColour(i);
        it.favorite = isFavoritePreset(it.stableId);
        items.push_back(std::move(it));
    }
    for (int u = 0; u < up.count(); ++u) {
        const auto& prof = up.profile(u);
        robovox::ui::PresetBrowserDrawer::Item it;
        it.programIndex = robovox::kNumPresets + u;
        it.stableId = prof.id;
        it.displayName = prof.name;
        it.meta = robovox::ui::userPresetMeta(prof);
        it.ledColour = robovox::ui::colours::cyan;
        it.favorite = isFavoritePreset(it.stableId);
        items.push_back(std::move(it));
    }
    presetBrowserDrawer_.setCatalogItems(std::move(items), processor_.getCurrentProgram());
}

void RobovoxAudioProcessorEditor::openSongFileChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Song or Robot Voice Audio",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.wav;*.mp3;*.flac;*.m4a;*.aiff;*.aif;*.aac;*.ogg");
    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser_->launchAsync(flags, [this](const juce::FileChooser& fc) {
        const auto chosen = fc.getResult();
        if (chosen.existsAsFile()) handleDroppedAudioFile(chosen);
    });
}

void RobovoxAudioProcessorEditor::openVoiceFileChooser() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Select Dry Voice WAV for Calibration",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory),
        "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.m4a");
    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser_->launchAsync(flags, [this](const juce::FileChooser& fc) {
        const auto chosen = fc.getResult();
        if (chosen.existsAsFile()) {
            const auto calDst = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
            if (chosen.copyFileTo(calDst)) {
                voiceCalAnalyzing_ = true;
                profilerClient_.startVoiceCalibration(calDst);
            } else {
                voiceCalAnalyzing_ = true;
                profilerClient_.startVoiceCalibration(chosen);
            }
            pollTelemetry();
        }
    });
}

void RobovoxAudioProcessorEditor::finishActiveCapture() {
    if (captureTarget_ == CaptureTarget::MyVoiceCalibration) {
        const auto calFile = robovox::UserPresetManager::userPresetsDirectory().getChildFile("_my_voice_calibration.wav");
        if (processor_.writeCapturedReferenceToFile(calFile)) {
            voiceCalAnalyzing_ = true;
            profilerClient_.startVoiceCalibration(calFile);
        }
        captureTarget_ = CaptureTarget::SongReference;
        return;
    }
    const auto capFile = RobovoxAudioProcessor::refCacheDirectory().getChildFile("live_capture.wav");
    if (processor_.writeCapturedReferenceToFile(capFile)) {
        profilerClient_.startQuickScan(capFile);
    }
}

void RobovoxAudioProcessorEditor::toggleCaptureReference(float maxSeconds, CaptureTarget target) {
    if (!processor_.isCapturingReference()) {
        captureTarget_ = target;
        processor_.startReferenceCapture(maxSeconds);
        pollTelemetry();
        return;
    }
    finishActiveCapture();
    pollTelemetry();
}

void RobovoxAudioProcessorEditor::cueCurrentSliceForAudition(bool autoPlay) {
    const auto ps = profilerClient_.stateSnapshot();
    bool loaded = false;
    if (ps.refStemMode && ps.resultRefStemFile.existsAsFile()) {
        loaded = processor_.loadReferenceSliceFile(ps.resultRefStemFile);
    } else if (!ps.refStemMode && ps.resultRefMixFile.existsAsFile()) {
        loaded = processor_.loadReferenceSliceFile(ps.resultRefMixFile);
    } else if (ps.sourceAudioFile.existsAsFile()) {
        loaded = processor_.loadReferenceSliceRange(ps.sourceAudioFile, ps.sliceStartSec, ps.sliceDurationSec);
    }
    if (loaded && autoPlay) {
        processor_.setAuditioningReference(true);
    }
}

void RobovoxAudioProcessorEditor::openKeyScaleMenu() {
    const auto curScale = processor_.scaleConfigOverride();
    const auto curChord = processor_.autoChordMode();
    juce::PopupMenu menu;
    menu.addSectionHeader("SCALE QUANTIZER");
    static constexpr std::array<const char*, 8> kScales{{
        "AUTO LEGACY", "CHROMATIC", "MAJOR", "NATURAL MINOR",
        "MINOR PENTATONIC", "FIXED MONOTONE", "HARMONIC MINOR", "CUSTOM MASK"}};
    for (int i = 0; i < 8; ++i) {
        menu.addItem(100 + i, kScales[static_cast<std::size_t>(i)], true,
                     static_cast<int>(curScale.scale) == i);
    }

    juce::PopupMenu rootMenu;
    static constexpr std::array<const char*, 12> kRoots{{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}};
    for (int pc = 0; pc < 12; ++pc) {
        rootMenu.addItem(200 + pc, kRoots[static_cast<std::size_t>(pc)], true,
                         robovox::ScaleQuantizer::normalizePc(curScale.rootPc) == pc);
    }
    menu.addSubMenu("ROOT KEY", rootMenu);

    menu.addSectionHeader("AUTO-CHORD HARMONIZER");
    static constexpr std::array<const char*, 4> kChords{{"OFF (MONO)", "POWER 5TH", "DIATONIC TRIAD", "LUSH 7TH"}};
    for (int c = 0; c < 4; ++c) {
        menu.addItem(300 + c, kChords[static_cast<std::size_t>(c)], true,
                     static_cast<int>(curChord) == c);
    }

    juce::Component::SafePointer<RobovoxAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&keyScaleButton_), [safeThis](int result) {
        if (safeThis == nullptr || result <= 0) return;
        auto cfg = safeThis->processor_.scaleConfigOverride();
        if (result >= 100 && result <= 107) {
            cfg.scale = static_cast<robovox::ScaleId>(result - 100);
            safeThis->processor_.setScaleConfigOverride(cfg);
        } else if (result >= 200 && result <= 211) {
            cfg.rootPc = result - 200;
            safeThis->processor_.setScaleConfigOverride(cfg);
        } else if (result >= 300 && result <= 303) {
            safeThis->processor_.setAutoChordMode(static_cast<robovox::AutoChordMode>(result - 300));
        }
        safeThis->pollTelemetry();
    });
}

bool RobovoxAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (f.endsWithIgnoreCase(".rvxprofile.json") || f.endsWithIgnoreCase(".json") ||
            f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".aif") ||
            f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".mp3") || f.endsWithIgnoreCase(".m4a") ||
            f.endsWithIgnoreCase(".aac") || f.endsWithIgnoreCase(".ogg")) {
            return true;
        }
    }
    return false;
}

void RobovoxAudioProcessorEditor::filesDropped(const juce::StringArray& files, int, int) {
    for (const auto& f : files) {
        const juce::File file(f);
        if (f.endsWithIgnoreCase(".rvxprofile.json") || f.endsWithIgnoreCase(".json")) {
            if (handleDroppedProfileFile(file)) return;
        } else if (handleDroppedAudioFile(file)) {
            return;
        }
    }
}

void RobovoxAudioProcessorEditor::syncPresetSelectorItems() {
    std::vector<robovox::ui::PresetSelector::UserItem> items;
    const auto& mgr = processor_.userPresets();
    items.reserve(static_cast<std::size_t>(mgr.count()));
    for (int i = 0; i < mgr.count(); ++i) {
        const auto& prof = mgr.profile(i);
        items.push_back({prof.name, prof.activeVariant().params.mode == robovox::Mode::Manual});
    }
    presetSelector_.setUserItems(std::move(items));
    syncPresetBrowserItems();
}

void RobovoxAudioProcessorEditor::fillCandidates(robovox::ui::TelemetryDisplay::State& s) const {
    s.candidates.clear();
    const auto* prof = processor_.activeUserProfile();
    if (prof == nullptr) {
        s.candidateProfileName = {};
        return;
    }
    s.candidateProfileName = prof->shortName.isNotEmpty() ? prof->shortName : prof->name;
    const int activeVar = processor_.activeUserVariant();
    static constexpr const char* kRoots[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (std::size_t i = 0; i < prof->variants.size() && i < 4; ++i) {
        const auto& v = prof->variants[i];
        robovox::ui::TelemetryDisplay::CandidateCard card;
        card.label = v.label;
        if (v.voiceEngine == robovox::VoiceEngineId::SamplingGlitch) card.engineName = "GLITCH SHRED";
        else if (v.voiceEngine == robovox::VoiceEngineId::MetallicDroid) card.engineName = "METAL DROID";
        else if (v.voiceEngine == robovox::VoiceEngineId::EuroVocalistDirect) card.engineName = "EURO DIRECT";
        else if (v.voiceEngine == robovox::VoiceEngineId::KeroTune97) card.engineName = "KEROTUNE 97";
        else card.engineName = robovox::UserPresetManager::carrierModelToString(v.engine).toUpperCase();
        card.scaleName = juce::String(kRoots[robovox::ScaleQuantizer::normalizePc(v.rootPc)]) + " " +
                         robovox::UserPresetManager::scaleIdToString(v.scale).toUpperCase();
        card.rationale = v.rationaleSummary;
        card.selected = static_cast<int>(i) == activeVar;
        s.candidates.push_back(std::move(card));
    }
}

int RobovoxAudioProcessorEditor::activeTouchKnob() const {
    if (previewKnob_ >= 0) return previewKnob_;
    if (dragKnob_ >= 0) return dragKnob_;
    if (releasedKnob_ >= 0 && nowMs() - releaseMs_ < static_cast<double>(kTouchHoldMs)) return releasedKnob_;
    return -1;
}

int RobovoxAudioProcessorEditor::heldNoteCount() const {
    int held = 0;
    for (int word = 0; word < 4; ++word) held += juce::countNumberOfBits(processor_.engine().getActiveNotesWord(word));
    return held;
}

juce::String RobovoxAudioProcessorEditor::cliffWarning(int knobIndex) const {
    const auto& apvts = processor_.state();
    if (juce::roundToInt(apvts.getRawParameterValue(robovox::param::kCarrier)->load()) != 0) return {};
    const bool retro = apvts.getRawParameterValue(robovox::param::kCharacter)->load() >= 0.5f;
    if (knobIndex == kVoiceSizeKnob && !retro) {
        // Digital Love is live only while STEP RATE and CHORUS also sit in its window.
        const bool othersOn = robovox::RobovoxEngine::computeDigitalLove(knobPlain(2), 1.0f, knobPlain(kChorusKnob)) > 0.0f;
        if (othersOn && knobPlain(kVoiceSizeKnob) < 0.8f) return "-> DIGI LOVE FADING";
    }
    if (knobIndex == kChorusKnob && retro) {
        const float chorus = knobPlain(kChorusKnob);
        if (chorus > 0.01f && chorus < 0.15f) return "-> CHIP MODE OFF";
    }
    return {};
}

void RobovoxAudioProcessorEditor::fillExplain(robovox::ui::TelemetryDisplay::State& s, int knobIndex) {
    auto& knob = knobs_[static_cast<std::size_t>(knobIndex)];
    const float plain = knobPlain(knobIndex);
    const float factory = knobValueFromParams(processor_.activePresetParams(), knobIndex);
    s.explainKnob = knobIndex;
    s.explainPlain = plain;
    s.explainNorm = static_cast<float>(knob.valueToProportionOfLength(plain));
    s.explainGhostNorm = static_cast<float>(knob.valueToProportionOfLength(factory));
    s.explainValue = knob.getTextFromValue(plain);
    s.explainFactory = knob.getTextFromValue(factory);
    s.cliffBadge = cliffWarning(knobIndex);
    if (s.cliffBadge.isEmpty() && processor_.voiceEngine() == robovox::VoiceEngineId::KeroTune97) {
        if (knobIndex == 0) s.cliffBadge = "KERO: RETUNE SPEED";
        else if (knobIndex == 1) s.cliffBadge = "KERO: SPLICE BITE";
        else if (knobIndex == 2) s.cliffBadge = "KERO: TRACKING SLOP";
        else if (knobIndex == 4) s.cliffBadge = "KERO: CONS PROTECT";
    }
}

void RobovoxAudioProcessorEditor::updateOverlay(robovox::ui::TelemetryDisplay::State& s, bool audioActive) {
    using Overlay = robovox::ui::TelemetryDisplay::Overlay;
    s.explainKnob = -1;
    s.cliffBadge = {};
    activityHold_ = audioActive ? 20 : std::max(0, activityHold_ - 1);
    const int touch = activeTouchKnob();
    if (touch >= 0) {
        s.overlay = Overlay::Explain;
        fillExplain(s, touch);
        return;
    }
    if (voiceCalWizardOpen_) {
        s.overlay = Overlay::VoiceCalWizard;
        return;
    }
    if (manual_ && heldNoteCount() == 0 && activityHold_ > 0 && !processor_.isAuditioningPreset()) {
        // Rescue guide only: never auto-mutates Mode.
        s.overlay = Overlay::MidiWait;
        s.caption = "MIDI KEY WAIT";
        s.readout = "PLAY NOTE";
        s.leftTag = "NO KEYS";
        s.rightTag = "MIDI";
        s.carrier = "PLAY MIDI KEYS";
        return;
    }
    if (candidateTreeOpen_ && processor_.activeUserProfile() != nullptr) {
        s.overlay = Overlay::CandidateTree;
        fillCandidates(s);
        return;
    }
    s.overlay = nowMs() < presetCardUntilMs_ ? Overlay::PresetCard : Overlay::None;
}

// ---- Layout and faceplate -----------------------------------------------------------------------------------

void RobovoxAudioProcessorEditor::resized() {
    autoButton_.setBounds(46, 88, 132, 26);
    manualButton_.setBounds(46, 116, 132, 26);
    characterSwitch_.setBounds(46, 158, 132, 26);
    carrierSelector_.setBounds(46, 200, 132, 32);
    presetSelector_.setBounds(338, 25, 224, 34);
    previewButton_.setBounds(440, 7, 60, 15);
    soundsButton_.setBounds(502, 7, 60, 15);
    abButton_.setBounds(568, 46, 36, 16);
    skinButton_.setBounds(608, 46, 44, 16);
    display_.setBounds(192, 84, 524, 148);
    for (std::size_t i = 0; i < knobs_.size(); ++i) {
        const float x = kKnobLeft + kKnobWidth * static_cast<float>(i);
        knobs_[i].setBounds(juce::Rectangle<float>(x, static_cast<float>(kKnobTop), kKnobWidth, 124.0f).toNearestInt());
    }
    keyScaleButton_.setBounds(434, 402, 104, 15);
    refButton_.setBounds(542, 402, 52, 15);
    learnButton_.setBounds(598, 402, 116, 15);
    profilerDrawer_.setBounds(0, kHeight, kWidth, kExpandedHeight - kHeight);
    presetBrowserDrawer_.setBounds(0, kHeight, kWidth, kBrowserExpandedHeight - kHeight);
    renderBackground();
}

void RobovoxAudioProcessorEditor::renderBackground() {
    constexpr float kScale = 2.0f;
    background_ = juce::Image(juce::Image::ARGB, juce::roundToInt(static_cast<float>(getWidth()) * kScale),
                              juce::roundToInt(static_cast<float>(getHeight()) * kScale), true);
    juce::Graphics g(background_);
    g.addTransform(juce::AffineTransform::scale(kScale));
    paintFaceplate(g);
}

void RobovoxAudioProcessorEditor::paint(juce::Graphics& g) {
    if (background_.isNull()) renderBackground();
    g.drawImage(background_, getLocalBounds().toFloat());
    const auto& pal = lnf_.palette();
    robovox::ui::drawLed(g, {706.0f, 54.0f}, 4.0f, pal.powerLed, 1.0f);
}

void RobovoxAudioProcessorEditor::paintFaceplate(juce::Graphics& g) const {
    namespace ui = robovox::ui;
    using juce::Justification;
    using juce::Rectangle;
    const auto& pal = lnf_.palette();
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());

    // Rack ears with screws and mounting slots (upper 420px geometry kept invariant when expanded).
    for (const float x : {0.0f, w - kEar}) {
        const Rectangle<float> ear(x, 0.0f, kEar, h);
        if (pal.carbonWeave) {
            ui::drawForgedCarbon(g, ear, pal.ear, x > 0.0f ? 11 : 7);
        } else {
            ui::drawBrushedMetal(g, ear, pal.ear, x > 0.0f ? 11 : 7, pal.grain);
        }
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRect(x > 0.0f ? ear.getX() : ear.getRight() - 1.0f, 0.0f, 1.0f, h);
        g.setColour(pal.bevelLight);
        g.fillRect(x > 0.0f ? ear.getX() + 1.0f : ear.getRight() - 2.0f, 0.0f, 1.0f, h);
        const float baseH = static_cast<float>(kHeight);
        for (const float y : {baseH * 0.5f - 60.0f, baseH * 0.5f + 46.0f}) {
            g.setColour(juce::Colours::black.withAlpha(0.7f));
            g.fillRoundedRectangle(x + 9.0f, y, 12.0f, 14.0f, 6.0f);
        }
        ui::drawScrew(g, pal, {x + kEar * 0.5f, 34.0f}, 7.0f, 0.6f);
        ui::drawScrew(g, pal, {x + kEar * 0.5f, baseH - 34.0f}, 7.0f, 2.1f);
        if (h > baseH + 10.0f) {
            ui::drawScrew(g, pal, {x + kEar * 0.5f, h - 26.0f}, 6.0f, 1.4f);
        }
    }

    const Rectangle<float> face(kEar, 0.0f, w - 2.0f * kEar, h);
    if (pal.carbonWeave) {
        ui::drawForgedCarbon(g, face, pal.plate, 64);
    } else {
        ui::drawBrushedMetal(g, face, pal.plate, 64, pal.grain);
    }
    g.setColour(pal.bevelLight);
    g.fillRect(face.withHeight(1.0f));
    g.setColour(pal.bevelDark);
    g.fillRect(face.withTop(h - 1.0f));

    // Header.
    ui::drawEngravedText(g, pal, "ROBOVOX-64", {50.0f, 10.0f, 285.0f, 40.0f}, ui::labelFont(38.0f, 0.05f), Justification::centredLeft);
    ui::drawEngravedText(g, pal, "VOICE-INPUT ROBOT VOCODER", {52.0f, 48.0f, 285.0f, 14.0f}, ui::labelFont(11.5f, 0.34f),
                         Justification::centredLeft, pal.inkSoft);
    ui::drawEngravedText(g, pal, "PRESET", {340.0f, 11.0f, 92.0f, 12.0f}, ui::labelFont(9.5f, 0.28f),
                         Justification::centredLeft, pal.inkSoft);
    ui::drawEngravedText(g, pal, "JARVIS LAB", {566.0f, 14.0f, 148.0f, 16.0f}, ui::labelFont(13.0f, 0.42f), Justification::centredRight);
    const juce::String modelStr = juce::String("MODEL RV-64 / 16-B  v") + ROBOVOX_VERSION_STRING;
    ui::drawEngravedText(g, pal, modelStr, {510.0f, 31.0f, 204.0f, 12.0f}, ui::labelFont(9.5f, 0.16f),
                         Justification::centredRight, pal.inkSoft);
    ui::drawEngravedText(g, pal, "POWER", {654.0f, 48.0f, 44.0f, 12.0f}, ui::labelFont(8.5f, 0.2f), Justification::centredRight,
                         pal.inkSoft);

    // Signature stripe with machined micro-bevel (solid or 3-stop optical light-pipe).
    const Rectangle<float> stripe(kEar, 68.0f, w - 2.0f * kEar, 5.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRect(stripe.expanded(0.0f, 1.0f));
    if (pal.stripe != pal.stripeRight) {
        juce::ColourGradient pipe(pal.stripe, stripe.getX(), stripe.getCentreY(), pal.stripeRight, stripe.getRight(),
                                  stripe.getCentreY(), false);
        pipe.addColour(0.52, pal.stripeMid);
        g.setGradientFill(pipe);
    } else {
        g.setGradientFill(juce::ColourGradient(pal.stripe.brighter(0.2f), 0.0f, stripe.getY(), pal.stripe.darker(0.5f),
                                               0.0f, stripe.getBottom(), false));
    }
    g.fillRect(stripe);
    g.setColour(pal.bevelLight);
    g.fillRect(stripe.getX(), stripe.getBottom() + 1.0f, stripe.getWidth(), 0.7f);

    ui::drawEngravedText(g, pal, "MODE", {48.0f, 76.0f, 132.0f, 11.0f}, ui::labelFont(10.5f, 0.3f), Justification::centredLeft);
    ui::drawEngravedText(g, pal, "CHARACTER", {48.0f, 146.0f, 132.0f, 11.0f}, ui::labelFont(10.5f, 0.3f), Justification::centredLeft);
    ui::drawEngravedText(g, pal, "CARRIER", {48.0f, 188.0f, 132.0f, 11.0f}, ui::labelFont(10.5f, 0.3f), Justification::centredLeft);

    paintKnobLegends(g);
    ui::drawEngravedText(g, pal, juce::String("SKIN ") + juce::String(lnf_.skin()) + "  " + pal.name, {48.0f, 404.0f, 380.0f, 11.0f},
                         ui::labelFont(8.0f, 0.24f), Justification::centredLeft, pal.inkDim);
    if (h > static_cast<float>(kHeight) + 10.0f) {
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRect(kEar, static_cast<float>(kHeight) - 1.0f, w - 2.0f * kEar, 1.5f);
        g.setColour(pal.bevelLight);
        g.fillRect(kEar, static_cast<float>(kHeight) + 0.5f, w - 2.0f * kEar, 0.8f);
    }
}

void RobovoxAudioProcessorEditor::paintKnobLegends(juce::Graphics& g) const {
    namespace ui = robovox::ui;
    using juce::Justification;
    const auto& pal = lnf_.palette();
    struct Group {
        const char* name;
        int first, last, idx;
    };
    for (const Group& grp : {Group{"ROBOT VOCODER", 0, 3, 0}, Group{"TEXTURE", 4, 6, 1}, Group{"OUTPUT", 7, 8, 2}}) {
        const float x0 = kKnobLeft + kKnobWidth * static_cast<float>(grp.first) + 8.0f;
        const float x1 = kKnobLeft + kKnobWidth * static_cast<float>(grp.last + 1) - 8.0f;
        const auto font = ui::labelFont(10.0f, 0.3f);
        const float textW = juce::GlyphArrangement::getStringWidth(font, grp.name) + 16.0f;
        const float cx = 0.5f * (x0 + x1);
        const auto bracketCol = pal.useGroupAccents ? pal.groupAccents[static_cast<std::size_t>(grp.idx)].withAlpha(0.75f)
                                                    : pal.ink.withAlpha(0.7f);
        g.setColour(bracketCol);
        g.fillRect(x0, 251.0f, cx - textW * 0.5f - x0, 1.2f);
        g.fillRect(cx + textW * 0.5f, 251.0f, x1 - cx - textW * 0.5f, 1.2f);
        g.fillRect(x0, 251.0f, 1.2f, 6.0f);
        g.fillRect(x1 - 1.2f, 251.0f, 1.2f, 6.0f);
        ui::drawEngravedText(g, pal, grp.name, {cx - textW * 0.5f, 245.0f, textW, 13.0f}, font, Justification::centred);
    }

    for (std::size_t i = 0; i < kKnobSpecs.size(); ++i) {
        const float x = kKnobLeft + kKnobWidth * static_cast<float>(i);
        ui::drawEngravedText(g, pal, kKnobSpecs[i].label, {x, 262.0f, kKnobWidth, 14.0f}, ui::labelFont(11.0f, 0.08f),
                             Justification::centred);
        if (pal.showPolarityFootnotes) {
            const auto footFont = ui::labelFont(7.2f, 0.06f);
            ui::drawEngravedText(g, pal, kKnobSpecs[i].lowFoot, {x + 4.0f, 372.0f, 32.0f, 10.0f}, footFont,
                                 Justification::centredLeft, pal.inkSoft);
            ui::drawEngravedText(g, pal, kKnobSpecs[i].highFoot, {x + kKnobWidth - 36.0f, 372.0f, 32.0f, 10.0f}, footFont,
                                 Justification::centredRight, pal.inkSoft);
        }
    }
}

// ---- Telemetry ----------------------------------------------------------------------------------------------

void RobovoxAudioProcessorEditor::updateLevels(robovox::ui::TelemetryDisplay::State& s) {
    const auto& engine = processor_.engine();
    for (int k = 0; k < robovox::ui::TelemetryDisplay::kBands; ++k) {
        const auto ku = static_cast<std::size_t>(k);
        const float env = engine.getBandEnvelope(k);
        const float db = 20.0f * std::log10(std::max(env, 1.0e-6f));
        const float level = juce::jlimit(0.0f, 1.0f, (db + 54.0f) / 48.0f);
        s.levels[ku] = std::max(level, s.levels[ku] * 0.72f);
        if (s.levels[ku] >= s.peaks[ku]) {
            s.peaks[ku] = s.levels[ku];
            peakHold_[ku] = 20;
        } else if (peakHold_[ku] > 0) {
            --peakHold_[ku];
        } else {
            s.peaks[ku] = std::max(s.levels[ku], s.peaks[ku] - 0.05f);
        }
    }
}

void RobovoxAudioProcessorEditor::updateReadout(robovox::ui::TelemetryDisplay::State& s) {
    const auto& engine = processor_.engine();

    // 1. Resolve PitchBend / ModWheel midTag
    const float pb = engine.getPitchBendSemitones();
    const float mod = engine.getModWheel();
    if (std::abs(pb) > 0.05f) {
        const juce::String sign = pb > 0.005f ? "+" : "";
        s.midTag = "PB " + sign + juce::String(pb, 1) + "ST";
    } else if (mod > 0.05f) {
        s.midTag = "VIB " + juce::String(juce::roundToInt(mod * 100.0f)) + "%";
    } else {
        s.midTag = {};
    }

    // 2. Resolve Physical Engine & Signal Path Badges (BEFORE manual_ early return!)
    const auto targets = engine.computeEngineTargets();
    const bool korgActive = (engine.getCarrierModel() == robovox::CarrierModel::KorgFormant) ||
                            (engine.getKorgMorph() > 0.5f) || (targets.korg > 0.5f);
    const bool talkerActive = (engine.getCarrierModel() == robovox::CarrierModel::DigitechTalker) ||
                              (engine.getTalkerMorph() > 0.5f) || (targets.talker > 0.5f);
    const bool vocalistActive = (engine.getCarrierModel() == robovox::CarrierModel::EuroVocalist) ||
                                (engine.getVocalistMorph() > 0.5f) || (targets.vocalist > 0.5f);
    const float chipM = engine.getChipMorph();
    const float dlM = engine.getDigitalLoveMorph();
    const float dfM = engine.getDanceFloorMorph();
    const float fmM = engine.getDx100FmMorph();

    const auto voiceEng = engine.voiceEngine();
    const auto dualCfg = processor_.dualEngineConfig();
    if (dualCfg.enabled && dualCfg.blend > 0.01f) {
        s.engineBadge = "[DUAL HYBRID]";
        s.pathBadge = "CARRIER + PSOLA";
        s.engineColour = robovox::ui::colours::talkerGreen;
    } else if (voiceEng == robovox::VoiceEngineId::SamplingGlitch) {
        s.engineBadge = "[SAMPLING GLITCH]";
        s.pathBadge = "MICRO-LOOP + EUCLID";
        s.engineColour = robovox::ui::colours::cyan;
    } else if (voiceEng == robovox::VoiceEngineId::MetallicDroid) {
        s.engineBadge = "[METALLIC DROID]";
        s.pathBadge = "RING + COMB + RADIO";
        s.engineColour = robovox::ui::colours::amber;
    } else if (voiceEng == robovox::VoiceEngineId::EuroVocalistDirect) {
        s.engineBadge = "[EURO DIRECT]";
        s.pathBadge = "DIRECT TD-PSOLA";
        s.engineColour = robovox::ui::colours::eiffelBlue;
    } else if (voiceEng == robovox::VoiceEngineId::KeroTune97) {
        s.engineBadge = "[KEROTUNE 97]";
        s.pathBadge = "RAW AC + 0MS SNAP";
        s.engineColour = robovox::ui::colours::ruby;
    } else if (vocalistActive) {
        s.engineBadge = "[EURO VOCALIST]";
        s.pathBadge = "TD-PSOLA + MIDI";
        s.engineColour = robovox::ui::colours::eiffelBlue;
    } else if (talkerActive) {
        s.engineBadge = "[LPC-24 NUVO]";
        s.pathBadge = "PCM3001E + BYPASS";
        s.engineColour = robovox::ui::colours::talkerGreen;
    } else if (korgActive) {
        s.engineBadge = "[KORG RES]";
        s.pathBadge = "KLM-62 + QS-1";
        s.engineColour = robovox::ui::colours::ymoGold;
    } else if (fmM > 0.5f) {
        s.engineBadge = "[DX100 4-OP]";
        s.pathBadge = "TUBE 1.6M + VCA";
        s.engineColour = robovox::ui::colours::cyan;
    } else if (dfM > 0.5f) {
        s.engineBadge = "[MINIMOOG TB]";
        s.pathBadge = "TUBE 1.6M + VCA";
        s.engineColour = robovox::ui::colours::amber;
    } else if (chipM > 0.5f) {
        s.engineBadge = "[TMS/SC-01]";
        s.pathBadge = "S&H + 12B DAC";
        s.engineColour = robovox::ui::colours::ruby;
    } else if (dlM > 0.5f) {
        s.engineBadge = "[F-TOUCH 3xO]";
        s.pathBadge = "TAPE + BBD";
        s.engineColour = robovox::ui::colours::turquoise;
    } else if (s.retro) {
        s.engineBadge = "[3xOSC VINT]";
        s.pathBadge = "STEREO BBD";
        s.engineColour = robovox::ui::colours::amber;
    } else {
        s.engineBadge = "[3xOSC SAW]";
        s.pathBadge = "STEREO BBD";
        s.engineColour = robovox::ui::colours::turquoise;
    }

    if (manual_) {
        juce::StringArray notes = collectHeldNoteNames(engine);
        const int held = notes.size();
        while (notes.size() > 3) notes.remove(3);
        s.readout = held > 0 ? notes.joinIntoString(" ") : juce::String("---");
        s.caption = "MIDI NOTES";
        s.leftTag = held > 1 ? "POLY 8V" : "NOTE";
        s.rightTag = "MIDI";
        s.carrier = held > 0 ? "HELD " + juce::String(held) + (held > 3 ? "  (+" + juce::String(held - 3) + ")" : "")
                             : juce::String("PLAY MIDI NOTES");
        return;
    }

    voicedHold_ = s.voiced ? 8 : std::max(0, voicedHold_ - 1);
    s.caption = "INPUT PITCH";
    s.leftTag = "NOTE";
    s.rightTag = "HZ";
    const int carrierNote = juce::roundToInt(engine.getCarrierPitchNote());
    s.carrier = "CARRIER " + robovox::ui::noteNameForDisplay(carrierNote);
    const float hz = engine.getDetectedPitchHz();
    if (voicedHold_ == 0 || hz <= 0.0f) {
        s.readout = "---";
        return;
    }
    const int note = juce::roundToInt(69.0f + 12.0f * std::log2(hz / 440.0f));
    const juce::String name = robovox::ui::noteNameForDisplay(note);
    const juce::String freq(juce::roundToInt(hz));
    const int pad = std::max(1, robovox::ui::TelemetryDisplay::kCells - robovox::ui::displayCellCount(name) - freq.length());
    s.readout = name + juce::String::repeatedString(" ", pad) + freq;
}

void RobovoxAudioProcessorEditor::updateEngines(robovox::ui::TelemetryDisplay::State& s) {
    const auto& eng = processor_.engine();
    const auto targets = eng.computeEngineTargets();
    const float chipM = eng.getChipMorph();
    const float dfM = eng.getDanceFloorMorph();
    const float fmM = eng.getDx100FmMorph();
    const float korgM = (eng.getCarrierModel() == robovox::CarrierModel::KorgFormant)
                            ? 1.0f
                            : std::clamp(std::max(eng.getKorgMorph(), targets.korg), 0.0f, 1.0f);
    const float talkerM = (eng.getCarrierModel() == robovox::CarrierModel::DigitechTalker)
                              ? 1.0f
                              : std::clamp(std::max(eng.getTalkerMorph(), targets.talker), 0.0f, 1.0f);
    const float vocalistM = (eng.getCarrierModel() == robovox::CarrierModel::EuroVocalist)
                                ? 1.0f
                                : std::clamp(std::max(eng.getVocalistMorph(), targets.vocalist), 0.0f, 1.0f);
    s.chipMorph = chipM;
    s.moogMorph = dfM;
    s.dx100Morph = fmM;
    s.korgMorph = korgM;
    s.talkerMorph = talkerM;
    s.vocalistMorph = vocalistM;
    s.osc3xMorph = std::clamp(1.0f - (chipM + dfM + fmM + korgM + talkerM + vocalistM), 0.0f, 1.0f);
    carrierSelector_.setActiveEngineWeights(s.osc3xMorph, s.chipMorph, s.moogMorph, s.dx100Morph, s.korgMorph, s.talkerMorph, s.vocalistMorph);
}

void RobovoxAudioProcessorEditor::pollTelemetry() {
    auto s = state_;
    s.manual = manual_;
    s.retro = processor_.engine().isRetro();
    s.freeze = processor_.engine().isFormantFrozen();
    updateEngines(s);
    characterSwitch_.setRetro(s.retro);

    const int program = processor_.getCurrentProgram();
    if (program != lastProgram_) handleProgramChange(program);
    presetSelector_.setPresetIndex(program);
    presetSelector_.setModified(processor_.isCurrentPresetModified());
    refreshKnobGuides();  // repaints a knob only when its ghost / cliff guide actually moved
    updateLevels(s);

    const float loudest = *std::max_element(s.levels.begin(), s.levels.end());
    s.voiced = processor_.engine().isVoiced();
    s.unvoiced = !s.voiced && loudest > 0.25f;

    const std::uint32_t midiCount = processor_.midiEventCount();
    if (midiCount != lastMidiCount_) {
        lastMidiCount_ = midiCount;
        midiHold_ = 5;
    }
    s.midi = midiHold_ > 0;
    midiHold_ = std::max(0, midiHold_ - 1);

    updateReadout(s);
    s.presetIndex = program;
    s.totalPresets = processor_.getNumPrograms();
    if (const auto* prof = processor_.activeUserProfile()) {
        const auto& v = prof->variants[static_cast<std::size_t>(
            juce::jlimit(0, static_cast<int>(prof->variants.size()) - 1, processor_.activeUserVariant()))];
        s.presetDisplayName = prof->name;
        s.presetShortName = prof->shortName;
        s.presetNeedsMidi = v.params.mode == robovox::Mode::Manual;
        s.presetIsRetro = v.params.character == robovox::Character::Retro;
        s.presetCarrier = v.params.carrier;
    } else {
        const auto& fp = robovox::kPresets[static_cast<std::size_t>(std::clamp(program, 0, robovox::kNumPresets - 1))];
        s.presetDisplayName = fp.name;
        s.presetShortName = fp.shortName;
        s.presetNeedsMidi = fp.params.mode == robovox::Mode::Manual;
        s.presetIsRetro = fp.params.character == robovox::Character::Retro;
        s.presetCarrier = fp.params.carrier;
    }
    s.tweakCount = tweakCount();
    s.comparingB = comparingB_;
    s.pulse = static_cast<float>(std::fmod(nowMs() * 0.0012, 1.0));
    s.hasTargetBands = processor_.hasTargetBandEnv();
    if (s.hasTargetBands) {
        const auto tgtDb = processor_.targetBandEnv16Db();
        for (int k = 0; k < robovox::ui::TelemetryDisplay::kBands; ++k) {
            const auto ku = static_cast<std::size_t>(k);
            s.targetLevels[ku] = juce::jlimit(0.0f, 1.0f, (tgtDb[ku] + 66.0f) / 54.0f);
        }
    }

    // Sync Direct/Hybrid badge on CarrierSelector.
    const auto dualCfg = processor_.dualEngineConfig();
    const auto ve = processor_.voiceEngine();
    if (dualCfg.enabled && dualCfg.blend > 0.01f) carrierSelector_.setDirectModeBadge(4);
    else if (ve == robovox::VoiceEngineId::EuroVocalistDirect) carrierSelector_.setDirectModeBadge(1);
    else if (ve == robovox::VoiceEngineId::SamplingGlitch) carrierSelector_.setDirectModeBadge(2);
    else if (ve == robovox::VoiceEngineId::MetallicDroid) carrierSelector_.setDirectModeBadge(3);
    else if (ve == robovox::VoiceEngineId::KeroTune97) carrierSelector_.setDirectModeBadge(5);
    else carrierSelector_.setDirectModeBadge(0);

    // Auto-complete 10s live capture or 3s My Voice capture when ring fills.
    if (processor_.isCapturingReference() && processor_.captureProgress01() >= 1.0f) {
        finishActiveCapture();
    }

    // Poll out-of-process Song Profiler IPC state.
    const auto ps = profilerClient_.stateSnapshot();
    if (ps.voiceCalSeq > lastProfilerVoiceCalSeq_) {
        lastProfilerVoiceCalSeq_ = ps.voiceCalSeq;
        voiceCalAnalyzing_ = false;
    }
    if (ps.phase == robovox::ui::ProfilerUiState::Phase::Error) {
        voiceCalAnalyzing_ = false;
    }
    const bool recMyVoice = processor_.isCapturingReference() && captureTarget_ == CaptureTarget::MyVoiceCalibration;
    if (recMyVoice) {
        s.voiceCalStep = 1;
        s.voiceCalProgress = processor_.captureProgress01();
    } else if (voiceCalAnalyzing_) {
        s.voiceCalStep = 2;
        s.voiceCalProgress = 0.65f;
    } else if (ps.hasUserVoiceCal) {
        s.voiceCalStep = 3;
        s.voiceCalProgress = 1.0f;
    } else {
        s.voiceCalStep = 0;
        s.voiceCalProgress = 0.0f;
    }
    s.voiceCalLevel = juce::jlimit(0.0f, 1.0f, loudest);
    s.voiceCalSummary = ps.userVoiceSummary;
    s.voiceCalHasActiveSong = ps.resultProfileFile.existsAsFile();
    if (ps.scanSeq > lastProfilerScanSeq_) {
        lastProfilerScanSeq_ = ps.scanSeq;
        if (ps.sourceAudioFile.existsAsFile()) {
            processor_.loadReferenceSliceRange(ps.sourceAudioFile, ps.sliceStartSec, ps.sliceDurationSec);
        }
    }
    if (ps.previewSeq > lastProfilerPreviewSeq_) {
        lastProfilerPreviewSeq_ = ps.previewSeq;
        if (ps.refStemMode && ps.resultRefStemFile.existsAsFile()) {
            processor_.loadReferenceSliceFile(ps.resultRefStemFile);
        } else if (ps.resultRefMixFile.existsAsFile()) {
            processor_.loadReferenceSliceFile(ps.resultRefMixFile);
        }
    }
    if (ps.completionSeq > lastProfilerCompletionSeq_) {
        lastProfilerCompletionSeq_ = ps.completionSeq;
        if (ps.resultProfileFile.existsAsFile()) {
            handleDroppedProfileFile(ps.resultProfileFile);
        }
        if (ps.refStemMode && ps.resultRefStemFile.existsAsFile()) {
            processor_.loadReferenceSliceFile(ps.resultRefStemFile);
        } else if (ps.resultRefMixFile.existsAsFile()) {
            processor_.loadReferenceSliceFile(ps.resultRefMixFile);
        } else if (ps.resultRefSliceFile.existsAsFile()) {
            processor_.loadReferenceSliceFile(ps.resultRefSliceFile);
        }
    }
    profilerDrawer_.setProfilerState(ps, processor_.isCapturingReference(), processor_.captureProgress01(),
                                     processor_.hasReferenceSlice(), processor_.isAuditioningReference(),
                                     processor_.referencePlayhead01(), processor_.activeUserVariant());

    // Update header & bottom-rail micro-button captions and states.
    const bool audActive = processor_.isAuditioningPreset();
    previewButton_.setToggleState(audActive, juce::dontSendNotification);
    previewButton_.setCaption(audActive ? "STOP" : "PREVIEW");
    soundsButton_.setToggleState(presetBrowserOpen_, juce::dontSendNotification);
    presetBrowserDrawer_.setAuditionUiState(audActive, processor_.isAuditionDryCompare(), autoAudition_, loopAudition_,
                                              processor_.auditionPhrase(), processor_.auditionPlayhead01(),
                                              processor_.hasMyVoiceCalibrationWav());

    const bool refAud = processor_.isAuditioningReference();
    refButton_.setToggleState(refAud, juce::dontSendNotification);
    refButton_.setCaption(refAud ? "REF*" : "REF");
    learnButton_.setToggleState(profilerDrawerOpen_, juce::dontSendNotification);

    const auto sc = processor_.scaleConfigOverride();
    static constexpr std::array<const char*, 12> kRoots{{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}};
    static constexpr std::array<const char*, 8> kShortScales{{
        "AUTO", "CHROM", "MAJ", "MIN", "PENT", "MONO", "HMIN", "CUST"}};
    const int scIdx = std::clamp(static_cast<int>(sc.scale), 0, 7);
    const int pcIdx = robovox::ScaleQuantizer::normalizePc(sc.rootPc);
    keyScaleButton_.setToggleState(sc.scale != robovox::ScaleId::AutoLegacy, juce::dontSendNotification);
    keyScaleButton_.setCaption(sc.scale == robovox::ScaleId::AutoLegacy
                                   ? juce::String("KEY: AUTO")
                                   : juce::String(kRoots[static_cast<std::size_t>(pcIdx)]) + " " +
                                         kShortScales[static_cast<std::size_t>(scIdx)]);

    updateOverlay(s, s.voiced || loudest > 0.2f);
    state_ = s;
    display_.setState(s);
}
