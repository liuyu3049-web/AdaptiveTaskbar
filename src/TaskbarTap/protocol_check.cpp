#include "protocol.h"
#include "tray_icon_classifier.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

int main() {
    using namespace adaptive_taskbar;

    // Exact byte sequence matching TapProtocolTests.Encode_MatchesExactCPlusPlusByteOffsets
    const uint8_t wire[24] = {
        0x31, 0x50, 0x41, 0x54, // Magic 0x54415031 LE
        0x01,                   // Version = 1
        0x01,                   // CommandType = SetTaskbarStyle
        0x02,                   // Appearance = Solid
        0x01,                   // Theme = Light
        0x01,                   // Flags = HideBorder
        0x00, 0x00, 0x00,       // Reserved
        0xF8, 0xEE, 0xE6, 0xFF, // ColorArgb = 0xFFE6EEF8 LE
        0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01 // TargetHwnd LE
    };

    TapCommandFrame frame{};
    std::memcpy(&frame, wire, sizeof(frame));

    if (!ValidateFrame(frame)) {
        std::fprintf(stderr, "FAIL: ValidateFrame rejected valid frame\n");
        return 1;
    }
    if (frame.command_type != static_cast<uint8_t>(TapCommandType::SetTaskbarStyle) ||
        frame.appearance != static_cast<uint8_t>(TaskbarAppearanceMode::Solid) ||
        frame.theme != static_cast<uint8_t>(TaskbarThemeMode::Light) ||
        (frame.flags & kFlagHideBorder) == 0 ||
        frame.color_argb != 0xFFE6EEF8u ||
        frame.target_hwnd != 0x0102030405060708ull) {
        std::fprintf(stderr, "FAIL: field mismatch\n");
        return 2;
    }

    TapCommandFrame bad = frame;
    bad.magic ^= 0xFFu;
    if (ValidateFrame(bad)) {
        std::fprintf(stderr, "FAIL: bad magic accepted\n");
        return 3;
    }

    // Verify monochrome tray icon classifier & premultiplied BGRA8 inversion
    {
        // 1. Dark monochrome icon (e.g., WeType black "中" with anti-aliased alpha)
        std::vector<uint8_t> darkIcon(16 * 4, 0);
        for (size_t i = 0; i < 12; ++i) {
            darkIcon[i * 4 + 0] = 0;
            darkIcon[i * 4 + 1] = 0;
            darkIcon[i * 4 + 2] = 0;
            darkIcon[i * 4 + 3] = 200;
        }
        std::vector<uint8_t> inv;
        auto cls = ClassifyAndInvertTrayPixels(darkIcon.data(), static_cast<uint32_t>(darkIcon.size()), inv);
        if (cls != TrayImageClass::DarkMonochrome || inv[0] != 200 || inv[1] != 200 || inv[2] != 200 || inv[3] != 200 || inv[15 * 4 + 3] != 0) {
            std::fprintf(stderr, "FAIL: dark monochrome inversion mismatch\n");
            return 4;
        }

        // 2. Light monochrome icon -> inverted to dark
        std::vector<uint8_t> lightIcon(16 * 4, 0);
        for (size_t i = 0; i < 12; ++i) {
            lightIcon[i * 4 + 0] = 240;
            lightIcon[i * 4 + 1] = 240;
            lightIcon[i * 4 + 2] = 240;
            lightIcon[i * 4 + 3] = 240;
        }
        cls = ClassifyAndInvertTrayPixels(lightIcon.data(), static_cast<uint32_t>(lightIcon.size()), inv);
        if (cls != TrayImageClass::LightMonochrome || inv[0] != 0 || inv[1] != 0 || inv[2] != 0 || inv[3] != 240) {
            std::fprintf(stderr, "FAIL: light monochrome inversion mismatch\n");
            return 5;
        }

        // 3. Colorful icon (e.g., green PixPin P) -> Colorful, untouched
        std::vector<uint8_t> greenIcon(16 * 4, 0);
        for (size_t i = 0; i < 12; ++i) {
            greenIcon[i * 4 + 0] = 115;
            greenIcon[i * 4 + 1] = 195;
            greenIcon[i * 4 + 2] = 10;
            greenIcon[i * 4 + 3] = 255;
        }
        cls = ClassifyAndInvertTrayPixels(greenIcon.data(), static_cast<uint32_t>(greenIcon.size()), inv);
        if (cls != TrayImageClass::Colorful) {
            std::fprintf(stderr, "FAIL: colorful icon misclassified\n");
            return 6;
        }

        // 4. Blank icon -> Unclassified
        std::vector<uint8_t> blankIcon(16 * 4, 0);
        cls = ClassifyAndInvertTrayPixels(blankIcon.data(), static_cast<uint32_t>(blankIcon.size()), inv);
        if (cls != TrayImageClass::Unclassified) {
            std::fprintf(stderr, "FAIL: blank icon misclassified\n");
            return 7;
        }
    }

    std::printf("PASS: TaskbarTap protocol layout (24 bytes) & monochrome tray classifier verified\n");
    return 0;
}
