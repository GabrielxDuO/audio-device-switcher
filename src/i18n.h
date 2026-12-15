#pragma once

#include <array>
#include <windows.h>

namespace ads {

struct Strings {
    const wchar_t *title, *playback, *recording, *primary, *communications;
    const wchar_t *hint, *settings, *refresh, *startup, *exit;
    const wchar_t *none, *empty, *loading, *offline, *busy;
    const wchar_t *switchFailed, *startupFailed, *settingsFailed;
    std::array<const wchar_t*, 4> groups;
    std::array<const wchar_t*, 4> tipLabels;
    const wchar_t* font;
};

inline constexpr Strings chinese{
    L"音频设备", L"播放", L"录音", L"默认", L"通信",
    L"按住 Ctrl 同时切换两项", L"声音设置", L"刷新设备列表", L"开机启动", L"退出",
    L"无", L"没有可用设备", L"正在读取设备…", L"音频服务不可用，正在重试…", L"正在切换…",
    L"未能完成切换，请检查设备", L"无法更改开机启动设置", L"无法打开声音设置",
    {L"播放设备", L"播放通信设备", L"录音设备", L"录音通信设备"},
    {L"播放：", L"播放通信：", L"录音：", L"录音通信："}, L"Microsoft YaHei UI"
};

inline constexpr Strings english{
    L"Audio devices", L"Playback", L"Recording", L"Default", L"Comms",
    L"Hold Ctrl to switch both", L"Sound settings", L"Refresh devices",
    L"Start at sign-in", L"Exit", L"None", L"No devices available", L"Loading devices…",
    L"Audio unavailable. Retrying…", L"Switching…", L"Switch failed. Check the device.",
    L"Could not update startup", L"Could not open sound settings",
    {L"Playback", L"Playback (communications)", L"Recording", L"Recording (communications)"},
    {L"Out: ", L"Out (call): ", L"In: ", L"In (call): "}, L"Segoe UI"
};

inline constexpr Strings japanese{
    L"オーディオ デバイス", L"再生", L"録音", L"既定", L"通話",
    L"Ctrl を押しながら両方を切り替え", L"サウンド設定", L"デバイス一覧を更新",
    L"ログオン時に起動", L"終了", L"なし", L"利用可能なデバイスがありません",
    L"読み込み中…", L"オーディオに接続できません。再試行中…", L"切り替え中…",
    L"デバイスを切り替えられません", L"自動起動を変更できません", L"サウンド設定を開けません",
    {L"再生デバイス", L"通話用の再生デバイス", L"録音デバイス", L"通話用の録音デバイス"},
    {L"再生：", L"通話再生：", L"録音：", L"通話録音："}, L"Yu Gothic UI"
};

inline const Strings& strings() {
    static const auto language = PRIMARYLANGID(GetUserDefaultUILanguage());
    switch (language) {
    case LANG_CHINESE: return chinese;
    case LANG_JAPANESE: return japanese;
    default: return english;
    }
}

} // namespace ads
