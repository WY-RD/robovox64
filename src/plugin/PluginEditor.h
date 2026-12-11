// ROBOVOX-64 — editor: two-skin rack faceplate (Kling-Klang Precision Silver / Obsidian Instrument Amber),
// MODE push buttons, LED bargraph, 7-segment readout, 9 cliff-aware knobs, Touch-to-Explain telemetry,
// A/B factory compare, Preset Card and MIDI WAIT rescue guide.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "PresetCatalogMeta.h"
#include "RobovoxLookAndFeel.h"
#include "SongProfilerClient.h"

namespace robovox::ui {

// "C3" style name for a MIDI note (48 = C3).
juce::String noteNameForDisplay(int midiNote);
// Number of 7-segment cells a string occupies ('#' rides on the previous cell).
int displayCellCount(const juce::String& text);
// True when every character of `text` can be drawn by the 7-segment font (space and '#' included).
bool isSevenSegmentRenderable(const juce::String& text);

// Exact rescue guide shown when MANUAL mode hears audio but no MIDI key is held.
juce::String midiWaitGuideText();
// Touch-to-Explain polarity banner for a knob, e.g. "<- DEEP (LARGE)  •  NATURAL  •  MINI (SMALL) ->".
juce::String polarityBanner(int knobIndex);

// Illuminated rack push button with an LED window.
class ModeButton final : public juce::Button {
public:
    explicit ModeButton(const juce::String& name);
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
};

// Compact hardware micro-button for the header ([A/B] compare, [SKIN] cycle).
class MicroButton final : public juce::Button {
public:
    explicit MicroButton(const juce::String& name);
    void setCaption(const juce::String& caption);
    void paintButton(juce::Graphics& g, bool highlighted, bool down) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void()> onRightClick;

private:
    juce::String caption_;
};

// 2-position rocker switch for CHARACTER selection: MODERN vs RETRO.
class CharacterSwitch final : public juce::Component {
public:
    CharacterSwitch();
    void setRetro(bool isRetro);
    bool isRetro() const noexcept { return retro_; }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void(bool)> onCharacterChanged;

private:
    bool retro_ = false;
};

// Hardware rack carrier physical model selector with recessed LED readout, 7-engine micro-pills, and < / > buttons.
class CarrierSelector final : public juce::Component {
public:
    CarrierSelector();
    void setCarrierModel(int modelIndex);  // 0: AUTO, 1: 3xOSC, 2: CHIP LSI, 3: MOOG TB, 4: DX100 FM, 5: KORG RES, 6: TALKER, 7: VOCALIST
    int carrierModel() const noexcept { return modelIndex_; }
    void setActiveEngineWeights(float osc3x, float chip, float moog, float dx100, float korg = 0.0f, float talker = 0.0f, float vocalist = 0.0f);
    void setDirectModeBadge(int directMode);  // 0: LegacyCarrier, 1: EuroDirect, 2: SamplingGlitch, 3: MetallicDroid, 4: DualHybrid, 5: KeroTune97
    void stepPrevious();
    void stepNext();
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void(int)> onCarrierChanged;
    std::function<void(int)> onDirectEngineSelected;

private:
    void selectModel(int index);
    int modelIndex_ = 0;
    int directMode_ = 0;
    std::array<float, 7> weights_{{1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
};

// Hardware rack preset selector with recessed readout, < / > step buttons, AUTO (mic) / MANUAL (keys) glyph
// and a popup grouped under VOICE ONLY (AUTO) / NEEDS MIDI (MANUAL).
class PresetSelector final : public juce::Component {
public:
    struct UserItem {
        juce::String name;
        bool needsMidi = false;
    };

    PresetSelector();
    void setUserItems(std::vector<UserItem> items);
    int totalPresets() const noexcept { return robovox::kNumPresets + static_cast<int>(userItems_.size()); }
    void setPresetIndex(int index);
    int presetIndex() const noexcept { return index_; }
    void setModified(bool modified);
    bool isModified() const noexcept { return modified_; }
    void selectPreset(int index);
    void stepPrevious();
    void stepNext();
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    // Popup menu as shown to the user (exposed so tests can verify grouping and program IDs).
    juce::PopupMenu buildMenu() const;

    std::function<void(int)> onPresetSelected;
    std::function<void()> onCenterClicked;
    std::function<void()> onImportRequested;
    std::function<void()> onSaveRequested;
    std::function<void()> onCandidateTreeRequested;
    std::function<void()> onLearnSongRequested;

private:
    int index_ = 0;
    bool modified_ = false;
    std::vector<UserItem> userItems_;
};

// Rotary knob with cliff-zone magnetic detents and Alt+Click raw-default reset.
class CliffKnob final : public juce::Slider {
public:
    CliffKnob() = default;
    // Values the drag gently snaps to when it comes within `width` of them (empty = no detent).
    void setDetents(std::vector<double> values, double width);
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    double snapValue(double attemptedValue, DragMode dragMode) override;

    std::function<void()> onAltReset;

private:
    std::vector<double> detents_;
    double detentWidth_ = 0.0;
    bool altGesture_ = false;
};

// Recessed display: 16-band LED bargraph, 7-segment readout, status LEDs and transient overlays.
class TelemetryDisplay final : public juce::Component {
public:
    static constexpr int kBands = 16;
    static constexpr int kCells = 9;

    // Priority: Explain > VoiceCalWizard > MidiWait > CandidateTree > PresetCard > None (16-band matrix).
    enum class Overlay { None, Explain, VoiceCalWizard, MidiWait, CandidateTree, PresetCard };

    struct CandidateCard {
        juce::String label;
        juce::String engineName;
        juce::String scaleName;
        juce::String rationale;
        bool selected = false;
    };

    struct State {
        std::array<float, kBands> levels{};
        std::array<float, kBands> peaks{};
        juce::String caption{"INPUT PITCH"};
        juce::String readout{"---"};
        juce::String leftTag{"NOTE"};
        juce::String midTag{};                       // "PB +2.0ST" or "VIB 5.8HZ"
        juce::String rightTag{"HZ"};
        juce::String carrier{"CARRIER C3"};
        juce::String engineBadge{"[3xOSC SAW]"};     // Active physical model badge
        juce::String pathBadge{"STEREO BBD"};        // Active acoustic tube / signal path badge
        juce::Colour engineColour{colours::turquoise};
        bool voiced = false;
        bool unvoiced = false;
        bool midi = false;
        bool retro = false;
        bool manual = false;
        bool freeze = false;                         // MIDI CC#64 Formant Freeze state
        float osc3xMorph = 1.0f;                     // Engine 4 active weight [0..1]
        float chipMorph = 0.0f;                      // Engine 3 active weight [0..1]
        float moogMorph = 0.0f;                      // Engine 1 active weight [0..1]
        float dx100Morph = 0.0f;                     // Engine 2 active weight [0..1]
        float korgMorph = 0.0f;                      // Engine 5 (KORG PS-3100 KLM-62) active weight [0..1]
        float talkerMorph = 0.0f;                    // Engine 6 (DigiTech Talker LPC-24) active weight [0..1]
        float vocalistMorph = 0.0f;                  // Engine 7 (EuroVocalist TD-PSOLA) active weight [0..1]
        bool hasTargetBands = false;                 // v3.0: Reference song 16-band Target Ghost overlay
        std::array<float, kBands> targetLevels{};    // Target Ghost normalized [0..1] per band

        // UX overlays.
        Overlay overlay = Overlay::None;
        int explainKnob = -1;                        // knob under Touch-to-Explain
        float explainNorm = 0.0f;                    // knob position [0..1]
        float explainPlain = 0.0f;                   // knob value in parameter units
        float explainGhostNorm = -1.0f;              // factory position [0..1] (-1 = none)
        juce::String explainValue{};                 // "+2.8 st"
        juce::String explainFactory{};               // factory value text of the active preset
        juce::String cliffBadge{};                   // "-> DIGI LOVE FADING" / "-> CHIP MODE OFF"
        int presetIndex = 0;
        int tweakCount = 0;                          // ΔN differing parameters vs active preset
        bool comparingB = false;                     // A/B: showing factory values
        float pulse = 0.0f;                          // animation phase [0..1)
        juce::String presetDisplayName{};            // factory or user preset name
        juce::String presetShortName{};
        bool presetNeedsMidi = false;
        bool presetIsRetro = false;
        robovox::CarrierModel presetCarrier = robovox::CarrierModel::Auto;
        int totalPresets = robovox::kNumPresets;
        juce::String candidateProfileName{};
        std::vector<CandidateCard> candidates{};

        // v3.2: Guided 3s My Voice Calibration Wizard state.
        int voiceCalStep = 0;           // 0=Ready, 1=Rec3s, 2=Analyzing, 3=Calibrated
        float voiceCalProgress = 0.0f;  // [0..1]
        float voiceCalLevel = 0.0f;     // [0..1] live input level
        juce::String voiceCalSummary{};
        bool voiceCalHasActiveSong = false;
    };

    void setState(const State& s);
    const State& state() const noexcept { return state_; }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;

    std::function<void(int)> onCandidateSelected;
    std::function<void()> onCandidateDismissed;
    std::function<void(int)> onVoiceCalAction;  // 1=Start/Stop 3s Rec, 2=Load WAV, 3=Adapt Song, 4=Clear, 5=Close

private:
    void paintBargraph(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintReadout(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintStatus(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintExplain(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintVoiceCalWizard(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintMidiWait(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintCandidateTree(juce::Graphics& g, juce::Rectangle<float> area) const;
    void paintPresetCard(juce::Graphics& g, juce::Rectangle<float> area) const;

    State state_;
};

// Collapsible bottom rack drawer (760x160) for Any-Song Reference Profiling & Waveform Slice Selection.
class SongProfilerDrawer final : public juce::Component {
public:
    enum class DragMode { None, ResizeLeft, ResizeRight, MoveSlice, PanView };

    SongProfilerDrawer();
    void setProfilerState(const ProfilerUiState& st, bool capturingRef, float captureProg, bool hasRefSlice,
                          bool refAuditioning, float refPlayhead01 = 0.0f, int activeVariant = 0);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    void setZoomFactor(int zoomFactor);
    int zoomFactor() const noexcept { return zoomFactor_; }
    DragMode activeDragMode() const noexcept { return dragMode_; }
    juce::Rectangle<float> hotspotPillRect(int index) const noexcept;
    juce::Rectangle<float> zoomPillRect(int zoomIndex) const noexcept;
    juce::Rectangle<float> selectionRect() const noexcept;
    juce::Rectangle<float> myVoicePillRect() const noexcept;
    juce::Rectangle<float> backendBadgeRect() const noexcept;

    std::function<void(bool loadMyVoice3s)> onLoadSongRequested;
    std::function<void()> onVoiceWizardRequested;
    std::function<void()> onCaptureToggleRequested;
    std::function<void(const juce::String& budget, bool deepMl, bool evolveSelected, const juce::String& nudge)>
        onGenerateRequested;
    std::function<void()> onRefToggleRequested;
    std::function<void()> onRefStemModeToggled;
    std::function<void(double startSec, double durationSec)> onSliceChanged;
    std::function<void(double startSec, double durationSec)> onSliceCommit;
    std::function<void(int variantIndex, bool evolveThisStrand)> onStrandClicked;

private:
    juce::Rectangle<float> waveformRect() const noexcept;
    juce::Rectangle<float> waveformSignalRect() const noexcept;
    double viewStartSec() const noexcept;
    double viewSpanSec() const noexcept;
    float timeToX(double sec) const noexcept;
    double xToTime(float x) const noexcept;
    void clampViewStart() noexcept;
    void openLoadMenu();
    void openCaptureMenu();
    void openGenerateMenu();

    MicroButton loadButton_{"LOAD SONG"};
    MicroButton captureButton_{"CAPTURE 10S"};
    MicroButton generateButton_{"GENERATE 4"};
    MicroButton playRefButton_{"PLAY [MIX]"};
    ProfilerUiState state_;
    bool capturing_ = false;
    float captureProg_ = 0.0f;
    bool hasRefSlice_ = false;
    bool refAuditioning_ = false;
    float refPlayhead01_ = 0.0f;
    int activeVariant_ = 0;
    int zoomFactor_ = 1;  // 1, 4, or 16
    double viewStartSec_ = 0.0;
    DragMode dragMode_ = DragMode::None;
    double dragAnchorSec_ = 0.0;
    double dragStartSlice_ = 0.0;
    double dragEndSlice_ = 2.5;
    float dragAnchorX_ = 0.0f;
    double dragAnchorViewStart_ = 0.0;
};

// Collapsible bottom rack drawer (760x220) for 18+ Sound Preset Browser, Live Audition Transport & Timbre Inspector.
class PresetBrowserDrawer final : public juce::Component {
public:
    struct Item {
        int programIndex = 0;
        juce::String stableId;
        juce::String displayName;
        PresetMeta meta;
        juce::Colour ledColour{colours::cyan};
        bool favorite = false;
    };

    PresetBrowserDrawer();
    void setCatalogItems(std::vector<Item> items, int activeProgramIndex);
    void setAuditionUiState(bool auditioning, bool dryCompare, bool autoAudition, bool loopAudition,
                            RobovoxAudioProcessor::AuditionPhrase phrase, float playhead01, bool hasMyVoice);
    void setCategory(SoundCategory cat);
    SoundCategory category() const noexcept { return category_; }
    void setInputFilter(int filter);  // 0=ALL, 1=VOICE, 2=MIDI
    int inputFilter() const noexcept { return inputFilter_; }
    void setSearchText(const juce::String& text);
    const std::vector<int>& filteredIndices() const noexcept { return filtered_; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    std::function<void(int programIndex)> onPresetClicked;
    std::function<void(const juce::String& stableId)> onFavoriteToggled;
    std::function<void()> onPlayStopToggled;
    std::function<void()> onDryWetToggled;
    std::function<void()> onAutoAuditionToggled;
    std::function<void()> onLoopAuditionToggled;
    std::function<void(RobovoxAudioProcessor::AuditionPhrase)> onPhraseSelected;

    juce::Rectangle<float> categoryPillRect(int index) const noexcept;
    juce::Rectangle<float> inputFilterPillRect() const noexcept;
    juce::Rectangle<float> cardRect(int visibleSlot) const noexcept;
    juce::Rectangle<float> cardStarRect(int visibleSlot) const noexcept;
    juce::Rectangle<float> transportPlayRect() const noexcept;
    juce::Rectangle<float> transportDryRect() const noexcept;
    juce::Rectangle<float> transportAutoRect() const noexcept;
    juce::Rectangle<float> transportLoopRect() const noexcept;
    juce::Rectangle<float> phrasePillRect(int index) const noexcept;

private:
    void rebuildFiltered();
    void clampScroll() noexcept;

    std::vector<Item> items_;
    std::vector<int> filtered_;
    int activeProgram_ = 0;
    SoundCategory category_ = SoundCategory::All;
    int inputFilter_ = 0;  // 0=ALL, 1=VOICE, 2=MIDI
    int scrollRow_ = 0;
    bool auditioning_ = false;
    bool dryCompare_ = false;
    bool autoAudition_ = true;
    bool loopAudition_ = false;
    RobovoxAudioProcessor::AuditionPhrase phrase_ = RobovoxAudioProcessor::AuditionPhrase::EnglishTalk;
    float playhead01_ = 0.0f;
    bool hasMyVoice_ = false;
    juce::TextEditor searchBox_;
};

}  // namespace robovox::ui

class RobovoxAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          public juce::FileDragAndDropTarget,
                                          private juce::Timer {
public:
    static constexpr int kWidth = 760;
    static constexpr int kHeight = 420;
    static constexpr int kExpandedHeight = 580;
    static constexpr int kBrowserExpandedHeight = 640;
    static constexpr int kKnobs = 9;
    static constexpr int kTouchHoldMs = 900;
    static constexpr int kPresetCardMs = 2000;

    explicit RobovoxAudioProcessorEditor(RobovoxAudioProcessor& processor);
    ~RobovoxAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    // Reads engine telemetry and refreshes the display; driven by the 30 Hz timer.
    void pollTelemetry();
    robovox::ui::CarrierSelector& carrierSelector() noexcept { return carrierSelector_; }
    const robovox::ui::CarrierSelector& carrierSelector() const noexcept { return carrierSelector_; }
    robovox::ui::PresetSelector& presetSelector() noexcept { return presetSelector_; }
    const robovox::ui::PresetSelector& presetSelector() const noexcept { return presetSelector_; }
    robovox::ui::TelemetryDisplay& display() noexcept { return display_; }
    const robovox::ui::TelemetryDisplay& display() const noexcept { return display_; }
    robovox::ui::CliffKnob& knob(int index) noexcept { return knobs_[static_cast<std::size_t>(index)]; }
    juce::Button& abButton() noexcept { return abButton_; }
    juce::Button& skinButton() noexcept { return skinButton_; }
    juce::Button& previewButton() noexcept { return previewButton_; }
    juce::Button& soundsButton() noexcept { return soundsButton_; }
    static juce::String knobLabel(int index);

    // Skins: 0 = Kling-Klang Precision Silver, 1 = Obsidian Instrument Amber (persisted in a PropertiesFile only).
    void setSkin(int skin);
    void cycleSkin();
    int skin() const noexcept { return lnf_.skin(); }
    // Redirects skin persistence (tests / headless snapshots must not touch the user's settings file).
    static void setSettingsFileOverride(const juce::File& file);
    static juce::File settingsFile();

    // A/B: toggles between the tweaked knob state (A) and the active preset's factory knob values (B).
    void toggleAB();
    bool isComparingB() const noexcept { return comparingB_; }
    // ΔN: number of parameters that differ from the active preset (matches isCurrentPresetModified()).
    int tweakCount() const;

    // Touch-to-Explain preview (-1 disables); dragging a knob does the same live.
    void setTouchExplainPreview(int knobIndex);
    void triggerPresetCardPreview();
    void dismissPresetCard();
    enum class CaptureTarget { SongReference, MyVoiceCalibration };

    void showCandidateTree(bool show);
    bool isCandidateTreeActive() const noexcept {
        return state_.overlay == robovox::ui::TelemetryDisplay::Overlay::CandidateTree;
    }
    void openVoiceCalWizard(bool open = true);
    bool isVoiceCalWizardActive() const noexcept {
        return state_.overlay == robovox::ui::TelemetryDisplay::Overlay::VoiceCalWizard;
    }
    CaptureTarget captureTarget() const noexcept { return captureTarget_; }
    void startMyVoiceCapture();
    bool handleDroppedProfileFile(const juce::File& file);
    bool handleDroppedAudioFile(const juce::File& file);
    void setProfilerDrawerOpen(bool open);
    bool isProfilerDrawerOpen() const noexcept { return profilerDrawerOpen_; }
    void setPresetBrowserOpen(bool open);
    bool isPresetBrowserOpen() const noexcept { return presetBrowserOpen_; }
    void toggleFavoritePreset(const juce::String& stableId);
    bool isFavoritePreset(const juce::String& stableId) const;
    robovox::ui::PresetBrowserDrawer& presetBrowserDrawer() noexcept { return presetBrowserDrawer_; }
    robovox::ui::SongProfilerDrawer& profilerDrawer() noexcept { return profilerDrawer_; }
    robovox::ui::SongProfilerClient& profilerClient() noexcept { return profilerClient_; }
    bool isMidiWaitActive() const noexcept { return state_.overlay == robovox::ui::TelemetryDisplay::Overlay::MidiWait; }

    // juce::FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override { pollTelemetry(); }
    void syncPresetSelectorItems();
    void fillCandidates(robovox::ui::TelemetryDisplay::State& s) const;
    void renderBackground();
    void paintFaceplate(juce::Graphics& g) const;
    void paintKnobLegends(juce::Graphics& g) const;
    void setMode(int index);
    void setCharacter(int index);
    void setKnobPlain(int index, float plainValue);
    float knobPlain(int index) const;
    void configureKnob(int index);
    void refreshKnobGuides();
    void handleProgramChange(int program);
    void updateLevels(robovox::ui::TelemetryDisplay::State& s);
    void updateReadout(robovox::ui::TelemetryDisplay::State& s);
    void updateEngines(robovox::ui::TelemetryDisplay::State& s);
    void updateOverlay(robovox::ui::TelemetryDisplay::State& s, bool audioActive);
    void fillExplain(robovox::ui::TelemetryDisplay::State& s, int knobIndex);
    juce::String cliffWarning(int knobIndex) const;
    int heldNoteCount() const;
    int activeTouchKnob() const;

    RobovoxAudioProcessor& processor_;
    robovox::ui::RobovoxLookAndFeel lnf_;
    std::unique_ptr<juce::PropertiesFile> settings_;

    robovox::ui::ModeButton autoButton_{"AUTO"}, manualButton_{"MANUAL"};
    robovox::ui::MicroButton abButton_{"A/B"}, skinButton_{"SKIN"};
    robovox::ui::MicroButton previewButton_{"PREVIEW"}, soundsButton_{"SOUNDS"};
    robovox::ui::MicroButton keyScaleButton_{"KEY: AUTO"}, refButton_{"REF"}, learnButton_{"SONG LEARN"};
    robovox::ui::CharacterSwitch characterSwitch_;
    robovox::ui::CarrierSelector carrierSelector_;
    robovox::ui::PresetSelector presetSelector_;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment_;
    std::unique_ptr<juce::ParameterAttachment> characterAttachment_;
    std::unique_ptr<juce::ParameterAttachment> carrierAttachment_;
    std::array<robovox::ui::CliffKnob, kKnobs> knobs_;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, kKnobs> knobAttachments_;
    robovox::ui::TelemetryDisplay display_;
    robovox::ui::SongProfilerDrawer profilerDrawer_;
    robovox::ui::PresetBrowserDrawer presetBrowserDrawer_;
    robovox::ui::SongProfilerClient profilerClient_;

    juce::Image background_;
    robovox::ui::TelemetryDisplay::State state_;
    std::array<int, robovox::ui::TelemetryDisplay::kBands> peakHold_{};
    std::uint32_t lastMidiCount_ = 0;
    int midiHold_ = 0, voicedHold_ = 0, activityHold_ = 0;
    bool manual_ = false;

    // UX state.
    bool comparingB_ = false;
    std::array<float, kKnobs> snapshotA_{};
    int lastProgram_ = -1;
    int dragKnob_ = -1;
    int releasedKnob_ = -1;
    double releaseMs_ = 0.0;
    int previewKnob_ = -1;
    double presetCardUntilMs_ = 0.0;
    bool candidateTreeOpen_ = false;
    bool voiceCalWizardOpen_ = false;
    bool voiceCalAnalyzing_ = false;
    CaptureTarget captureTarget_ = CaptureTarget::SongReference;
    bool profilerDrawerOpen_ = false;
    bool presetBrowserOpen_ = false;
    bool autoAudition_ = true;
    bool loopAudition_ = false;
    juce::StringArray favoriteIds_;
    void loadFavoritesFromSettings();
    void saveFavoritesToSettings();
    void syncPresetBrowserItems();
    int lastProfilerScanSeq_ = 0;
    int lastProfilerPreviewSeq_ = 0;
    int lastProfilerCompletionSeq_ = 0;
    int lastProfilerVoiceCalSeq_ = 0;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    void openKeyScaleMenu();
    void openSongFileChooser();
    void openVoiceFileChooser();
    void toggleCaptureReference(float maxSeconds = 10.0f, CaptureTarget target = CaptureTarget::SongReference);
    void finishActiveCapture();
    void cueCurrentSliceForAudition(bool autoPlay = false);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RobovoxAudioProcessorEditor)
};
