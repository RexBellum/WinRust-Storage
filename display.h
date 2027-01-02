// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Store the two zoom levels separately. Window placement belongs to this
// session only, since the next launch may have different monitors.
struct DisplayPrefs
{
    DWORD fullscreen = 0, windowZoom = 100, fullZoom = 100;
    static bool supported(DWORD percent)
    {
        return percent == 100 || percent == 125 || percent == 150;
    }
    bool valid() const
    {
        return fullscreen <= 1 && supported(windowZoom) && supported(fullZoom);
    }
    DWORD &zoom()
    {
        return fullscreen ? fullZoom : windowZoom;
    }
} displayPrefs;

int displayDpi(int width, int height, int systemDpi)
{
    int desired = MulDiv(systemDpi, int(displayPrefs.zoom()), 100);
    // Bound both axes so every control stays inside the smallest usable layout.
    return max(1, min({desired, MulDiv(width, 96, 790), MulDiv(height, 96, 444)}));
}

void saveDisplay()
{
    if (!testingUI && RegSetKeyValueW(HKEY_CURRENT_USER, layoutKey, L"Display1", REG_BINARY, &displayPrefs,
                                      sizeof(displayPrefs)) != ERROR_SUCCESS)
        status = tr(L"Display changed for this session only.", L"Настройки экрана действуют до выхода.",
                    L"Cambio de pantalla solo para esta sesión.");
}

struct WindowMode
{
    WINDOWPLACEMENT desktop{};
    LONG desktopStyle = 0;
    bool changing = false;
    bool monitorRect(RECT &bounds)
    {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &info))
            return false;
        bounds = info.rcMonitor;
        return true;
    }
    static bool style(LONG value)
    {
        SetLastError(ERROR_SUCCESS);
        return SetWindowLongW(win, GWL_STYLE, value) != 0 || GetLastError() == ERROR_SUCCESS;
    }
    static bool fit(RECT r)
    {
        return SetWindowPos(win, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                            SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    bool restore()
    {
        if (!style(desktopStyle))
            return false;
        // WINDOWPLACEMENT uses workspace coordinates. Pass it straight back to
        // Windows, including the prior maximized state and original restore bounds.
        if (!SetWindowPlacement(win, &desktop))
            return false;
        return SetWindowPos(win, nullptr, 0, 0, 0, 0,
                            SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    void refit()
    {
        if (!displayPrefs.fullscreen || changing || IsIconic(win))
            return;
        RECT bounds{};
        changing = true;
        if (monitorRect(bounds))
            fit(bounds);
        changing = false;
    }
    bool toggle()
    {
        if (changing || dragSplit || IsIconic(win))
            return false;
        const bool entering = !displayPrefs.fullscreen;
        RECT bounds{};
        if (entering)
        {
            desktop.length = sizeof(desktop);
            if (!GetWindowPlacement(win, &desktop) || !monitorRect(bounds))
                return false;
            desktopStyle = GetWindowLongW(win, GWL_STYLE);
            if (!desktopStyle)
                return false;
        }
        changing = true;
        displayPrefs.fullscreen = entering;
        LONG borderless = (desktopStyle & ~(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE)) | WS_POPUP;
        bool ok = entering ? (style(borderless) && fit(bounds)) : restore();
        if (!ok)
        {
            displayPrefs.fullscreen = !entering;
            if (entering)
                restore();
            else if (style(borderless) && monitorRect(bounds))
                fit(bounds);
        }
        changing = false;
        return ok;
    }
} windowMode;

void changeDisplay(int command)
{
    if (dragSplit || windowMode.changing)
        return;
    if (command == 30)
    {
        if (!windowMode.toggle())
        {
            status = tr(L"Could not switch display mode.", L"Не удалось сменить режим экрана.",
                        L"No se pudo cambiar la pantalla.");
            redraw();
            return;
        }
    }
    else if (command >= 31 && command <= 33)
        displayPrefs.zoom() = 100 + (command - 31) * 25;
    else
        return;
    saveDisplay();
    hover = -1;
    redraw();
    UpdateWindow(win);
}
void loadDisplay()
{
    DisplayPrefs saved;
    DWORD len = sizeof(saved);
    if (testingUI ||
        RegGetValueW(HKEY_CURRENT_USER, layoutKey, L"Display1", RRF_RT_REG_BINARY, nullptr, &saved, &len) !=
            ERROR_SUCCESS ||
        len != sizeof(saved) || !saved.valid())
        return;
    displayPrefs.windowZoom = saved.windowZoom;
    displayPrefs.fullZoom = saved.fullZoom;
    if (saved.fullscreen)
        windowMode.toggle();
}
