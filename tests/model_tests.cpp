#include "check.h"
#include "i18n.h"
#include "model.h"
#include "PolicyConfig.h"
#include "theme.h"

#include <algorithm>

int main() {
    using namespace ads;
    const auto navy = RGB(0, 24, 80), yellow = RGB(255, 240, 32);
    CHECK(makePalette(false, navy).accent == navy);
    CHECK(makePalette(true, yellow).accent == yellow);
    for (bool dark : {false, true}) {
        const auto neutral = neutralPalette(dark);
        CHECK(neutral.surface == (dark ? RGB(41, 41, 41) : RGB(248, 248, 248)));
        CHECK(neutral.hover == (dark ? RGB(56, 56, 56) : RGB(236, 236, 236)));
        for (auto color : {neutral.text, neutral.muted, neutral.border, neutral.ring})
            CHECK(GetRValue(color) == GetGValue(color) && GetRValue(color) == GetBValue(color));
        const auto blue = makePalette(dark, RGB(0, 120, 212));
        const auto red = makePalette(dark, RGB(230, 0, 20));
        for (const auto& c : {blue, red}) {
            CHECK(c.surface == neutral.surface && c.hover == neutral.hover);
            CHECK(c.border == neutral.border && c.ring == neutral.ring);
            CHECK(c.text == neutral.text && c.muted == neutral.muted);
        }
        CHECK(GetBValue(blue.accent) > GetRValue(blue.accent));
        CHECK(GetRValue(red.accent) > GetBValue(red.accent));
        const auto contrast = makePalette(dark, dark ? RGB(0, 0, 0) : RGB(255, 255, 255));
        // At 4.5:1 the limiting gray levels are 161 on #383838 and 107 on #ececec.
        CHECK(dark ? GetRValue(contrast.accent) >= 161 : GetRValue(contrast.accent) <= 107);
        CHECK(contrast.hover == neutral.hover && contrast.accent != contrast.onAccent);
    }

    std::vector<ERole> calls;
    auto record = [&](ERole role) { calls.push_back(role); return S_OK; };
    CHECK(policy::setRoles(Role::Default, record) == S_OK);
    CHECK(calls == std::vector<ERole>({eConsole, eMultimedia}));
    calls.clear();
    CHECK(policy::setRoles(Role::Communications, record) == S_OK);
    CHECK(calls == std::vector<ERole>({eCommunications}));
    calls.clear();
    CHECK(policy::setRoles(Role::Both, record) == S_OK);
    CHECK(calls == std::vector<ERole>({eConsole, eMultimedia, eCommunications}));
    calls.clear();
    CHECK(policy::setRoles(Role::Both, [&](ERole role) {
        calls.push_back(role);
        return role == eMultimedia ? E_ACCESSDENIED : S_OK;
    }) == E_ACCESSDENIED);
    CHECK(calls == std::vector<ERole>({eConsole, eMultimedia}));

    Snapshot data;
    auto& playback = data.playback;
    playback.devices = {{L"b", L"USB & DAC"}, {L"a", L"USB & DAC"}, {L"c", L"TV\tL\nR"}};
    playback.primary = L"a";
    playback.communications = L"b";
    prepareNames(playback);

    CHECK(playback.find(L"a")->name == L"USB & DAC (1)");
    CHECK(playback.find(L"b")->name == L"USB & DAC (2)");
    CHECK(playback.find(L"c")->name == L"TV L R");
    CHECK(!playback.find(L"missing"));
    CHECK(menuLabel(L"A & B && C") == L"A && B &&&& C");
    CHECK(playback.matches(L"a", Role::Default));
    CHECK(!playback.matches(L"b", Role::Default));
    CHECK(playback.matches(L"b", Role::Communications));
    CHECK(!playback.matches(L"b", Role::Both));
    CHECK(!data.recording.matches(L"", Role::Both));
    CHECK(tooltip(data, english) == L"Out: USB & DAC (1)\nOut (call): USB & DAC (2)\nIn: None\nIn (call): None");

    playback.primary = L"b";
    CHECK(playback.matches(L"b", Role::Both));
    for (int size = 0; size < 130; ++size) {
        auto longName = std::wstring(size, L'x') + L"🎧" + std::wstring(200, L'声');
        playback.devices = {{L"b", longName}};
        data.recording = playback;
        for (auto labels : {&english, &chinese, &japanese}) {
            const auto tip = tooltip(data, *labels);
            CHECK(tip.size() <= 127);
            CHECK(std::count(tip.begin(), tip.end(), L'\n') == 3);
            for (const auto& label : labels->tipLabels) CHECK(tip.find(label) != tip.npos);
            for (size_t i = 0; i < tip.size(); ++i) {
                if (IS_HIGH_SURROGATE(tip[i]))
                    CHECK(i + 1 < tip.size() && IS_LOW_SURROGATE(tip[i + 1]));
            }
        }
    }
    return 0;
}
