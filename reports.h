// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Reports cover every file under the visible folder, independent of the active highlight.
// The background writer borrows the completed Data object. start() blocks replacement
// until the UI has joined this worker, including when the user closes the window.
string utf8(const S &s)
{
    if (s.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    if (!n)
        throw runtime_error("UTF-8 conversion");
    string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}
string field(const S &s, bool json)
{
    string out = "\"";
    auto raw = utf8(s);
    // Neutralize spreadsheet formulas while retaining exact strings in JSON.
    auto first = raw.find_first_not_of(" \r\n\t");
    if (!json && first != string::npos && string("=+-@").find(raw[first]) != string::npos)
        out += "'";
    for (unsigned char c : raw)
    {
        if (json && c < 32)
        {
            char esc[7];
            sprintf_s(esc, "\\u%04x", unsigned(c));
            out += esc;
        }
        else
        {
            if (c == '"')
                out += json ? '\\' : '"';
            if (json && c == '\\')
                out += '\\';
            out += char(c);
        }
    }
    return out + "\"";
}
atomic<bool> cancelReport = false, reportReady = false;

bool reportOK = false;
bool writeReport(const Data &d, int root, const S &dest, bool json)
{
    // A sibling temporary file keeps an existing report intact on disk-full or cancellation.
    GUID g{};
    wchar_t suffix[48] = {};
    if (FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g, suffix, 48))
        return false;
    S tmp = extended(dest) + L"." + suffix + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    bool ok = false;
    try
    {
        string buffer = json ? "{\"scope\":\"relative paths\",\"scan_skipped\":" + to_string(d.skipped) + ",\"files\":["
                             : "\xEF\xBB\xBFrelative_path,extension,logical_bytes\r\n";
        auto flush = [&]() {
            DWORD n = 0;
            if (!WriteFile(f, buffer.data(), DWORD(buffer.size()), &n, nullptr) || n != buffer.size())
                throw runtime_error("Write");
            buffer.clear();
        };
        V stack{root};
        bool first = true;
        S base = join(path(d, root), L"");
        while (!stack.empty() && !cancelReport)
        {
            int id = stack.back();
            stack.pop_back();
            auto &v = d.nodes[id];
            if (v.dir)
            {
                stack.insert(stack.end(), v.kids.rbegin(), v.kids.rend());
                continue;
            }
            S rel = path(d, id).substr(base.size());
            auto name = field(rel, json), ext = field(v.kind < 0 ? S{} : d.types[v.kind].first, json);
            if (json)
            {
                if (!first)
                    buffer += ",";
                buffer += "\n{\"relative_path\":" + name + ",\"extension\":" + ext +
                          ",\"logical_bytes\":" + to_string(v.bytes) + "}";
            }
            else
                buffer += name + "," + ext + "," + to_string(v.bytes) + "\r\n";
            first = false;
            if (buffer.size() >= 65536)
                flush();
        }
        if (json)
            buffer += "\n]}\n";
        flush();
        ok = FlushFileBuffers(f) != 0;
    }
    catch (...)
    {
        ok = false;
    }
    CloseHandle(f);
    if (ok && !cancelReport &&
        MoveFileExW(tmp.c_str(), extended(dest).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
void exportReport()
{
    if (busy || reportThread.joinable() || dataSet->nodes.empty() || page != 0)
        return;
    IFileSaveDialog *dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
        return;
    COMDLG_FILTERSPEC formats[] = {{L"CSV (*.csv)", L"*.csv"}, {L"JSON (*.json)", L"*.json"}};
    dlg->SetFileTypes(2, formats);
    dlg->SetDefaultExtension(L"csv");
    dlg->SetFileName(L"storage-report");
    dlg->SetTitle(tr(L"Export this folder and all subfolders", L"Экспорт папки с подпапками",
                     L"Exportar esta carpeta y sus subcarpetas"));
    dlg->SetOptions(FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM | FOS_STRICTFILETYPES);
    S dest;
    IShellItem *item = nullptr;
    if (SUCCEEDED(dlg->Show(win)) && SUCCEEDED(dlg->GetResult(&item)))
    {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)))
        {
            dest = p;
            CoTaskMemFree(p);
        }
        item->Release();
    }
    dlg->Release();
    if (dest.empty() || busy || !IsWindow(win) || reportThread.joinable())
        return;
    auto dot = dest.rfind(L'.');
    if (dot == S::npos)
        return;
    bool json = !_wcsicmp(dest.c_str() + dot, L".json");
    if (!json && _wcsicmp(dest.c_str() + dot, L".csv"))
        return;
    cancelReport = false;
    reportReady = false;
    if (!SetTimer(win, 2, 150, nullptr))
        return;
    try
    {
        reportThread = thread([dest, json, root = current, source = dataSet.get()] {
            try
            {
                reportOK = writeReport(*source, root, dest, json);
            }
            catch (...)
            {
                reportOK = false;
            }
            reportReady = true;
        });
    }
    catch (...)
    {
        KillTimer(win, 2);
        status = L"Export could not start.";
    }
    redraw();
}
