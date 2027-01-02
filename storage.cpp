// SPDX-License-Identifier: MIT OR Apache-2.0
// WinRust Storage | Native Windows scanner, interactive map and regression entry points.

#include <condition_variable>
#include <mutex>
#include <unordered_map>
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <algorithm>
#include <atomic>
#include <dwmapi.h>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>
#include <shlobj.h>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
using namespace std;

// S holds UTF-16 text, U counts logical bytes, and V stores integer indices.
using S = wstring;
using U = unsigned long long;
using V = vector<int>;

// Scan model
// The root is node 0. Parent and child indices survive vector reallocations.
// A file stores its own length and a type index. A folder receives its total after enumeration.
struct Item
{
    S name;
    U bytes = 0;
    int parent = -1;
    bool dir = false;
    V kids;
    int kind = -1;
};

// Registry estimates are independent of the measured bytes in the scanned tree.
struct App
{
    S name, publisher, path;
    U estimate;
};

// A worker builds a private result. The UI adopts it only after a successful scan.
// The largest and review lists reference nodes rather than copying file paths.
struct Data
{
    vector<Item> nodes;
    vector<App> apps;
    V largest, review;
    vector<pair<S, U>> types;
    int skipped = 0, batched = 0;
    DWORD rootError = ERROR_SUCCESS;
};
atomic<bool> stopScan;
atomic<int> files;
atomic<U> total;

// Format display values in binary units. All arithmetic elsewhere uses integer bytes.
S sizeText(U n)
{
    double v = (double)n;
    int i = 0;
    while (i < 6 && v >= (i ? 1023.995 : 1024.0))
    {
        v /= 1024;
        ++i;
    }
    wchar_t s[64];
    swprintf_s(s, L"%.*f %s", i ? 2 : 0, v, L"B\0\0\0KiB\0MiB\0GiB\0TiB\0PiB\0EiB" + i * 4);
    return s;
}

// Append one path component, preserving the separator already present on a drive root.
S join(S a, const S &b)
{
    if (!a.empty() && a.back() != L'\\')
        a += L'\\';
    a += b;
    return a;
}

// Prepare long local and UNC paths for Win32 without adding a second extended prefix.
S extended(const S &p)
{
    if (p.starts_with(L"\\\\?\\"))
        return p;
    return p.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + p.substr(2) : L"\\\\?\\" + p;
}

// Normalize the requested root before starting workers. Return a Windows error code
// so a failed scan can leave the previous map intact.
DWORD resolveFolder(S &p)
{
    if (p.empty())
        return ERROR_BAD_PATHNAME;
    replace(p.begin(), p.end(), L'/', L'\\');
    if (!p.starts_with(L"\\\\?\\"))
    {
        DWORD need = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
        if (!need)
            return ERROR_BAD_PATHNAME;
        S resolved(need, L'\0');
        DWORD n = GetFullPathNameW(p.c_str(), need, resolved.data(), nullptr);
        if (!n || n >= need)
            return ERROR_BAD_PATHNAME;
        resolved.resize(n);
        p = move(resolved);
    }
    DWORD attrs = GetFileAttributesW(extended(p).c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES)
        return GetLastError();
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
        return ERROR_DIRECTORY;
    return ERROR_SUCCESS;
}

// Reconstruct a path on demand. Storing only leaf names saves space on large volumes.
S path(const Data &d, int i)
{
    // Walk parent links twice instead of allocating and copying each intermediate path.
    size_t length = 0;
    for (int j = i; j >= 0; j = d.nodes[j].parent)
    {
        const auto &entry = d.nodes[j];
        length += entry.name.size();
        if (entry.parent >= 0 && !d.nodes[entry.parent].name.ends_with(L'\\'))
            ++length;
    }
    S s(length, L'\0');
    for (; i >= 0; i = d.nodes[i].parent)
    {
        const auto &entry = d.nodes[i];
        length -= entry.name.size();
        copy(entry.name.begin(), entry.name.end(), s.data() + length);
        if (entry.parent >= 0 && !d.nodes[entry.parent].name.ends_with(L'\\'))
            s[--length] = L'\\';
    }
    return s;
}

// Read a string or expanded string. Missing and oversized registry values yield empty text.
S reg(HKEY key, const wchar_t *value)
{
    wchar_t s[4096] = {};
    DWORD len = sizeof(s);
    return RegGetValueW(key, nullptr, value, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, s, &len) == 0 ? s : L"";
}

// Treat unavailable DWORD values as zero, including unknown application sizes.
DWORD number(HKEY key, const wchar_t *value)
{
    DWORD v = 0, len = 4;
    return RegGetValueW(key, nullptr, value, RRF_RT_REG_DWORD, nullptr, &v, &len) == 0 ? v : 0;
}

// Application inventory
// Read both registry views for the machine and current user. A registered uninstall
// command indicates an app entry. The program never executes that command.
void inventory(Data &d)
{
    for (auto hive : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER})
        for (auto view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY})
        {
            HKEY root;
            if (RegOpenKeyExW(hive, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ | view,
                              &root))
                continue;
            wchar_t sub[512];
            for (int i = 0; !stopScan && !RegEnumKeyW(root, i, sub, 512); ++i)
            {
                HKEY k;
                if (RegOpenKeyExW(root, sub, 0, KEY_READ | view, &k))
                    continue;
                auto n = reg(k, L"DisplayName");
                if (!n.empty() && !number(k, L"SystemComponent") && reg(k, L"ParentKeyName").empty() &&
                    !reg(k, L"UninstallString").empty())
                {
                    auto p = reg(k, L"InstallLocation");
                    if (p.size() > 1 && p.front() == L'"' && p.back() == L'"')
                        p = p.substr(1, p.size() - 2);
                    if (!any_of(d.apps.begin(), d.apps.end(), [&](auto &a) { return a.name == n && a.path == p; }))
                        d.apps.push_back({n, reg(k, L"Publisher"), p, 1024ull * number(k, L"EstimatedSize")});
                }
                RegCloseKey(k);
            }
            RegCloseKey(root);
        }
    sort(d.apps.begin(), d.apps.end(),
         [](auto &a, auto &b) { return a.estimate != b.estimate ? a.estimate > b.estimate : a.name < b.name; });
}
using KindMap = unordered_map<int, U>;

// Preview type IDs share the order of Data::types. Each section holds only the
// types present in one of the largest visible top-level groups.
struct LiveTypes
{
    vector<pair<S, U>> types;
    vector<U> totals;
    V order;
    vector<KindMap> sections;
};
int selectedType = -1, previewType = -1, previewOffset = 0;

// A frame contains enough data to draw progress without exposing mutable scanner nodes.
struct Preview
{
    shared_ptr<LiveTypes> breakdown;
    S root, location;
    vector<Item> groups;
    V ids;
    U bytes = 0;
    int done = 0, found = 1, count = 0, skips = 0;
    bool sorting = false;
};

// Protect only the handoff of the latest frame. The UI copies a snapshot before drawing.
mutex displayLock;
Preview live;
U began;

// Parallel directory scan
// Build a parent-first tree, publish bounded map previews, then aggregate directory sizes.
// Start one scan at a time because cancellation and progress counters are shared.
#include "enumeration.h"
bool preferBatches = false;
void scan(Data &d, S root, bool requestBatch = false)
{
    // The group identifies the first directory below the root. Files directly in the
    // root are grouped separately so deep paths still contribute to a single preview block.
    struct Job
    {
        int id, group;
        S folder;
    };
    d.rootError = resolveFolder(root);
    if (d.rootError != ERROR_SUCCESS)
        return;
    const bool useBatch = requestBatch && ntfsFolder(root);
    auto &a = d.nodes;
    a.reserve(32768);
    a.push_back({root, 0, -1, true});
    vector<Job> pending{{0, -1, root}};
    unordered_map<S, int> extensions;
    unordered_map<int, KindMap> groupTypes;
    unordered_map<int, U> sizes;
    // Protect the queue, active worker count and tree mutations with the same lock.
    // An empty queue means completion only once no worker can discover another directory.
    mutex gate;
    condition_variable ready;
    int active = 0, done = 0;
    bool failed = false;
    U nextFrame = 0;
    S last = root;
    // Keep filesystem calls and drawing outside the merge lock.
    // Publish at most one periodic update per 130 ms, plus the first data and final frame.
    // The final call runs after all workers join. Earlier calls run inside the merge lock.
    auto publish = [&](bool sorting) {
        U now = GetTickCount64();
        if (!sorting && now < nextFrame)
            return;
        nextFrame = now + 130;
        Preview frame;
        frame.root = root;
        frame.location = last;
        frame.done = done;
        frame.found = done + int(pending.size()) + active;
        frame.bytes = total.load();
        frame.count = files.load();
        frame.skips = d.skipped;
        frame.sorting = sorting;
        vector<pair<U, int>> top;
        for (auto [id, n] : sizes)
            if (n)
                top.emplace_back(n, id);
        auto limit = min<size_t>(32, top.size());
        partial_sort(top.begin(), top.begin() + limit, top.end(), greater<>());
        // Subtract the visible groups from the total so the Other block accounts for the remainder.
        U rest = frame.bytes;
        for (size_t i = 0; i < limit; i++)
        {
            auto [n, id] = top[i];
            rest -= n;
            frame.groups.push_back({id == 0 ? L"Files in this folder" : a[id].name, n});
        }
        if (rest)
            frame.groups.push_back({L"Other folders", rest});
        frame.breakdown = make_shared<LiveTypes>();
        auto &bt = *frame.breakdown;
        bt.types = d.types;
        for (int i = 0; i < int(d.types.size()); ++i)
        {
            bt.order.push_back(i);
            bt.totals.push_back(d.types[i].second);
        }
        sort(bt.order.begin(), bt.order.end(), [&](int i, int j) {
            return bt.totals[i] != bt.totals[j] ? bt.totals[i] > bt.totals[j] : bt.types[i].first < bt.types[j].first;
        });
        for (size_t i = 0; i < limit; ++i)
            bt.sections.push_back(groupTypes[top[i].second]);
        frame.ids.resize(frame.groups.size());
        iota(frame.ids.begin(), frame.ids.end(), 0);
        lock_guard lock(displayLock);
        live = move(frame);
    };
    // Workers take one directory at a time and enumerate outside the lock. Local batches
    // limit contention while still showing progress inside a very large directory.
    auto work = [&] {
        try
        {
            vector<U> block;
            vector<Item> batch;
            batch.reserve(512);
            for (;;)
            {
                Job job;
                {
                    unique_lock lock(gate);
                    ready.wait(lock, [&] { return failed || stopScan || !pending.empty() || active == 0; });
                    if (failed || stopScan || pending.empty())
                        return;
                    job = move(pending.back());
                    pending.pop_back();
                    ++active;
                }
                int skipped = 0;
                bool batched = false;
                // Commit a batch as a unit. Only the last batch retires this directory from active work.
                auto merge = [&](bool finished) {
                    lock_guard lock(gate);
                    U bytes = 0;
                    int count = 0;
                    bool spawned = false;
                    // Group mappings stay stable until the batch releases the lock.
                    auto &section = groupTypes[max(0, job.group)];
                    int lastKind = -1;
                    bool review = false;
                    U *sectionBytes = nullptr;
                    auto &kids = a[job.id].kids;
                    if (kids.empty())
                        kids.reserve(batch.size());
                    // Append parents before their children. The final reverse pass depends on this ordering.
                    for (auto &entry : batch)
                    {
                        int j = int(a.size());
                        a[job.id].kids.push_back(j);
                        a.push_back(move(entry));
                        auto &node = a.back();
                        if (node.dir)
                        {
                            pending.push_back({j, job.id ? job.group : j, join(job.folder, node.name)});
                            spawned = true;
                        }
                        else
                        {
                            bytes += node.bytes;
                            ++count;
                            auto dot = node.name.rfind(L'.');
                            S e = dot == S::npos ? L"No extension" : node.name.substr(dot);
                            if (dot != S::npos)
                            {
                                for (auto &ch : e)
                                {
                                    if (ch >= 128)
                                    {
                                        CharLowerBuffW(e.data(), DWORD(e.size()));
                                        break;
                                    }
                                    if (ch >= L'A' && ch <= L'Z')
                                        ch += 32;
                                }
                            }
                            // Common runs of one extension need only one pair of hash lookups.
                            if (lastKind < 0 || d.types[lastKind].first != e)
                            {
                                auto [it, added] = extensions.try_emplace(e, int(d.types.size()));
                                if (added)
                                    d.types.emplace_back(e, 0);
                                lastKind = it->second;
                                sectionBytes = &section[lastKind];
                                review = e == L".tmp" || e == L".dmp" || e == L".bak" || e == L".log" || e == L".old";
                            }
                            node.kind = lastKind;
                            d.types[lastKind].second += node.bytes;
                            *sectionBytes += node.bytes;
                            if (review)
                                d.review.push_back(j);
                        }
                    }
                    batch.clear();
                    files += count;
                    total += bytes;
                    d.skipped += skipped;
                    skipped = 0;
                    if (bytes)
                        sizes[max(0, job.group)] += bytes;
                    if (finished)
                    {
                        --active;
                        if (batched)
                            ++d.batched;
                        ++done;
                    }
                    if ((count && files.load() == count) || GetTickCount64() >= nextFrame)
                    {
                        last = job.folder;
                        nextFrame = 0;
                        publish(false);
                    }
                    if (spawned || !active || stopScan)
                        ready.notify_all();
                };
                auto accept = [&](const wchar_t *n, size_t length, DWORD attributes, U bytes) {
                    if ((length == 1 && n[0] == L'.') || (length == 2 && n[0] == L'.' && n[1] == L'.'))
                        return;
                    if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
                    {
                        ++skipped;
                        return;
                    }
                    bool dir = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                    batch.push_back({S(n, length), dir ? 0 : bytes, job.id, dir});
                    if (batch.size() == 512)
                        merge(false);
                };
                DWORD error = ERROR_SUCCESS;
                batched = useBatch && readDirectoryBatch(job.folder, block, accept, error);
                if (!batched && !stopScan)
                {
                    WIN32_FIND_DATAW fd;
                    HANDLE h = FindFirstFileExW(join(extended(job.folder), L"*").c_str(), FindExInfoBasic, &fd,
                                                FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
                    if (h == INVALID_HANDLE_VALUE)
                    {
                        error = GetLastError();
                        if (error == ERROR_FILE_NOT_FOUND)
                            error = ERROR_SUCCESS;
                    }
                    else
                    {
                        unique_ptr<void, decltype(&FindClose)> handle(h, FindClose);
                        do
                        {
                            accept(fd.cFileName, wcslen(fd.cFileName), fd.dwFileAttributes,
                                   (U(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow);
                        } while (!stopScan && FindNextFileW(h, &fd));
                        error = GetLastError();
                        if (error == ERROR_NO_MORE_FILES)
                            error = ERROR_SUCCESS;
                    }
                }
                if (!stopScan && error)
                {
                    if (!job.id)
                        d.rootError = error;
                    ++skipped;
                }
                merge(true);
            }
        }
        catch (...)
        {
            lock_guard lock(gate);
            failed = true;
            ready.notify_all();
        }
    };
    {
        // The calling thread also scans. Leaving this scope joins the remaining workers
        // before the final sort reads their results.
        vector<jthread> pool;
        unsigned threads = clamp(thread::hardware_concurrency(), 2u, 6u);
        for (unsigned i = 1; i < threads; i++)
            pool.emplace_back(work);
        work();
    }
    if (failed)
        throw bad_alloc();
    if (d.rootError)
        return;
    if (stopScan)
        return;
    publish(true);
    // Walk backwards so every child has a final size before its parent sorts and sums it.
    auto bySize = [&](int i, int j) { return a[i].bytes > a[j].bytes; };
    // Retain at most 1000 indices. The smallest retained file stays at the heap root.
    constexpr size_t cap = 1000;
    auto &ranked = d.largest;
    ranked.reserve(min(cap, a.size()));
    for (int i = int(a.size()) - 1; i >= 0 && !stopScan; --i)
    {
        if (a[i].dir)
            sort(a[i].kids.begin(), a[i].kids.end(), bySize);
        else if (ranked.size() < cap)
        {
            ranked.push_back(i);
            if (ranked.size() == cap)
                make_heap(ranked.begin(), ranked.end(), bySize);
        }
        else if (a[i].bytes > a[ranked.front()].bytes)
        {
            pop_heap(ranked.begin(), ranked.end(), bySize);
            ranked.back() = i;
            push_heap(ranked.begin(), ranked.end(), bySize);
        }
        if (i)
            a[a[i].parent].bytes += a[i].bytes;
    }
    if (stopScan)
        return;
    sort(ranked.begin(), ranked.end(), bySize);
    sort(d.review.begin(), d.review.end(), bySize);
}

// Window state and coordinates
// The UI thread owns the displayed result. Screen pixels are converted to the same
// 96-DPI coordinate system used by the layout and hit-testing functions.
HWND win;
int keepList = -1, keepType = -1;
int screenDpi = 96, paintDpi = 96, focusHit = -1;

// Convert a layout distance to physical pixels for Windows APIs.
int px(int x)
{
    return MulDiv(x, paintDpi, 96);
}

// Convert a physical distance back to layout units at the current drawing scale.
int dip(int x)
{
    return MulDiv(x, 96, paintDpi);
}

// Convert both coordinates after Windows has translated them to client space.
POINT logical(POINT p)
{
    return {dip(p.x), dip(p.y)};
}

// Return client pixels before converting a popup position to screen coordinates.
POINT pixels(POINT p)
{
    return {px(p.x), px(p.y)};
}

// Unpack signed mouse coordinates. Dragging outside the client area can produce negatives.
POINT mousePoint(LPARAM l)
{
    return logical({(short)LOWORD(l), (short)HIWORD(l)});
}

unique_ptr<Data> dataSet = make_unique<Data>();
thread worker, reportThread;

// The worker publishes this pointer before setting resultReady. The UI joins the worker
// before taking ownership, even when the timer delivers the completion notification.
unique_ptr<Data> completedScan;
atomic<bool> resultReady = false;
void resetInteraction();

bool busy = false, appsBusy = false;

// Keep existing shortcuts stable. Duplicates reuses the former file-types page ID.
// current indexes nodes, chosen indexes apps, and hover indexes the current hit list.
int page = 0, current = 0, scroll = 0, rows = 0, hover = -1, chosen = -1;
S status = L"Choose a drive or folder to see what takes up space.", filter;
V visibleApps;

// Queue a repaint so several input events can share a frame.
void redraw()
{
    InvalidateRect(win, nullptr, FALSE);
}

// Filter the inventory by name or publisher. Reset selection to avoid acting on a hidden row.
void refreshApps()
{
    visibleApps.clear();
    for (int i = 0; i < (int)dataSet->apps.size(); ++i)
    {
        auto &a = dataSet->apps[i];
        S label = a.name + L" " + a.publisher;
        if (filter.empty() || FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | NORM_IGNORECASE, label.c_str(),
                                              -1, filter.c_str(), -1, nullptr, nullptr, nullptr, 0) >= 0)
            visibleApps.push_back(i);
    }
    chosen = -1;
    scroll = 0;
}

// An empty path requests the application inventory. Otherwise launch a disk scan.
// Keep the last good result visible to the UI until the replacement is ready.
void start(S p)
{
    if (busy || reportThread.joinable())
        return;
    began = GetTickCount64();
    previewType = -1;
    previewOffset = 0;
    live = Preview{};
    live.root = live.location = p;
    appsBusy = p.empty();
    busy = true;
    files = 0;
    total = 0;
    stopScan = false;
    resetInteraction();
    resultReady = false;
    if (!SetTimer(win, 1, 100, nullptr))
    {
        busy = false;
        status = L"Could not create scan timer.";
        redraw();
        return;
    }
    try
    {
        worker = thread([p, fast = preferBatches] {
            try
            {
                auto result = make_unique<Data>();
                if (p.empty())
                    inventory(*result);
                else
                    scan(*result, p, fast);
                completedScan = move(result);
            }
            catch (...)
            {
                completedScan.reset();
            }
            // Ownership stays with the process if the window closes or posting fails.
            resultReady.store(true, memory_order_release);
            PostMessageW(win, WM_APP + 1, 0, 0);
        });
    }
    catch (...)
    {
        KillTimer(win, 1);
        busy = false;
        status = L"Could not start a scan worker.";
    }
    redraw();
}

// Open a Windows Settings page. Windows handles any subsequent app removal.
void openSettings(const wchar_t *uri)
{
    if ((INT_PTR)ShellExecuteW(win, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL) <= 32)
        MessageBoxW(win, L"Windows could not open Settings.", L"Storage", MB_OK);
}

// Ask the shell to select the item in its containing folder without launching the file.
void reveal(S p)
{
    PIDLIST_ABSOLUTE id = ILCreateFromPathW(p.c_str());
    if (!id || FAILED(SHOpenFolderAndSelectItems(id, 0, nullptr, 0)))
        MessageBoxW(win, L"Could not show this item in Explorer.", L"Storage", MB_OK);
    ILFree(id);
}

// Restrict the folder picker to filesystem paths the directory scanner can enumerate.
void choose()
{
    IFileOpenDialog *dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
        return;
    dlg->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetOkButtonLabel(L"Scan folder");
    if (SUCCEEDED(dlg->Show(win)))
    {
        IShellItem *item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)))
        {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
            {
                start(p);
                CoTaskMemFree(p);
            }
            item->Release();
        }
    }
    dlg->Release();
}

using C = COLORREF;
C actionText = RGB(10, 16, 24);
C bg = RGB(15, 19, 25), panel = RGB(25, 31, 40), muted = RGB(160, 175, 192), ink = RGB(242, 247, 253),
  mint = RGB(99, 227, 191), hot = RGB(44, 59, 73);
C colors[] = {RGB(22, 116, 117), RGB(62, 90, 166), RGB(119, 73, 161), RGB(166, 78, 65),
              RGB(24, 107, 151), RGB(81, 91, 153), RGB(144, 99, 40)};
HDC dc;
// One display-compatible surface per role. Never delete a selected GDI bitmap.
struct Surface
{
    HDC context = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    int w = 0, h = 0;
    void clear()
    {
        if (context && original)
            SelectObject(context, original);
        if (context)
            DeleteDC(context);
        if (bitmap)
            DeleteObject(bitmap);
        context = nullptr;
        bitmap = nullptr;
        original = nullptr;
        w = h = 0;
    }
    ~Surface()
    {
        clear();
    }
    bool ensure(HDC reference, int width, int height)
    {
        if (context && width == w && height == h)
            return true;
        clear();
        if (width <= 0 || height <= 0)
            return false;
        context = CreateCompatibleDC(reference);
        if (context)
            bitmap = CreateCompatibleBitmap(reference, width, height);
        if (bitmap)
            original = SelectObject(context, bitmap);
        if (!original)
        {
            clear();
            return false;
        }
        w = width;
        h = height;
        return true;
    }
} frameBuffer;
HFONT fonts[4];

// Drawing and interaction
// Each paint builds an ordered list of actionable rectangles. The meaning of id
// depends on action, for example a node, extension, application or tab index.
struct Hit
{
    RECT r;
    int action, id;
    S hint;
};
vector<Hit> hits;

// Discard rectangles belonging to a previous frame before a view or scan changes.
void resetInteraction()
{
    focusHit = -1;
    hits.clear();
    hover = -1;
}

enum
{
    Tab,
    Drive,
    Browse,
    Cancel,
    Enter,
    Up,
    Select,
    Remove,
    Rescan,
    Settings,
    Analyze,
    Clear,
    Show,
    LayoutMenu,
    PickType,
    Options,
    CompareCopies,
    FullView,
    Export
};

// Fill a rectangle and release the short-lived GDI brush.
void box(RECT r, C c)
{
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// Draw a single clipped line. Treat ampersands in file names as literal characters.
void label(RECT r, const S &t, C c = ink, int f = 0, int align = DT_LEFT)
{
    SelectObject(dc, fonts[f]);
    SetTextColor(dc, c);
    DrawTextW(dc, t.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

// Register a target in draw order and tell the caller whether to paint its hover state.
bool hit(RECT r, int act, int i = 0, S hint = L"")
{
    hits.push_back({r, act, i, move(hint)});
    return hover == (int)hits.size() - 1;
}

// Use a shared rectangle for both rendering and pointer input.
bool highContrast = false;
void outline(RECT area, C color)
{
    SetDCBrushColor(dc, color);
    FrameRect(dc, &area, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void button(int x, int y, int w, S t, int act, int id = 0, bool accent = false)
{
    RECT r{x, y, x + w, y + 36};
    bool over = hit(r, act, id);
    if (highContrast)
    {
        box(r, accent || over ? GetSysColor(COLOR_HIGHLIGHT) : bg);
        outline(r, ink);
        label(r, t, accent || over ? GetSysColor(COLOR_HIGHLIGHTTEXT) : ink, 1, DT_CENTER);
        return;
    }
    box(r, accent ? (over ? muted : mint) : (over ? hot : panel));
    label(r, t, accent ? actionText : ink, 1, DT_CENTER);
}
S digits(U);

// This structure is saved as a binary registry value. Version the value name if its
// layout changes. Each pane orientation remembers its own divider percentage.
struct LayoutPrefs
{
    DWORD stacked = 0, across = 44, down = 40, tiles = 0;
    DWORD &fraction()
    {
        return stacked ? down : across;
    }
    bool valid() const
    {
        return stacked <= 1 && tiles <= 2 && across >= 10 && across <= 90 && down >= 10 && down <= 90;
    }
} layout;
bool dragSplit = false, testingUI = false;
RECT mapArea{}, divider{}, listArea{};
constexpr auto layoutKey = L"Software\\Bellum Labs\\WinRust Storage";

// Accept only a complete, validated settings record. Otherwise keep the defaults.
void loadLayout()
{
    LayoutPrefs saved;
    DWORD len = sizeof(saved);
    if (RegGetValueW(HKEY_CURRENT_USER, layoutKey, L"Layout1", RRF_RT_REG_BINARY, nullptr, &saved, &len) ==
            ERROR_SUCCESS &&
        len == sizeof(saved) && saved.valid())
        layout = saved;
}

// Persist layout choices only. Automated UI tests must leave user preferences alone.
void saveLayout()
{
    if (!testingUI &&
        RegSetKeyValueW(HKEY_CURRENT_USER, layoutKey, L"Layout1", REG_BINARY, &layout, sizeof(layout)) != ERROR_SUCCESS)
        status = L"Layout changed for this session. Windows could not save the preference.";
}
C accent = RGB(93, 235, 196), faded = RGB(35, 43, 55);

// Keep small nonzero matches distinguishable from zero and partial matches from 100%.
#include "appearance.h"
#include "duplicates.h"
#include "reports.h"
S percent(U value, U sum)
{
    if (!value || !sum)
        return L"0%";
    if (value == sum)
        return L"100%";
    double x = 100. * value / sum;
    if (x < 0.1)
        return L"<0.1%";
    if (x > 99.9)
        return L">99.9%";
    wchar_t b[32];
    swprintf_s(b, L"%.1f%%", x);
    return b;
}

// File type panel
// Cache the current folder breakdown separately from the scan-wide selected-type totals.
struct TypeView
{
    int folder = -1, offset = 0, cached = -2;
    vector<U> totals, matched;
    V order, filtered;
    S query;
};
TypeView tv;
RECT typeArea{};
S typeQuery;

// Reserve the right rail for file types before dividing the remaining area into panes.
int contentWidth(int w)
{
    return w - clamp(w / 5, 216, 294) - 14;
}

// Changing folders rebuilds the ranked extension list. Changing the selected extension
// recomputes matching bytes once for the whole tree so navigation can reuse them.
void prepareTypes()
{
    auto &d = *dataSet;
    if (tv.folder != current)
    {
        tv.folder = current;
        tv.offset = 0;
        tv.totals.assign(d.types.size(), 0);
        tv.order.clear();
        tv.query.clear();
        if (!current)
        {
            for (int i = 0; i < int(d.types.size()); ++i)
            {
                tv.totals[i] = d.types[i].second;
                tv.order.push_back(i);
            }
        }
        else
        {
            V stack{current};
            vector<bool> seen(d.types.size());
            while (!stack.empty())
            {
                int parent = stack.back();
                stack.pop_back();
                for (int id : d.nodes[parent].kids)
                {
                    auto &x = d.nodes[id];
                    if (x.dir)
                        stack.push_back(id);
                    else if (x.kind >= 0)
                    {
                        if (!seen[x.kind])
                        {
                            seen[x.kind] = true;
                            tv.order.push_back(x.kind);
                        }
                        tv.totals[x.kind] += x.bytes;
                    }
                }
            }
        }
        sort(tv.order.begin(), tv.order.end(), [&](int a, int b) {
            return tv.totals[a] != tv.totals[b] ? tv.totals[a] > tv.totals[b] : d.types[a].first < d.types[b].first;
        });
    }
    if (tv.cached != selectedType)
    {
        tv.cached = selectedType;
        tv.matched.clear();
        if (selectedType >= 0)
        {
            // Parents precede children. One reverse pass handles every depth without further disk reads.
            tv.matched.resize(d.nodes.size(), 0);
            for (int i = int(d.nodes.size()) - 1; i > 0; --i)
            {
                auto &x = d.nodes[i];
                if (!x.dir && x.kind == selectedType)
                    tv.matched[i] = x.bytes;
                if (tv.matched[i])
                    tv.matched[x.parent] += tv.matched[i];
            }
        }
    }
}
vector<U> liveMatch;

// Preview IDs index visible groups. Completed-map IDs index the full scan tree.
U matchAt(int i, bool preview = false)
{
    auto &v = preview ? liveMatch : tv.matched;
    return i >= 0 && i < int(v.size()) ? v[i] : 0;
}

// Use the same panel for live and completed results. Ranking and search change row
// order, so bind each click to the underlying type ID instead of the row number.
void typePanel(int w, int h, int top, const vector<pair<S, U>> &types, const V &order, const vector<U> &totals, U sum,
               int active, int &offset)
{
    int x = contentWidth(w) - 10, r = w - 24, end = h - 53;
    typeArea = {x, top, r, end};
    box(typeArea, panel);
    label({x + 10, top, r - 68, top + 32}, tr(L"File types", L"Типы файлов", L"Tipos de archivo"), ink, 1);
    bool filtering = active >= 0 && active < int(types.size());
    if (filtering)
    {
        RECT clear{r - 64, top + 2, r - 4, top + 31};
        if (hit(clear, PickType, -1, tr(L"Clear file type", L"Снять выделение", L"Borrar selección")))
            box(clear, hot);
        label(clear, tr(L"Clear", L"Сброс", L"Borrar"), accent, 1, DT_CENTER);
    }
    else
        label({r - 73, top, r - 10, top + 32}, digits(order.size()), muted, 0, DT_RIGHT);
    int y = top + 33;
    if (filtering)
    {
        label({x + 10, y, r - 80, y + 23}, types[active].first, accent, 1);
        label({r - 80, y, r - 10, y + 23}, percent(totals[active], sum), accent, 1, DT_RIGHT);
        label({x + 10, y + 22, r - 6, y + 44}, sizeText(totals[active]) + L" matched", ink);
        y += 48;
    }
    else
    {
        label({x + 10, y, r - 3, y + 25},
              tr(L"Click a type to highlight", L"Выберите тип файлов", L"Elige un tipo de archivo"), muted);
        y += 30;
    }
    auto &found = tv.filtered;
    bool search = !busy && !typeQuery.empty();
    if (!busy)
    {
        RECT field{x + 7, y, r - 7, y + 29};
        box(field, bg);
        label({x + 13, y, r - 12, y + 29},
              search ? typeQuery : tr(L"Type to find extension", L"Поиск расширения", L"Buscar extensión"),
              search ? ink : muted);
        if (search)
        {
            RECT clearText{r - 38, y, r - 7, y + 29};
            box(clearText, bg);
            if (hit(clearText, PickType, -2, tr(L"Clear search", L"Очистить поиск", L"Borrar búsqueda")))
                box(clearText, hot);
            label(clearText, L"\u00d7", accent, 1, DT_CENTER);
            if (tv.query != typeQuery)
            {
                tv.query = typeQuery;
                found.clear();
                for (int id : order)
                    if (FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | NORM_IGNORECASE,
                                        types[id].first.c_str(), -1, typeQuery.c_str(), -1, nullptr, nullptr, nullptr,
                                        0) >= 0)
                        found.push_back(id);
            }
        }
        y += 34;
    }
    const auto &items = search ? found : order;
    int count = int(items.size()), visible = max(1, (end - y) / 36);
    if (keepType >= 0)
        offset = max(offset, keepType - visible + 1);
    offset = clamp(offset, 0, max(0, count - visible));
    if (!count)
        label({x + 10, y, r - 6, y + 36},
              busy     ? L"Discovering..."
              : search ? tr(L"No matching types", L"Нет совпадений", L"Sin resultados")
                       : tr(L"No files", L"Нет файлов", L"Sin archivos"),
              muted);
    for (int k = 0; k < visible && k + offset < count; k++)
    {
        int id = items[offset + k], a = y + 36 * k;
        U bytes = totals[id];
        RECT row{x + 3, a, r - 5, a + 34};
        bool over = hit(row, PickType, id,
                        types[id].first + L"    /    " + sizeText(bytes) + L"    /    " + percent(bytes, sum));
        bool on = id == active;
        if (over || on)
            box(row, on ? selectedPanel : hot);
        label({x + 10, a, r - 103, a + 29}, types[id].first, on ? accent : ink, 1);
        label({r - 104, a, r - 10, a + 29}, sizeText(bytes), on ? accent : muted, 0, DT_RIGHT);
        box({x + 10, a + 30, r - 10, a + 33}, bg);
        if (bytes && sum)
            box({x + 10, a + 30, x + 10 + max(1, int(double(bytes) / sum * (r - x - 20))), a + 33},
                on ? accent : RGB(69, 156, 163));
    }
    if (count > visible)
    {
        int track = visible * 36, thumb = max(10, track * visible / count),
            pos = y + int(double(offset) * (track - thumb) / (count - visible));
        box({r - 4, pos, r - 1, pos + thumb}, muted);
    }
}

// Compute nonoverlapping list, divider and map rectangles, preserving usable pane minimums.
void arrange(int w, int h, int top)
{
    const int gap = 18;
    int end = h - 53;
    listArea = {24, top, w - 24, end};
    mapArea = listArea;
    if (layout.stacked)
    {
        int span = max(2, end - top - gap);
        int low = min(84, span / 2);
        int y = top + clamp(int(span * layout.down / 100), low, span - low);
        listArea.bottom = y;
        mapArea.top = y + gap;
        divider = {24, y, w - 24, y + gap};
    }
    else
    {
        int span = max(2, w - 48 - gap);
        int x = 24 + clamp(int(span * layout.across / 100), min(260, span / 2), span - min(170, span / 2));
        listArea.right = x;
        mapArea.left = x + gap;
        divider = {x, top, x + gap, end};
    }
    int x = (divider.left + divider.right) / 2, y = (divider.top + divider.bottom) / 2;
    if (layout.stacked)
        box({x - 32, y - 2, x + 32, y + 2}, dragSplit ? mint : muted);
    else
        box({x - 2, y - 32, x + 2, y + 32}, dragSplit ? mint : muted);
}

// Convert the pointer position to a percentage so the layout survives window resizing.
void moveSplit(POINT p)
{
    RECT client;
    GetClientRect(win, &client);
    client.right = dip(client.right);
    client.bottom = dip(client.bottom);
    int span = layout.stacked ? int(client.bottom) - 53 - listArea.top - 18 : contentWidth(client.right) - 66;
    int offset = layout.stacked ? p.y - listArea.top - 9 : p.x - 33;
    layout.fraction() = clamp(offset * 100 / max(1, span), 10, 90);
    hover = -1;
    redraw();
}

// Offer independent choices for pane placement and the direction of treemap splits.
#include "display.h"
bool controllerEnabled = true;
void watchController(bool active);
const wchar_t *controllerLabel();
void showChoices(HMENU menu, int target);
void layoutMenu(POINT pt, bool pad = false, int selected = 0)
{
    HMENU menu = CreatePopupMenu();
    auto option = [&](int n, const wchar_t *s, bool checked) {
        AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0), n, s);
    };
    if (!busy)
    {
        option(1, tr(L"Horizontal   |   Side by side", L"Рядом", L"Lado a lado"), !layout.stacked);
        option(2, tr(L"Vertical   |   Stacked", L"Друг над другом", L"Apilados"), layout.stacked);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    option(30, tr(L"Fullscreen   F11", L"На весь экран   F11", L"Pantalla completa   F11"),
           displayPrefs.fullscreen != 0);
    option(31, tr(L"Desktop   100%", L"Стандартный   100%", L"Escritorio   100%"), displayPrefs.zoom() == 100);
    option(32, tr(L"Handheld   125%", L"Портативный   125%", L"Portátil   125%"), displayPrefs.zoom() == 125);
    option(33, tr(L"Large   150%", L"Крупный   150%", L"Grande   150%"), displayPrefs.zoom() == 150);
    if (!busy)
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        option(3, tr(L"Automatic tiles", L"Авторазбиение", L"Mosaico automático"), layout.tiles == 0);
        option(4, tr(L"Horizontal strips", L"Горизонтальные полосы", L"Franjas horizontales"), layout.tiles == 1);
        option(5, tr(L"Vertical strips", L"Вертикальные полосы", L"Franjas verticales"), layout.tiles == 2);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 6, tr(L"Reset layout", L"Сбросить вид", L"Restablecer vista"));
        option(7, tr(L"Batch NTFS reads", L"Пакетное чтение NTFS", L"Lectura NTFS por lotes"), preferBatches);
        option(8, controllerLabel(), controllerEnabled);
        addPreferences(menu);
    }
    if (pad)
    {
        showChoices(menu, -1);
        return;
    }
    int cmd = selected ? selected : TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(menu);
    if (!cmd)
        return;
    if (cmd >= 30 && cmd <= 33)
    {
        changeDisplay(cmd);
        return;
    }
    if (cmd == 8)
    {
        controllerEnabled = !controllerEnabled;
        DWORD value = controllerEnabled;
        if (!testingUI && RegSetKeyValueW(HKEY_CURRENT_USER, layoutKey, L"Controller", REG_DWORD, &value,
                                          sizeof(value)) != ERROR_SUCCESS)
            status = L"Controller input changed for this session. Windows could not save the preference.";
        watchController(GetFocus() == win);
        redraw();
        return;
    }
    if (cmd == 7)
    {
        preferBatches = !preferBatches;
        status = tr(L"Scan mode changed for the next scan.", L"Режим изменён для следующего поиска.",
                    L"Nuevo modo para el próximo análisis.");
        redraw();
        return;
    }
    if (cmd >= 10)
    {
        if (cmd >= 20)
            language = cmd - 20;
        else
            appearance = cmd - 10;
        preferences(true);
        applyAppearance();
        resetInteraction();
        redraw();
        return;
    }
    if (cmd <= 2)
        layout.stacked = cmd - 1;
    else if (cmd <= 5)
        layout.tiles = cmd - 3;
    else
        layout = {};
    saveLayout();
    hits.clear();
    hover = -1;
    redraw();
}

// Remember the parent node and scroll offset on descent so Up restores the previous row.
struct Location
{
    int folder, offset;
    bool fromMap = false;
};
vector<Location> historyRows;

// On success the clipboard takes ownership of the movable buffer. Free it on failure.
bool clipboardText(const S &s)
{
    SIZE_T bytes = (s.size() + 1) * sizeof(wchar_t);
    auto mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
        return false;
    void *ptr = GlobalLock(mem);
    if (!ptr)
    {
        GlobalFree(mem);
        return false;
    }
    memcpy(ptr, s.c_str(), bytes);
    GlobalUnlock(mem);
    if (!OpenClipboard(win))
    {
        GlobalFree(mem);
        return false;
    }
    bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
    CloseClipboard();
    if (!ok)
        GlobalFree(mem);
    return ok;
}
void run(int, int);

// Build the native menu from the item kind and which navigation actions are possible.
HMENU itemCommands(bool dir, int id)
{
    HMENU m = CreatePopupMenu();
    if (dir)
        AppendMenuW(m, MF_STRING, 1, tr(L"Explore in disk map", L"Открыть на карте", L"Explorar en el mapa"));
    AppendMenuW(m, MF_STRING, 2, tr(L"Show in Explorer", L"Показать в Проводнике", L"Mostrar en el Explorador"));
    AppendMenuW(m, MF_STRING, 3, tr(L"Copy full path", L"Копировать полный путь", L"Copiar ruta completa"));
    AppendMenuW(m, MF_STRING, 4, tr(L"Copy name", L"Копировать имя", L"Copiar nombre"));
    AppendMenuW(m, MF_STRING, 5, tr(L"Copy size in bytes", L"Копировать размер в байтах", L"Copiar tamaño en bytes"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 6, tr(L"Details", L"Сведения", L"Detalles"));
    if (id)
        AppendMenuW(m, MF_STRING, 7,
                    tr(L"Show parent in disk map", L"Показать родительскую папку", L"Mostrar carpeta superior"));
    if (current && page == 0)
        AppendMenuW(m, MF_STRING, 8, tr(L"Return to scan root", L"В корень сканирования", L"Volver al inicio"));
    return m;
}

// The native popup runs a nested message loop. Recheck the active dataset before
// using the selected node because another scan can finish while the menu is open.
// Hidden navigation tests capture the requested node without opening a modal menu.
int testMenuNode = -1, testDrive = -1;
void itemMenu(int id, POINT pt, bool pad = false, int selected = 0)
{
    if (testingUI && !pad)
    {
        testMenuNode = id;
        return;
    }
    if (busy || id < 0 || id >= int(dataSet->nodes.size()))
        return;
    auto before = dataSet.get();
    HMENU m = itemCommands(before->nodes[id].dir, id);
    if (pad)
    {
        showChoices(m, id);
        return;
    }
    int cmd = selected ? selected : TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(m);
    if (!cmd || busy || before != dataSet.get())
        return;
    auto &n = before->nodes[id];
    S p = path(*before, id);
    if (cmd == 1)
    {
        page = 0;
        if (id != current)
            run(Enter, id);
    }
    if (cmd == 2)
        reveal(p);
    if (cmd >= 3 && cmd <= 5)
    {
        bool ok = clipboardText(cmd == 3 ? p : cmd == 4 ? n.name : to_wstring(n.bytes));
        if (!ok)
            MessageBoxW(win, L"Clipboard unavailable.", L"Storage", MB_OK);
    }
    if (cmd == 6)
    {
        S msg = p + L"\n\nLogical size   " + sizeText(n.bytes) + L"   (" + digits(n.bytes) + L" bytes)";
        if (n.dir)
            msg += L"\nDirect children   " + digits(n.kids.size());
        MessageBoxW(win, msg.c_str(), L"Scan details", MB_OK);
    }
    if (cmd == 7 || cmd == 8)
    {
        current = cmd == 7 ? n.parent : 0;
        page = scroll = 0;
        historyRows.clear();
    }
    hover = -1;
    hits.clear();
    redraw();
}

#include "treemap.h"

// Group decimal digits for the file counters and details view.
S digits(U v)
{
    S t = to_wstring(v);
    for (int i = int(t.size()) - 3; i > 0; i -= 3)
        t.insert(i, L",");
    return t;
}

// Show elapsed time in minutes and seconds from the monotonic scan clock.
S durationText(U ms)
{
    wchar_t s[80];
    swprintf_s(s, L"%02llu:%02llu", ms / 60000, (ms / 1000) % 60);
    return s;
}

// Copy the latest published frame, then paint without holding the scanner lock.
// The unknown number of undiscovered directories makes progress indeterminate.
bool showingPrompts();
void drawLive(int w, int h)
{
    Preview p;
    {
        lock_guard lock(displayLock);
        p = live;
    }
    U elapsed = GetTickCount64() - began;
    label({156, 15, w - 184, 57},
          stopScan    ? L"Stopping..."
          : p.sorting ? tr(L"Finishing results", L"Подготовка итогов", L"Finalizando")
                      : tr(L"Scanning   /   ", L"Сканирование   /   ", L"Analizando   /   ") + p.root,
          mint, 1);
    int col = (w - 48) / 4;
    auto stat = [&](int i, S caption, S value) {
        int x = 24 + i * col;
        box({x, 78, x + col - 6, 161}, panel);
        label({x + 14, 84, x + col - 16, 110}, caption, muted, 1);
        label({x + 14, 108, x + col - 14, 153}, value, ink, 2);
    };
    stat(0, tr(L"Files found", L"Найдено файлов", L"Archivos"), digits(p.count));
    stat(1, tr(L"Size found", L"Объём", L"Tamaño"), sizeText(p.bytes));
    stat(2, tr(L"Files / second", L"Файлов в секунду", L"Archivos por segundo"),
         digits(U(p.count) * 1000 / max<U>(1, elapsed)));
    stat(3, tr(L"Elapsed", L"Прошло", L"Tiempo"), durationText(elapsed));
    int len = w - 48;
    box({24, 174, w - 24, 180}, hot);
    int offset = int((elapsed % 2400) * 2 * (len - len / 4) / 2400);
    int left = 24 + min(offset, 2 * (len - len / 4) - offset);
    if (p.sorting)
        box({24, 174, w - 24, 180}, mint);
    else
        box({left, 174, left + len / 4, 180}, mint);
    int split = w * 40 / 100;
    label({24, 188, split, 224}, tr(L"Folders by size so far", L"Папки по размеру", L"Carpetas por tamaño"), ink, 1);
    label({split + 18, 188, w - 24, 224},
          digits(p.done) + L" checked   /   " + digits(p.found - p.done) + L" pending   /   " + digits(p.skips) +
              L" skipped",
          muted, 0, DT_RIGHT);
    arrange(contentWidth(w), h, 228);
    LiveTypes empty;
    const auto &bt = p.breakdown ? *p.breakdown : empty;
    typePanel(w, h, 228, bt.types, bt.order, bt.totals, p.bytes, previewType, previewOffset);
    liveMatch.assign(p.groups.size(), 0);
    if (previewType >= 0 && previewType < int(bt.types.size()))
    {
        U rem = bt.totals[previewType];
        for (size_t i = 0; i < bt.sections.size(); ++i)
        {
            auto it = bt.sections[i].find(previewType);
            if (it != bt.sections[i].end())
            {
                liveMatch[i] = it->second;
                rem -= it->second;
            }
        }
        if (p.groups.size() > bt.sections.size())
            liveMatch.back() = rem;
    }
    split = listArea.right;
    RECT r = mapArea;
    box(r, panel);
    if (!p.bytes)
        label(r, tr(L"Discovering folders...", L"Поиск папок...", L"Buscando carpetas..."), muted, 1, DT_CENTER);
    else
        treemap(p.ids, 0, int(p.ids.size()), p.bytes, r, &p.groups);
    for (int i = 0; i < int(p.groups.size()) && 228 + 40 * (i + 1) <= listArea.bottom; ++i)
    {
        int y = 228 + 40 * i;
        auto &g = p.groups[i];
        box({24, y, split, y + 37}, panel);
        box({24, y, 29, y + 37}, previewType < 0 ? colors[i % 7] : liveMatch[i] ? accent : faded);
        label({38, y, split - 110, y + 37}, g.name);
        label({split - 108, y, split - 9, y + 37}, sizeText(g.bytes), mint, 0, DT_RIGHT);
    }
    label({24, h - 46, w - (showingPrompts() ? 190 : 24), h - 6},
          p.sorting ? tr(L"Sorting files and calculating folder totals...", L"Сортировка и подсчёт размеров...",
                         L"Ordenando y calculando tamaños...")
                    : p.location,
          muted, 0, DT_LEFT | DT_PATH_ELLIPSIS);
}

// Return the size of the active view after filtering for scrollbar calculations.
int countRows()
{
    auto &d = *dataSet;
    if (page == 2)
        return int(copies.ids.size());
    if (page == 3)
        return (int)visibleApps.size();
    if (d.nodes.empty())
        return 0;
    return (int)(page == 0   ? d.nodes[current].kids.size()
                 : page == 1 ? d.largest.size()

                             : d.review.size());
}

// Rebuild visible targets every frame. Live disk scans replace the normal tab content.
// Device queries may touch removable and network volumes. Never repeat them on every hover.
DWORD driveMask = 0;
U drivesUntil = 0;
DWORD fixedDrives()
{
    const U now = GetTickCount64();
    if (now >= drivesUntil)
    {
        DWORD present = GetLogicalDrives();
        driveMask = 0;
        for (int i = 0; i < 26; ++i)
            if (present & (1u << i))
            {
                wchar_t root[] = {wchar_t('A' + i), L':', L'\\', 0};
                if (GetDriveTypeW(root) == DRIVE_FIXED)
                    driveMask |= 1u << i;
            }
        drivesUntil = now + 10000;
    }
    return driveMask;
}
void paint(int w, int h)
{
    hits.clear();
    typeArea = mapArea = divider = listArea = RECT{};
    if (busy || page != 0 || tv.folder != current)
        mapLayer.clear();
    box({0, 0, w, h}, bg);
    SetBkMode(dc, TRANSPARENT);
    auto &d = *dataSet;
    label({24, 14, 260, 56}, L"Storage", ink, 2);
    button(262, 21, 126,
           displayPrefs.fullscreen ? tr(L"Windowed", L"В окно", L"En ventana")
                                   : tr(L"Fullscreen", L"Во весь экран", L"Ampliar"),
           FullView);
    int x = w - 168;
    if (busy)
        button(x, 21, 144, tr(L"Cancel scan", L"Отменить", L"Cancelar"), Cancel);
    else
    {
        button(x, 21, 144, tr(L"Scan folder…", L"Выбор папки…", L"Elegir carpeta…"), Browse, 0, true);
        if (!d.nodes.empty())
            button(x -= 108, 21, 100, tr(L"Rescan", L"Обновить", L"Repetir"), Rescan);
        button(149, 21, 105, tr(L"Layout  \u25be", L"Вид  \u25be", L"Vista  \u25be"), LayoutMenu);
        DWORD drives = fixedDrives();
        const int driveStep = w < 915 ? 50 : 60;
        int visibleDrives = 0;
        for (int i = 0; i < 26 && x - driveStep * (visibleDrives + 1) >= 396; ++i)
            if (drives & (1u << i))
                ++visibleDrives;
        x -= visibleDrives * driveStep;
        for (int i = 0; i < 26 && visibleDrives; i++)
            if (drives & (1 << i))
            {
                S p = S(1, wchar_t('A' + i)) + L":\\";
                button(x, 21, driveStep - 8, p.substr(0, 2), Drive, i);
                x += driveStep;
                --visibleDrives;
            }
    }
    if (busy && !appsBusy)
    {
        if (comparing)
        {
            label({24, 85, w - 24, 142},
                  stopScan ? tr(L"Stopping...", L"Остановка...", L"Deteniendo...")
                           : tr(L"Comparing file contents", L"Сравнение файлов", L"Comparando archivos"),
                  ink, 2);
            int count = candidates.load(), done = inspected.load();
            label({24, 152, w - 24, 198},
                  digits(done) + L" / " + digits(count) + tr(L" candidates", L" файлов", L" candidatos"), mint, 1);
            box({24, 215, w - 24, 224}, hot);
            if (count)
                box({24, 215, 24 + int(double(w - 48) * done / count), 224}, mint);
        }
        else
            drawLive(w, h);
        return;
    }
    S tabs[] = {tr(L"Disk map", L"Карта диска", L"Mapa de disco"),
                tr(L"Largest files", L"Крупные файлы", L"Más grandes"), tr(L"Duplicates", L"Дубликаты", L"Duplicados"),
                tr(L"Applications", L"Приложения", L"Aplicaciones"),
                tr(L"Cleanup review", L"Очистка", L"Revisar archivos")};
    int tabX = 24;
    for (int i : {0, 1, 3, 4, 2})
    {
        int step = min(145, (w - 200) / 5);
        button(tabX, 76, step - 5, tabs[i], Tab, i, page == i);
        tabX += step;
    }
    if (!busy && (page == 0 || (page == 2 && copies.checked)) && !d.nodes.empty())
        button(w - 170, 76, 146,
               reportThread.joinable() ? tr(L"Cancel export", L"Отмена", L"Cancelar")
                                       : tr(L"Export...", L"Экспорт...", L"Exportar..."),
               Export);
    S footer =
        busy ? (stopScan   ? L"Stopping…"
                : appsBusy ? L"Reading installed applications…"
                           : L"Scanning   /   " + to_wstring(files.load()) + L" files   /   " + sizeText(total.load()))
             : status;
    int n = countRows(), right = w - 24;
    rows = max(1, (h - 272) / 42);
    if (page == 0 && !d.nodes.empty())
    {
        prepareTypes();
        arrange(contentWidth(w), h, 180);
        typePanel(w, h, 180, d.types, tv.order, tv.totals, d.nodes[current].bytes, selectedType, tv.offset);
        right = listArea.right;
        rows = max(1, int(listArea.bottom - listArea.top) / 42);
    }
    if (keepList >= 0)
        scroll = max(scroll, keepList - rows + 1);
    scroll = clamp(scroll, 0, max(0, n - rows));
    if (page == 3)
    {
        label({24, 119, w - 336, 170},
              filter.empty() ? L"Type to filter " + to_wstring(n) + L" desktop apps" : L"Search   /   " + filter, ink,
              1);
        button(w - 328, 127, 76, tr(L"Clear", L"Сброс", L"Borrar"), Clear);
        button(w - 244, 127, 86, tr(L"Refresh", L"Обновить", L"Actualizar"), Rescan);
        button(w - 150, 127, 126, tr(L"All apps ↗", L"Все ↗", L"Todas ↗"), Settings);
        footer = busy ? footer
                      : tr(L"Sizes are publisher estimates. Select an app for options. Esc clears search.",
                           L"Размеры указаны издателями. Выберите приложение. Esc сбрасывает поиск.",
                           L"Tamaños estimados por el editor. Selecciona una aplicación. Esc borra la búsqueda.");
        if (chosen >= 0 && chosen < int(d.apps.size()))
        {
            auto &a = d.apps[chosen];
            label({24, h - 86, w - 355, h - 46}, a.name + L"    " + a.path, mint, 1);
            if (!a.path.empty())
                button(w - 345, h - 84, 138, tr(L"Scan location", L"Папка", L"Analizar carpeta"), Analyze);
            button(w - 199, h - 84, 175, tr(L"Uninstall via Settings", L"Открыть параметры", L"Abrir Configuración"),
                   Remove, 0, true);
        }
    }
    else if (d.nodes.empty())
    {
        label({30, 175, w - 30, h / 2},
              busy ? L"Analyzing storage…"
                   : tr(L"Where is your space going?", L"Чем занято место на диске?", L"¿Qué ocupa espacio?"),
              ink, 2, DT_CENTER);
        label({30, h / 2 - 40, w - 30, h / 2 + 22},
              tr(L"Choose a drive above or scan a single folder. You can also drop a folder here.",
                 L"Выберите диск или перетащите сюда папку.", L"Elige un disco o arrastra una carpeta aquí."),
              muted, 0, DT_CENTER);
    }
    else if (page == 2)
    {
        S summary = copies.checked
                        ? digits(copies.count) + tr(L" groups   /   ", L" групп   /   ", L" grupos   /   ") +
                              sizeText(copies.extra) + tr(L" in extra copies", L" в копиях", L" en copias adicionales")
                        : tr(L"Compare all files under ", L"Сравнить файлы в ", L"Comparar archivos en ") + path(d, 0);
        label({24, 120, w - 230, 170}, summary, ink, 1);
        button(w - 217, 127, 193, tr(L"Check duplicates", L"Найти дубликаты", L"Buscar duplicados"), CompareCopies, 0,
               true);
        if (copies.checked && !reportThread.joinable())
            footer = status + L"    /    " + digits(copies.aliases) +
                     tr(L" hard links ignored   /   ", L" ссылок   /   ", L" enlaces omitidos   /   ") +
                     digits(copies.unreadable) + tr(L" skipped reads", L" пропусков", L" lecturas omitidas");
    }
    else
    {
        auto &root = d.nodes[page == 0 ? current : 0];
        if (page == 0 && current)
            button(24, 127, 66, tr(L"↑ Up", L"↑ Вверх", L"↑ Subir"), Up);
        label({page == 0 && current ? 102 : 24, 120, w - (page == 0 ? 266 : 225), 170},
              page == 4 ? tr(L"Review only   /   Logs, backups, dumps and temporary files",
                             L"Обзор журналов, копий, дампов и временных файлов",
                             L"Revisión de registros, copias, volcados y archivos temporales")
                        : path(d, page == 0 ? current : 0),
              ink, 1);
        if (page == 4)
            button(w - 210, 127, 186, tr(L"Windows cleanup ↗", L"Очистка Windows ↗", L"Limpieza de Windows ↗"),
                   Settings);
        else
            label({w - 220, 120, w - 24, 170}, sizeText(root.bytes), mint, 2, DT_RIGHT);
        if (page == 0)
        {
            button(w - 263, 127, 40, L"\u22ef", Options, current);
            RECT r = mapArea;
            box(r, panel);
            if (!root.bytes)
                label(r, tr(L"No measurable data", L"Нет данных", L"Sin datos"), muted, 1, DT_CENTER);
            else
                completedMap(root, r);
        }
    }
    if (page == 3 || !d.nodes.empty())
    {
        if (!n)
            label({24, 180, right, page == 0 ? listArea.bottom : h - 120},
                  page == 2 && !copies.checked
                      ? tr(L"Read-only check of nonempty files. No files will be removed.",
                           L"Проверка без удаления файлов.", L"Solo lectura. No se eliminará ningún archivo.")
                      : tr(L"No items to display", L"Список пуст", L"Sin elementos"),
                  muted, 1, DT_CENTER);
        for (int k = 0; k < rows && k + scroll < n; k++)
        {
            int i = k + scroll, y = 180 + k * 42, id = -1, action = Enter;
            S t, hint;
            U size = 0;
            if (page == 3)
            {
                id = visibleApps[i];
                auto &a = d.apps[id];
                t = a.name + L"    ·    " + a.publisher;
                size = a.estimate;
                hint = a.path;
                action = Select;
            }
            else
            {
                id = (page == 0 ? d.nodes[current].kids : page == 1 ? d.largest : page == 2 ? copies.ids : d.review)[i];
                auto &a = d.nodes[id];
                t = (a.dir ? L"▸   " : L"") + a.name;
                if (page == 2)
                    t = L"#" + to_wstring(copies.groups[i]) + L"    " + t;
                size = a.bytes;
                hint = path(d, id);
                if (page)
                    t += L"     ·     " + path(d, a.parent);
            }
            RECT r{24, y, right, y + 40};
            bool over = hit(r, action, id, hint);
            box(r, over || (page == 3 && id == chosen) ? hot : panel);
            if (page != 3)
            {
                U sum = d.nodes[page == 0 ? current : 0].bytes;
                if (sum)
                    box({24, y + 37, 24 + LONG((right - 24) * double(size) / sum), y + 40},
                        page == 0 && selectedType >= 0 ? hot : colors[i % 7]);
                if (page == 0 && selectedType >= 0 && matchAt(id))
                {
                    box({24, y, 28, y + 40}, accent);
                    box({24, y + 37, 24 + max(1L, LONG((right - 24) * double(matchAt(id)) / sum)), y + 40}, accent);
                }
            }
            int pad = action == Enter ? 34 : 0;
            if (pad)
            {
                RECT opts{right - pad, y, right, y + 38};
                if (hit(opts, Options, id,
                        tr(L"Item options   /   Ctrl-click a block or right-click a row",
                           L"Меню   /   Ctrl + щелчок по блоку", L"Opciones   /   Ctrl + clic en un bloque")))
                    box(opts, hot);
                label(opts, L"\u22ef", muted, 1, DT_CENTER);
            }
            label({36, y, right - 114 - pad, y + 38}, t);
            label({right - 110 - pad, y, right - 10 - pad, y + 38},
                  page == 3 && !size ? tr(L"Unknown", L"Нет данных", L"Desconocido") : sizeText(size), mint, 0,
                  DT_RIGHT);
        }
        if (n > rows)
        {
            int track = rows * 42, thumb = max(15, track * rows / n),
                y = 180 + int(double(scroll) * (track - thumb) / (n - rows));
            box({right + 3, y, right + 6, y + thumb}, muted);
        }
    }
    if (!showingPrompts() && !busy && page == 0 && !d.nodes.empty())
        footer += tr(L"    /    Right-click map to go back", L"    /    Назад правой кнопкой",
                     L"    /    Clic derecho para volver");
    if (reportThread.joinable())
        footer =
            tr(L"Writing report…  Esc to cancel", L"Запись отчёта…  Esc для отмены", L"Guardando…  Esc para cancelar");
    if (!busy && hover >= 0 && hover < (int)hits.size() && !hits[hover].hint.empty())
        footer = hits[hover].hint;
    if (showingPrompts())
        return;
    label({24, h - 44, w - 200, h - 6}, footer, muted);
    if (n)
        label({w - 200, h - 44, w - 24, h - 6},
              to_wstring(scroll + 1) + L"–" + to_wstring(min(scroll + rows, n)) + L" of " + to_wstring(n), muted, 0,
              DT_RIGHT);
}

// Search back to front so an options button wins over the row underneath it.
int at(POINT p)
{
    for (int i = (int)hits.size() - 1; i >= 0; i--)
        if (PtInRect(&hits[i].r, p))
            return i;
    return -1;
}

// Dispatch an action already resolved from a hit target or keyboard shortcut.
void run(int act, int id)
{
    auto &d = *dataSet;
    switch (act)
    {
    case CompareCopies:
        checkCopies();
        break;
    case Tab:
        page = id;
        scroll = 0;
        if (page == 3 && d.apps.empty() && !busy)
            start(L"");
        break;
    case Cancel:
        stopScan = true;
        break;
    case FullView:
        changeDisplay(30);
        return;
    case Drive:
        if (testingUI)
        {
            testDrive = id;
            break;
        }
        start(S(1, wchar_t('A' + id)) + L":\\");
        break;
    case Export:
        if (reportThread.joinable())
            cancelReport = true;
        else
            exportReport();
        break;
    case Browse:
        choose();
        break;
    case Enter:
        if (id < 0 || id >= int(d.nodes.size()))
            break;
        if (d.nodes[id].dir)
        {
            historyRows.emplace_back(current, scroll);
            current = id;
            scroll = 0;
        }
        else
            reveal(path(d, id));
        break;
    case Up:
        if (current)
        {
            current = d.nodes[current].parent;
            scroll = 0;
            if (!historyRows.empty() && historyRows.back().folder == current)
            {
                scroll = historyRows.back().offset;
                historyRows.pop_back();
            }
            else
                historyRows.clear();
        }
        break;
    case Select:
        chosen = id >= 0 && id < int(d.apps.size()) ? id : -1;
        break;
    case Clear:
        filter.clear();
        refreshApps();
        break;
    case Settings:
        openSettings(page == 3 ? L"ms-settings:appsfeatures" : L"ms-settings:storagesense");
        break;
    case Rescan:
        if (page == 3)
            start(L"");
        else if (!d.nodes.empty())
            start(d.nodes[0].name);
        break;
    case Analyze:
        if (chosen >= 0 && chosen < int(d.apps.size()))
        {
            auto p = d.apps[chosen].path;
            if (p.size() > 2 && p[1] == L':' && p[2] == L'\\' &&
                GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES)
                start(p);
            else
                MessageBoxW(win, L"The registered install location is unavailable.", L"Storage", MB_OK);
        }
        break;
    case Remove:
        if (chosen >= 0 && chosen < int(d.apps.size()))
        {
            S n = d.apps[chosen].name;
            if (MessageBoxW(win,
                            (L"Open Installed Apps and copy this name to the clipboard?\n\n" + n +
                             L"\n\nPaste it in the Settings search box, verify the publisher, then choose Uninstall.")
                                .c_str(),
                            L"Uninstall via Windows", MB_OKCANCEL) == IDOK)
            {
                if (!clipboardText(n))
                    MessageBoxW(win, L"Could not copy the application name. Enter it manually in Settings.", L"Storage",
                                MB_OK);
                openSettings(L"ms-settings:appsfeatures");
            }
        }
        break;
    }
    resetInteraction();
    redraw();
}

// Mouse, keyboard and controller share selection and search reset semantics.
void pickExtension(int key)
{
    int &active = busy && !appsBusy ? previewType : selectedType;

    if (key != -2)
        active = active == key ? -1 : key;
    if (!busy && !typeQuery.empty())
    {
        typeQuery.clear();
        tv.offset = 0;
    }
    hover = -1;
    resetInteraction();
    redraw();
}
#include "navigation.h"
bool showingPrompts()
{
    return source != Source::Mouse;
}
void drawNavigation(int w, int h)
{
    if (!showingPrompts())
        return;
    int end = prompts(w, h);
    if (busy && !appsBusy)
        return;
    S info = status;
    if (source == Source::Pad && !busy && !focused() && dataSet->nodes.empty() && page == 0)
        info = tr(L"Press Up to choose a drive", L"Нажмите вверх для выбора диска",
                  L"Pulsa arriba para elegir una unidad");
    if (busy)
        info = tr(L"Reading applications…", L"Чтение приложений…", L"Leyendo aplicaciones…");
    else if (reportThread.joinable())
        info = tr(L"Writing report…", L"Запись отчёта…", L"Guardando…");
    else if (focused())
    {
        auto &target = hits[focusHit];
        if (target.action == Drive)
            info = tr(L"Quick scan", L"Быстрый анализ", L"Análisis rápido") + S(L"    /    ") +
                   wchar_t('A' + target.id) + L":\\";
        else if (target.action == Enter)
        {
            const auto &node = dataSet->nodes[target.id];
            info = node.name + L"   /   " + sizeText(node.bytes);
            if (page == 0 && selectedType >= 0)
                info += L"   /   " + percent(matchAt(target.id), node.bytes);
        }
        else if (!target.hint.empty())
            info = target.hint;
    }
    label({24, h - 44, end - 4, h - 6}, info, muted);
}

void renderClient(int w, int h)
{
    // Layout is in 96-DPI units, clipped to a usable size on compact displays.
    paintDpi = displayDpi(w, h, screenDpi);
    int state = SaveDC(dc);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 96, 96, nullptr);
    SetViewportExtEx(dc, paintDpi, paintDpi, nullptr);
    Pane original = focused() ? paneOf(hits[focusHit]) : Pane::None;
    int action = focused() ? hits[focusHit].action : -1, id = focused() ? hits[focusHit].id : -1;
    // Keep the focused row on screen when a larger scale reduces capacity.
    keepList = keepType = -1;
    if (!busy && id >= 0 && (original == Pane::List || original == Pane::Types))
    {
        int rank = 0;
        for (int i = 0; i < focusHit; ++i)
            if (hits[i].id >= 0 && paneOf(hits[i]) == original)
                ++rank;
        if (original == Pane::List)
            keepList = scroll + rank;
        else
            keepType = tv.offset + rank;
    }
    // Reflow can move the old hit index to another node. Draw one focus ring
    // after resolving the identity against the fresh hit list.
    if (original != Pane::None)
        hover = -1;
    paint(dip(w) + 1, dip(h) + 1);
    if (original != Pane::None)
        focusHit = hover = findTarget(original, action, id);
    else
        focusHit = -1;
    if (focused() && !busy && choices.entries.empty())
        focusRing(hits[focusHit].r);
    drawNavigation(dip(w), dip(h));
    choices.draw(dip(w), dip(h));
    RestoreDC(dc, state);
}

// Window message handling
// Keep user input and drawing on the UI thread. Workers signal completion through
// WM_APP + 1, with WM_TIMER as a fallback if the notification cannot be posted.
#ifdef WINRUST_HOST
extern "C" unsigned storage_key(unsigned);
extern "C" bool storage_reload_keys(unsigned);
#endif
LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    if (win && msg == WM_MOUSEWHEEL && !GET_WHEEL_DELTA_WPARAM(w))
        return 0;
    if (win && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN))
    {
        if (source == Source::Pad && !keyboardIntent(w))
            return DefWindowProcW(hwnd, msg, w, l);
        useSource(Source::Keyboard);
    }
    if (win && msg == WM_MOUSEMOVE && source != Source::Mouse && !dragSplit)
    {
        POINT point{};
        if (!choices.entries.empty() || !GetCursorPos(&point) || !meaningfulMotion(point, GetTickCount64()))
            return 0;
    }
    if (win && (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN || msg == WM_RBUTTONUP || msg == WM_MOUSEWHEEL) &&
        choices.entries.empty())
        useSource(Source::Mouse);
#ifdef WINRUST_HOST
    if (win && msg >= 0xc000 && storage_reload_keys(msg))
        return 0;
    if (choices.entries.empty() && !testingUI && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN))
    {
        auto command = storage_key(unsigned(w));
        if (command)
        {
            if (busy || (l & (1LL << 30)))
                return 0;
            switch (command)
            {
            case 1:
                choose();
                break;
            case 2:
                run(Rescan, 0);
                break;
            case 3:
                exportReport();
                break;
            case 4:
                layout.stacked ^= 1;
                saveLayout();
                redraw();
                break;
            }
            return 0;
        }
    }
#endif
    if (win && ((styleChanged && msg == styleChanged) || msg == WM_SETTINGCHANGE) && !testingUI)
    {
        applyAppearance();
        redraw();
        return 0;
    }
    if (!choices.entries.empty())
    {
        if (msg == WM_KEYDOWN)
        {
            if (w == VK_ESCAPE)
                navigate(Input::Back, false);
            if (w == VK_RETURN && !(l & (1LL << 30)))
                navigate(Input::Accept, false);
            if (w == VK_UP || w == VK_DOWN)
                navigate(w == VK_UP ? Input::Previous : Input::Next, false);
            return 0;
        }
        if (msg == WM_CHAR || msg == WM_MOUSEWHEEL || msg == WM_LBUTTONDOWN)
            return 0;
        if (msg == WM_LBUTTONUP || msg == WM_RBUTTONUP)
        {
            choices.close();
            return 0;
        }
        if (msg == WM_DROPFILES)
            choices.close();
    }
    switch (msg)
    {
    case WM_SETFOCUS:
    case WM_EXITMENULOOP:
        if (win)
            watchController(GetFocus() == win);
        break;
    case WM_KILLFOCUS:
    case WM_ENTERMENULOOP:
        if (win)
        {
            watchController(false);
            choices.close();
        }
        break;
    case WM_DPICHANGED: {
        screenDpi = HIWORD(w) ? HIWORD(w) : 96;
        auto r = reinterpret_cast<RECT *>(l);
        if (displayPrefs.fullscreen)
            windowMode.refit();
        else if (r && !windowMode.changing)
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        if (!windowMode.changing)
            resetInteraction();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if (w == GIDC_REMOVAL)
            sonyReader.removed(reinterpret_cast<HANDLE>(l));
        return 0;
    case WM_INPUT:
        if (GET_RAWINPUT_CODE_WPARAM(w) == RIM_INPUT)
            sonyReader.read(reinterpret_cast<HRAWINPUT>(l));
        return DefWindowProcW(hwnd, msg, w, l);
    case WM_DEVICECHANGE:
        drivesUntil = 0;
        redraw();
        return 0;
    case WM_GETMINMAXINFO:
        if (displayPrefs.fullscreen)
            break;
        ((MINMAXINFO *)l)->ptMinTrackSize = {820, 520};
        return 0;
    case WM_TIMER:
        if (w == padTimer)
        {
            pollController();
            return 0;
        }
        if (w == 2)
        {
            if (reportReady && reportThread.joinable())
            {
                reportThread.join();
                KillTimer(hwnd, 2);
                status = reportOK       ? tr(L"Report saved.", L"Отчёт сохранён.", L"Informe guardado.")
                         : cancelReport ? L"Export cancelled."
                                        : L"Export failed. Check folder permissions and disk space.";
                if (!reportOK && !cancelReport)
                    MessageBoxW(hwnd, status.c_str(), L"Storage", MB_OK);
                redraw();
            }
            return 0;
        }
        if (!resultReady.load(memory_order_acquire))
        {
            redraw();
            return 0;
        }
        [[fallthrough]];
    // A delayed message can arrive after timer completion. Consume each result only once.
    case WM_APP + 1: {
        if (!busy || !worker.joinable() || !resultReady.load(memory_order_acquire))
            return 0;
        KillTimer(hwnd, 1);
        worker.join();
        busy = false;
        resultReady = false;
        if (comparing)
        {
            comparing = false;
            if (pendingCopies.checked && !stopScan)
            {
                copies = move(pendingCopies);
                scroll = 0;
                status = tr(L"Comparison complete.", L"Сравнение завершено.", L"Comparación completa.");
            }
            else
                status = stopScan ? tr(L"Comparison cancelled.", L"Сравнение отменено.", L"Comparación cancelada.")
                                  : tr(L"Comparison failed.", L"Ошибка сравнения.", L"Error de comparación.");
            pendingCopies = {};
            resetInteraction();
            redraw();
            return 0;
        }
        auto d = move(completedScan);
        live = Preview{};
        liveMatch.clear();
        if (stopScan || !d)
            status = stopScan ? L"Cancelled. Previous results retained." : L"Scan failed.";
        else if (d->rootError)
        {
            DWORD error = d->rootError;
            S reason = error == ERROR_ACCESS_DENIED                                     ? L"Access denied"
                       : error == ERROR_DIRECTORY                                       ? L"Choose a folder"
                       : error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? L"Folder not found"
                                                                                        : L"Folder unavailable";
            status = reason + L" (Windows " + to_wstring(error) + L"). " +
                     (dataSet->nodes.empty() ? L"Choose a different location." : L"Previous results retained.");
            page = 0;
        }
        else if (appsBusy)
        {
            dataSet->apps = move(d->apps);
            refreshApps();
        }
        else
        {
            status = digits(files.load()) + L" files in " + durationText(GetTickCount64() - began) + L"    /    " +
                     to_wstring(d->skipped) + L" skipped or inaccessible    /    Logical sizes";
            d->apps = move(dataSet->apps);
            copies = {};
            dataSet = move(d);
            typeQuery.clear();
            tv = TypeView{};
            selectedType = previewType >= 0 && previewType < int(dataSet->types.size()) ? previewType : -1;
            historyRows.clear();
            page = current = scroll = 0;
        }
        hover = -1;
        hits.clear();
        redraw();
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)w;
        wchar_t p[32768] = {};
        DragQueryFileW(drop, 0, p, 32768);
        DragFinish(drop);
        auto f = GetFileAttributesW(p);
        if (f != INVALID_FILE_ATTRIBUTES && (f & FILE_ATTRIBUTE_DIRECTORY))
            start(p);
        return 0;
    }
    case WM_SETCURSOR: {
        if (LOWORD(l) == HTCLIENT)
        {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            p = logical(p);
            if (dragSplit || PtInRect(&divider, p))
            {
                SetCursor(LoadCursorW(nullptr, layout.stacked ? IDC_SIZENS : IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        focusHit = -1;
        POINT p = mousePoint(l);
        if (PtInRect(&divider, p))
        {
            dragSplit = true;
            SetCapture(hwnd);
            redraw();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (dragSplit)
        {
            dragSplit = false;
            saveLayout();
            redraw();
        }
        return 0;
    case WM_RBUTTONUP: {
        if (busy || dragSplit)
            return 0;
        POINT p = mousePoint(l);
        if (page == 0 && PtInRect(&mapArea, p))
        {
            run(Up, 0);
            return 0;
        }
        int i = at(p);
        p = pixels(p);
        ClientToScreen(hwnd, &p);
        if (i >= 0 && (hits[i].action == Enter || hits[i].action == Options))
            itemMenu(hits[i].id, p);
        else if (i < 0)
            layoutMenu(p);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (source != Source::Mouse)
            return 0;
        hover = -1;
        redraw();
        return 0;
    case WM_MOUSEMOVE: {
        if (focusHit >= 0)
        {
            focusHit = -1;
            redraw();
        }
        if (dragSplit)
        {
            moveSplit(mousePoint(l));
            return 0;
        }
        int i = at(mousePoint(l));
        if (i != hover)
        {
            if (hover < 0)
            {
                TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&track);
            }
            hover = i;
            redraw();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p = mousePoint(l);
        if (dragSplit)
        {
            moveSplit(p);
            ReleaseCapture();
            return 0;
        }
        int target = at(p);
        if (target >= 0 && hits[target].action == FullView)
        {
            changeDisplay(30);
            return 0;
        }
        if (target >= 0 && hits[target].action == PickType)
        {
            pickExtension(hits[target].id);
            return 0;
        }
        if (target >= 0 && !busy)
        {
            auto action = hits[target].action;
            p = pixels(p);
            ClientToScreen(hwnd, &p);
            if (action == LayoutMenu)
            {
                layoutMenu(p);
                return 0;
            }
            if (action == Options || (action == Enter && (w & MK_CONTROL)))
            {
                itemMenu(hits[target].id, p);
                return 0;
            }
        }
        if (busy && !appsBusy)
        {
            int i = at(mousePoint(l));
            if (i >= 0 && hits[i].action == Cancel)
                stopScan = true;
            return 0;
        }
        int i = at(mousePoint(l));
        if (i >= 0)
            run(hits[i].action, hits[i].id);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        focusHit = hover = -1;
        POINT p{(short)LOWORD(l), (short)HIWORD(l)};
        ScreenToClient(hwnd, &p);
        p = logical(p);
        if (PtInRect(&typeArea, p))
        {
            int &off = busy && !appsBusy ? previewOffset : tv.offset;
            off -= GET_WHEEL_DELTA_WPARAM(w) / 120 * 3;
            hover = -1;
            redraw();
            return 0;
        }
    }
        scroll -= GET_WHEEL_DELTA_WPARAM(w) / 120 * 3;
        redraw();
        return 0;
    case WM_KEYDOWN:
        if (w == VK_F11)
        {
            if (!(l & (1LL << 30)))
                changeDisplay(30);
            return 0;
        }
        if (GetKeyState(VK_CONTROL) & 0x8000)
        {
            bool plus = w == VK_OEM_PLUS || w == VK_ADD, minus = w == VK_OEM_MINUS || w == VK_SUBTRACT;
            if (plus || minus || w == '0' || w == VK_NUMPAD0)
            {
                int index = (int(displayPrefs.zoom()) - 100) / 25;
                changeDisplay(31 + (plus ? min(index + 1, 2) : minus ? max(index - 1, 0) : 0));
                return 0;
            }
        }
        if (w == VK_ESCAPE && reportThread.joinable())
        {
            cancelReport = true;
            return 0;
        }
#ifndef WINRUST_HOST
        if (w == 'E' && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            exportReport();
            return 0;
        }
#endif
        if (!busy && w == VK_F6)
        {
            switchPane((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
            return 0;
        }
        if (!busy && w == VK_TAB)
        {
            cycleFocus(GetKeyState(VK_SHIFT) & 0x8000 ? -1 : 1);
            return 0;
        }
        if (!busy && (w == VK_UP || w == VK_DOWN || w == VK_LEFT || w == VK_RIGHT))
        {
            navigate(w == VK_UP     ? Input::Previous
                     : w == VK_DOWN ? Input::Next
                     : w == VK_LEFT ? Input::Left
                                    : Input::Right,
                     false);
            return 0;
        }
        if (!busy && w == VK_RETURN && focused())
        {
            if (!(l & (1LL << 30)))
                navigate(Input::Accept, false);
            return 0;
        }
        if (!busy && (w == VK_APPS || (w == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000))) && focused())
        {
            navigate(Input::Context, false);
            return 0;
        }
        if (w == VK_ESCAPE && displayPrefs.fullscreen && !busy &&
            !(page == 0 && (!typeQuery.empty() || selectedType >= 0)) && !(page == 3 && !filter.empty()))
        {
            if (!(l & (1LL << 30)))
                changeDisplay(30);
            return 0;
        }
        if (w != VK_SHIFT && w != VK_CONTROL && focusHit >= 0)
            focusHit = hover = -1;
#ifndef WINRUST_HOST
        if (!busy && w == 'O' && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            choose();
            return 0;
        }
#endif
#ifndef WINRUST_HOST
        if (!busy && w == VK_F5)
        {
            run(Rescan, 0);
            return 0;
        }
#endif
        if (!busy && (GetKeyState(VK_CONTROL) & 0x8000) && w >= '1' && w <= '5')
        {
            constexpr int pages[] = {0, 1, 3, 4, 2};
            run(Tab, pages[w - '1']);
            return 0;
        }

        if (!busy && page == 0 && !typeQuery.empty())
        {
            if (w == VK_BACK)
                return 0;
            if (w == VK_ESCAPE)
            {
                typeQuery.clear();
                tv.offset = 0;
                redraw();
                return 0;
            }
            if (w == VK_RETURN)
            {
                for (auto h : hits)
                    if (h.action == PickType && h.id >= 0)
                    {
                        selectedType = h.id;
                        typeQuery.clear();
                        tv.offset = 0;
                        redraw();
                        break;
                    }
                return 0;
            }
        }
        if (!busy && (w == VK_APPS || (w == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000))))
        {
            POINT p;
            GetCursorPos(&p);
            POINT local = p;
            ScreenToClient(hwnd, &local);
            local = logical(local);
            int i = at(local);
            if (i >= 0 && (hits[i].action == Enter || hits[i].action == Options))
                itemMenu(hits[i].id, p);
            else if (page == 0 && !dataSet->nodes.empty())
                itemMenu(current, p);
            return 0;
        }
#ifndef WINRUST_HOST
        if (!busy && w == 'L' && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            layout.stacked ^= 1;
            saveLayout();
            redraw();
            return 0;
        }
#endif
        if (!busy && w == VK_BACK && page == 0 && current)
        {
            navigate(Input::Back, false);
            return 0;
        }
        if (w == VK_ESCAPE)
        {
            if (busy)
                stopScan = true;
            else if (page == 0)
                selectedType = -1;
            else if (page == 3)
                run(Clear, 0);
        }
        if (w == VK_NEXT)
            scroll += rows;
        if (w == VK_PRIOR)
            scroll -= rows;
        if (w == VK_HOME)
            scroll = 0;
        if (w == VK_END)
            scroll = countRows();
        redraw();
        return 0;
    case WM_CHAR:
        if (GetKeyState(VK_CONTROL) & 0x8000)
            return 0;
        // TranslateMessage also emits WM_CHAR for Tab, Enter and Backspace.
        // Only accepted search edits should clear navigation focus.
        if (!busy && page == 0 && !dataSet->nodes.empty())
        {
            if (w == 8 && !typeQuery.empty())
                typeQuery.pop_back();
            else if (w >= 32 && w != 127 && typeQuery.size() < 48)
                typeQuery += wchar_t(w);
            else
                return 0;
            tv.offset = 0;
            resetInteraction();
            redraw();
            return 0;
        }
        if (page == 3)
        {
            if (w == 8 && !filter.empty())
                filter.pop_back();
            else if (w >= 32)
                filter += wchar_t(w);
            else
                return 0;
            refreshApps();
            resetInteraction();
            redraw();
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DISPLAYCHANGE:
        windowMode.refit();
        mapLayer.clear();
        frameBuffer.clear();
        redraw();
        break;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED)
        {
            mapLayer.clear();
            frameBuffer.clear();
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        auto out = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        if (out && !IsRectEmpty(&r))
        {
            bool buffered = frameBuffer.ensure(out, r.right, r.bottom);
            dc = buffered ? frameBuffer.context : out;
            renderClient(r.right, r.bottom);
            if (buffered && !BitBlt(out, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY))
            {
                dc = out;
                renderClient(r.right, r.bottom);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        cancelReport = true;
        stopScan = true;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        watchController(false);
        mapLayer.clear();
        frameBuffer.clear();
        stopScan = true;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

// Shared entry point and automated checks
// Standalone Win32 and Cargo builds both enter here. Test modes use the same scanner
// and window handlers as interactive sessions and report failures through exit codes.
extern "C" int storage_main()
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int argc;
    auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!args)
        return 1;
    if (argc == 3 && S(args[1]) == L"--report-test")
    {
        S dir = args[2];
        Data d;
        scan(d, dir);
        if (d.rootError || d.nodes.empty() || sizeText((1ull << 30) - 1) != L"1.00 GiB" ||
            sizeText(1023) != L"1023 B" || sizeText(1048500) != L"1023.93 KiB")
            return 61;
        if (!writeReport(d, 0, join(dir, L"out.csv"), false) || !writeReport(d, 0, join(dir, L"out.json"), true))
            return 62;
        for (int i : d.nodes[0].kids)
            if (d.nodes[i].dir && d.nodes[i].name == L"nested")
            {
                if (!writeReport(d, i, join(dir, L"nested.json"), true))
                    return 63;
            }
        cancelReport = true;
        if (writeReport(d, 0, join(dir, L"out.json"), true))
            return 64;
        if (field(L"=1+2", false) != "\"'=1+2\"" || field(L"a\"b", true) != "\"a\\\"b\"")
            return 65;
        return 0;
    }
    if (argc == 3 && S(args[1]) == L"--copies-test")
    {
        Data d;
        scan(d, args[2], true);
        if (d.nodes.empty() || d.rootError || d.nodes[0].bytes != 15)
            return 71;

        auto result = compareFiles(d);
        if (result.count || result.ids.size())
            return 72;
        stopScan = true;
        if (compareFiles(d).checked)
            return 73;
        return 0;
    }
    if (argc == 3 && S(args[1]) == L"--similar-test")
    {
        Data d;
        scan(d, args[2]);
        if (d.nodes.empty() || d.rootError)
            return 81;
        auto result = compareFiles(d);
        // Same size and identical edges force promotion to the secondary index.
        if (result.count != 1 || result.ids.size() != 2 || result.extra != 262144 || result.unreadable ||
            result.indexed < 120 || result.comparisons > 12)
            return 82;
        if (!writeReport(d, 0, join(args[2], L"groups.csv"), false, &result) ||
            !writeReport(d, 0, join(args[2], L"groups.json"), true, &result))
            return 83;
        return 0;
    }
    if (argc == 3 && S(args[1]) == L"--matches-test")
    {
        Data d;
        scan(d, args[2], true);
        if (d.nodes.empty() || d.rootError)
            return 74;
        int id = d.largest.front();
        FileVersion stamp;
        {
            auto held = openCopy(d, id, stamp);
            if (!held)
                return 88;
        }
        if (!unchanged(d, id, stamp))
            return 89;
        ++stamp.written;
        if (unchanged(d, id, stamp))
            return 90;
        --stamp.written;
        stamp.identity[0] ^= 1;
        if (unchanged(d, id, stamp))
            return 91;
        auto result = compareFiles(d);
        if (result.count != 2 || result.ids.size() != 5 || result.extra != 300008 || result.unreadable)
            return 75;
        if (result.aliases != int(d.nodes.size()) - 9)
            return 76;
        Data ordinary;
        scan(ordinary, args[2]);
        if (ordinary.nodes.size() != d.nodes.size() || ordinary.nodes[0].bytes != d.nodes[0].bytes ||
            ordinary.skipped != d.skipped)
            return 77;
        return 0;
    }
    // Check scan totals against the 15-byte tree created by test.ps1.
    if (argc >= 3 && S(args[1]) == L"--test")
    {
        Data d;
        scan(d, args[2]);
        inventory(d);
        return d.nodes.size() == 5 && d.nodes[0].bytes == 15 && files == 3 && d.review.size() == 1 &&
                       d.types.size() == 2 && d.nodes[d.largest[0]].bytes == 9 && d.skipped == 0
                   ? 0
                   : 2;
    }
    bool automated = argc > 1 && S(args[1]).starts_with(L"--");
    screenDpi = paintDpi = automated ? 96 : int(GetDpiForSystem());
    WNDCLASSW wc = {};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(101));
    if (!wc.hIcon)
        wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpfnWndProc = proc;
    wc.lpszClassName = L"BellumStorage";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);
    for (int i = 0; i < 3; i++)
        fonts[i] = CreateFontW(i == 2 ? -27 : -16, 0, 0, 0, i ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, 0, L"Segoe UI");
    win = CreateWindowW(wc.lpszClassName, L"WinRust Storage 0.9.6  •  Bellum Labs", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                        CW_USEDEFAULT, min(px(1170), GetSystemMetrics(SM_CXSCREEN)),
                        min(px(780), GetSystemMetrics(SM_CYSCREEN) - 60), nullptr, nullptr, wc.hInstance, nullptr);
    if (!win)
        return 3;
    screenDpi = paintDpi = automated ? 96 : int(GetDpiForWindow(win));
    styleChanged = RegisterWindowMessageW(L"WinRustStyleChanged");
    if (!automated)
    {
        preferences(false);
        applyAppearance();
    }
    DragAcceptFiles(win, TRUE);
    // Test the real Win32 frame without displaying a window or saving settings.
    if (argc == 2 && S(args[1]) == L"--fullscreen-test")
    {
        testingUI = true;
        auto frame = []() { SendMessageW(win, WM_PAINT, 0, 0); };
        auto key = [](WPARAM code) { SendMessageW(win, WM_KEYDOWN, code, 0); };
        if (!DisplayPrefs{}.valid() || DisplayPrefs{2, 100, 100}.valid() || DisplayPrefs{1, 0, 125}.valid() ||
            DisplayPrefs{0, 100, 200}.valid())
            return 171;
        RECT initial{}, bounds{}, now{};
        if (!GetWindowRect(win, &initial) || !windowMode.monitorRect(bounds))
            return 172;
        auto style = GetWindowLongW(win, GWL_STYLE);
        dataSet->nodes = {
            {L"C:\\", 100, -1, true, {1}}, {L"Music", 100, 0, true, {2}}, {L"Take.wav", 100, 1, false, {}, 0}};
        dataSet->types = {{L".wav", 100}};
        selectedType = 0;
        for (int i = 0; i < 4; i++)
        {
            key(VK_F11);
            if (!displayPrefs.fullscreen || !GetWindowRect(win, &now) || !EqualRect(&now, &bounds) ||
                (GetWindowLongW(win, GWL_STYLE) & WS_CAPTION))
                return 173;
            SendMessageW(win, WM_KEYDOWN, VK_F11, 1LL << 30);
            if (!displayPrefs.fullscreen)
                return 174;
            layoutMenu({}, false, 32);
            frame();
            if (displayPrefs.fullZoom != 125 || displayPrefs.windowZoom != 100 || selectedType != 0 ||
                matchAt(0) != 100)
                return 175;
            int tile = findTarget(Pane::Map, Enter, 1);
            if (tile < 0)
                return 176;
            focusOn(tile);
            navigate(Input::Menu, true);
            if (choices.entries.empty())
                return 177;
            navigate(Input::Next, true);
            navigate(Input::Next, true);
            navigate(Input::Accept, true);
            frame();
            if (displayPrefs.fullscreen || !GetWindowRect(win, &now) || !EqualRect(&initial, &now) ||
                (GetWindowLongW(win, GWL_STYLE) & WS_OVERLAPPEDWINDOW) != (style & WS_OVERLAPPEDWINDOW))
                return 178;
            if (!focused() || hits[focusHit].id != 1 || paneOf(hits[focusHit]) != Pane::Map)
                return 179;
        }
        if (displayDpi(1280, 800, 96) != 96)
            return 180;
        changeDisplay(33);
        if (displayDpi(1280, 720, 96) != 144 || displayDpi(1920, 1080, 120) != 180 || displayDpi(800, 480, 96) > 98)
            return 181;
        frame();
        int toggle = findTarget(Pane::Header, FullView, 0);
        if (toggle < 0)
            return 182;
        auto r = hits[toggle].r;
        SendMessageW(win, WM_LBUTTONUP, 0, MAKELPARAM(px((r.left + r.right) / 2), px((r.top + r.bottom) / 2)));
        if (!displayPrefs.fullscreen || displayPrefs.zoom() != 125)
            return 183;
        key(VK_ESCAPE);
        if (!displayPrefs.fullscreen || selectedType != -1)
            return 184;
        key(VK_ESCAPE);
        if (displayPrefs.fullscreen || displayPrefs.zoom() != 150)
            return 185;
        return 0;
    }
    // Exercise scaled input and both pane layouts using offscreen frames on hosted runners.
    if (argc == 2 && S(args[1]) == L"--display-test")
    {
        testingUI = true;
        auto &a = dataSet->nodes;
        a = {{L"C:\\", 30, -1, true, {1, 2}}, {L"Folder", 20, 0, true, {3}}, {L"B", 10, 0}, {L"A", 20, 1}};
        for (int dpi : {96, 120, 144, 168, 192, 240, 288, 96})
        {
            RECT r{-1100, 30, -1100 + MulDiv(1080, dpi, 96), 30 + MulDiv(670, dpi, 96)};
            // A hosted runner may clamp a top-level window to its virtual desktop.
            // Render the requested client area offscreen, retaining the real DPI and input handlers.
            SendMessageW(win, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), 0);
            auto drawFrame = [&]() {
                int width = r.right - r.left, height = r.bottom - r.top;
                HDC screen = GetDC(win);
                dc = CreateCompatibleDC(screen);
                auto bitmap = CreateCompatibleBitmap(screen, width, height);
                ReleaseDC(win, screen);
                if (!dc || !bitmap)
                {
                    if (dc)
                        DeleteDC(dc);
                    if (bitmap)
                        DeleteObject(bitmap);
                    return false;
                }
                auto old = SelectObject(dc, bitmap);
                bool valid = true;
                if (!highContrast)
                {
                    shadeTile({0, 0, 120, 100}, RGB(35, 120, 70), true, 50, 100);
                    auto dim = GetPixel(dc, 60, 25), lit = GetPixel(dc, 60, 75);
                    valid = dim != CLR_INVALID && lit != CLR_INVALID && GetGValue(dim) > GetRValue(dim) &&
                            GetGValue(lit) > GetGValue(dim) + 25;
                }
                renderClient(width, height);
                DWORD initial = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
                for (int pass = 0; pass < 3; pass++)
                    renderClient(width, height);
                valid = valid && GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) <= initial + 2;
                SelectObject(dc, old);
                DeleteObject(bitmap);
                DeleteDC(dc);
                return valid;
            };
            for (int mode = 0; mode < 2; mode++)
            {
                layout.stacked = mode;
                if (!drawFrame())
                    return 57;
                if (screenDpi != dpi || paintDpi != dpi || IsRectEmpty(&mapArea))
                    return 51;
                RECT collision;
                if (IntersectRect(&collision, &mapArea, &typeArea))
                    return 52;
                auto pt = MAKELPARAM(px(mapArea.left + 10), px(mapArea.top + 10));
                SendMessageW(win, WM_LBUTTONUP, 0, pt);
                if (current != 1)
                    return 53;
                if (!drawFrame())
                    return 57;
                SendMessageW(win, WM_RBUTTONUP, 0, pt);
                if (current)
                    return 54;
            }
        }
        SendMessageW(win, WM_PAINT, 0, 0);
        for (int i = 0; i < int(hits.size()); ++i)
        {
            SendMessageW(win, WM_KEYDOWN, VK_TAB, 0);
            if (focusHit >= 0 && hits[focusHit].action == Tab && hits[focusHit].id == 1)
            {
                SendMessageW(win, WM_KEYDOWN, VK_RETURN, 0);
                return page == 1 ? 0 : 55;
            }
        }
        return 56;
    }
    // Drive the real message loop against the larger fixture created by regression.ps1.
    if (argc == 3 && S(args[1]) == L"--regression")
    {
        testingUI = true;
        S root = args[2];
        auto drain = []() {
            U until = GetTickCount64() + 20000;
            while (busy && GetTickCount64() < until)
            {
                MSG msg;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                Sleep(1);
            }
            if (busy)
                ExitProcess(40);
        };
        auto draw = []() { SendMessageW(win, WM_PAINT, 0, 0); };
        auto valid = []() {
            auto &d = *dataSet;
            if (d.nodes.empty() || d.nodes.front().bytes != 65808 || d.largest.size() != 1000 ||
                d.largest.capacity() > 1000 || d.review.size() != 64 || files != 1154 || d.skipped != 0)
                return false;
            U bytes = 0;
            for (auto &t : d.types)
                bytes += t.second;
            if (bytes != 65808)
                return false;
            for (auto &item : d.nodes)
                if (item.dir)
                {
                    U sum = 0;
                    for (int i : item.kids)
                        sum += d.nodes[i].bytes;
                    if (sum != item.bytes)
                        return false;
                }
            for (int i = 1; i < int(d.largest.size()); ++i)
                if (d.nodes[d.largest[i - 1]].bytes < d.nodes[d.largest[i]].bytes)
                    return false;
            return true;
        };
        start(root);
        changeDisplay(30);
        if (!displayPrefs.fullscreen)
            return 186;
        changeDisplay(32);
        changeDisplay(30);
        if (displayPrefs.fullscreen)
            return 187;
        drain();
        if (!valid())
            return 41;
        auto prior = dataSet.get();
        start(join(root, L"missing"));
        drain();
        if (dataSet.get() != prior || status.find(L"not found") == S::npos)
            return 42;
        start(join(root, L"empty.bin"));
        drain();
        if (dataSet.get() != prior || status.find(L"Choose a folder") == S::npos)
            return 43;
        for (int i = 0; i < 10; i++)
        {
            start(root);
            stopScan = true;
            drain();
            if (dataSet.get() != prior)
                return 44;
        }
        start(extended(root));
        drain();
        if (!valid())
            return 45;
        SendMessageW(win, WM_APP + 1, 0, 0);
        draw();
        auto initial = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        for (int i = 0; i < 72; ++i)
        {
            layout.stacked = i % 2;
            layout.tiles = (i / 2) % 3;
            layout.across = layout.down = (i % 4) ? 10 : 90;
            selectedType = i % int(dataSet->types.size());
            scroll = i % 2 ? INT_MAX : -3;
            SetWindowPos(win, nullptr, 0, 0, i % 2 ? 820 : 1210, i % 2 ? 520 : 810,
                         SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
            draw();
            if (tv.matched.empty() || tv.matched[0] != dataSet->types[selectedType].second)
                return 46;
            RECT overlap;
            if (IntersectRect(&overlap, &typeArea, &mapArea) || IntersectRect(&overlap, &mapArea, &listArea))
                return 47;
        }
        if (GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS) > initial + 2)
            return 48;
        start(join(root, L"empty"));
        drain();
        draw();
        if (dataSet->nodes.size() != 1 || !dataSet->types.empty() || selectedType != -1 || countRows())
            return 49;
        start(root);
        SendMessageW(win, WM_CLOSE, 0, 0);
        if (worker.joinable())
            worker.join();
        completedScan.reset();
        return IsWindow(win) ? 50 : 0;
    }

    // Interrupt one scan and verify a second scan starts with clean counters.
    if (argc == 3 && S(args[1]) == L"--cancel-test")
    {
        Data d;
        thread t([&] { scan(d, args[2]); });
        Sleep(10);
        stopScan = true;
        t.join();
        if (live.sorting)
            return 7;
        stopScan = false;
        files = 0;
        total = 0;
        Data again;
        scan(again, args[2]);
        return live.sorting && !again.nodes.empty() && again.nodes[0].bytes == total && files > 0 ? 0 : 8;
    }
    // Sample intermediate frames and reconcile the last frame with the completed tree.
    if (argc == 3 && S(args[1]) == L"--live-test")
    {
        began = GetTickCount64();
        busy = true;
        Data d;
        thread t([&] { scan(d, args[2]); });
        int frames = 0;
        bool ok = false;
        for (int i = 0; i < 3000; ++i)
        {
            Sleep(10);
            Preview p;
            {
                lock_guard lock(displayLock);
                p = live;
            }
            if (p.sorting)
                break;
            if (p.count && p.bytes)
            {
                U sum = 0;
                for (auto &g : p.groups)
                    sum += g.bytes;
                if (sum != p.bytes || p.found < p.done)
                {
                    stopScan = true;
                    t.join();
                    return 6;
                }
                SendMessageW(win, WM_PAINT, 0, 0);
                ++frames;
            }
        }
        t.join();
        ok = live.sorting && !d.nodes.empty() && live.bytes == d.nodes[0].bytes && live.count == files &&
             live.done == live.found;
        return ok && frames > 0 ? 0 : 5;
    }
    // Exercise XInput translation and the real window handlers without attaching a pad.
    if (argc == 2 && S(args[1]) == L"--controller-test")
    {
        testingUI = true;
        // Sony reports use distinct button offsets for USB, simple Bluetooth
        // and enhanced Bluetooth. Include Windows' padded simple reports.
        for (int mode = 0; mode < 4; mode++)
        {
            BYTE report[78]{};
            size_t length = mode == 0 ? 64 : mode == 1 ? 10 : 78;
            report[0] = mode == 3 ? 0x31 : 1;
            BYTE *axes = report + (mode == 3 ? 2 : 1);
            fill_n(axes, 4, BYTE(128));
            bool simple = mode == 1 || mode == 2;
            BYTE *buttons = axes + (simple ? 4 : 7);
            BYTE *triggers = axes + (simple ? 7 : 4);
            Input key;
            auto expect = [&](Input expected) { return decodeDualSense(report, length, key) && key == expected; };
            buttons[0] = 8;
            if (!expect(Input::None))
                return 140;
            for (auto [bits, expected] : {pair{0, Input::Previous}, pair{2, Input::Right}, pair{4, Input::Next},
                                          pair{6, Input::Left}, pair{0x18, Input::Context}, pair{0x28, Input::Accept},
                                          pair{0x48, Input::Back}, pair{0x88, Input::Highlight}})
            {
                buttons[0] = BYTE(bits);
                if (!expect(expected))
                    return 141;
            }
            buttons[0] = 8;
            for (auto [bits, expected] : {pair{1, Input::PrevTab}, pair{2, Input::NextTab}, pair{16, Input::Drives},
                                          pair{32, Input::Menu}, pair{64, Input::Rescan}, pair{128, Input::Layout}})
            {
                buttons[1] = BYTE(bits);
                if (!expect(expected))
                    return 142;
            }
            buttons[1] = 0;
            triggers[0] = 255;
            if (!expect(Input::PrevPane))
                return 143;
            triggers[0] = 0;
            triggers[1] = 255;
            if (!expect(Input::NextPane))
                return 144;
            triggers[1] = 0;
            axes[1] = 0;
            if (!expect(Input::Previous))
                return 145;
            axes[1] = 128;
            axes[3] = 255;
            if (!expect(Input::ScrollDown))
                return 146;
            buttons[0] = 15;
            if (decodeDualSense(report, length, key) || decodeDualSense(report, 9, key))
                return 147;
            report[0] = 0xff;
            buttons[0] = 8;
            if (decodeDualSense(report, length, key))
                return 148;
        }
        PadEdges sample;
        XINPUT_GAMEPAD pad{};
        pad.wButtons = XINPUT_GAMEPAD_A;
        if (sample.feed(decodePad(pad), 0) != Input::None)
            return 101;
        sample.feed(Input::None, 1);
        if (sample.feed(decodePad(pad), 2) != Input::Accept || sample.feed(decodePad(pad), 900) != Input::None)
            return 102;
        sample.feed(Input::None, 901);
        pad = {};
        pad.sThumbLY = -22000;
        if (sample.feed(decodePad(pad), 902) != Input::Next || sample.feed(decodePad(pad), 1100) != Input::None ||
            sample.feed(decodePad(pad), 1300) != Input::Next)
            return 103;
        pad.sThumbLY = -4000;
        if (decodePad(pad) != Input::None)
            return 104;
        pad.bRightTrigger = 150;
        if (decodePad(pad) != Input::NextPane)
            return 105;
        // Draw order deliberately disagrees with geometry. The center ray
        // through the wide tile should land on the middle neighbor.
        mapArea = {100, 0, 500, 500};
        hits = {{{110, 10, 200, 180}, Enter, 1}, {{202, 142, 290, 180}, Enter, 2}, {{202, 10, 290, 48}, Enter, 3},
                {{202, 50, 290, 140}, Enter, 4}, {{10, 10, 90, 90}, Enter, 1},     {{292, 10, 380, 180}, Enter, 5}};
        focusOn(0);
        if (adjacentTile(Input::Right) != 3 || adjacentTile(Input::Left) != 0 || adjacentTile(Input::Previous) != 0)
            return 126;
        focusOn(3);
        if (adjacentTile(Input::Previous) != 2 || adjacentTile(Input::Next) != 1 || adjacentTile(Input::Left) != 0 ||
            adjacentTile(Input::Right) != 5)
            return 127;
        resetInteraction();
        auto &d = *dataSet;
        d.nodes = {{L"C:\\", 41, -1, true, {1}}, {L"Folder", 1, 0, true, {2}}, {L"A", 1, 1, false, {}, 0}};
        for (int i = 0; i < 40; i++)
        {
            d.nodes[0].kids.push_back(i + 3);
            d.nodes.push_back({L"file" + to_wstring(i), 1, 0, false, {}, i});
            d.types.emplace_back(L"." + to_wstring(i), i ? 1 : 2);
        }
        auto draw = []() { SendMessageW(win, WM_PAINT, 0, 0); };
        auto press = [&](Input key) {
            navigate(key, true);
            draw();
        };
        auto on = [](Pane pane) { return focused() && paneOf(hits[focusHit]) == pane; };
        draw();
        SendMessageW(win, WM_KEYDOWN, VK_DOWN, 0);
        if (!on(Pane::List) || hits[focusHit].id != 1)
            return 106;
        press(Input::Context);
        if (choices.target != 1 || choices.entries.empty())
            return 107;
        press(Input::Back);
        press(Input::Accept);
        if (current != 1)
            return 108;
        press(Input::Back);
        if (current != 0 || !on(Pane::List) || hits[focusHit].id != 1)
            return 109;
        SendMessageW(win, WM_KEYDOWN, VK_F6, 0);
        if (source != Source::Keyboard || !on(Pane::Map))
            return 122;
        press(Input::Accept);
        if (current != 1 || !on(Pane::Map) || source != Source::Pad)
            return 123;
        press(Input::Back);
        if (!on(Pane::Map) || hits[focusHit].id != 1)
            return 124;
        for (int key : {VK_RETURN, VK_BACK})
        {
            SendMessageW(win, WM_KEYDOWN, key, 0);
            SendMessageW(win, WM_CHAR, key, 0);
            draw();
            if (!on(Pane::Map) || current != (key == VK_RETURN ? 1 : 0))
                return 132;
        }
        useSource(Source::Pad);
        SendMessageW(win, WM_KEYDOWN, VK_SHIFT, 0);
        SendMessageW(win, WM_KEYDOWN, 0xcb, 0);
        SendMessageW(win, WM_MOUSEWHEEL, 0, 0);
        SendMessageW(win, WM_MOUSEMOVE, 0, MAKELPARAM(2, 2));
        if (!focused() || source != Source::Pad)
            return 125;
        anchor = {40, 40};
        anchored = true;
        if (meaningfulMotion({42, 41}, lastPad + 500) || !meaningfulMotion({140, 40}, lastPad + 500))
            return 152;
        SendMessageW(win, WM_LBUTTONDOWN, 0, MAKELPARAM(2, 2));
        if (focused() || showingPrompts())
            return 151;
        press(Input::Next);
        press(Input::NextPane);
        if (!on(Pane::Map))
            return 110;
        press(Input::NextPane);
        if (!on(Pane::Types))
            return 111;
        press(Input::Highlight);
        if (selectedType != 0 || matchAt(0) != 2 || !on(Pane::Types))
            return 112;
        press(Input::Highlight);
        if (selectedType != -1)
            return 113;
        press(Input::ScrollDown);
        if (scroll != 0 || tv.offset != 3 || !on(Pane::Types))
            return 114;
        press(Input::NextPane);
        press(Input::NextPane);
        press(Input::ScrollDown);
        if (scroll != 3 || tv.offset != 3 || !on(Pane::List))
            return 115;
        press(Input::NextTab);
        if (page != 1)
            return 116;
        press(Input::PrevTab);
        press(Input::Next);
        int visible = rows;
        for (int i = 0; i < visible; i++)
            press(Input::Next);
        if (scroll != 1 || !on(Pane::List) || hits[focusHit].id != d.nodes[0].kids[visible])
            return 117;
        press(Input::Menu);
        if (choices.entries.empty())
            return 118;
        press(Input::Next);
        press(Input::Accept);
        if (!layout.stacked || !choices.entries.empty())
            return 119;
        press(Input::Menu);
        press(Input::Back);
        if (!choices.entries.empty())
            return 120;
        // Drive shortcuts must work before a scan and after the map appears.
        // The test dispatcher records the requested drive without reading it.
        for (int empty = 0; empty <= 1; ++empty)
        {
            if (empty)
            {
                dataSet = make_unique<Data>();
                tv = TypeView{};
                mapLayer.clear();
            }
            page = current = scroll = 0;
            resetInteraction();
            driveMask = (1u << 2) | (1u << 3) | (1u << 5);
            drivesUntil = GetTickCount64() + 60000;
            draw();
            auto onDrive = [](int drive) {
                return focused() && hits[focusHit].action == Drive && hits[focusHit].id == drive;
            };
            press(Input::Previous);
            if (!onDrive(2))
                return 153;
            press(Input::Right);
            if (!onDrive(3))
                return 154;
            press(Input::Previous);
            if (!onDrive(3))
                return 155;
            press(Input::Right);
            if (!onDrive(5))
                return 156;
            press(Input::Left);
            if (!onDrive(3))
                return 157;
            auto top = hits[focusHit].r.top;
            press(Input::Next);
            if (!focused() || hits[focusHit].r.top <= top)
                return 158;
            focusOn(findTarget(Pane::Header, Tab, 0));
            press(Input::Right);
            if (!focused() || hits[focusHit].action != Tab || hits[focusHit].id != 1)
                return 159;
            press(Input::Left);
            if (!focused() || hits[focusHit].action != Tab || hits[focusHit].id != 0)
                return 160;
            focusOn(findTarget(Pane::Header, Drive, 3));
            testDrive = -1;
            press(Input::Accept);
            if (testDrive != 3)
                return 161;
        }
        // One physical press may also arrive from a virtual XInput controller.
        dispatchPad(Input::NextTab, true, 1000);
        dispatchPad(Input::NextTab, false, 1030);
        if (page != 1 || !sonyPrompts)
            return 149;
        dispatchPad(Input::PrevTab, false, 1350);
        if (page != 0 || sonyPrompts)
            return 150;
        busy = true;
        stopScan = false;
        navigate(Input::NextTab, true);
        navigate(Input::Back, true);
        if (!stopScan || page != 0)
            return 121;
        return 0;
    }
    // Check navigation and divider dragging across both pane orientations and all tile modes.
    if (argc == 2 && S(args[1]) == L"--navigation-test")
    {
        testingUI = true;
        auto &a = dataSet->nodes;
        a = {{L"C:\\", 30, -1, true, {1, 2}}, {L"Folder", 20, 0, true, {3}}, {L"B", 10, 0}, {L"A", 20, 1}};
        auto draw = []() { SendMessageW(win, WM_PAINT, 0, 0); };
        for (int mode = 0; mode < 2; mode++)
            for (int tile = 0; tile < 3; tile++)
            {
                layout.stacked = mode;
                layout.tiles = tile;
                draw();
                int first = findTarget(Pane::Map, Enter, 1), second = findTarget(Pane::Map, Enter, 2);
                if (first < 0 || second < 0)
                    return 128;
                bool across = hits[first].r.right <= hits[second].r.left;
                focusOn(first);
                navigate(across ? Input::Right : Input::Next, true);
                if (focusHit != second)
                    return 129;
                navigate(across ? Input::Right : Input::Next, true);
                if (focusHit != second)
                    return 130;
                SendMessageW(win, WM_KEYDOWN, across ? VK_LEFT : VK_UP, 0);
                if (focusHit != first)
                    return 131;
                useSource(Source::Mouse);
                RECT cross;
                if (IntersectRect(&cross, &mapArea, &listArea) || IsRectEmpty(&mapArea) || IsRectEmpty(&listArea))
                    return 10;
                auto pos = [](RECT b) { return MAKELPARAM((b.left + b.right) / 2, (b.top + b.bottom) / 2); };
                LPARAM pt = MAKELPARAM(mapArea.left + 5, mapArea.top + 5);
                SendMessageW(win, WM_LBUTTONUP, 0, pt);
                if (current != 1)
                    return 11;
                draw();
                SendMessageW(win, WM_RBUTTONUP, 0, pos(mapArea));
                if (current != 0)
                    return 12;
                draw();
                DWORD old = layout.fraction();
                SendMessageW(win, WM_LBUTTONDOWN, 0, pos(divider));
                SendMessageW(win, WM_MOUSEMOVE, MK_LBUTTON, pos(mapArea));
                SendMessageW(win, WM_LBUTTONUP, 0, pos(mapArea));
                if (dragSplit || layout.fraction() == old)
                    return 13;
                layout = LayoutPrefs{};
            }
        HMENU menu = itemCommands(true, 1);
        bool ok = GetMenuState(menu, 1, MF_BYCOMMAND) != UINT(-1);
        DestroyMenu(menu);
        if (!ok)
            return 14;
        scroll = 7;
        run(Enter, 1);
        run(Up, 0);
        return scroll == 7 ? 0 : 15;
    }
    // Check case folding, nested matches, live selection, clearing and keyboard search.
    if (argc == 3 && S(args[1]) == L"--types-test")
    {
        testingUI = true;
        auto &d = *dataSet;
        scan(d, args[2]);
        int key = -1;
        for (int i = 0; i < int(d.types.size()); ++i)
            if (d.types[i].first == L".bin")
                key = i;
        if (key < 0 || d.types[key].second != 11 || !live.breakdown)
            return 21;
        auto draw = []() { SendMessageW(win, WM_PAINT, 0, 0); };
        auto click = [&](int k) {
            for (auto h : hits)
                if (h.action == PickType && h.id == k)
                {
                    SendMessageW(win, WM_LBUTTONUP, 0, MAKELPARAM(h.r.left + 8, h.r.top + 5));
                    return true;
                }
            return false;
        };
        busy = true;
        began = GetTickCount64();
        draw();
        if (!click(key))
            return 22;
        draw();
        if (accumulate(liveMatch.begin(), liveMatch.end(), 0ull) != 11)
            return 23;
        busy = false;
        selectedType = previewType;
        int folder = -1;
        for (int i : d.nodes[0].kids)
            if (d.nodes[i].dir)
                folder = i;
        if (folder < 0)
            return 24;
        for (int mode = 0; mode < 2; ++mode)
            for (int tile = 0; tile < 3; ++tile)
            {
                layout.stacked = mode;
                layout.tiles = tile;
                draw();
                RECT cross;
                if (IntersectRect(&cross, &typeArea, &mapArea) || IntersectRect(&cross, &typeArea, &listArea))
                    return 25;
                if (matchAt(0) != 11 || matchAt(folder) != 2)
                    return 26;
                run(Enter, folder);
                draw();
                if (tv.totals[key] != 2 || tv.order.size() != 2)
                    return 27;
                if (!click(key))
                    return 28;
                draw();
                if (selectedType != -1 || !tv.matched.empty())
                    return 29;
                if (!click(key))
                    return 30;
                draw();
                run(Up, 0);
            }
        draw();
        if (!click(-1) || selectedType != -1)
            return 31;
        SendMessageW(win, WM_CHAR, 'T', 0);
        SendMessageW(win, WM_CHAR, 'M', 0);
        draw();
        SendMessageW(win, WM_KEYDOWN, VK_RETURN, 0);
        draw();
        if (selectedType < 0 || d.types[selectedType].first != L".tmp" || matchAt(0) != 4 || !typeQuery.empty())
            return 32;
        SendMessageW(win, WM_KEYDOWN, VK_ESCAPE, 0);
        if (selectedType != -1)
            return 33;
        return 0;
    }

    // Render all four pages using synthetic data without scanning a real drive.
    if (argc == 3 && S(args[1]) == L"--compare-ui")
    {
        testingUI = true;
        scan(*dataSet, args[2]);
        run(Tab, 2);
        run(CompareCopies, 0);
        if (!busy || !comparing)
            return 78;
        while (!resultReady)
            Sleep(5);
        SendMessageW(win, WM_APP + 1, 0, 0);
        SendMessageW(win, WM_PAINT, 0, 0);
        if (busy || comparing || countRows() != 5 || !copies.checked)
            return 79;
        if (none_of(hits.begin(), hits.end(), [](const Hit &h) { return h.action == Export; }))
            return 84;
        for (int i = 0; i < int(hits.size()); ++i)
            if (hits[i].action == Enter)
            {
                focusHit = i;
                break;
            }
        if (focusHit < 0 || focusHit >= int(hits.size()))
            return 86;
        int expectedNode = hits[focusHit].id;
        SendMessageW(win, WM_KEYDOWN, VK_APPS, 0);
        if (testMenuNode != expectedNode)
            return 87;
        run(CompareCopies, 0);
        stopScan = true;
        while (!resultReady)
            Sleep(5);
        SendMessageW(win, WM_APP + 1, 0, 0);
        if (busy || comparing || countRows() != 5)
            return 80;
        return 0;
    }
    if (argc == 2 && S(args[1]) == L"--appearance-test")
    {
        testingUI = true;
        applyAppearance(true);
        if (!highContrast || ink != GetSysColor(COLOR_WINDOWTEXT) || bg != GetSysColor(COLOR_WINDOW))
            return 85;
        SendMessageW(win, WM_PAINT, 0, 0);
        for (int a : {0, 1, 2})
            for (int b : {0, 1, 2, 3})
            {
                appearance = a;
                language = b;
                applyAppearance();
                if (b && localeId != b)
                    return 66;
                if (abs(lightness(ink) - lightness(bg)) < 80)
                    return 67;
                for (int tab : {0, 1, 3, 4, 2})
                {
                    page = tab;
                    SendMessageW(win, WM_PAINT, 0, 0);
                }
            }
        return 0;
    }
    if (argc == 2 && S(args[1]) == L"--smoke")
    {
        Data d;
        d.nodes = {{L"C:\\", 15, -1, true, {1, 2}}, {L"sample.bin", 10, 0}, {L"demo.tmp", 5, 0}};
        d.largest = {1, 2};
        d.review = {2};
        d.types = {{L".bin", 10}, {L".tmp", 5}};
        d.apps = {{L"Example", L"Publisher", L"", 10}};
        *dataSet = move(d);
        refreshApps();
        for (int tab : {0, 1, 3, 4, 2})
        {
            page = tab;
            RedrawWindow(win, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
            SendMessageW(win, WM_PAINT, 0, 0);
            if (hits.size() < 6)
                return 4;
        }
        return 0;
    }
    loadLayout();
    DWORD enabled = 1, len = sizeof(enabled);
    if (!RegGetValueW(HKEY_CURRENT_USER, layoutKey, L"Controller", RRF_RT_REG_DWORD, nullptr, &enabled, &len))
        controllerEnabled = enabled != 0;
    ShowWindow(win, SW_SHOW);
    loadDisplay();
    if (argc == 2 && args[1][0])
        start(args[1]);
    LocalFree(args);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    if (worker.joinable())
        worker.join();
    completedScan.reset();
    for (auto font : fonts)
        if (font)
            DeleteObject(font);
    cancelReport = true;
    if (reportThread.joinable())
        reportThread.join();
    CoUninitialize();
    return 0;
}
#ifndef CARGO_PLUGIN

// The standalone executable supplies its own Windows entry point. Cargo uses main.rs.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    return storage_main();
}
#endif
