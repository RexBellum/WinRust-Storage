// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include <Xinput.h>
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
void switchPane(int delta)
{
    int start = focused() ? int(paneOf(hits[focusHit])) : 0;
    for (int i = 1; i <= 4; i++)
    {
        int next = findTarget(Pane((start + i * delta + 4) % 4));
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
            first = findTarget(Pane::Header, Browse, 0);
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
struct MenuChoice
{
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
                entries.push_back({int(GetMenuItemID(menu, i)), S(state & MF_CHECKED ? L"\u2713  " : L"    ") + name});
        }
        DestroyMenu(menu);
        redraw();
    }
    void draw(int w, int h)
    {
        if (entries.empty())
            return;
        int n = int(entries.size()), visible = min(n, max(1, (h - 80) / 36));
        int start = clamp(index - visible / 2, 0, n - visible), x = w / 2 - 215, y = (h - visible * 36) / 2;
        RECT frame{x - 10, y - 10, x + 440, y + visible * 36 + 10};
        box(frame, panel);
        outline(frame, ink);
        for (int i = 0; i < visible; i++)
        {
            RECT row{x, y + i * 36, x + 430, y + i * 36 + 35};
            bool active = i + start == index;
            if (active)
                box(row, GetSysColor(COLOR_HIGHLIGHT));
            label(row, entries[i + start].name, active ? GetSysColor(COLOR_HIGHLIGHTTEXT) : ink, 1);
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
    using Score = tuple<bool, LONG, LONG, LONG, int>;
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
        LONG miss = max({0L, 2 * start - lo - hi, lo + hi - 2 * end});
        Score score{gap >= 0, distance + max(0L, gap), miss, abs(start + end - lo - hi), candidate.id};
        if (best == focusHit || score < minimum)
        {
            best = i;
            minimum = score;
        }
    }
    return best;
}

enum class Source
{
    Mouse,
    Keyboard,
    Pad
};
Source source = Source::Mouse;
bool sonyPrompts = false;
void useSource(Source next)
{
    if (source == next)
        return;
    source = next;
    if (next == Source::Mouse)
        focusHit = -1;
    hover = focusHit;
    redraw();
}

// Use measured label widths so optional hints drop out on compact screens.
// Keep the left part of the footer available for names and scan progress.
int prompts(int w, int h)
{
    if (source == Source::Mouse)
        return w - 24;
    bool pad = source == Source::Pad;
    int x = w - 24;
    auto hint = [&](const wchar_t *key, const wchar_t *title) {
        if (pad && sonyPrompts)
        {
            // Labels use words so they remain legible without a symbol font.
            if (!wcscmp(key, L"A"))
                key = L"Cross";
            else if (!wcscmp(key, L"B"))
                key = L"Circle";
            else if (!wcscmp(key, L"X"))
                key = L"Square";
            else if (!wcscmp(key, L"Y"))
                key = L"Triangle";
            else if (!wcscmp(key, L"View"))
                key = L"Create";
            else if (!wcscmp(key, L"LT RT"))
                key = L"L2 R2";
            else if (!wcscmp(key, L"LB RB"))
                key = L"L1 R1";
        }
        auto measure = [](const wchar_t *str, int font) {
            SelectObject(dc, fonts[font]);
            SIZE size{};
            GetTextExtentPoint32W(dc, str, int(wcslen(str)), &size);
            return int(size.cx);
        };
        int cap = max(26, measure(key, 1) + 14), width = cap + 8 + measure(title, 0);
        if (x - width < min(272, w / 4))
            return;
        x -= width;
        RECT r{x, h - 38, x + cap, h - 12};
        C fill = highContrast ? GetSysColor(COLOR_HIGHLIGHT) : hot;
        C text = highContrast ? GetSysColor(COLOR_HIGHLIGHTTEXT) : accent;
        box(r, fill);
        outline(r, highContrast ? ink : muted);
        label(r, key, text, 1, DT_CENTER);
        label({r.right + 8, h - 44, x + width + 2, h - 6}, title, ink);
        x -= 18;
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
    if (pad && !type && page == 0 && !dataSet->types.empty())
        hint(L"Y", selectedType >= 0 ? tr(L"Clear", L"Сброс", L"Borrar") : tr(L"Types", L"Типы", L"Tipos"));
    if (pad && !target)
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
    if (busy)
        return;
    if (focused() && paneOf(hits[focusHit]) == Pane::Map &&
        (key == Input::Left || key == Input::Right || key == Input::Previous || key == Input::Next))
    {
        int next = adjacentTile(key);
        if (next != focusHit)
            focusOn(next);
        return;
    }
    if (key == Input::Previous || key == Input::Next)
    {
        stepFocus(key == Input::Previous ? -1 : 1);
        return;
    }
    if (key == Input::Left || key == Input::Right || key == Input::PrevPane || key == Input::NextPane)
    {
        switchPane(key == Input::Left || key == Input::PrevPane ? -1 : 1);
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
    if (key == Input::Menu)
    {
        layoutMenu({}, true);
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
             ((key == Input::Left || key == Input::Right) && focused() && paneOf(hits[focusHit]) == Pane::Map)))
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
            useSource(Source::Mouse);
            choices.close();
            padOwnerUntil = 0;
        }
        return;
    }
    U now = GetTickCount64();
    dispatchPad(edges.feed(decodePad(state.Gamepad), now), false, now);
}
