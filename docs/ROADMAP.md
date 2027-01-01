# Development roadmap

## 0.6 • Preview

- Follow WinRust colors and language, with manual overrides.
- Export folder inventories and keep size labels consistent at unit boundaries.
- Build and exercise the component in a pinned WinRust workspace.

## Before proposing integration

- Validate installation, upgrades, launcher discovery and complete removal in a disposable Windows VM.
- Check keyboard access, high contrast and translated labels on real displays.
- Share the demo and measurements with maintainers and ask how Storage should coexist with the existing disk utility.

## 0.7 • Candidates for investigation

- Benchmark optional NTFS metadata enumeration against the current scanner. Preserve the standard-user fallback and compare skipped entries and logical totals.
- Prototype read-only duplicate grouping. Confirm matches by content before reporting them and distinguish hard links.
- Expand translations and add repeatable scan comparisons.

These are investigation goals. Priorities depend on test results and upstream feedback.
