// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Subtle light near the top and shallow shadows along the sides keep the
// folder hue recognizable. Both parts of a selected tile use the same surface.
C litColor(C color, int gain, int lift)
{
    auto scale = [&](int channel) { return clamp((channel * gain + 50) / 100 + lift, 0, 255); };
    return RGB(scale(GetRValue(color)), scale(GetGValue(color)), scale(GetBValue(color)));
}
void tileFace(RECT r, C color, int brightness)
{
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w < 14 || h < 14)
    {
        box(r, litColor(color, brightness, 0));
        return;
    }
    int x[] = {0, 1, min(14, w / 5), w * 2 / 5, w - min(14, w / 5), w - 1, w};
    int y[] = {0, 1, min(12, h / 5), h / 3, h - min(13, h / 5), h - 1, h};
    constexpr int side[] = {-19, -7, 0, 5, -2, -10, -22}, vertical[] = {16, 7, 5, 1, -5, -11, -18};
    TRIVERTEX vertices[49]{};
    GRADIENT_TRIANGLE faces[72]{};
    int n = 0;
    for (int row = 0; row < 7; row++)
        for (int col = 0; col < 7; col++)
        {
            ULONG index = ULONG(row * 7 + col);
            int gain = brightness * (100 + side[col] + vertical[row]) / 100;
            C c = litColor(color, gain, brightness * (row == 0 ? 22 : row == 1 ? 8 : row == 2 ? 4 : 0) / 100);
            vertices[index] = {r.left + x[col],
                               r.top + y[row],
                               COLOR16(GetRValue(c) << 8),
                               COLOR16(GetGValue(c) << 8),
                               COLOR16(GetBValue(c) << 8),
                               0};
            if (col && row)
            {
                faces[n++] = {index - 8, index - 7, index};
                faces[n++] = {index - 8, index, index - 1};
            }
        }
    if (!GdiGradientFill(dc, vertices, 49, faces, 72, GRADIENT_FILL_TRIANGLE))
        box(r, litColor(color, brightness, 0));
}

void shadeTile(RECT b, C color, bool active, U matched, U bytes)
{
    int height = b.bottom - b.top;
    int cut = b.bottom;
    if (matched && bytes)
        cut -= clamp(int(height * (double(matched) / bytes) + 0.5), 1, height);
    if (highContrast)
    {
        box(b, bg);
        if (cut < b.bottom)
            box({b.left, cut, b.right, b.bottom}, GetSysColor(COLOR_HIGHLIGHT));
        outline(b, ink);
        return;
    }
    int saved = SaveDC(dc);
    if (saved && b.right - b.left >= 26 && height >= 26 && BeginPath(dc))
    {
        RoundRect(dc, b.left, b.top, b.right + 1, b.bottom + 1, 10, 10);
        if (EndPath(dc))
            SelectClipPath(dc, RGN_AND);
    }
    if (!active || cut == b.bottom || cut == b.top || !saved)
        tileFace(b, color, !active ? 100 : cut == b.bottom ? 52 : 117);
    else
    {
        int clipped = SaveDC(dc);
        if (clipped)
        {
            IntersectClipRect(dc, b.left, b.top, b.right, cut);
            tileFace(b, color, 52);
            RestoreDC(dc, clipped);
            IntersectClipRect(dc, b.left, cut, b.right, b.bottom);
            tileFace(b, color, 117);
            box({b.left, cut, b.right, cut + 1}, litColor(color, 117, 42));
        }
        else
        {
            box(b, litColor(color, 52, 0));
            box({b.left, cut, b.right, b.bottom}, litColor(color, 117, 0));
        }
    }
    if (saved)
        RestoreDC(dc, saved);
}

// Reuse the completed map across mouse moves. Only one viewport is retained.
// Live previews stay uncached because their byte totals change every frame.
struct MapLayer
{
    Surface image;
    RECT bounds{};
    int folder = -1, kind = -2, dpi = 0;
    DWORD direction = 0;
    C backdrop = 0, foreground = 0, highlight = 0;
    bool contrast = false;
    vector<pair<RECT, int>> tiles;
    void clear()
    {
        image.clear();
        folder = -1;
        tiles.clear();
    }
} mapLayer;
// Treemap rendering
// Split the size-ranked range near half its bytes and assign space in proportion to size.
// The highlight changes fill, never geometry. Preview blocks do not navigate.
void treemap(const V &ids, int l, int r, U sum, RECT b, const vector<Item> *preview = nullptr)
{
    if (l >= r || !sum || b.right - b.left < 5 || b.bottom - b.top < 5)
        return;
    auto &a = preview ? *preview : dataSet->nodes;
    if (l + 1 == r)
    {
        int id = ids[l];
        auto &n = a[id];
        b.right -= 2;
        b.bottom -= 2;
        bool active = (preview ? previewType : selectedType) >= 0;
        U portion = active ? matchAt(id, preview) : 0;
        if (!preview)
            mapLayer.tiles.push_back({b, id});
        shadeTile(b, colors[l % 7], active, portion, n.bytes);
        if (highContrast)
        {
            SetBkColor(dc, bg);
            SetBkMode(dc, OPAQUE);
        }
        if (b.right - b.left > 54 && b.bottom - b.top > 27)
        {
            label({b.left + 9, b.top + 3, b.right - 6, b.top + 26}, n.name,
                  highContrast         ? ink
                  : active && !portion ? RGB(185, 198, 213)
                                       : tileText,
                  1);
            if (b.bottom - b.top > 52)
                label({b.left + 9, b.top + 24, b.right - 4, b.top + 47},
                      active ? percent(portion, n.bytes) + (b.right - b.left < 148 ? S{} : L"  " + sizeText(portion))
                             : sizeText(n.bytes),
                      highContrast         ? ink
                      : active && !portion ? RGB(185, 198, 213)
                                           : tileText);
        }
        if (highContrast)
            SetBkMode(dc, TRANSPARENT);
        return;
    }
    U s = 0;
    int m = l;
    do
    {
        s += a[ids[m++]].bytes;
    } while (m < r - 1 && s < sum / 2);
    RECT p = b, q = b;
    double fraction = (double)s / sum;
    if (layout.tiles == 2 || (!layout.tiles && b.right - b.left > b.bottom - b.top))
        p.right = q.left = b.left + LONG((b.right - b.left) * fraction);
    else
        p.bottom = q.top = b.top + LONG((b.bottom - b.top) * fraction);
    treemap(ids, l, m, s, p, preview);
    treemap(ids, m, r, sum - s, q, preview);
}

// Cache the unhovered map and regenerate only the hit records and focus outline.
// Use the same viewport mapping as renderClient, including fractional DPI rounding.
void completedMap(const Item &root, RECT r)
{
    auto &m = mapLayer;
    const int left = px(r.left), top = px(r.top), width = px(r.right) - left, height = px(r.bottom) - top;
    bool reusable = m.folder == current && m.kind == selectedType && m.direction == layout.tiles && m.dpi == paintDpi &&
                    m.backdrop == panel && m.foreground == ink && m.highlight == GetSysColor(COLOR_HIGHLIGHT) &&
                    m.contrast == highContrast && EqualRect(&m.bounds, &r);
    bool cached = !dragSplit && U(width) * height <= 4'000'000 && m.image.ensure(dc, width, height);
    if (!cached || !reusable)
    {
        m.folder = -1;
        m.tiles.clear();
        HDC dest = dc;
        int state = cached ? SaveDC(m.image.context) : 0;
        if (!state)
            cached = false;
        if (cached)
        {
            dc = m.image.context;
            SetMapMode(dc, MM_ANISOTROPIC);
            SetWindowExtEx(dc, 96, 96, nullptr);
            SetViewportExtEx(dc, paintDpi, paintDpi, nullptr);
            SetViewportOrgEx(dc, -left, -top, nullptr);
            SetBkMode(dc, TRANSPARENT);
            box(r, panel);
        }
        treemap(root.kids, 0, int(root.kids.size()), root.bytes, r);
        if (cached)
        {
            RestoreDC(dc, state);
            dc = dest;
            m.folder = current;
            m.kind = selectedType;
            m.direction = layout.tiles;
            m.dpi = paintDpi;
            m.backdrop = panel;
            m.foreground = ink;
            m.highlight = GetSysColor(COLOR_HIGHLIGHT);
            m.contrast = highContrast;
            m.bounds = r;
        }
    }
    if (cached)
    {
        int mode = SaveDC(dc);
        if (mode)
            SetMapMode(dc, MM_TEXT);
        bool copied = mode && BitBlt(dc, left, top, width, height, m.image.context, 0, 0, SRCCOPY);
        if (mode)
            RestoreDC(dc, mode);
        if (!copied)
        {
            m.clear();
            treemap(root.kids, 0, int(root.kids.size()), root.bytes, r);
        }
    }
    for (const auto &[bounds, id] : m.tiles)
    {
        if (!hit(bounds, Enter, id))
            continue;
        const auto &n = dataSet->nodes[id];
        U portion = matchAt(id);
        S detail = selectedType < 0 ? sizeText(n.bytes)
                                    : sizeText(portion) + L" matched of " + sizeText(n.bytes) + L" (" +
                                          percent(portion, n.bytes) + L")";
        hits.back().hint = n.name + L"   /   " + detail + L"   |   Ctrl-click options";
        outline(bounds, highContrast ? ink : RGB(235, 248, 255));
    }
}
