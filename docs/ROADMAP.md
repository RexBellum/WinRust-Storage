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

## 0.9.4 • Shared navigation

- Share focus, selection and pane navigation between the keyboard and an optional XInput controller.
- Preserve mouse controls and WinRust shortcuts. Save the input preference per user.
- Keep the executable size increase below 50 KiB versus 0.9.3. Avoid a Steam dependency.

## 0.9.5 • Spatial navigation and prompts (implemented)

- Select nearby tiles by direction and geometry in each tiling mode.
- Add contextual button hints and a clear focus indicator that follows the active input device.

## 0.9.6 • Handheld and fullscreen options (implemented)

- Toggle fullscreen on the active monitor and restore the desktop window.
- Remember independent 100%, 125% and 150% sizes and test transitions during scans.

## 0.9.7 • Compatibility and performance

- Test physical controllers, reconnects, focus changes, Steam Input, Big Picture and handheld scaling.
- Measure idle CPU, frame time, memory and scan performance with and without controller input.

## 1.0 • Stable release

- Resolve blocking regressions, verify upgrades and rollback, review accessibility and complete distribution checks.
- Track upstream acceptance and signing separately from standalone functionality.

## Future investigations

- Benchmark cold scans on SSD and HDD volumes, deep trees and wide directories.
- Validate contrast themes on physical displays and review screen reader behavior.
- Validate the installer lifecycle and accessibility before proposing bundled distribution.
