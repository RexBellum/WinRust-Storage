# Development roadmap

## 0.6 • Preview

- Follow WinRust colors and language, with manual overrides.
- Export folder inventories and keep size labels consistent at unit boundaries.
- Build and exercise the component in a pinned WinRust workspace.

## Before proposing integration

- Validate installation, upgrades, launcher discovery and complete removal in a disposable Windows VM.
- Check keyboard access, high contrast and translated labels on real displays.
- Share the demo and measurements with maintainers and ask how Storage should coexist with the existing disk utility.

## 0.7 • Preview

- Compare nonempty files byte for byte on request, with hard-link exclusion and cancellation.
- Compare the standard reader with optional batched NTFS directory reads. Keep the standard reader as default after the first benchmark.
- Translate the new view, scan mode and additional navigation hints.

## 0.8 • Preview

- Measure and reduce repeated comparisons on files with identical headers and tails.
- Export duplicate groups to CSV and JSON.
- Follow Windows contrast settings and route keyboard menus to the focused item.

## 0.9 • Integration preview

- Per-user setup and a separate WinRust component.
- Pinned maintainer patch, Explorer action, configurable keyboard commands and updater registration.
- Test the launcher on a disposable Windows runner. Validate interactive behavior and signed cross-version upgrades before upstream distribution.

## Future investigations

- Benchmark cold scans on SSD and HDD volumes, deep trees and wide directories.
- Validate contrast themes on physical displays and review screen reader behavior.
- Validate the installer lifecycle and accessibility before proposing bundled distribution.
