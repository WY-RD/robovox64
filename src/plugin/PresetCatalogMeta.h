// ROBOVOX-64 — Sound catalog metadata, category taxonomy, and 4-axis timbre metrics for Preset Browser.
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <vector>

#include <juce_core/juce_core.h>

#include "RobovoxPresets.h"
#include "UserPresetManager.h"

namespace robovox::ui {

enum class SoundCategory {
    All = 0,
    Favorites,
    TalkAndFunk,
    Chip80s,
    ChoirAndSyn,
    TuneAndFx,
    UserTwin
};

struct TimbreMetrics {
    float robot01 = 0.0f;      // [0..1] pitch quantization / robotic lock
    float edge01 = 0.0f;       // [0..1] filter Q + bitcrush + consonant bite
    float sizeBipolar = 0.0f;  // [-1..+1] formant shift (-1 = deep chest, +1 = small/nasal)
    float space01 = 0.0f;      // [0..1] stereo chorus / ensemble width
};

struct PresetMeta {
    SoundCategory category = SoundCategory::TalkAndFunk;
    juce::String tagline;
    juce::String lineage;
    juce::String tip;
    juce::String keywords;
    bool needsMidi = false;
    bool isUser = false;
    TimbreMetrics timbre;
};

inline juce::String categoryLabel(SoundCategory cat) {
    switch (cat) {
        case SoundCategory::All:         return "ALL";
        case SoundCategory::Favorites:   return "FAV";
        case SoundCategory::TalkAndFunk: return "TALK & FUNK";
        case SoundCategory::Chip80s:     return "80S CHIP";
        case SoundCategory::ChoirAndSyn: return "CHOIR & SYN";
        case SoundCategory::TuneAndFx:   return "TUNE & FX";
        case SoundCategory::UserTwin:    return "USER TWIN";
    }
    return "ALL";
}

inline TimbreMetrics computeTimbreMetrics(const robovox::RobovoxParams& p) noexcept {
    TimbreMetrics m;
    m.robot01 = std::clamp(p.robot, 0.0f, 1.0f);
    const float res01 = std::clamp((p.resonance - 3.0f) / 15.0f, 0.0f, 1.0f);
    m.edge01 = std::clamp(0.45f * res01 + 0.35f * p.crush + 0.20f * p.consonant, 0.0f, 1.0f);
    m.sizeBipolar = std::clamp(p.formant / 4.0f, -1.0f, 1.0f);
    m.space01 = std::clamp(p.chorus, 0.0f, 1.0f);
    return m;
}

inline PresetMeta factoryPresetMeta(int index) {
    const int clamped = std::clamp(index, 0, robovox::kNumPresets - 1);
    const auto& preset = robovox::kPresets[static_cast<std::size_t>(clamped)];
    PresetMeta m;
    m.needsMidi = preset.params.mode == robovox::Mode::Manual;
    m.isUser = false;
    m.timbre = computeTimbreMetrics(preset.params);

    switch (clamped) {
        case 0:  // 01: STUDIO DEFAULT
            m.category = SoundCategory::TalkAndFunk;
            m.tagline = "Balanced studio 16-band auto vocoder";
            m.lineage = juce::String::fromUTF8("3xOSC Saw \xe2\x80\xa2 Modern Studio");
            m.tip = juce::String::fromUTF8("汎用的な基準サウンド。VOICE SIZE と CHORUS で質感を調整できます。");
            m.keywords = "studio default modern 3xosc auto balanced";
            break;
        case 1:  // 02: ELECTRONIC APEMAN
            m.category = SoundCategory::Chip80s;
            m.tagline = "Deep sub-chest cold quartz speech chip";
            m.lineage = juce::String::fromUTF8("Karl Bartos 1986 \xe2\x80\xa2 Speech LSI");
            m.tip = juce::String::fromUTF8("低めの声でハキハキ話すと、冷たいサブチェスト共鳴が際立ちます。");
            m.keywords = "apeman bartos kraftwerk retro chip sub chest b2 c3";
            break;
        case 2:  // 03: APEMAN OPEN (CLASSIC)
            m.category = SoundCategory::Chip80s;
            m.tagline = "Natural vocal-tract 80s speech synthesizer";
            m.lineage = juce::String::fromUTF8("Votrax / Classic LPC \xe2\x80\xa2 Open");
            m.tip = juce::String::fromUTF8("クセのない自然な80年代ロボットボイス。ナレーションに最適です。");
            m.keywords = "apeman open classic lpc speech chip natural";
            break;
        case 3:  // 04: APEMAN TUBE (CLEAN CHIP)
            m.category = SoundCategory::Chip80s;
            m.tagline = "Clean plastic-resonator Speak & Spell tone";
            m.lineage = juce::String::fromUTF8("Speak & Spell / MacinTalk \xe2\x80\xa2 Clean");
            m.tip = juce::String::fromUTF8("鼻にかかった小型プラスチック筐体風のクリーンなチップサウンドです。");
            m.keywords = "apeman tube clean chip speak spell macintalk nasal";
            break;
        case 4:  // 05: APEMAN GRIT (CHIP)
            m.category = SoundCategory::Chip80s;
            m.tagline = "Driven 10-bit vintage speech LSI crunch";
            m.lineage = juce::String::fromUTF8("Vintage 10-bit DAC \xe2\x80\xa2 Bone-Dry");
            m.tip = juce::String::fromUTF8("CRUSH で10bit DAC特有のザラつきとエッジ感をさらに強められます。");
            m.keywords = "apeman grit chip 10bit dac vintage dry crush";
            break;
        case 5:  // 06: APEMAN AMBIENT (3xOSC)
            m.category = SoundCategory::Chip80s;
            m.tagline = "Studio U87 sibilance + short stereo BBD";
            m.lineage = juce::String::fromUTF8("3xOSC Sub-Saw \xe2\x80\xa2 Short BBD");
            m.tip = juce::String::fromUTF8("ドライなチップ感にスタジオ空気感と短いステレオ広がりを加えます。");
            m.keywords = "apeman ambient 3xosc bbd stereo u87 sibilance";
            break;
        case 6:  // 07: APEMAN VOCODER (MIDI)
            m.category = SoundCategory::ChoirAndSyn;
            m.tagline = "Polyphonic MIDI chord vocoder with 3xOSC";
            m.lineage = juce::String::fromUTF8("3xOSC Poly \xe2\x80\xa2 MIDI Keys");
            m.tip = juce::String::fromUTF8("MIDI鍵盤で和音を弾きながら話すと、重厚なボコーダー和音になります。");
            m.keywords = "apeman vocoder midi polyphonic chord 3xosc manual";
            break;
        case 7:  // 08: ELECTRIC CAFE 1986
            m.category = SoundCategory::Chip80s;
            m.tagline = "Crisp 12-bit Fairlight-era electro staccato";
            m.lineage = juce::String::fromUTF8("Kraftwerk 1986 \xe2\x80\xa2 Dimension-D");
            m.tip = juce::String::fromUTF8("T/K/Pなどの破裂音を強調すると86年エレクトロ特有のキレが出ます。");
            m.keywords = "electric cafe 1986 kraftwerk musique non stop electro 12bit";
            break;
        case 8:  // 09: VOTRAX SC-01 RAW
            m.category = SoundCategory::Chip80s;
            m.tagline = "100% monotone 70 bps hardware speech IC";
            m.lineage = juce::String::fromUTF8("Votrax SC-01 \xe2\x80\xa2 Switched-Cap");
            m.tip = juce::String::fromUTF8("完全モノトーン発音。抑揚を付けずに平坦に話すとハード実機らしさが出ます。");
            m.keywords = "votrax sc01 raw monotone hardware speech chip";
            break;
        case 9:  // 10: KLING KLANG STRINGS
            m.category = SoundCategory::ChoirAndSyn;
            m.tagline = "Lush polyphonic singing choir & BBD strings";
            m.lineage = juce::String::fromUTF8("Roland VP-330 \xe2\x80\xa2 MN3004 Ensemble");
            m.tip = juce::String::fromUTF8("MIDI鍵盤で長い白玉和音を押さえながら歌うと美しいクワイアになります。");
            m.keywords = "kling klang strings vp330 choir ensemble midi singing";
            break;
        case 10:  // 11: DIGITAL LOVE
            m.category = SoundCategory::TuneAndFx;
            m.tagline = "Glossy French-Touch diatonic singing vocoder";
            m.lineage = juce::String::fromUTF8("Daft Punk 2001 \xe2\x80\xa2 A-Major Discovery");
            m.tip = juce::String::fromUTF8("メロディを歌うとAメジャー音階へ滑らかに補正され、煌びやかに響きます。");
            m.keywords = "digital love daft punk discovery french touch singing major";
            break;
        case 11:  // 12: DANCE FLOOR
            m.category = SoundCategory::TalkAndFunk;
            m.tagline = "Punchy Minimoog + 1.6m vinyl tube talkbox";
            m.lineage = juce::String::fromUTF8("Zapp & Roger 1982 \xe2\x80\xa2 Minimoog + EV");
            m.tip = juce::String::fromUTF8("母音をはっきり発音すると、トークボックス特有の唸るようなリードになります。");
            m.keywords = "dance floor zapp roger troutman talkbox minimoog funk";
            break;
        case 12:  // 13: COMPUTER LOVE FM
            m.category = SoundCategory::TalkAndFunk;
            m.tagline = "Glassy 4-op FM carrier through talkbox tube";
            m.lineage = juce::String::fromUTF8("Yamaha DX100 \xe2\x80\xa2 4-Op FM Talkbox");
            m.tip = juce::String::fromUTF8("倍音の鋭いFMキャリアにより、抜けの良いモダン・トークボックスが得られます。");
            m.keywords = "computer love fm dx100 yamaha talkbox glassy";
            break;
        case 13:  // 14: RYDEEN JOA
            m.category = SoundCategory::ChoirAndSyn;
            m.tagline = "1979 vactrol formant cry + QS-1 stereo swirl";
            m.lineage = juce::String::fromUTF8("YMO 1979 \xe2\x80\xa2 KORG PS-3100 KLM-62");
            m.tip = juce::String::fromUTF8("「ジョア！」のような短い母音変化でKLM-62特有のフォルマントが動きます。");
            m.keywords = "rydeen joa ymo hosono korg ps3100 klm62 formant";
            break;
        case 14:  // 15: HARDER BETTER TALKER
            m.category = SoundCategory::TalkAndFunk;
            m.tagline = "24-order LPC NuVo robotic step articulation";
            m.lineage = juce::String::fromUTF8("DigiTech Talker \xe2\x80\xa2 ADSP-2186 LPC");
            m.tip = juce::String::fromUTF8("リズミカルに言葉を刻むと、F#m音階でキレのあるトーカーボイスになります。");
            m.keywords = "harder better faster stronger hbfs digitech talker lpc24";
            break;
        case 15:  // 16: BLUE DA BA DEE
            m.category = SoundCategory::TuneAndFx;
            m.tagline = "Instant staircase Eurodance hard-tune & nasal lift";
            m.lineage = juce::String::fromUTF8("Eiffel 65 1998 \xe2\x80\xa2 IVL TD-PSOLA");
            m.tip = juce::String::fromUTF8("音程を大きく上下させて歌うと、90sユーロダンスの階段ピッチ補正が掛かります。");
            m.keywords = "blue da ba dee eiffel 65 eurodance hardtune psola";
            break;
        default:
            break;
    }
    return m;
}

inline PresetMeta userPresetMeta(const robovox::UserPresetProfile& profile) {
    PresetMeta m;
    m.category = SoundCategory::UserTwin;
    m.isUser = true;
    const auto& v = profile.variants.empty() ? robovox::UserPresetVariant{} : profile.activeVariant();
    m.needsMidi = v.params.mode == robovox::Mode::Manual;
    m.timbre = computeTimbreMetrics(v.params);

    const auto engName = robovox::UserPresetManager::voiceEngineToString(v.voiceEngine, v.engine);
    if (v.voiceEngine == robovox::VoiceEngineId::SamplingGlitch) {
        m.tagline = v.rationaleSummary.isNotEmpty()
                        ? v.rationaleSummary
                        : juce::String("Micro-loop stutter & Euclidean gate shredder");
        m.lineage = "SamplingGlitch Engine";
        m.tip = juce::String::fromUTF8("子音の多いフレーズでリズミカルなマイクロループ・グリッチが発動します。");
    } else if (v.voiceEngine == robovox::VoiceEngineId::MetallicDroid) {
        m.tagline = v.rationaleSummary.isNotEmpty()
                        ? v.rationaleSummary
                        : juce::String("Ring-mod + comb resonator metallic droid");
        m.lineage = "MetallicDroid Engine";
        m.tip = juce::String::fromUTF8("RESONANCE と VOICE SIZE で金属的なコム共鳴とラジオ帯域を調整できます。");
    } else if (v.voiceEngine == robovox::VoiceEngineId::KeroTune97) {
        m.category = SoundCategory::TuneAndFx;
        m.tagline = v.rationaleSummary.isNotEmpty()
                        ? v.rationaleSummary
                        : juce::String("1997 raw auto-tune zero-hysteresis kero voice");
        m.lineage = juce::String::fromUTF8("Antares 1997 \xe2\x80\xa2 KeroTune97");
        m.tip = juce::String::fromUTF8("ROBOT=Retune速度 / STEP RATE=Tracking雑さ / EDGE=裏返り質感 / KEYボタンで音階ロック。");
    } else {
        m.tagline = v.rationaleSummary.isNotEmpty()
                        ? v.rationaleSummary
                        : juce::String("Song-matched .rvxprofile voice twin");
        m.lineage = (profile.sourceTitle.isNotEmpty() ? profile.sourceTitle + juce::String::fromUTF8(" \xe2\x80\xa2 ") : juce::String()) + engName;
        m.tip = juce::String::fromUTF8("MY VOICE 3S キャリブレーションで自分の声質に合わせて微調整できます。");
    }

    m.keywords = (profile.id + " " + profile.name + " " + profile.shortName + " " + profile.sourceTitle + " " +
                  engName + " " + v.rationaleSummary + " user twin")
                     .toLowerCase();
    return m;
}

inline bool metaMatchesFilter(const PresetMeta& meta, SoundCategory cat, int inputFilter,
                              bool isFavorite, const juce::String& searchText,
                              const juce::String& displayName) {
    if (cat == SoundCategory::Favorites && !isFavorite) return false;
    if (cat != SoundCategory::All && cat != SoundCategory::Favorites && meta.category != cat) return false;
    if (inputFilter == 1 && meta.needsMidi) return false;   // 1 = VOICE ONLY
    if (inputFilter == 2 && !meta.needsMidi) return false;  // 2 = MIDI
    const auto q = searchText.trim().toLowerCase();
    if (q.isEmpty()) return true;
    const auto hay = (displayName + " " + meta.tagline + " " + meta.lineage + " " + meta.keywords).toLowerCase();
    return hay.contains(q);
}

}  // namespace robovox::ui
