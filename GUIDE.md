# WinRust Storage 0.9.6

Bellum Labs • Unsigned prerelease • Windows x64

Choose Setup for a per-user installation, or extract the ZIP and open winrust-storage.exe for portable use. Setup adds WinRust Storage (Bellum Labs) to Start. Remove this edition through Windows Installed Apps. Reports and preferences stay in place. Both editions work without WinRust and do not modify your shell. The WinRust-managed component requires a separate upstream build. Windows may display an unknown-publisher warning. Use only a copy from a source you trust.

## Start here

1. Choose Scan folder or drop a folder onto the window. Start with a folder you know before trying a whole drive.
2. Select an extension in File types. The brighter lower section shows its share of each block. The rest keeps a dimmer version of the folder color. High contrast uses the system highlight. Click it again to clear. After scanning, type to find extensions and press Enter to select.
3. Click a folder to enter. Right-click the map or press Backspace to return. Ctrl-click a block or right-click a row for options. Clicking a file reveals it in Explorer.
4. Use Layout to stack the panes or place them side by side. Drag the divider. Automatic tiles, horizontal strips and vertical strips are available.

## Fullscreen and display size

Use **F11** or the toolbar button to fill the current monitor. Press F11 again to restore the previous desktop window. On a controller, open **Options** (PlayStation) or **Menu** (Xbox) and choose the display setting. Display changes are also available during a scan.

Choose **Desktop (100%)**, **Handheld (125%)** or **Large (150%)** in Layout. **Ctrl + Plus** and **Ctrl + Minus** step through sizes. **Ctrl + 0** resets the current mode to 100%. The app remembers the last mode and saves separate sizes for windowed and fullscreen use. On small screens it limits the scale to keep controls accessible. Try 125% first on a 1280×800 display.

## Keyboard

Tab and Shift+Tab move between visible controls. Enter activates the focused control. Ctrl+O opens the folder picker. F5 refreshes. Ctrl+1 through Ctrl+5 switch views. Ctrl+L toggles the layout. Esc cancels an active scan or clears a search or highlight.

## Check for duplicates

Scan a folder, press **Ctrl+5**, then choose **Check duplicates**. The comparison covers the entire scan root, including folders outside the current map view. For a narrower search, scan that folder directly. Press **Esc** to cancel and keep the previous completed comparison.

The scanner groups nonempty files by length, checks the first and last 4 KiB of larger files, and uses a full-file checksum to narrow crowded groups of candidates. It then compares all bytes of the main data stream before grouping matches. Hard-linked names for the same file count once. Inaccessible files, offline placeholders and files without usable identities may be skipped. Many similar files or slow drives can make this step expensive.

Each group has a number. Click a row to reveal its location in Explorer. Three identical 2 GiB files contribute 4 GiB to the extra-copy total. This is a logical estimate. Compression, sparse files and shared storage can change the physical space involved. The tool never deletes or merges copies. Recheck after changes and review the purpose of each copy, including backups.

## Export duplicate groups

After **Check duplicates** finishes, press **Ctrl+E** on the **Duplicates** tab. The CSV and JSON reports contain only verified matches. Each row includes a group number, a path relative to the scan root, an extension and a logical byte count. JSON includes group totals, extra logical bytes, hard-link aliases and skipped reads. Group numbers apply to one comparison. Review filenames before sharing. Disk map exports still cover every scanned file under the visible folder.

## Keyboard and contrast

Use Tab or Shift+Tab to focus a file, then use **Shift+F10** or the menu key for that item’s options. Windows contrast themes take precedence over the app palette while active. The app keeps your saved theme choice.

## Experimental scan mode

Choose **Layout → Batch NTFS reads** before starting a new scan to try batched directory metadata on fixed NTFS drives. The toggle lasts for this session. Other drives use the regular scanner. The app uses documented directory APIs under your account and never reads a raw volume.

## Appearance and language

Open **Layout** to follow WinRust or choose a fixed dark or light theme. Choose automatic language, English, Russian or Spanish in the same menu. Some messages and diagnostics still use English. Preferences are saved for your Windows account.

## Export the current folder

After a scan, open a folder on the disk map and press **Ctrl+E** or choose **Export**. Select CSV for a spreadsheet or JSON for automation. The report includes all scanned files below that folder, even when an extension is highlighted. Press **Esc** to cancel an export in progress.

Each row contains a relative path, extension and logical byte count. JSON also records the scan-wide skipped count. CSV prefixes formula-like paths with an apostrophe. Use JSON when exact spelling matters. Check filenames before sharing a report.

## What the numbers mean

File sizes are logical bytes. Hard-linked names can count more than once. Compression, sparse files, permissions and skipped reparse points can cause differences from allocated disk space. A scan is a snapshot. Some slow filesystem calls delay cancellation. The animated bar shows activity. The total folder count grows as folders are discovered.

Cleanup review is read-only. Applications uses desktop uninstall records and publisher estimates. Uninstall via Settings offers to copy a name, then opens Windows Settings for manual review. No program is automatically removed.

The app remembers layout preferences under HKCU\Software\Bellum Labs\WinRust Storage. To stop using it, close it and remove the extracted files. Reset layout restores the defaults.

This prerelease is for testing. It is an independent project and is not an official WinRust distribution. See RELEASE.md for test coverage. The supplied SHA-256 checksum detects accidental changes and does not authenticate the publisher.

## License

Choose the MIT License or Apache License 2.0. See LICENSE-MIT and LICENSE-APACHE. WinRust-MIT.txt preserves the upstream notice.

## Keyboard and controller navigation

**Quick scan.** With nothing focused, press **Up** to reach the first visible drive. Move left or right across the letters and press **Cross** or **A** to start scanning. If you're already in a pane, use **L2/R2** or **LT/RT** to cycle back to the toolbar. **Create** or **View** opens the full list of fixed drives, including drives that don't fit across the top.

On the toolbar, left and right move across a row. Up and down move between rows. On the map, a direction only selects a tile that overlaps the current tile along that side. At an edge the selection stays put. Active settings have check marks on the right. A colored stripe marks the current menu row.

In **Layout → Controller input**, turn controller input on or off for this Windows account. It starts enabled. Storage checks for a native DualSense or DualSense Edge and the first connected XInput controller while focused. Release held controls after connecting or switching back to the window. Steam is optional.

On an XInput controller, press **View**, choose a fixed drive and press **A** to scan. Once the scan finishes, press **Down** to focus the first row. Press the right trigger twice to reach the file types if the map has tiles. Choose an extension and press **Y**. Press **Y** again to clear it.

| Controller | Action |
| --- | --- |
| D-pad or left stick | Move to a neighboring map tile in any direction. In lists and menus use up / down |
| LT / RT | Cycle through toolbar, list, map and file types, skipping empty panes |
| Right stick up / down | Scroll three rows in the list or focused file types |
| A | Activate the focused item. With no focus, first place focus |
| B | Close the menu, cancel ongoing work, clear a search, go up a folder or return to the map |
| X | Show options for the focused file or folder |
| Y | Toggle a focused extension, clear a highlight or move to file types |
| LB / RB | Previous / next tab in visible order |
| Left / right stick click | Rescan / switch pane layout |
| Menu / View | Open layout settings / pick a fixed drive |

Arrow keys move between nearby tiles and stop at the map edge. When several tiles share a side, movement favors the closest edge aligned with the center of the current tile. Use F6 or Shift+F6 to switch panes. The footer follows your last input device and shows the available actions. Tab and Shift+Tab still visit individual controls, including row options. Press Enter to activate. Use Shift+F10 for file options. A click, a wheel scroll or deliberate pointer movement restores mouse control. Brief pointer jitter just after a controller press is ignored.

For Steam Big Picture, add the executable as a non-Steam shortcut and try a gamepad layout that supplies XInput. Avoid also mapping buttons to keyboard shortcuts. Disable **Controller input** if you prefer keyboard emulation. Windows dialogs, Explorer and Settings may need a keyboard or pointer. Physical controller and Steam Input testing is still pending.

## DualSense connection check

1. Start the standalone app with the controller paired over Bluetooth or connected by a data-capable USB cable. Keep the window in front and release the controls briefly.
2. Press **Options**. If Layout opens, the app is receiving button input. **Create** opens the fixed-drive list. Neither test starts a scan.
3. If nothing happens, use the mouse to open **Layout**. Make sure **Controller input** is checked. The label includes **(DualSense)** when a valid Sony report arrived within the last three seconds. Close the menu before pressing buttons again.
4. To isolate a mapping conflict, try launching directly outside Steam without a controller remapper. A virtual Xbox controller can produce Xbox prompts. If input is still absent, check the controller in Windows with `joy.cpl` and try USB. When reporting a problem, include your connection type and whether the DualSense label appeared.

| DualSense | XInput equivalent |
| --- | --- |
| Cross / Circle | A / B |
| Square / Triangle | X / Y |
| Create / Options | View / Menu |
| L1 / R1 | LB / RB |
| L2 / R2 | LT / RT |
| L3 / R3 | Left / right stick click |

The app uses Windows Raw Input only while focused and does not change controller lighting, haptics, pairing or drivers.
