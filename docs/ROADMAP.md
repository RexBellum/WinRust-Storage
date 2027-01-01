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

## Future investigations

- Benchmark cold scans on SSD and HDD volumes, deep trees and wide directories.
- Measure worst-case comparison time for many files with matching prefixes.
- Validate the installer lifecycle and accessibility before proposing bundled distribution.
