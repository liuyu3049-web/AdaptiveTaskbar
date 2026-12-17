#include "protocol.h"
#include "ime_icon_matcher.h"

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

    // Verify IME icon matcher (WeType / Sogou / Windows Input Indicator vs colorful non-IME tray apps)
    if (!IsImeClassName(L"SystemTray.LanguageImageIconContent") ||
        !IsImeClassName(L"SystemTray.IMEButton") ||
        IsImeClassName(L"SystemTray.ImageIconContent")) {
        std::fprintf(stderr, "FAIL: IsImeClassName mismatch\n");
        return 4;
    }
    if (!IsImeAutomationName(L"\u5FAE\u4FE1\u8F93\u5165\u6CD5") ||  // 微信输入法
        !IsImeAutomationName(L"WeType") ||
        !IsImeAutomationName(L"\u4E2D") ||                          // 中
        !IsImeAutomationName(L"Windows IME") ||
        IsImeAutomationName(L"\u5FAE\u4FE1") ||                     // 微信 (chat app must NOT match)
        IsImeAutomationName(L"PixPin") ||
        IsImeAutomationName(L"Time and date") ||
        IsImeAutomationName(L"AdaptiveTaskbar")) {
        std::fprintf(stderr, "FAIL: IsImeAutomationName mismatch\n");
        return 5;
    }

    std::printf("PASS: TaskbarTap protocol layout (24 bytes) & IME matcher verified\n");
    return 0;
}
