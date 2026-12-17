#pragma once

#include <cwctype>
#include <string>

namespace adaptive_taskbar {

inline std::wstring ToLowerCopy(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size());
    for (wchar_t ch : s) {
        out.push_back(static_cast<wchar_t>(std::towlower(ch)));
    }
    return out;
}

inline bool IsImeClassName(const std::wstring& cls) noexcept {
    if (cls.empty()) return false;
    return cls.find(L"LanguageImageIconContent") != std::wstring::npos ||
           cls.find(L"LanguageTextIconContent") != std::wstring::npos ||
           cls.find(L"IMEButton") != std::wstring::npos ||
           cls.find(L"InputIndicatorButton") != std::wstring::npos ||
           cls.find(L"ImeSystemTray") != std::wstring::npos;
}

inline bool IsImeAutomationName(const std::wstring& rawName) {
    if (rawName.empty()) return false;

    // Trim leading/trailing whitespace
    size_t start = 0;
    while (start < rawName.size() && std::iswspace(rawName[start])) ++start;
    size_t end = rawName.size();
    while (end > start && std::iswspace(rawName[end - 1])) --end;
    if (start >= end) return false;

    std::wstring trimmed = rawName.substr(start, end - start);

    // Exact single-character IME status labels ("中" / "英")
    if (trimmed == L"\u4E2D" || trimmed == L"\u82F1") {
        return true;
    }

    // Chinese IME / input indicator keywords (never matches plain "微信" chat app)
    static constexpr const wchar_t* kZhKeywords[] = {
        L"\u8F93\u5165\u6CD5",     // 输入法
        L"\u8F93\u5165\u6307\u793A", // 输入指示
        L"\u5FAE\u4FE1\u8F93\u5165", // 微信输入
        L"\u641C\u72D7",           // 搜狗
        L"\u767E\u5EA6\u8F93\u5165", // 百度输入
        L"\u8BAF\u98DE",           // 讯飞
        L"\u62FC\u97F3",           // 拼音
        L"\u4E94\u7B14",           // 五笔
        L"\u4E2D/\u82F1",          // 中/英
        L"\u4E2D\u82F1\u6587",     // 中英文
        L"\u4E2D\u6587",           // 中文
        L"\u82F1\u6587",           // 英文
        L"\u952E\u76D8",           // 键盘
        L"\u8BED\u8A00\u680F",     // 语言栏
        L"\u6258\u76D8\u8F93\u5165" // 托盘输入
    };
    for (const wchar_t* kw : kZhKeywords) {
        if (trimmed.find(kw) != std::wstring::npos) return true;
    }

    std::wstring lower = ToLowerCopy(trimmed);
    static constexpr const wchar_t* kEnKeywords[] = {
        L"wetype",
        L"input method",
        L"input indicator",
        L"pinyin",
        L"sogou",
        L"keyboard layout",
        L"ime"
    };
    for (const wchar_t* kw : kEnKeywords) {
        if (lower.find(kw) != std::wstring::npos) {
            // Avoid false-positive "ime" inside unrelated English words like "time" / "timer" / "prime"
            if (std::wstring(kw) == L"ime") {
                size_t pos = lower.find(L"ime");
                while (pos != std::wstring::npos) {
                    bool leftOk = (pos == 0) || !std::iswalpha(lower[pos - 1]);
                    bool rightOk = (pos + 3 >= lower.size()) || !std::iswalpha(lower[pos + 3]);
                    if (leftOk && rightOk) return true;
                    pos = lower.find(L"ime", pos + 1);
                }
                continue;
            }
            return true;
        }
    }

    return false;
}

} // namespace adaptive_taskbar
