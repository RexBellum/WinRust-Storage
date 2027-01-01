// SPDX-License-Identifier: MIT OR Apache-2.0
// Use the production scanner without its GUI entry point. This console tool
// measures a single scan and prints aggregate figures without file names.
#define CARGO_PLUGIN
#include "storage.cpp"
#include <psapi.h>
int wmain(int argc, wchar_t **argv)
{
    if (argc != 2)
        return 2;
    Data d;
    auto t = GetTickCount64();
    scan(d, argv[1]);
    auto elapsed = GetTickCount64() - t;
    if (d.rootError || d.nodes.empty())
    {
        printf("root error %lu\n", d.rootError);
        return 3;
    }
    // Time only the scan. Check extension and directory totals afterwards.
    U sum = 0;
    for (auto &v : d.types)
        sum += v.second;
    U folders = 0;
    for (auto &x : d.nodes)
        if (x.dir)
        {
            ++folders;
            U check = 0;
            for (int child : x.kids)
                check += d.nodes[child].bytes;
            if (check != x.bytes)
                return 4;
        }
    if (sum != d.nodes.front().bytes || sum != total || files != live.count || live.bytes != sum)
        return 5;
    // The peak includes verification and excludes the interactive map window.
    PROCESS_MEMORY_COUNTERS pm{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm)))
        return 6;
    printf("files %d folders %llu skipped %d elapsed_ms %llu peak_working_MiB %.2f verified logical totals\n",
           files.load(), folders, d.skipped, elapsed, pm.PeakWorkingSetSize / 1048576.);
    return 0;
}
