// ROBOVOX-64 CLI — minimal RIFF/WAVE reader (PCM 16/24/32, float 32/64) and 16-bit writer.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace robovox::wav {

struct WavData {
    int sampleRate = 0;
    int channels = 0;
    std::vector<float> samples;  // interleaved
    std::size_t frames() const { return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0; }
};

namespace detail {

inline std::uint32_t u32(const std::uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
inline std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }

inline float decodeSample(const std::uint8_t* p, int format, int bits) {
    if (format == 3 && bits == 32) {
        float f;
        std::memcpy(&f, p, 4);
        return f;
    }
    if (format == 3 && bits == 64) {
        double d;
        std::memcpy(&d, p, 8);
        return static_cast<float>(d);
    }
    if (bits == 16) return static_cast<float>(static_cast<std::int16_t>(u16(p))) / 32768.0f;
    if (bits == 24) {
        const std::uint32_t packed = (static_cast<std::uint32_t>(p[0]) << 8) |
                                     (static_cast<std::uint32_t>(p[1]) << 16) |
                                     (static_cast<std::uint32_t>(p[2]) << 24);
        const std::int32_t v = static_cast<std::int32_t>(packed) >> 8;
        return static_cast<float>(v) / 8388608.0f;
    }
    return static_cast<float>(static_cast<std::int32_t>(u32(p))) / 2147483648.0f;
}

inline void put16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v & 0xFF));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
inline void put32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    put16(b, static_cast<std::uint16_t>(v & 0xFFFF));
    put16(b, static_cast<std::uint16_t>(v >> 16));
}

}  // namespace detail

inline bool read(const std::string& path, WavData& out, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot open " + path;
        return false;
    }
    const std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
        error = "not a RIFF/WAVE file";
        return false;
    }
    int format = 0, bits = 0;
    std::size_t pos = 12;
    while (pos + 8 <= b.size()) {
        const std::uint8_t* chunk = b.data() + pos;
        const std::size_t size = detail::u32(chunk + 4);
        const std::size_t body = pos + 8;
        const std::size_t avail = std::min(size, b.size() - body);
        if (std::memcmp(chunk, "fmt ", 4) == 0 && avail >= 16) {
            format = detail::u16(b.data() + body);
            out.channels = detail::u16(b.data() + body + 2);
            out.sampleRate = static_cast<int>(detail::u32(b.data() + body + 4));
            bits = detail::u16(b.data() + body + 14);
            if (format == 0xFFFE && avail >= 26) format = detail::u16(b.data() + body + 24);
        }
        if (std::memcmp(chunk, "data", 4) == 0) {
            if (format == 0 || out.channels <= 0 || bits <= 0) {
                error = "data chunk before fmt chunk";
                return false;
            }
            const bool supported = (format == 1 && (bits == 16 || bits == 24 || bits == 32)) ||
                                   (format == 3 && (bits == 32 || bits == 64));
            if (!supported) {
                error = "unsupported sample format " + std::to_string(format) + "/" + std::to_string(bits);
                return false;
            }
            const std::size_t bytes = static_cast<std::size_t>(bits / 8);
            const std::size_t count = avail / bytes;
            out.samples.resize(count - count % static_cast<std::size_t>(out.channels));
            for (std::size_t i = 0; i < out.samples.size(); ++i) {
                out.samples[i] = detail::decodeSample(b.data() + body + i * bytes, format, bits);
            }
            return true;
        }
        pos = body + size + (size & 1u);
    }
    error = "no data chunk";
    return false;
}

inline bool write16(const std::string& path, int sampleRate, int channels, const std::vector<float>& interleaved,
                    std::string& error) {
    const auto dataBytes = static_cast<std::uint32_t>(interleaved.size() * 2);
    std::vector<std::uint8_t> b;
    b.reserve(44 + dataBytes);
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    detail::put32(b, 36 + dataBytes);
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    detail::put32(b, 16);
    detail::put16(b, 1);
    detail::put16(b, static_cast<std::uint16_t>(channels));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate * channels * 2));
    detail::put16(b, static_cast<std::uint16_t>(channels * 2));
    detail::put16(b, 16);
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    detail::put32(b, dataBytes);
    for (float s : interleaved) {
        const float c = std::isfinite(s) ? std::clamp(s, -1.0f, 1.0f) : 0.0f;
        const auto v = static_cast<std::int16_t>(std::lround(c * 32767.0f));
        detail::put16(b, static_cast<std::uint16_t>(v));
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot write " + path;
        return false;
    }
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return static_cast<bool>(f);
}

inline bool write24(const std::string& path, int sampleRate, int channels, const std::vector<float>& interleaved,
                    std::string& error) {
    const auto dataBytes = static_cast<std::uint32_t>(interleaved.size() * 3);
    std::vector<std::uint8_t> b;
    b.reserve(44 + dataBytes);
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    detail::put32(b, 36 + dataBytes);
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    detail::put32(b, 16);
    detail::put16(b, 1);
    detail::put16(b, static_cast<std::uint16_t>(channels));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate * channels * 3));
    detail::put16(b, static_cast<std::uint16_t>(channels * 3));
    detail::put16(b, 24);
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    detail::put32(b, dataBytes);
    for (float s : interleaved) {
        const float c = std::isfinite(s) ? std::clamp(s, -1.0f, 1.0f) : 0.0f;
        const auto v = static_cast<std::int32_t>(std::lround(c * 8388607.0f));
        b.push_back(static_cast<std::uint8_t>(v & 0xFF));
        b.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
        b.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFF));
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot write " + path;
        return false;
    }
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return static_cast<bool>(f);
}

inline bool writeFloat32(const std::string& path, int sampleRate, int channels, const std::vector<float>& interleaved,
                         std::string& error) {
    const auto dataBytes = static_cast<std::uint32_t>(interleaved.size() * 4);
    std::vector<std::uint8_t> b;
    b.reserve(44 + dataBytes);
    b.insert(b.end(), {'R', 'I', 'F', 'F'});
    detail::put32(b, 36 + dataBytes);
    b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    detail::put32(b, 16);
    detail::put16(b, 3);  // IEEE float
    detail::put16(b, static_cast<std::uint16_t>(channels));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate));
    detail::put32(b, static_cast<std::uint32_t>(sampleRate * channels * 4));
    detail::put16(b, static_cast<std::uint16_t>(channels * 4));
    detail::put16(b, 32);
    b.insert(b.end(), {'d', 'a', 't', 'a'});
    detail::put32(b, dataBytes);
    for (float s : interleaved) {
        const float c = std::isfinite(s) ? s : 0.0f;
        std::uint8_t raw[4];
        std::memcpy(raw, &c, 4);
        b.insert(b.end(), raw, raw + 4);
    }
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        error = "cannot write " + path;
        return false;
    }
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return static_cast<bool>(f);
}

}  // namespace robovox::wav
