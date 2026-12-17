#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace adaptive_taskbar {

enum class TrayImageClass : uint8_t {
    Unclassified = 0,
    DarkMonochrome = 1,
    LightMonochrome = 2,
    Colorful = 3
};

// Classifies a premultiplied BGRA8 tray icon capture and, if monochrome dark or light,
// writes an inverted premultiplied BGRA8 buffer preserving exact anti-aliased alpha.
inline TrayImageClass ClassifyAndInvertTrayPixels(
    const uint8_t* bgra,
    uint32_t byteLen,
    std::vector<uint8_t>& outInverted) noexcept {
    if (!bgra || byteLen < 4) {
        return TrayImageClass::Unclassified;
    }

    const uint32_t pixelCount = byteLen / 4;
    uint32_t visible = 0;
    uint32_t darkMono = 0;
    uint32_t lightMono = 0;
    uint32_t colorful = 0;

    for (uint32_t i = 0; i < pixelCount; ++i) {
        const uint8_t b = bgra[i * 4 + 0];
        const uint8_t g = bgra[i * 4 + 1];
        const uint8_t r = bgra[i * 4 + 2];
        const uint8_t a = bgra[i * 4 + 3];

        if (a < 24) {
            continue;
        }
        ++visible;

        // Unpremultiply safely (clamp to 255 in case of slight rounding overshoot)
        const int ru = std::min(255, (static_cast<int>(r) * 255) / static_cast<int>(a));
        const int gu = std::min(255, (static_cast<int>(g) * 255) / static_cast<int>(a));
        const int bu = std::min(255, (static_cast<int>(b) * 255) / static_cast<int>(a));

        const int cmax = std::max({ru, gu, bu});
        const int cmin = std::min({ru, gu, bu});
        const int chroma = cmax - cmin;
        const int lum = (ru * 299 + gu * 587 + bu * 114) / 1000;

        if (chroma <= 32) {
            if (lum <= 105) {
                ++darkMono;
            } else if (lum >= 175) {
                ++lightMono;
            }
        } else {
            ++colorful;
        }
    }

    // Too few visible pixels -> likely not laid out or blank capture yet
    if (visible < 8) {
        return TrayImageClass::Unclassified;
    }

    // Never touch colorful icons (e.g., PixPin green P, AdaptiveTaskbar logo, WeChat)
    if (colorful * 100 > visible * 10) {
        return TrayImageClass::Colorful;
    }

    TrayImageClass result = TrayImageClass::Colorful;
    if (darkMono * 100 >= visible * 85) {
        result = TrayImageClass::DarkMonochrome;
    } else if (lightMono * 100 >= visible * 85) {
        result = TrayImageClass::LightMonochrome;
    } else {
        return TrayImageClass::Colorful;
    }

    try {
        outInverted.resize(static_cast<size_t>(pixelCount) * 4);
    } catch (...) {
        return TrayImageClass::Unclassified;
    }

    for (uint32_t i = 0; i < pixelCount; ++i) {
        const uint8_t b = bgra[i * 4 + 0];
        const uint8_t g = bgra[i * 4 + 1];
        const uint8_t r = bgra[i * 4 + 2];
        const uint8_t a = bgra[i * 4 + 3];

        // Premultiplied RGB inversion: c' = A - c preserves exact anti-aliased alpha edges
        outInverted[i * 4 + 0] = (a >= b) ? static_cast<uint8_t>(a - b) : 0;
        outInverted[i * 4 + 1] = (a >= g) ? static_cast<uint8_t>(a - g) : 0;
        outInverted[i * 4 + 2] = (a >= r) ? static_cast<uint8_t>(a - r) : 0;
        outInverted[i * 4 + 3] = a;
    }

    return result;
}

} // namespace adaptive_taskbar
