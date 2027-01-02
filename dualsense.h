// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Read only the game controls. No feature or output reports are sent to the pad.
// Windows pads short Bluetooth packets to the collection's maximum length.
bool decodeDualSense(const BYTE *data, size_t size, Input &key)
{
    if (!data || !size)
        return false;
    const bool simple = data[0] == 1 && (size == 10 || size == 78);
    const bool usb = data[0] == 1 && size == 64;
    const bool extended = data[0] == 0x31 && size == 78;
    if (!simple && !usb && !extended)
        return false;
    const BYTE *axes = data + (extended ? 2 : 1);
    const BYTE *buttons = axes + (simple ? 4 : 7);
    const BYTE *triggers = axes + (simple ? 7 : 4);
    const BYTE hat = buttons[0] & 15;
    if (hat > 8)
        return false;
    // Convert to the same axis convention and dead zones as the Xbox path.
    XINPUT_GAMEPAD pad{};
    auto axis = [](BYTE v) { return SHORT((int(v) - 128) * 255); };
    pad.sThumbLX = axis(axes[0]);
    pad.sThumbLY = -axis(axes[1]);
    pad.sThumbRY = -axis(axes[3]);
    pad.bLeftTrigger = triggers[0];
    pad.bRightTrigger = triggers[1];
    constexpr WORD directions[] = {XINPUT_GAMEPAD_DPAD_UP,   XINPUT_GAMEPAD_DPAD_UP,   XINPUT_GAMEPAD_DPAD_RIGHT,
                                   XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_DOWN,
                                   XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_UP,   0};
    pad.wButtons = directions[hat];
    if (buttons[0] & 0x10)
        pad.wButtons |= XINPUT_GAMEPAD_X; // Square
    if (buttons[0] & 0x20)
        pad.wButtons |= XINPUT_GAMEPAD_A; // Cross
    if (buttons[0] & 0x40)
        pad.wButtons |= XINPUT_GAMEPAD_B; // Circle
    if (buttons[0] & 0x80)
        pad.wButtons |= XINPUT_GAMEPAD_Y; // Triangle
    if (buttons[1] & 1)
        pad.wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (buttons[1] & 2)
        pad.wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (buttons[1] & 16)
        pad.wButtons |= XINPUT_GAMEPAD_BACK; // Create
    if (buttons[1] & 32)
        pad.wButtons |= XINPUT_GAMEPAD_START; // Options
    if (buttons[1] & 64)
        pad.wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (buttons[1] & 128)
        pad.wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    key = decodePad(pad);
    return true;
}

bool canReadPad()
{
    return controllerEnabled && GetFocus() == win && GetForegroundWindow() == win && IsWindowEnabled(win) &&
           !IsIconic(win) && !dragSplit;
}

// A remapper can expose the same physical controller through both APIs.
// Consume both edge streams but give the active one a short exclusive interval.
U padOwnerUntil = 0;
void dispatchPad(Input command, bool sony, U now)
{
    if (command == Input::None || (now < padOwnerUntil && sony != sonyPrompts))
        return;
    if (sonyPrompts != sony)
    {
        sonyPrompts = sony;
        redraw();
    }
    padOwnerUntil = now + 220;
    navigate(command, true);
}

struct SonyReader
{
    HANDLE device = nullptr, ignored = nullptr;
    bool registered = false;
    PadEdges buttons;
    U received = 0;
    void clear()
    {
        device = ignored = nullptr;
        buttons = {};
        received = 0;
    }
    void watch(bool active)
    {
        clear();
        if (active == registered)
            return;
        RAWINPUTDEVICE pad{1, 5, active ? DWORD(RIDEV_DEVNOTIFY) : DWORD(RIDEV_REMOVE), active ? win : nullptr};
        if (RegisterRawInputDevices(&pad, 1, sizeof(pad)))
            registered = active;
    }
    bool accepts(HANDLE handle)
    {
        if (!handle || handle == ignored)
            return false;
        if (device == handle)
            return true;
        if (device)
            return false;
        RID_DEVICE_INFO info{};
        UINT length = info.cbSize = sizeof(info);
        if (GetRawInputDeviceInfoW(handle, RIDI_DEVICEINFO, &info, &length) == UINT(-1))
            return false;
        const auto &hid = info.hid;
        if (info.dwType != RIM_TYPEHID || hid.usUsagePage != 1 || hid.usUsage != 5 || hid.dwVendorId != 0x054c ||
            (hid.dwProductId != 0x0ce6 && hid.dwProductId != 0x0df2))
        {
            ignored = handle;
            return false;
        }
        device = handle;
        return true;
    }
    void removed(HANDLE handle)
    {
        if (handle == ignored)
            ignored = nullptr;
        if (handle != device)
            return;
        clear();
        if (sonyPrompts && source == Source::Pad)
        {
            choices.close();
            useSource(Source::Mouse);
            padOwnerUntil = 0;
        }
    }
    void read(HRAWINPUT packet)
    {
        if (!registered || !canReadPad())
        {
            buttons = {};
            return;
        }
        alignas(RAWINPUT) BYTE bytes[4096];
        UINT capacity = sizeof(bytes);
        UINT used = GetRawInputData(packet, RID_INPUT, bytes, &capacity, sizeof(RAWINPUTHEADER));
        constexpr size_t offset = offsetof(RAWINPUT, data) + offsetof(RAWHID, bRawData);
        if (used == UINT(-1) || used < offset || used > sizeof(bytes))
            return;
        auto &raw = *reinterpret_cast<const RAWINPUT *>(bytes);
        if (raw.header.dwType != RIM_TYPEHID || !accepts(raw.header.hDevice))
            return;
        auto &h = raw.data.hid;
        if (!h.dwSizeHid || h.dwCount > (used - offset) / h.dwSizeHid)
            return;
        U now = GetTickCount64();
        for (DWORD i = 0; i < h.dwCount; i++)
        {
            Input key;
            if (!decodeDualSense(bytes + offset + i * h.dwSizeHid, h.dwSizeHid, key))
                continue;
            received = now;
            Input command = buttons.feed(key, now);
            if (command != Input::None)
            {
                dispatchPad(command, true, now);
                // Opening a menu or changing focus can invalidate the rest of this batch.
                if (!registered || !device || !canReadPad())
                    break;
            }
        }
    }
} sonyReader;

const wchar_t *controllerLabel()
{
    if (controllerEnabled && sonyReader.received && GetTickCount64() - sonyReader.received < 3000)
        return tr(L"Controller input (DualSense)", L"Геймпад (DualSense)", L"Control por mando (DualSense)");
    return tr(L"Controller input", L"Геймпад", L"Control por mando");
}
