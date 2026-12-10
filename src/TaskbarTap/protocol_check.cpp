#include "protocol.h"

#include <cstdio>
#include <cstring>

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

    std::printf("PASS: TaskbarTap protocol layout verified (24 bytes)\n");
    return 0;
}
