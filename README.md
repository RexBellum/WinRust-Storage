# WinRust Storage

[![Windows x64 build and tests](https://github.com/RexBellum/WinRust-Storage/actions/workflows/windows.yml/badge.svg)](https://github.com/RexBellum/WinRust-Storage/actions/workflows/windows.yml)

**Bellum Labs · Windows x64 · 0.9.6 · [MIT](LICENSE-MIT) or [Apache 2.0](LICENSE-APACHE)**

Find the folders consuming your disk space, then see what kinds of files are inside them. WinRust Storage combines a live treemap, a size-ranked folder list and a searchable file-type panel in one native Windows window.

## Download for Windows x64

**[Install for my account](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/WinRust-Storage-0.9.6-Setup-x64.exe)** · **[Download winrust-storage.exe](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/winrust-storage.exe)** · [Portable ZIP with guide and licenses](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/WinRust-Storage-0.9.6-Portable.zip) · [SHA-256 checksums](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/SHA256SUMS.txt)

[0.9.6](https://github.com/RexBellum/WinRust-Storage/releases/tag/v0.9.6) is an **unsigned prerelease**. Windows may display an unknown-publisher warning. Setup adds a per-user Start menu shortcut and an Installed Apps entry. For portable use, run the bare executable or extract the ZIP. All three options run independently of WinRust.

**Try this first.** Scan a project folder and select `.zip` in **File types**. If archives account for 3 GiB of a 12 GiB folder, the bottom quarter lights up in the folder’s color and the rest dims. High contrast uses the system highlight. The block keeps its original size. Open the folder to see which subfolders contain those archives. Right-click the map to go back.

[Build](#build-and-run) · [Controls](#controls) · [How scanning works](#how-scanning-works) · [Tests](#tests-and-profiling) · [WinRust integration](#experimental-winrust-integration) · [License](#license)

![Disk map with folder sizes and extension totals](docs/map.png)

**Where are the archives?** In this synthetic 142 GiB studio library, selecting `.zip` reveals that Projects contains 21.32 GiB of archives. The [highlighted map](docs/zip.png) keeps each folder at its original size so you can compare it with the [stacked layout](docs/stack.png) and [light theme](docs/light.png).

![The brighter lower sections show the proportion of ZIP files in each folder](docs/zip.png)

[Changelog](CHANGELOG.md) · [Roadmap](docs/ROADMAP.md) · [Contributing](CONTRIBUTING.md)

## Project status

The standalone executable is an independent C++20 and Win32 application. It works alongside Explorer or [WinRust](https://github.com/HuhDept/WinRust) without changing the desktop shell. The [integration guide](docs/INTEGRATION.md) covers the proposed WinRust-managed edition, pinned to upstream commit `bf4b412ec7`. Approval and upstream release are pending.

The [0.9.6 downloads](https://github.com/RexBellum/WinRust-Storage/releases/tag/v0.9.6) are for testing. Routine CI runs verify local packages without publishing new releases. See [RELEASE.md](RELEASE.md) for test results and remaining release checks.

## Build and run

Use 64-bit Windows, Git, Visual Studio 2022 with **Desktop development with C++**, and a Windows SDK containing `rc.exe`. Use PowerShell 7 for the test and packaging scripts. The standalone build does not require Rust.

Open an **x64 Developer PowerShell** for Visual Studio. The scripts also look for the default Visual Studio 2022 Community installation.

~~~powershell
git clone https://github.com/RexBellum/WinRust-Storage.git
Set-Location WinRust-Storage
.\build.cmd
.\winrust-storage.exe
~~~

To open a particular location, pass its path as the first argument.

~~~powershell
.\winrust-storage.exe "$env:USERPROFILE\Downloads"
~~~

If you already have a portable ZIP, extract it and run `winrust-storage.exe` as a standard user. Compare the output of `Get-FileHash .\winrust-storage.exe -Algorithm SHA256` with the bundled `SHA256SUMS.txt` to check for accidental changes. The checksum does not establish who signed or supplied the package.

## Explore a scan

Choose a drive button, select **Scan folder**, or drag a folder onto the window. During discovery, the map updates alongside the file count, total logical size, average files per second and elapsed time. The activity bar moves while the scanner discovers more directories. The pending count can grow as new branches appear.

| View | What to look for |
| --- | --- |
| Disk map | The immediate children of the current folder, ranked by size. The file-type panel includes all descendants. |
| Duplicates | On-demand byte comparison with numbered groups, logical extra-copy totals and Explorer navigation. |
| Largest files | Up to 1,000 files across the entire scan. Click a file to reveal it in Explorer. |
| Applications | Registered desktop applications with publisher size estimates. Select an entry to scan its recorded install location when available. |
| Cleanup review | Files ending in `.tmp`, `.bak`, `.log`, `.dmp` or `.old`. These are candidates for inspection and may still be needed. |

**Cleanup is read-only.** The application does not delete the flagged files. **Uninstall via Settings** offers to copy an app name and opens Windows Installed Apps. Verify the publisher and complete any removal in Windows. The scanner never runs a registry uninstall command.

### Controls

| Action | Mouse or keyboard |
| --- | --- |
| Choose a folder or refresh | Ctrl+O or F5 |
| Switch between the five views | Ctrl+1 through Ctrl+5 |
| Enter a folder or reveal a file | Left-click its row or block |
| Go up and restore the previous scroll position | Right-click the completed map or press Backspace with an empty search |
| Show item options | Shift+F10 on a focused item, Ctrl-click a block, right-click a row or use the three-dot button |
| Highlight a file type | Click an extension. After scanning, type part of an extension and press Enter for the first visible match. |
| Clear a highlight | Click the selected type again or use **Clear**. After scanning, Esc clears the search first, then the selection. |
| Cancel an active scan | Esc or **Cancel scan**. The last completed result is retained. |
| Move through visible controls | Tab, Shift+Tab and Enter |
| Change the layout | Ctrl+L switches orientation. Drag the divider or open **Layout** for tile directions and reset. |

The file-type list scrolls independently under the mouse. Hover over a block to inspect its size. A fine line marks the boundary between matching and remaining space. Very small blocks can disappear at the current zoom level. Their rows remain accessible in the list.

## Check for duplicates

Scan a folder, press **Ctrl+5**, then choose **Check duplicates**. The comparison covers the entire scan root, including folders outside the current map view. For a narrower search, scan that folder directly. Press **Esc** to cancel and keep the previous completed comparison.

The scanner groups nonempty files by length, checks the first and last 4 KiB of larger files, and uses a full-file checksum to narrow crowded groups of candidates. It then compares all bytes of the main data stream before grouping matches. Hard-linked names for the same file count once. Inaccessible files, offline placeholders and files without usable identities may be skipped. Many similar files or slow drives can make this step expensive.

Each group has a number. Click a row to reveal its location in Explorer. Three identical 2 GiB files contribute 4 GiB to the extra-copy total. This is a logical estimate. Compression, sparse files and shared storage can change the physical space involved. The tool never deletes or merges copies. Recheck after changes and review the purpose of each copy, including backups.

![Read-only duplicate groups in a synthetic studio library](docs/copies.png)

## Export duplicate groups

After **Check duplicates** finishes, press **Ctrl+E** on the **Duplicates** tab. The CSV and JSON reports contain only verified matches. Each row includes a group number, a path relative to the scan root, an extension and a logical byte count. JSON includes group totals, extra logical bytes, hard-link aliases and skipped reads. Group numbers apply to one comparison. Review filenames before sharing. Disk map exports still cover every scanned file under the visible folder.

## Fullscreen and display size

Use **F11** or the toolbar button to fill the current monitor. Press F11 again to restore the previous desktop window. On a controller, open **Options** (PlayStation) or **Menu** (Xbox) and choose the display setting. Display changes are also available during a scan.

Choose **Desktop (100%)**, **Handheld (125%)** or **Large (150%)** in Layout. **Ctrl + Plus** and **Ctrl + Minus** step through sizes. **Ctrl + 0** resets the current mode to 100%. The app remembers the last mode and saves separate sizes for windowed and fullscreen use. On small screens it limits the scale to keep controls accessible. Try 125% first on a 1280×800 display.

![Fullscreen at 125% with DualSense prompts and sample data](docs/handheld.png)

## Controller support

**Quick scan with a controller.** From a fresh window, press **Up** to focus a drive, move **Left / Right** across the drive letters, then press **Cross** or **A** to scan. When a pane has focus, the triggers cycle back to the toolbar. [Quick scan preview](docs/drive.png) · [Settings menu](docs/choices.png)

**DualSense and DualSense Edge** can send input directly over USB or Bluetooth. Launch Storage, release the controls and press **Options** for Layout or **Create** for the drive list. Use **Cross** to select, **Circle** to go back, **Square** for options and **Triangle** for file types. L1/R1 switch tabs and L2/R2 switch panes. The footer follows the active controller. See the [connection check](GUIDE.md#dualsense-connection-check).

Move between adjacent tiles with the D-pad, left stick or arrow keys. Focus stops at the map edge. Switch panes with **LT / RT** or **Shift+F6 / F6**. The footer shows shortcuts for the focused control and restores the usual status text when you move the mouse. On XInput controllers, **View** opens the drive picker, **A** selects, **B** backs out, **X** opens item options and **Y** selects a file type. The bumpers change tabs. **Layout → Controller input** saves your preference. Steam is optional.

[Controller mapping and Big Picture setup](GUIDE.md#keyboard-and-controller-navigation) · [Roadmap through 1.0](docs/ROADMAP.md)

![DualSense symbols beneath the selected Projects tile](docs/sony.png)

[Xbox preview](docs/pad.png)

[Keyboard preview](docs/keys.png) · DualSense navigation has been tested on desktop. Physical handhelds and Steam Big Picture still need hands-on testing. Windows dialogs may require a keyboard or mouse.

## Keyboard and contrast

Use Tab or Shift+Tab to focus a file, then use **Shift+F10** or the menu key for that item’s options. Windows contrast themes take precedence over the app palette while active. The app keeps your saved theme choice.

### Duplicate comparison benchmark

Each synthetic set held 129 files of 256 KiB with one identical pair. Times are the median of five warm runs after one warm-up. The measurement covers comparison after the directory scan. Both builds reported one group, 262,144 extra logical bytes and no skipped reads.

| Difference between files | 0.7 | 0.8 |
| --- | ---: | ---: |
| Last byte only | 3,648 ms | 50 ms |
| Byte at offset 170,000 only | 3,850 ms | 106 ms |

These workloads deliberately stress the old prefix filter. Timings on mixed folders and cold disks will vary. The [test suite](test.ps1) recreates the interior difference and checks the comparison count and exported rows.

## Experimental scan mode

Choose **Layout → Batch NTFS reads** before starting a new scan to try batched directory metadata on fixed NTFS drives. The toggle lasts for this session. Other drives use the regular scanner. The app uses documented directory APIs under your account and never reads a raw volume.

The regular scanner remains the default. On a warm synthetic tree with 40,000 files across 81 folders, nine alternating runs of the 0.7 profiler produced medians of **17.17 ms regular** and **22.45 ms batched**. Both reported 635,680 bytes and zero skipped entries. This measures one cached workload. Results depend on folder shape, storage and cache state.

## Appearance and language

Open **Layout** to follow WinRust or choose a fixed dark or light theme. Choose automatic language, English, Russian or Spanish in the same menu. Some messages and diagnostics still use English. Preferences are saved for your Windows account.

## Export the current folder

After a scan, open a folder on the disk map and press **Ctrl+E** or choose **Export**. Select CSV for a spreadsheet or JSON for automation. The report includes all scanned files below that folder, even when an extension is highlighted. Press **Esc** to cancel an export in progress.

Each row contains a relative path, extension and logical byte count. JSON also records the scan-wide skipped count. CSV prefixes formula-like paths with an apostrophe. Use JSON when exact spelling matters. Check filenames before sharing a report.

## How scanning works

1. **Discover.** Up to six workers enumerate directories with Win32 APIs. They collect entries locally and merge batches into an indexed tree. A parent always receives a lower index than its children.
2. **Preview.** Workers publish snapshots about every 130 ms while results arrive. The map groups files directly under the root together and combines groups beyond the largest 32 into **Other folders**. The UI reads snapshots without traversing the moving tree.
3. **Finish.** Once the workers join, a reverse pass accumulates each child's logical bytes into its parent. A partial sort selects the largest files. The UI adopts the completed tree only on success.
4. **Explore.** Changing folders recomputes the local extension ranking. Choosing a type builds a cache of matching bytes for every node. Navigating through that selection requires no new scan.

### Interpreting totals

- The scanner adds **logical file lengths**. Compressed, sparse and hard-linked files can make totals differ from Windows' allocated space. Each hard-linked name can contribute its full size.
- Nested reparse points, including many links and cloud placeholders, are skipped. Inaccessible entries and enumeration failures contribute to the skipped count. Skips can hide entire subtrees.
- Extension matching uses the final suffix and ignores case. A file without a dot appears under **No extension**. The app does not inspect contents to identify formats.
- This is a snapshot of a changing filesystem. Rescan after moving or removing files. Cancellation may wait for an outstanding filesystem call.
- Application sizes come from publisher estimates. Install folders can contain shared content, and some Store apps or portable tools may be absent from the inventory.

## Tests and profiling

Run the following from the repository root after building.

~~~powershell
.\test.ps1
.\regression.ps1
.\profile.cmd
.\profile.exe "$env:USERPROFILE\Downloads"
# Use a stable local NTFS folder. The first round warms the cache.
.\compare.ps1 -Folder "$env:USERPROFILE\Downloads" -Rounds 9
~~~

| Check | Coverage |
| --- | --- |
| [Core tests](test.ps1) | Report scope and cancellation, appearance, unit rounding, known byte totals, extension selection, hidden rendering, map navigation, pane layouts and simulated DPI changes |
| [Regression tests](regression.ps1) | A generated 1,154-file fixture, long Unicode paths, ranking limits, failed rescans, cancellation, resizing and shutdown |
| [Profiler](profile.cpp) | One scan, aggregate timings, peak process working set and consistency checks across folders, extensions and progress totals |
| [Windows workflow](.github/workflows/windows.yml) | MSVC build, core tests, lifecycle regression and package verification and Cargo builds standalone and in a pinned WinRust checkout |

For timing-sensitive checks, use a large tree that takes at least a few tenths of a second to scan. The GUI executable returns an exit code. PowerShell's `Start-Process` lets you wait for it.

~~~powershell
$root = 'C:\Program Files'
foreach ($mode in '--live-test', '--cancel-test') {
    $p = Start-Process .\winrust-storage.exe -ArgumentList "$mode `"$root`"" -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "$mode failed with exit code $($p.ExitCode)" }
}
~~~

## Package a local build

~~~powershell
.\package.ps1
~~~

The script checks the executable version, builds two archives under `outputs\`, extracts both and verifies the license files. It runs the portable verification suite against the extracted executable. Existing local ZIPs with the same version are replaced.

- **Portable** includes the executable, [user guide](GUIDE.md), release notes, checksum and notices.
- **Developer** contains the source, icon resources, tests, packaging scripts, integration patch and notices.

To verify an extracted portable copy on another Windows system, run `.\verify-private.ps1 -PortableDirectory 'C:\path\to\extracted-folder'` from the developer kit.

## Experimental WinRust integration

[Maintainer guide](docs/INTEGRATION.md) · [Full activation patch](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/WinRust-Storage-0.9.6.patch) · [Developer ZIP](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.6/WinRust-Storage-0.9.6-Developer.zip)

The optional component adds installer selection, updater mappings, Start menu launch, folder launch from WinRust Explorer and remappable shortcuts. It coexists with WinRust Disk. A maintainer can apply the patch to the tested revision and build with WinRust's normal scripts.

To compile the independent per-user setup, install Inno Setup 6.3 or later and run `.\build-setup.ps1` after `.\build.cmd`. The installer leaves reports and preferences in place on uninstall.

## Source guide

| Files | Responsibility |
| --- | --- |
| [setup.iss](setup.iss), [build-setup.ps1](build-setup.ps1) | Independent per-user setup |
| [verify-setup.ps1](verify-setup.ps1), [verify-host.ps1](verify-host.ps1) | Lifecycle tests restricted to disposable GitHub runners |
| [duplicates.h](duplicates.h) | File identities, byte comparisons and cancellable worker |
| [enumeration.h](enumeration.h), [compare.ps1](compare.ps1) | Optional directory reader and repeatable comparisons |
| [appearance.h](appearance.h) | Palette selection, language preferences and WinRust settings |
| [reports.h](reports.h) | Native Save dialog, file serialization and cancellable writes |
| [dualsense.h](dualsense.h) | Foreground Sony gamepad input, USB and Bluetooth report decoding and duplicate-input suppression |
| [navigation.h](navigation.h) | Directional tile navigation, focus rings and contextual prompts, controller menus, XInput polling and button repeat |
| [treemap.h](treemap.h) | Proportional tile layout, shading, high contrast and cached drawing |
| [storage.cpp](storage.cpp) | Scan model, worker queue, preview snapshots, file-type cache, Win32 messages and test entry points |
| [build.cmd](build.cmd), [storage.rc](storage.rc), [make-icon.ps1](make-icon.ps1) | Standalone MSVC build, Windows metadata and generation of the multiresolution icon |
| [main.rs](main.rs), [build.rs](build.rs), [Cargo.toml](Cargo.toml) | Optional Rust entry point and compilation of the shared native code |
| [winrust.patch](winrust.patch), [integrate.ps1](integrate.ps1), [verify-plugin.ps1](verify-plugin.ps1) | Upstream workspace changes and wrapper checks |
| [package.ps1](package.ps1), [verify-private.ps1](verify-private.ps1) | Local distribution assembly and verification |

## Troubleshooting and contributions

- **Missing compiler or resource compiler.** Open the x64 Developer PowerShell and check `Get-Command cl.exe, rc.exe`. Install the C++ workload and Windows SDK if needed.
- **Failed scan.** Read the Windows error in the status bar. Try an accessible subfolder and check whether a removable drive or share is still available.
- **Unexpected layout.** Choose **Layout → Reset layout**. The app stores pane preferences under `HKCU\Software\Bellum Labs\WinRust Storage`. Removing the extracted folder leaves those preferences in place.

[Open an issue](https://github.com/RexBellum/WinRust-Storage/issues) with your Windows build, app version, reproduction steps and expected result. Redact personal paths and filenames from screenshots. For code changes, keep the pull request focused, describe the behavior and include the tests you ran. Changes to the map should cover both pane orientations.

## License

WinRust Storage is available under either the [MIT License](LICENSE-MIT) or the [Apache License, Version 2.0](LICENSE-APACHE), **at your option**. The SPDX expression is `MIT OR Apache-2.0`.

The integration patch and theme presets incorporate context from [HuhDept/WinRust](https://github.com/HuhDept/WinRust). Its original [MIT notice](WinRust-MIT.txt) is preserved. WinRust Storage is maintained independently by Bellum Labs.
