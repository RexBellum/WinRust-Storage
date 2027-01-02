// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include <Xinput.h>
#include <cmath>
#include <tuple>
#pragma comment(lib, "xinput.lib")

// Hit rectangles are rebuilt on each paint. A list row and its map tile share
// a node ID, so preserve the pane as well as the action and ID across redraws.
enum class Pane
{
    Header,
    List,
    Map,
    Types,
    None
};
Pane paneOf(const Hit &h)
{
    if (h.action == PickType)
        return Pane::Types;
    if (h.action == Select)
        return Pane::List;
    if (h.action == Enter)
    {
        POINT center{(h.r.left + h.r.right) / 2, (h.r.top + h.r.bottom) / 2};
        return PtInRect(&mapArea, center) ? Pane::Map : Pane::List;
    }
    return Pane::Header;
}
bool focused()
{
    return focusHit >= 0 && focusHit < int(hits.size());
}
void focusOn(int index)
{
    focusHit = hover = index;
    redraw();
}
int findTarget(Pane pane, int action = -1, int id = -1, bool last = false)
{
    for (int j = 0; j < int(hits.size()); j++)
    {
        int i = last ? int(hits.size()) - 1 - j : j;
        const auto &h = hits[i];
        if (h.action < 0 || paneOf(h) != pane)
            continue;
        if (action < 0 && (h.action == Options || (h.action == PickType && h.id < 0)))
            continue;
        if (action < 0 || (h.action == action && h.id == id))
            return i;
    }
    return -1;
}
void cycleFocus(int delta)
{
    int count = int(hits.size());
    int origin = focused() ? focusHit : (delta > 0 ? -1 : 0);
    for (int j = 1; j <= count; j++)
    {
        int i = (origin + count + j * delta) % count;
        if (hits[i].action >= 0)
        {
            focusOn(i);
            return;
        }
    }
}
// Prefer the first visible drive over the folder picker for quick scans.
int quickDrive()
{
    int first = -1;
    for (int i = 0; i < int(hits.size()); ++i)
        if (hits[i].action == Drive && (first < 0 || hits[i].id < hits[first].id))
            first = i;
    return first >= 0 ? first : findTarget(Pane::Header, Browse, 0);
}
void switchPane(int delta)
{
    int start = focused() ? int(paneOf(hits[focusHit])) : 0;
    for (int i = 1; i <= 4; i++)
    {
        Pane pane = Pane((start + i * delta + 4) % 4);
        int next = pane == Pane::Header ? quickDrive() : findTarget(pane);
        if (next >= 0)
        {
            focusOn(next);
            return;
        }
    }
}
void stepFocus(int delta)
{
    if (!focused())
    {
        int first = findTarget(Pane::List);
        if (first < 0)
            first = quickDrive();
        if (first >= 0)
            focusOn(first);
        else
            cycleFocus(delta);
        return;
    }
    Pane pane = paneOf(hits[focusHit]);
    for (int i = focusHit + delta; i >= 0 && i < int(hits.size()); i += delta)
    {
        auto &h = hits[i];
        if (h.action >= 0 && h.action != Options && paneOf(h) == pane)
        {
            focusOn(i);
            return;
        }
    }
    if (pane == Pane::List || pane == Pane::Types)
    {
        int &offset = pane == Pane::List ? scroll : tv.offset;
        offset = max(0, offset + delta);
        // The next paint clamps the offset and chooses the newly exposed row.
        focusHit = hover = -1;
        redraw();
        SendMessageW(win, WM_PAINT, 0, 0);
        focusOn(findTarget(pane, -1, -1, delta > 0));
    }
    else
    {
        int next = findTarget(pane, -1, -1, delta < 0);
        if (next >= 0)
            focusOn(next);
    }
}

// Controller menus use the same translated commands and checked states as the
// native menus. Keep them local to this window, without sending system keystrokes.
C shadeBetween(C a, C b, double part);
struct MenuChoice
{
    bool checked;
    int command;
    S name;
};
struct ChoiceList
{
    vector<MenuChoice> entries;
    int target = -1, index = 0;
    void close()
    {
        entries.clear();
        redraw();
    }
    void show(HMENU menu, int node)
    {
        entries.clear();
        target = node;
        index = 0;
        for (int i = 0; i < GetMenuItemCount(menu); i++)
        {
            UINT state = GetMenuState(menu, i, MF_BYPOSITION);
            if (state & (MF_SEPARATOR | MF_DISABLED | MF_GRAYED))
                continue;
            wchar_t name[256]{};
            if (GetMenuStringW(menu, i, name, 256, MF_BYPOSITION))
                entries.push_back({(state & MF_CHECKED) != 0, int(GetMenuItemID(menu, i)), name});
        }
        DestroyMenu(menu);
        redraw();
    }
    void draw(int w, int h)
    {
        if (entries.empty())
            return;
        constexpr int step = 38;
        int n = int(entries.size()), visible = min(n, max(1, (h - 140) / step));
        int start = clamp(index - visible / 2, 0, n - visible), x = w / 2 - 224, y = (h - 50 - visible * step - 72) / 2;
        RECT frame{x - 12, y, x + 460, y + visible * step + 72};
        C line = highContrast ? ink : shadeBetween(panel, ink, .2);
        if (!highContrast)
        {
            RECT shadow = frame;
            OffsetRect(&shadow, 4, 6);
            box(shadow, shadeBetween(bg, RGB(0, 0, 0), .35));
        }
        box(frame, panel);
        outline(frame, line);
        auto title = target == -2   ? tr(L"Quick scan", L"Быстрый анализ", L"Análisis rápido")
                     : target == -1 ? tr(L"Layout & settings", L"Вид и настройки", L"Vista y ajustes")
                                    : tr(L"Item options", L"Параметры", L"Opciones");
        label({x + 12, y + 4, x + 338, y + 48}, title, ink, 1);
        label({x + 338, y + 4, x + 436, y + 48}, to_wstring(index + 1) + L" / " + to_wstring(n), muted, 0, DT_RIGHT);
        box({x + 10, y + 48, x + 438, y + 49}, line);
        y += 58;
        for (int i = 0; i < visible; i++)
        {
            int top = y + i * step;
            RECT row{x, top, x + 448, top + step - 2};
            auto &choice = entries[start + i];
            bool active = start + i == index;
            C fg = highContrast && active ? GetSysColor(COLOR_HIGHLIGHTTEXT) : ink;
            if (active)
            {
                box(row, highContrast ? GetSysColor(COLOR_HIGHLIGHT) : shadeBetween(panel, accent, .21));
                box({x, top, x + 4, row.bottom}, highContrast ? fg : accent);
            }
            label({x + 16, top, x + 403, row.bottom}, choice.name, fg, active ? 1 : 0);
            if (choice.checked)
                label({x + 404, top, x + 440, row.bottom}, L"\u2713", highContrast ? fg : mint, 1, DT_CENTER);
        }
    }
} choices;
void showChoices(HMENU menu, int target)
{
    choices.show(menu, target);
}

enum class Input
{
    None,
    Previous,
    Next,
    Left,
    Right,
    Accept,
    Back,
    Context,
    Highlight,
    PrevTab,
    NextTab,
    PrevPane,
    NextPane,
    Rescan,
    Layout,
    Menu,
    Drives,
    ScrollUp,
    ScrollDown
};

// Work in logical coordinates, using only visible map targets. Project the
// direction onto one axis so all four moves use identical tie breaking.
// Prefer a shared span, then the nearest edge and the tile under the center ray.
int adjacentTile(Input direction)
{
    if (!focused() || paneOf(hits[focusHit]) != Pane::Map)
        return -1;
    const bool horizontal = direction == Input::Left || direction == Input::Right;
    const bool forward = direction == Input::Next || direction == Input::Right;
    const RECT a = hits[focusHit].r;
    const LONG lo = horizontal ? a.top : a.left, hi = horizontal ? a.bottom : a.right;
    const LONG edge = horizontal ? (forward ? a.right : a.left) : (forward ? a.bottom : a.top);
    int best = focusHit;
    using Score = tuple<LONG, LONG, LONG, int>;
    Score minimum{};
    for (int i = 0; i < int(hits.size()); i++)
    {
        const Hit &candidate = hits[i];
        if (candidate.action != Enter || i == focusHit || paneOf(candidate) != Pane::Map)
            continue;
        const RECT b = candidate.r;
        LONG nearEdge = horizontal ? (forward ? b.left : b.right) : (forward ? b.top : b.bottom);
        LONG distance = forward ? nearEdge - edge : edge - nearEdge;
        if (distance < 0)
            continue;
        LONG start = horizontal ? b.top : b.left, end = horizontal ? b.bottom : b.right;
        LONG gap = max(start, lo) - min(end, hi);
        if (gap >= 0)
            continue; // Never drift diagonally at a strip or outside edge.
        LONG miss = max({0L, 2 * start - lo - hi, lo + hi - 2 * end});
        Score score{distance, miss, abs(start + end - lo - hi), candidate.id};
        if (best == focusHit || score < minimum)
        {
            best = i;
            minimum = score;
        }
    }
    return best;
}

// Toolbar creation order differs from visual order. Horizontal moves stay
// on the current row. Vertical moves cross rows and prefer aligned centers.
int nearbyControl(Input key)
{
    const RECT a = hits[focusHit].r;
    bool horizontal = key == Input::Left || key == Input::Right;
    bool forward = key == Input::Right || key == Input::Next;
    int best = focusHit;
    using Rank = tuple<LONG, LONG, LONG>;
    Rank rank{};
    for (int i = 0; i < int(hits.size()); ++i)
    {
        const auto &h = hits[i];
        if (i == focusHit || h.action < 0 || h.action == Options || (h.action == PickType && h.id < 0))
            continue;
        RECT b = h.r;
        LONG gap = horizontal ? (forward ? b.left - a.right : a.left - b.right)
                              : (forward ? b.top - a.bottom : a.top - b.bottom);
        if (gap < 0)
            continue;
        LONG lo = horizontal ? a.top : a.left, hi = horizontal ? a.bottom : a.right;
        LONG start = horizontal ? b.top : b.left, end = horizontal ? b.bottom : b.right;
        if (horizontal && (start >= hi || end <= lo))
            continue;
        LONG miss = max({0L, 2 * start - lo - hi, lo + hi - 2 * end});
        Rank candidate{gap * 3 + miss, miss, abs(start + end - lo - hi)};
        if (best == focusHit || candidate < rank)
        {
            best = i;
            rank = candidate;
        }
    }
    return best;
}

void directionalFocus(Input key)
{
    bool horizontal = key == Input::Left || key == Input::Right;
    if (!focused())
    {
        if (key == Input::Previous || findTarget(Pane::List) < 0)
            focusOn(quickDrive());
        else
            stepFocus(1);
        return;
    }
    Pane pane = paneOf(hits[focusHit]);
    if (pane == Pane::Map)
    {
        int next = adjacentTile(key);
        if (next != focusHit)
            focusOn(next);
        return;
    }
    if (pane == Pane::Header || horizontal)
    {
        int next = nearbyControl(key);
        if (next != focusHit)
            focusOn(next);
        return;
    }
    // The top of a scrolled list must first expose its hidden rows.
    int delta = key == Input::Previous ? -1 : 1;
    int offset = pane == Pane::Types ? tv.offset : scroll;
    if (delta < 0 && !offset && focusHit == findTarget(pane))
    {
        focusOn(nearbyControl(key));
        return;
    }
    if (delta > 0 && pane == Pane::List && offset + rows >= countRows() && focusHit == findTarget(pane, -1, -1, true))
    {
        int next = nearbyControl(key);
        if (next != focusHit && (paneOf(hits[next]) == Pane::Map || paneOf(hits[next]) == Pane::Header))
            focusOn(next);
        return;
    }
    stepFocus(delta);
}

enum class Source
{
    Mouse,
    Keyboard,
    Pad
};
Source source = Source::Mouse;
bool sonyPrompts = false;
// WM_MOUSEMOVE can be posted by Windows after repaint or cursor changes.
// Use screen coordinates, independent of window movement and DPI reflow.
POINT anchor{};
bool anchored = false;
U lastPad = 0;
bool meaningfulMotion(POINT point, U now)
{
    if (!anchored || (source == Source::Pad && now - lastPad < 350))
    {
        anchor = point;
        anchored = true;
        return false;
    }
    LONG tolerance = source == Source::Pad ? max(10, px(10)) : 3;
    return abs(point.x - anchor.x) >= tolerance || abs(point.y - anchor.y) >= tolerance;
}
bool keyboardIntent(WPARAM w)
{
    return !(w >= 0xc3 && w <= 0xda) && w != VK_SHIFT && w != VK_CONTROL && w != VK_MENU && w != VK_LWIN &&
           w != VK_RWIN && w != VK_PROCESSKEY && w != VK_PACKET && w != 0xff;
}
void useSource(Source next)
{
    if (next == Source::Pad)
        lastPad = GetTickCount64();
    if (next != Source::Mouse)
        anchored = GetCursorPos(&anchor) != FALSE;
    if (source == next)
        return;
    source = next;
    if (next == Source::Mouse)
        focusHit = -1;
    hover = focusHit;
    redraw();
}

// Native 30-DIP face buttons. Keep a single set of antialiased rasters for
// the current scale, palette and controller, independent of the installed fonts.
C shadeBetween(C a, C b, double part)
{
    int mix = int(clamp(part, 0., 1.) * 256);
    auto channel = [&](int x, int y) { return (x * (256 - mix) + y * mix + 128) >> 8; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}
void faceButton(int x, int y, int index, const wchar_t *key)
{
    static vector<DWORD> cache[4];
    static C backdrop = CLR_INVALID;
    static int side = 0;
    static bool symbols = false;
    const int size = clamp(px(30), 12, 140);
    if (backdrop != bg || side != size || symbols != sonyPrompts)
    {
        for (auto &image : cache)
            image.clear();
        backdrop = bg;
        side = size;
        symbols = sonyPrompts;
    }
    constexpr C sony[] = {RGB(114, 192, 255), RGB(255, 123, 133), RGB(246, 151, 214), RGB(89, 228, 185)};
    constexpr C xbox[] = {RGB(134, 230, 120), RGB(255, 117, 109), RGB(101, 187, 255), RGB(255, 210, 88)};
    C color = symbols ? sony[index] : xbox[index];
    auto &pixels = cache[index];
    if (pixels.empty())
    {
        pixels.resize(size * size);
        const double scale = size / 30.;
        auto coverage = [&](double inside) { return clamp(.5 + inside * scale, 0., 1.); };
        for (int i = 0; i < size * size; ++i)
        {
            double u = (i % size + .5) / scale - 15, v = (i / size + .5) / scale - 15;
            double radius = sqrt(u * u + v * v);
            C well = shadeBetween(RGB(52, 60, 73), RGB(18, 22, 30), (v + 14) / 28);
            C rim = shadeBetween(well, color, .55);
            C c = shadeBetween(bg, rim, coverage(14 - radius));
            c = shadeBetween(c, well, coverage(12.8 - radius));
            if (symbols)
            {
                double a = abs(u), b = abs(v);
                double line = 0;
                switch (index)
                {
                case 0:
                    line = max(abs(a - b) * .7071, max(a, b) - 4.6);
                    break;
                case 1:
                    line = abs(radius - 6.1);
                    break;
                case 2:
                    line = abs(max(a, b) - 5.6);
                    break;
                case 3:
                    line = abs(max(v - 5., .866 * a - .5 * v - 3.85));
                    break;
                }
                c = shadeBetween(c, color, coverage(1.12 - line));
            }
            pixels[i] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
        }
    }
    BITMAPINFO bitmap{};
    auto &head = bitmap.bmiHeader;
    head.biSize = sizeof(head);
    head.biWidth = size;
    head.biHeight = -size;
    head.biPlanes = 1;
    head.biBitCount = 32;
    int drawn = StretchDIBits(dc, x, y, 30, 30, 0, 0, size, size, pixels.data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
    if (!symbols || drawn <= 0)
        label({x, y, x + 30, y + 30}, key, drawn > 0 ? color : ink, 1, DT_CENTER);
}

void keycap(RECT r, const wchar_t *key)
{
    if (highContrast)
    {
        box(r, GetSysColor(COLOR_HIGHLIGHT));
        label(r, key, GetSysColor(COLOR_HIGHLIGHTTEXT), 1, DT_CENTER);
        return;
    }
    auto oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
    auto oldPen = SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, shadeBetween(bg, ink, .105));
    SetDCPenColor(dc, shadeBetween(bg, ink, .22));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, 10, 10);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    label(r, key, ink, 1, DT_CENTER);
}

// Use measured label widths so optional hints drop out on compact screens.
// Keep the left part of the footer available for names and scan progress.
int prompts(int w, int h)
{
    if (source == Source::Mouse)
        return w - 24;
    bool pad = source == Source::Pad;
    int x = w - 24;
    if (!busy)
        box({24, h - 50, w - 24, h - 49}, highContrast ? ink : shadeBetween(bg, ink, .14));
    auto hint = [&](const wchar_t *key, const wchar_t *title) {
        int face = -1;
        if (pad && key[0] && !key[1])
        {
            if (key[0] == 'A')
                face = 0;
            if (key[0] == 'B')
                face = 1;
            if (key[0] == 'X')
                face = 2;
            if (key[0] == 'Y')
                face = 3;
        }
        if (pad && sonyPrompts)
        {
            if (face >= 0)
            {
                constexpr const wchar_t *names[] = {L"Cross", L"Circle", L"Square", L"Triangle"};
                key = names[face];
            }
            else if (!wcscmp(key, L"View"))
                key = L"Create";
            else if (!wcscmp(key, L"LT RT"))
                key = L"L2 R2";
            else if (!wcscmp(key, L"LB RB"))
                key = L"L1 R1";
        }
        auto measure = [&](const wchar_t *str, int font) {
            SelectObject(dc, fonts[font]);
            SIZE size{};
            GetTextExtentPoint32W(dc, str, int(wcslen(str)), &size);
            return int(size.cx);
        };
        bool glyph = face >= 0 && !highContrast;
        bool pair = pad && wcslen(key) == 5 && key[2] == L' ';
        int half = pair ? max(34, measure(key + 3, 1) + 14) : 0;
        int cap = glyph ? 30 : pair ? 2 * half + 4 : max(30, measure(key, 1) + 16);
        int width = cap + 7 + measure(title, 0) + 2;
        if (x - width < min(246, w / 4))
            return;
        x -= width;
        if (glyph)
            faceButton(x, h - 40, face, key);
        else if (pair)
        {
            wchar_t left[] = {key[0], key[1], 0};
            keycap({x, h - 38, x + half, h - 12}, left);
            keycap({x + half + 4, h - 38, x + cap, h - 12}, key + 3);
        }
        else
            keycap({x, h - 38, x + cap, h - 12}, key);
        label({x + cap + 7, h - 44, x + width, h - 6}, title, ink);
        x -= 20;
    };
    if (busy || reportThread.joinable())
    {
        hint(pad ? L"B" : L"Esc", tr(L"Cancel", L"Отмена", L"Cancelar"));
        return x;
    }
    if (!choices.entries.empty())
    {
        hint(pad ? L"B" : L"Esc", tr(L"Close", L"Закрыть", L"Cerrar"));
        hint(pad ? L"A" : L"Enter", tr(L"Choose", L"Выбрать", L"Elegir"));
        return x;
    }
    const Hit *target = focused() ? &hits[focusHit] : nullptr;
    bool item = target && (target->action == Enter || target->action == Options);
    bool type = target && target->action == PickType;
    if (target)
    {
        auto title = tr(L"Select", L"Выбрать", L"Elegir");
        if (type)
            title = target->id < 0 || target->id == selectedType ? tr(L"Clear", L"Сброс", L"Borrar")
                                                                 : tr(L"Highlight", L"Выделить", L"Resaltar");
        else if (target->action == Enter && target->id >= 0 && target->id < int(dataSet->nodes.size()))
            title = dataSet->nodes[target->id].dir ? tr(L"Open", L"Открыть", L"Abrir")
                                                   : tr(L"Reveal", L"Показать", L"Mostrar");
        else if (target->action == Browse)
            title = tr(L"Folder", L"Папка", L"Carpeta");
        else if (target->action == LayoutMenu)
            title = tr(L"Layout", L"Вид", L"Vista");
        else if (target->action == Rescan)
            title = tr(L"Rescan", L"Обновить", L"Repetir");
        else if (target->action == Export)
            title = tr(L"Export", L"Экспорт", L"Exportar");
        else if (target->action == FullView)
            title = displayPrefs.fullscreen ? tr(L"Windowed", L"В окно", L"Ventana")
                                            : tr(L"Fullscreen", L"На весь экран", L"Ampliar");
        else if (target->action == Drive)
            title = tr(L"Scan", L"Сканировать", L"Analizar");
        hint(pad ? (type ? L"Y" : L"A") : L"Enter", title);
    }
    if (page == 0 && current && (pad || typeQuery.empty()))
        hint(pad ? L"B" : L"Backspace", tr(L"Up", L"Вверх", L"Subir"));
    else if (pad && page != 0)
        hint(L"B", tr(L"Back", L"Назад", L"Volver"));
    if (item)
        hint(pad ? L"X" : L"Shift+F10", tr(L"Options", L"Опции", L"Opciones"));
    if (pad && item && !type && page == 0 && !dataSet->types.empty())
        hint(L"Y", selectedType >= 0 ? tr(L"Clear", L"Сброс", L"Borrar") : tr(L"Types", L"Типы", L"Tipos"));
    if (pad && (!target || target->action == Drive))
        hint(L"View", tr(L"Drives", L"Диски", L"Unidades"));
    hint(pad ? L"LT RT" : L"F6", tr(L"Pane", L"Панель", L"Panel"));
    if (pad)
        hint(L"LB RB", tr(L"Tab", L"Вкладка", L"Pestaña"));
    return x;
}

void focusRing(RECT r)
{
    if (IsRectEmpty(&r))
        return;
    C edge = highContrast ? ink : source == Source::Pad ? mint : accent;
    int depth = min(4L, min(r.right - r.left, r.bottom - r.top) / 2);
    for (int i = 0; i < depth; i++)
    {
        outline(r, i == 0 || i == 3 ? bg : edge);
        InflateRect(&r, -1, -1);
    }
    if (depth < 2)
        outline(hits[focusHit].r, ink);
}

void navigate(Input key, bool pad)
{
    if (key == Input::None || dragSplit)
        return;
    useSource(pad ? Source::Pad : Source::Keyboard);
    if (!choices.entries.empty())
    {
        int n = int(choices.entries.size());
        if (key == Input::Back)
        {
            choices.close();
            return;
        }
        if (key == Input::Accept)
        {
            int cmd = choices.entries[choices.index].command, node = choices.target;
            choices.close();
            if (node == -1)
                layoutMenu({}, false, cmd);
            else if (node == -2)
                run(Drive, cmd - 1);
            else
                itemMenu(node, {}, false, cmd);
            return;
        }
        int step = (key == Input::Previous || key == Input::ScrollUp) ? -1
                   : (key == Input::Next || key == Input::ScrollDown) ? 1
                                                                      : 0;
        choices.index = (choices.index + step + n) % n;
        redraw();
        return;
    }
    if (key == Input::Back)
    {
        if (reportThread.joinable())
            cancelReport = true;
        else if (busy)
            stopScan = true;
        else if (page == 0 && !typeQuery.empty())
        {
            typeQuery.clear();
            tv.offset = 0;
        }
        else if (page == 0 && current)
        {
            int child = current;
            bool map = !historyRows.empty() && historyRows.back().fromMap;
            run(Up, 0);
            SendMessageW(win, WM_PAINT, 0, 0);
            int index = findTarget(map ? Pane::Map : Pane::List, Enter, child);
            if (index < 0)
                index = findTarget(map ? Pane::List : Pane::Map, Enter, child);
            focusOn(index);
        }
        else if (page == 0)
            selectedType = -1;
        else if (page == 3 && !filter.empty())
            run(Clear, 0);
        else
            run(Tab, 0);
        redraw();
        return;
    }
    if (key == Input::Menu)
    {
        layoutMenu({}, true);
        return;
    }
    if (busy)
        return;
    if (key == Input::Left || key == Input::Right || key == Input::Next || key == Input::Previous)
    {
        directionalFocus(key);
        return;
    }
    if (key == Input::PrevPane || key == Input::NextPane)
    {
        switchPane(key == Input::PrevPane ? -1 : 1);
        return;
    }
    if (key == Input::ScrollUp || key == Input::ScrollDown)
    {
        bool types = focused() && paneOf(hits[focusHit]) == Pane::Types;
        int &offset = types ? tv.offset : scroll;
        offset = max(0, offset + (key == Input::ScrollUp ? -3 : 3));
        focusOn(-1);
        SendMessageW(win, WM_PAINT, 0, 0);
        focusOn(findTarget(types ? Pane::Types : Pane::List));
        return;
    }
    if (key == Input::PrevTab || key == Input::NextTab)
    {
        constexpr int tabs[] = {0, 1, 3, 4, 2};
        for (int i = 0; i < 5; i++)
            if (page == tabs[i])
            {
                run(Tab, tabs[(i + (key == Input::NextTab ? 1 : 4)) % 5]);
                break;
            }
        return;
    }
    if (key == Input::Rescan)
    {
        run(Rescan, 0);
        return;
    }
    if (key == Input::Layout)
    {
        layout.stacked ^= 1;
        saveLayout();
        redraw();
        return;
    }

    if (key == Input::Drives)
    {
        HMENU menu = CreatePopupMenu();
        DWORD drives = fixedDrives();
        for (int i = 0; i < 26; i++)
            if (drives & (1UL << i))
                AppendMenuW(menu, MF_STRING, i + 1, (S(1, wchar_t('A' + i)) + L":\\").c_str());
        choices.show(menu, -2);
        return;
    }
    if (key == Input::Highlight)
    {
        if (page != 0)
            return;
        if (focused() && hits[focusHit].action == PickType)
            key = Input::Accept;
        else if (selectedType >= 0)
        {
            selectedType = -1;
            redraw();
            return;
        }
        else
        {
            focusOn(findTarget(Pane::Types));
            return;
        }
    }
    if (!focused())
    {
        stepFocus(1);
        return;
    }
    auto h = hits[focusHit];
    POINT point = pixels({h.r.left + 8, h.r.bottom});
    ClientToScreen(win, &point);
    if (key == Input::Context)
    {
        if (h.action == Enter || h.action == Options)
            itemMenu(h.id, point, pad);
        return;
    }
    if (key != Input::Accept)
        return;
    if (h.action == LayoutMenu)
        layoutMenu(point, pad);
    else if (h.action == Options)
        itemMenu(h.id, point, pad);
    else if (h.action == PickType)
    {
        pickExtension(h.id);
        SendMessageW(win, WM_PAINT, 0, 0);
        int index = findTarget(Pane::Types, PickType, h.id);
        focusOn(index >= 0 ? index : findTarget(Pane::Types));
    }
    else if (h.action == Tab || h.action == Select)
    {
        run(h.action, h.id);
        if (!busy)
        {
            SendMessageW(win, WM_PAINT, 0, 0);
            focusOn(findTarget(h.action == Tab ? Pane::Header : Pane::List, h.action, h.id));
        }
    }
    else if (h.action == Enter && paneOf(h) == Pane::Map)
    {
        bool folder = dataSet->nodes[h.id].dir;
        run(h.action, h.id);
        if (folder)
            historyRows.back().fromMap = true;
        SendMessageW(win, WM_PAINT, 0, 0);
        focusOn(folder ? findTarget(Pane::Map) : findTarget(Pane::Map, Enter, h.id));
    }
    else
        run(h.action, h.id);
}

// A held button at focus gain or reconnection must be released before an
// action is accepted. Only movement repeats, never A, Back or a shortcut.
Input decodePad(const XINPUT_GAMEPAD &p)
{
    WORD b = p.wButtons;
    if (b & XINPUT_GAMEPAD_B)
        return Input::Back;
    if (b & XINPUT_GAMEPAD_A)
        return Input::Accept;
    if (b & XINPUT_GAMEPAD_X)
        return Input::Context;
    if (b & XINPUT_GAMEPAD_Y)
        return Input::Highlight;
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER)
        return Input::PrevTab;
    if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER)
        return Input::NextTab;
    if (b & XINPUT_GAMEPAD_START)
        return Input::Menu;
    if (b & XINPUT_GAMEPAD_BACK)
        return Input::Drives;
    if (b & XINPUT_GAMEPAD_LEFT_THUMB)
        return Input::Rescan;
    if (b & XINPUT_GAMEPAD_RIGHT_THUMB)
        return Input::Layout;
    if (p.bLeftTrigger > 90)
        return Input::PrevPane;
    if (p.bRightTrigger > 90)
        return Input::NextPane;
    if (b & XINPUT_GAMEPAD_DPAD_UP)
        return Input::Previous;
    if (b & XINPUT_GAMEPAD_DPAD_DOWN)
        return Input::Next;
    if (b & XINPUT_GAMEPAD_DPAD_LEFT)
        return Input::Left;
    if (b & XINPUT_GAMEPAD_DPAD_RIGHT)
        return Input::Right;
    if (abs(int(p.sThumbRY)) > 14000)
        return p.sThumbRY > 0 ? Input::ScrollUp : Input::ScrollDown;
    int x = p.sThumbLX, y = p.sThumbLY;
    if (max(abs(x), abs(y)) < 15000)
        return Input::None;
    if (abs(x) > abs(y))
        return x > 0 ? Input::Right : Input::Left;
    return y > 0 ? Input::Previous : Input::Next;
}
struct PadEdges
{
    bool armed = false;
    Input held = Input::None;
    U next = 0;
    Input feed(Input key, U now)
    {
        if (key == Input::None)
        {
            armed = true;
            held = key;
            return key;
        }
        if (!armed)
            return Input::None;
        auto direction = [](Input k) {
            return k == Input::Left || k == Input::Right || k == Input::Previous || k == Input::Next;
        };
        if (held != key)
        {
            if (held != Input::None && !(direction(held) && direction(key)))
            {
                armed = false;
                return Input::None;
            }
            held = key;
            next = now + 370;
            return key;
        }
        if (now >= next &&
            (key == Input::Next || key == Input::Previous || key == Input::ScrollUp || key == Input::ScrollDown ||
             ((key == Input::Left || key == Input::Right) && focused() &&
              (paneOf(hits[focusHit]) == Pane::Map || paneOf(hits[focusHit]) == Pane::Header))))
        {
            next = now + 105;
            return key;
        }
        return Input::None;
    }
} edges;
#include "dualsense.h"
constexpr UINT_PTR padTimer = 3;
DWORD slot = XUSER_MAX_COUNT;
void watchController(bool active)
{
    sonyReader.watch(active && controllerEnabled && !testingUI);
    padOwnerUntil = 0;
    KillTimer(win, padTimer);
    slot = XUSER_MAX_COUNT;
    edges = {};
    if (active && controllerEnabled && !testingUI)
        SetTimer(win, padTimer, 50, nullptr);
}
void pollController()
{
    if (!canReadPad())
    {
        edges = {};
        return;
    }
    XINPUT_STATE state{};
    if (slot == XUSER_MAX_COUNT)
    {
        for (DWORD i = 0; i < XUSER_MAX_COUNT; i++)
            if (XInputGetState(i, &state) == ERROR_SUCCESS)
            {
                slot = i;
                break;
            }
        SetTimer(win, padTimer, slot == XUSER_MAX_COUNT ? 1000 : 20, nullptr);
        if (slot == XUSER_MAX_COUNT)
            return;
    }
    else if (XInputGetState(slot, &state) != ERROR_SUCCESS)
    {
        edges = {};
        slot = XUSER_MAX_COUNT;
        if (!sonyPrompts && source == Source::Pad)
        {
            choices.close();
            padOwnerUntil = 0;
        }
        return;
    }
    U now = GetTickCount64();
    dispatchPad(edges.feed(decodePad(state.Gamepad), now), false, now);
}
