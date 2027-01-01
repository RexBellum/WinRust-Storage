// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include <array>
#include <set>

// Duplicate analysis is opt-in. Only the worker touches its provisional result.
// Row IDs reference the current immutable scan and expire on the next successful scan.
struct Copies
{
    V ids, groups;
    int count = 0, aliases = 0, unreadable = 0;
    U extra = 0;
    bool checked = false;
};
Copies copies, pendingCopies;
bool comparing = false;
atomic<int> candidates = 0, inspected = 0;
using Identity = array<BYTE, 24>;
using Reader = unique_ptr<void, decltype(&CloseHandle)>;

// Avoid hydrating placeholders and do not follow final links. Deny concurrent writes
// and deletion while comparing. Refuse files whose size changed since enumeration.
Reader openCopy(const Data &d, int id, Identity &identity)
{
    Reader none(nullptr, CloseHandle);
    auto name = extended(path(d, id));
    constexpr DWORD skip = FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                           FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN;
    if (GetFileAttributesW(name.c_str()) & skip)
        return none;
    HANDLE raw = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (raw == INVALID_HANDLE_VALUE)
        return none;
    Reader file(raw, CloseHandle);
    BY_HANDLE_FILE_INFORMATION info{};
    FILE_ID_INFO key{};
    if (!GetFileInformationByHandle(raw, &info) || (info.dwFileAttributes & skip) ||
        ((U(info.nFileSizeHigh) << 32) | info.nFileSizeLow) != d.nodes[id].bytes ||
        !GetFileInformationByHandleEx(raw, FileIdInfo, &key, sizeof(key)))
        return none;
    static_assert(sizeof(key) == sizeof(identity));
    memcpy(identity.data(), &key, sizeof(key));
    return file;
}

Copies compareFiles(const Data &d)
{
    Copies result;
    // Sort indices by length, leaving the treemap and file ordering untouched.
    V ids;
    for (int i = 0; i < int(d.nodes.size()) && !stopScan; i++)
        if (!d.nodes[i].dir && d.nodes[i].bytes)
            ids.push_back(i);
    auto size = [&](int i) { return d.nodes[i].bytes; };
    sort(ids.begin(), ids.end(), [&](int a, int b) { return size(a) > size(b); });
    for (size_t i = 0; i < ids.size(); i++)
        if ((i && size(ids[i - 1]) == size(ids[i])) || (i + 1 < ids.size() && size(ids[i + 1]) == size(ids[i])))
            ++candidates;
    vector<BYTE> a(128 * 1024), b(a.size());
    struct Group
    {
        Identity key;
        V members;
    };
    for (size_t i = 0; i < ids.size() && !stopScan;)
    {
        U length = size(ids[i]);
        size_t end = i + 1;
        while (end < ids.size() && size(ids[end]) == length)
            ++end;
        if (end == i + 1)
        {
            i = end;
            continue;
        }
        set<Identity> seen;
        unordered_map<U, vector<Group>> buckets;
        for (; i < end && !stopScan; i++)
        {
            int id = ids[i];
            Identity key{};
            auto file = openCopy(d, id, key);
            ++inspected;
            if (!file)
            {
                ++result.unreadable;
                continue;
            }
            if (!seen.insert(key).second)
            {
                ++result.aliases;
                continue;
            }
            // A small prefix only narrows the candidates. Equality always requires all bytes.
            DWORD want = DWORD(min<U>(length, 4096)), got = 0;
            if (!ReadFile(file.get(), a.data(), want, &got, nullptr) || got != want)
            {
                ++result.unreadable;
                continue;
            }
            U prefix = 0;
            for (DWORD j = 0; j < got; j++)
                prefix = prefix * 131 + a[j];
            auto &groups = buckets[prefix];
            bool handled = false;
            for (auto &group : groups)
            {
                Identity original{};
                auto other = openCopy(d, group.members.front(), original);
                if (!other || original != group.key)
                {
                    ++result.unreadable;
                    continue;
                }
                if (!SetFilePointerEx(file.get(), {}, nullptr, FILE_BEGIN))
                {
                    ++result.unreadable;
                    handled = true;
                    break;
                }
                U remaining = length;
                while (remaining && !stopScan)
                {
                    DWORD take = DWORD(min<U>(remaining, a.size()));
                    if (!ReadFile(file.get(), a.data(), take, &got, nullptr) || got != take ||
                        !ReadFile(other.get(), b.data(), take, &got, nullptr) || got != take)
                    {
                        ++result.unreadable;
                        handled = true;
                        break;
                    }
                    if (memcmp(a.data(), b.data(), take))
                        break;
                    remaining -= take;
                }
                if (!remaining)
                {
                    group.members.push_back(id);
                    handled = true;
                }
                if (handled || stopScan)
                    break;
            }
            if (!handled)
                groups.push_back({key, {id}});
        }
        for (auto &bucket : buckets)
            for (auto &group : bucket.second)
                if (group.members.size() > 1)
                {
                    ++result.count;
                    result.extra += length * (group.members.size() - 1);
                    for (int id : group.members)
                    {
                        result.ids.push_back(id);
                        result.groups.push_back(result.count);
                    }
                }
    }
    result.checked = !stopScan;
    return result;
}

void checkCopies()
{
    if (busy || reportThread.joinable() || dataSet->nodes.empty())
        return;
    if (!SetTimer(win, 1, 100, nullptr))
        return;
    stopScan = false;
    resultReady = false;
    comparing = busy = true;
    appsBusy = false;
    inspected = candidates = 0;
    resetInteraction();
    try
    {
        worker = thread([] {
            try
            {
                pendingCopies = compareFiles(*dataSet);
            }
            catch (...)
            {
                pendingCopies = {};
            }
            resultReady.store(true, memory_order_release);
            PostMessageW(win, WM_APP + 1, 0, 0);
        });
    }
    catch (...)
    {
        KillTimer(win, 1);
        busy = comparing = false;
        status = L"Could not start comparison.";
    }
    redraw();
}
