# WinRust Storage 0.5 RC2

Bellum Labs • Private test build • Windows x64

Extract the entire ZIP, then open winrust-storage.exe as a standard user. This unsigned portable app runs independently of WinRust. No installation, service or startup entry is required. Windows may display an unknown-publisher warning. Use only a copy from a source you trust.

## Start here

1. Choose Scan folder or drop a folder onto the window. Start with a folder you know before trying a whole drive.
2. Select an extension in File types. Teal shows its share of each block. Click it again to clear. After scanning, type to find extensions and press Enter to select.
3. Click a folder to enter. Right-click the map or press Backspace to return. Ctrl-click a block or right-click a row for options. Clicking a file reveals it in Explorer.
4. Use Layout to stack the panes or place them side by side. Drag the divider. Automatic tiles, horizontal strips and vertical strips are available.

## Keyboard

Tab and Shift+Tab move between visible controls. Enter activates the focused control. Ctrl+O opens the folder picker. F5 refreshes. Ctrl+1 through Ctrl+4 switch views. Ctrl+L toggles the layout. Esc cancels an active scan or clears a search or highlight.

## What the numbers mean

File sizes are logical bytes. Hard-linked names can count more than once. Compression, sparse files, permissions and skipped reparse points can cause differences from allocated disk space. A scan is a snapshot. Some slow filesystem calls delay cancellation. The animated bar shows activity. The total folder count grows as folders are discovered.

Cleanup review is read-only. Applications uses desktop uninstall records and publisher estimates. Uninstall via Settings offers to copy a name, then opens Windows Settings for manual review. No program is automatically removed.

The app remembers layout preferences under HKCU\Software\Bellum Labs\WinRust Storage. To stop using it, close it and remove the extracted files. Reset layout restores the defaults.

This build is for private evaluation. It is an independent project and is not an official WinRust distribution. See RELEASE.md for test coverage. The supplied SHA-256 checksum detects accidental changes and does not authenticate the publisher.

## License

Choose the MIT License or Apache License 2.0. See LICENSE-MIT and LICENSE-APACHE. WinRust-MIT.txt preserves the upstream notice.
