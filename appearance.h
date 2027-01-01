// SPDX-License-Identifier: MIT OR Apache-2.0
// Preset COLORREF values from WinRust v0.9.1 common/src/style/palette.rs (WinRust-MIT.txt).
#pragma once
struct Preset
{
    const wchar_t *name;
    C values[7];
};
constexpr Preset presets[] = {
    {L"normal",
     {RGB(22, 22, 24), RGB(46, 46, 50), RGB(36, 36, 40), RGB(44, 44, 49), RGB(10, 132, 255), RGB(245, 245, 247),
      RGB(142, 142, 147)}},
    {L"terminal",
     {RGB(8, 11, 9), RGB(30, 48, 35), RGB(16, 28, 20), RGB(22, 38, 27), RGB(74, 222, 128), RGB(204, 232, 212),
      RGB(98, 132, 108)}},
    {L"dock",
     {RGB(17, 18, 25), RGB(40, 42, 56), RGB(29, 31, 42), RGB(37, 40, 54), RGB(124, 134, 255), RGB(240, 241, 246),
      RGB(138, 142, 160)}},
    {L"tiling",
     {RGB(16, 17, 20), RGB(38, 40, 46), RGB(27, 29, 34), RGB(35, 37, 43), RGB(245, 182, 82), RGB(224, 226, 231),
      RGB(120, 125, 138)}},
    {L"road",
     {RGB(247, 245, 240), RGB(226, 220, 207), RGB(238, 233, 222), RGB(232, 225, 210), RGB(176, 134, 52),
      RGB(28, 26, 22), RGB(124, 117, 104)}},
    {L"ruby",
     {RGB(26, 7, 13), RGB(72, 22, 36), RGB(46, 13, 24), RGB(60, 17, 31), RGB(232, 52, 84), RGB(252, 238, 241),
      RGB(178, 126, 139)}},
    {L"win98",
     {RGB(192, 192, 192), RGB(128, 128, 128), RGB(212, 208, 200), RGB(160, 160, 160), RGB(0, 0, 128), RGB(0, 0, 0),
      RGB(64, 64, 64)}},
    {L"win7",
     {RGB(38, 62, 92), RGB(92, 122, 158), RGB(58, 90, 128), RGB(78, 115, 158), RGB(112, 200, 255), RGB(255, 255, 255),
      RGB(184, 201, 222)}},
    {L"win7-dark",
     {RGB(18, 20, 26), RGB(46, 51, 63), RGB(33, 37, 47), RGB(45, 51, 65), RGB(88, 156, 255), RGB(243, 245, 249),
      RGB(150, 158, 174)}},
    {L"win11-light",
     {RGB(243, 243, 243), RGB(229, 229, 229), RGB(234, 234, 234), RGB(214, 214, 214), RGB(0, 103, 192), RGB(26, 26, 26),
      RGB(97, 97, 97)}},
    {L"win11-dark",
     {RGB(32, 32, 32), RGB(59, 59, 59), RGB(42, 42, 42), RGB(51, 51, 51), RGB(96, 205, 255), RGB(255, 255, 255),
      RGB(157, 157, 157)}},
    {L"oxid",
     {RGB(30, 30, 32), RGB(62, 62, 66), RGB(50, 50, 54), RGB(64, 64, 68), RGB(10, 132, 255), RGB(242, 242, 247),
      RGB(152, 152, 158)}},
    {L"sakura",
     {RGB(253, 240, 245), RGB(243, 205, 220), RGB(249, 226, 236), RGB(244, 212, 226), RGB(214, 51, 121),
      RGB(58, 24, 40), RGB(142, 92, 112)}},
    {L"lagoon",
     {RGB(6, 30, 34), RGB(24, 74, 80), RGB(12, 48, 54), RGB(18, 62, 69), RGB(45, 212, 191), RGB(226, 250, 247),
      RGB(128, 176, 178)}},
    {L"caelestia",
     {RGB(19, 19, 24), RGB(70, 70, 80), RGB(31, 31, 37), RGB(42, 41, 48), RGB(190, 194, 255), RGB(229, 225, 233),
      RGB(199, 197, 208)}},
};
#ifdef WINRUST_HOST
extern "C" unsigned storage_palette(C *);
#endif
int appearance = 0, language = 0, localeId = 1;
UINT styleChanged = 0;
C selectedPanel, tileText = RGB(255, 255, 255);
const wchar_t *tr(const wchar_t *en, const wchar_t *ru, const wchar_t *es)
{
    return localeId == 2 ? ru : localeId == 3 ? es : en;
}
S setting(const wchar_t *file)
{
    PWSTR dir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramData, KF_FLAG_DONT_VERIFY, nullptr, &dir)))
        return {};
    S p = join(join(dir, L"WinRust"), file);
    CoTaskMemFree(dir);
    ifstream f(p.c_str(), ios::binary);
    char data[64] = {};
    f.read(data, 63);
    S value;
    for (unsigned char c : data)
    {
        if (!c || c == '\r' || c == '\n')
            break;
        if (c > 32 && c < 127)
            value += wchar_t(tolower(c));
    }
    return value;
}
int lightness(C c)
{
    return (299 * GetRValue(c) + 587 * GetGValue(c) + 114 * GetBValue(c)) / 1000;
}
// Windows contrast themes override application preferences for as long as enabled.
void applyAppearance(bool simulateContrast = false)
{
    C pal[7] = {};
    int langId = 1;
#ifdef WINRUST_HOST
    langId = int(storage_palette(pal));
#else
    S style = setting(L"style.txt"), lang = setting(L"lang.txt");
    if (lang.empty())
    {
        auto ui = PRIMARYLANGID(GetUserDefaultUILanguage());
        lang = ui == LANG_RUSSIAN ? L"ru" : ui == LANG_SPANISH ? L"es" : L"en";
    }
    langId = lang == L"ru" ? 2 : lang == L"es" ? 3 : 1;
    const Preset *presetChoice = &presets[0];
    if (style.empty())
    {
        DWORD light = 1, len = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &len);
        style = light ? L"win11-light" : L"win11-dark";
    }
    for (auto &v : presets)
        if (style == v.name)
            presetChoice = &v;
    copy_n(presetChoice->values, 7, pal);
#endif
    localeId = language ? language : langId;
    if (appearance == 1)
        copy_n(presets[10].values, 7, pal);
    if (appearance == 2)
        copy_n(presets[9].values, 7, pal);
    bg = pal[0];
    panel = pal[2];
    hot = pal[3];
    ink = pal[5];
    muted = pal[6];
    mint = accent = pal[4];
    bool dark = lightness(bg) < 128;
    if (abs(lightness(muted) - lightness(panel)) < 84)
        muted = ink;
    if (abs(lightness(mint) - lightness(panel)) < 68)
        mint = accent = dark ? RGB(101, 226, 199) : RGB(0, 99, 111);
    actionText = lightness(mint) > 145 ? RGB(10, 16, 24) : RGB(255, 255, 255);
    selectedPanel = hot;
    faded = RGB(42, 50, 63);
    HIGHCONTRASTW settings{};
    settings.cbSize = sizeof(settings);
    highContrast = simulateContrast || (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings), &settings, 0) &&
                                        (settings.dwFlags & HCF_HIGHCONTRASTON));
    if (highContrast)
    {
        bg = panel = hot = selectedPanel = GetSysColor(COLOR_WINDOW);
        ink = mint = accent = muted = GetSysColor(COLOR_WINDOWTEXT);
        actionText = bg;
        dark = lightness(bg) < 128;
    }
    if (win)
    {
        BOOL flag = dark;
        DwmSetWindowAttribute(win, 20, &flag, sizeof(flag));
    }
}
void preferences(bool save)
{
    if (testingUI)
        return;
    DWORD pair[2] = {DWORD(appearance), DWORD(language)}, len = sizeof(pair);
    if (save)
        RegSetKeyValueW(HKEY_CURRENT_USER, layoutKey, L"Appearance1", REG_BINARY, pair, len);
    else if (!RegGetValueW(HKEY_CURRENT_USER, layoutKey, L"Appearance1", RRF_RT_REG_BINARY, nullptr, pair, &len) &&
             len == sizeof(pair) && pair[0] <= 2 && pair[1] <= 3)
    {
        appearance = int(pair[0]);
        language = int(pair[1]);
    }
}
void addPreferences(HMENU menu)
{
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    auto add = [&](int id, const wchar_t *text, bool on) {
        AppendMenuW(menu, MF_STRING | (on ? MF_CHECKED : 0), id, text);
    };
    add(10, tr(L"Follow WinRust theme", L"Тема WinRust", L"Tema de WinRust"), !appearance);
    add(11, tr(L"Dark", L"Тёмная", L"Oscuro"), appearance == 1);
    add(12, tr(L"Light", L"Светлая", L"Claro"), appearance == 2);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    add(20, tr(L"Automatic language", L"Автоматический язык", L"Idioma automático"), !language);
    add(21, L"English", language == 1);
    add(22, L"Русский", language == 2);
    add(23, L"Español", language == 3);
}
