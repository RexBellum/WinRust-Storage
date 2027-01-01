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
    U extra = 0, comparisons = 0, indexed = 0;
    bool checked = false;
};
Copies copies, pendingCopies;
bool comparing = false;
atomic<int> candidates = 0, inspected = 0;
using Identity = array<BYTE, 24>;
// Identity alone survives an in-place rewrite, even when the size is unchanged.
struct FileVersion
{
    Identity identity{};
    U written = 0;
    bool operator==(const FileVersion &) const = default;
};
using Reader = unique_ptr<void, decltype(&CloseHandle)>;

// Avoid hydrating placeholders and do not follow final links. Deny concurrent writes
// and deletion while comparing. Refuse files whose size changed since enumeration.
Reader openCopy(const Data &d, int id, FileVersion &version)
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
    static_assert(sizeof(key) == sizeof(version.identity));
    memcpy(version.identity.data(), &key, sizeof(key));
    version.written = (U(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
    return file;
}

// The samples and rolling checksum are filters only. Even identical filters must
// pass byte comparison. Read at most two small blocks on the ordinary path.
bool copyKey(HANDLE file, U length, vector<BYTE> &scratch, bool full, U &value)
{
    value = 0;
    auto readAt = [&](U offset, U amount) {
        LARGE_INTEGER pos{};
        pos.QuadPart = LONGLONG(offset);
        if (!SetFilePointerEx(file, pos, nullptr, FILE_BEGIN))
            return false;
        while (amount && !stopScan)
        {
            DWORD got = 0, take = DWORD(min<U>(scratch.size(), amount));
            if (!ReadFile(file, scratch.data(), take, &got, nullptr) || got != take)
                return false;
            // Process one machine word at a time, including a zero-padded last word.
            for (DWORD i = 0; i < take; i += 8)
            {
                U word = 0;
                memcpy(&word, scratch.data() + i, min<DWORD>(8, take - i));
                value = (value ^ word) * 1099511628211ull;
                value ^= value >> 31;
            }
            amount -= take;
        }
        return !stopScan;
    };
    if (full || length <= 8192)
        return readAt(0, length);
    return readAt(0, 4096) && readAt(length - 4096, 4096);
}

bool unchanged(const Data &d, int id, const FileVersion &stamp)
{
    FileVersion now;
    return openCopy(d, id, now) && stamp == now;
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
    if (stopScan)
        return result;
    sort(ids.begin(), ids.end(), [&](int a, int b) { return size(a) > size(b); });
    int count = 0;
    for (size_t i = 0; i < ids.size() && !stopScan; i++)
        if ((i && size(ids[i - 1]) == size(ids[i])) || (i + 1 < ids.size() && size(ids[i + 1]) == size(ids[i])))
            ++count;
    candidates = count;
    vector<BYTE> a(128 * 1024), b(a.size());
    struct Group
    {
        FileVersion key;
        int first;
        // Singletons require no separate member allocation.
        vector<pair<int, FileVersion>> members;
    };
    struct Bucket
    {
        vector<Group> simple;
        // Allocate the secondary index only for repeated sample collisions.
        unique_ptr<unordered_map<U, vector<Group>>> index;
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
        unordered_map<U, Bucket> buckets;
        for (; i < end && !stopScan; i++)
        {
            int id = ids[i];
            FileVersion key{};
            auto file = openCopy(d, id, key);
            ++inspected;
            if (!file)
            {
                ++result.unreadable;
                continue;
            }
            if (seen.contains(key.identity))
            {
                ++result.aliases;
                continue;
            }
            U sample = 0;
            DWORD got = 0;
            if (!copyKey(file.get(), length, a, false, sample))
            {
                ++result.unreadable;
                continue;
            }
            seen.insert(key.identity);
            auto &bucket = buckets[sample];
            // Four distinct representatives sharing both ends indicate a run of similar
            // files. Index the middle as well to avoid reopening every previous candidate.
            if (!bucket.index && bucket.simple.size() >= 4)
            {
                bucket.index = make_unique<unordered_map<U, vector<Group>>>();
                for (auto &group : bucket.simple)
                {
                    FileVersion original{};
                    auto other = openCopy(d, group.first, original);
                    U fingerprint = 0;
                    if (!other || original != group.key || !copyKey(other.get(), length, b, true, fingerprint))
                    {
                        ++result.unreadable;
                        continue;
                    }
                    (*bucket.index)[fingerprint].push_back(move(group));
                    group.members.clear();
                    ++result.indexed;
                }
            }
            U keyValue = 0;
            if (bucket.index)
            {
                if (!copyKey(file.get(), length, a, true, keyValue))
                {
                    ++result.unreadable;
                    continue;
                }
                ++result.indexed;
            }
            auto &groups = bucket.index ? (*bucket.index)[keyValue] : bucket.simple;
            bool handled = false;
            for (auto &group : groups)
            {
                FileVersion original{};
                auto other = openCopy(d, group.first, original);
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
                ++result.comparisons;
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
                    group.members.emplace_back(id, key);
                    handled = true;
                }
                if (handled || stopScan)
                    break;
            }
            if (!handled)
                groups.push_back({key, id, {}});
        }
        auto collect = [&](const vector<Group> &groups) {
            for (auto &group : groups)
            {
                if (stopScan)
                    return;
                if (group.members.empty())
                    continue;
                // Recheck every path before counting it. A replaced representative must
                // never connect two sets compared against different contents.
                size_t begin = result.ids.size();
                auto keep = [&](int id, const FileVersion &stamp) {
                    if (unchanged(d, id, stamp))
                        result.ids.push_back(id);
                    else
                        ++result.unreadable;
                };
                keep(group.first, group.key);
                for (auto &member : group.members)
                {
                    if (stopScan)
                        return;
                    keep(member.first, member.second);
                }
                size_t valid = result.ids.size() - begin;
                if (valid < 2)
                {
                    result.ids.resize(begin);
                    continue;
                }
                result.extra += length * (valid - 1);
                result.groups.resize(result.ids.size(), ++result.count);
            }
        };
        for (auto &entry : buckets)
        {
            if (stopScan)
                return result;
            auto &bucket = entry.second;
            collect(bucket.simple);
            if (bucket.index)
                for (auto &pair : *bucket.index)
                    collect(pair.second);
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
