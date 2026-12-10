#pragma once

#include <cstddef>
#include <cstdint>

namespace adaptive_taskbar {

constexpr uint32_t kTapProtocolMagic = 0x54415031u; // "TAP1" little-endian
constexpr uint8_t kTapProtocolVersion = 1;
constexpr uint8_t kFlagHideBorder = 0x01;

enum class TapCommandType : uint8_t {
    SetTaskbarStyle = 1,
    RestoreAll = 2,
    Ping = 3,
};

enum class TaskbarAppearanceMode : uint8_t {
    Default = 0,
    Clear = 1,
    Solid = 2,
    Acrylic = 3,
    Blur = 4,
};

enum class TaskbarThemeMode : uint8_t {
    Default = 0,
    Light = 1,
    Dark = 2,
};

#pragma pack(push, 1)
struct TapCommandFrame {
    uint32_t magic;
    uint8_t version;
    uint8_t command_type;
    uint8_t appearance;
    uint8_t theme;
    uint8_t flags;
    uint8_t reserved[3];
    uint32_t color_argb;
    uint64_t target_hwnd;
};
#pragma pack(pop)

static_assert(sizeof(TapCommandFrame) == 24, "TapCommandFrame must be exactly 24 bytes");
static_assert(offsetof(TapCommandFrame, magic) == 0, "magic offset must be 0");
static_assert(offsetof(TapCommandFrame, version) == 4, "version offset must be 4");
static_assert(offsetof(TapCommandFrame, command_type) == 5, "command_type offset must be 5");
static_assert(offsetof(TapCommandFrame, appearance) == 6, "appearance offset must be 6");
static_assert(offsetof(TapCommandFrame, theme) == 7, "theme offset must be 7");
static_assert(offsetof(TapCommandFrame, flags) == 8, "flags offset must be 8");
static_assert(offsetof(TapCommandFrame, color_argb) == 12, "color_argb offset must be 12");
static_assert(offsetof(TapCommandFrame, target_hwnd) == 16, "target_hwnd offset must be 16");

inline bool ValidateFrame(const TapCommandFrame& frame) noexcept {
    if (frame.magic != kTapProtocolMagic || frame.version != kTapProtocolVersion) {
        return false;
    }
    if (frame.command_type < 1 || frame.command_type > 3) {
        return false;
    }
    if (frame.appearance > 4 || frame.theme > 2) {
        return false;
    }
    return true;
}

} // namespace adaptive_taskbar
