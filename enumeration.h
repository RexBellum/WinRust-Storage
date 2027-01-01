// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Use documented directory metadata calls. Never open a raw volume or request elevation.
bool ntfsFolder(const S &root)
{
    wchar_t mount[MAX_PATH + 1]{}, fs[32]{};
    return GetVolumePathNameW(root.c_str(), mount, MAX_PATH) && GetDriveTypeW(mount) == DRIVE_FIXED &&
           GetVolumeInformationW(mount, nullptr, 0, nullptr, nullptr, nullptr, fs, 32) && !_wcsicmp(fs, L"NTFS");
}

// FileFullDirectoryInfo advances the handle on each call. Restart with FindFirstFile
// only before producing a batch, otherwise a retry could count children twice.
template <class Accept>
bool readDirectoryBatch(const S &folder, vector<unsigned long long> &block, Accept accept, DWORD &error)
{
    HANDLE raw = CreateFileW(extended(folder).c_str(), FILE_LIST_DIRECTORY,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                             FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw == INVALID_HANDLE_VALUE)
        return false;
    unique_ptr<void, decltype(&CloseHandle)> handle(raw, CloseHandle);
    if (block.empty())
        block.resize(8192);
    bool received = false;
    while (!stopScan)
    {
        if (!GetFileInformationByHandleEx(raw, FileFullDirectoryInfo, block.data(), DWORD(block.size() * sizeof(U))))
        {
            DWORD code = GetLastError();
            if (code == ERROR_NO_MORE_FILES)
                return true;
            if (!received)
                return false;
            error = code;
            return true;
        }
        received = true;
        auto p = reinterpret_cast<const FILE_FULL_DIR_INFO *>(block.data());
        for (;;)
        {
            accept(p->FileName, p->FileNameLength / sizeof(wchar_t), p->FileAttributes, U(p->EndOfFile.QuadPart));
            if (!p->NextEntryOffset || stopScan)
                break;
            p = reinterpret_cast<const FILE_FULL_DIR_INFO *>(reinterpret_cast<const BYTE *>(p) + p->NextEntryOffset);
        }
    }
    return true;
}
