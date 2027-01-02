# Changelog

## 0.9.6 • Fullscreen and handheld display

- Toggle fullscreen with F11, the toolbar or a controller and return to the previous desktop window.
- Save separate windowed and fullscreen sizes. Keep controls within reach on compact displays.
- Keep display settings available during scans and preserve row focus as the layout changes.
- Exercise window restoration, scaling and active scans in standalone and integration tests.

## 0.9.5.2 • Controller navigation fixes

- Move across toolbar controls in screen order and between rows vertically. Map movement no longer jumps diagonally at edges.
- Focus a drive with Up from an unfocused view. Navigate drive letters in alphabetical order and scan with Cross or A.
- Preserve focus on incidental mouse messages, minor pointer drift, gamepad key notifications and reconnects.
- Draw controller-specific face buttons and shoulder labels. Separate the menu cursor from check marks for enabled settings.

## 0.9.5.1 • DualSense hotfix

- Added direct controller input for Sony DualSense and DualSense Edge gamepad collections over USB and Bluetooth.
- Display PlayStation button names, indicate recent Sony input in Layout and suppress overlapping XInput events from remappers.
- Added simulated report tests for USB, compact and padded Bluetooth, enhanced Bluetooth and invalid packets.

## 0.9.5 • Spatial navigation

- Navigate visible tiles by direction with the arrow keys, D-pad or left stick. Use F6 and Shift+F6 or the triggers to change panes.
- Follow the current selection with a high-contrast outline and contextual controller or keyboard prompts.
- Restore focus to the previous row or tile when returning from a folder. Preserve focus after Windows translates Tab, Enter and Backspace into character messages.
- Test uneven tile arrangements, edges, pane changes and input switching in addition to all six layout and tiling combinations.

## 0.9.4 • Controller preview

- Added shared arrow-key and XInput navigation with pane switching and independent scrolling.
- Added controller menus for fixed drives, item options and layout settings. The controller toggle is saved per user.
- Stopped polling outside the focused window. Require neutral input after connecting and limit repeat to navigation.
- Added a simulated controller test to both Windows builds.

## 0.9.3 • Treemap and reliability preview

Three development passes ship together in 0.9.3.

- 0.9.1 rechecks duplicate candidates for identity, size and write-time changes, improves report cancellation and clears hover when the pointer leaves.
- 0.9.2 bounds largest-file ranking to 1,000 indices, cuts repeated path and filter work and reuses drawing resources.
- 0.9.3 adds softly shaded tiles with a brighter same-color share for the selected extension. High contrast retains solid system colors. A single cached map of up to four million pixels reduces redraw work on hover.

## 0.9.0 • Integration preview

- Added per-user Windows setup, repair and uninstall checks.
- Added opt-in WinRust installer selection, deployment, update targets and owned-file removal.
- Connected WinRust Explorer folder launch, application resources and four customizable shortcuts.
- Added a self-contained patch for upstream review and a pinned build pipeline.

## 0.8.0 • Testing preview

- Sample both ends of large files and index repeated collisions before full byte comparisons.
- Export duplicate groups with relative paths to CSV or JSON.
- Honor Windows contrast themes and use the keyboard-focused row for context menus.
- Test common headers and tails, export contents and keyboard focus.

## 0.7.0 • Testing preview

- Added a read-only Duplicates view with progress, cancellation, hard-link exclusion and byte confirmation.
- Added session-only batched NTFS directory reads and a comparison script with high-resolution timings and total checks.
- Reused consecutive extension lookups during scan merges and added translated navigation hints.
- Added tests for equal prefixes with different endings, empty files, multiple groups and cancelled rechecks.

## 0.6.0 • Testing preview

- Added WinRust theme and language preferences with light and dark overrides and English, Russian and Spanish controls.
- Added cancellable CSV and JSON exports for the current folder tree.
- Fixed size labels rounding to 1024 instead of advancing to the next unit.
- Added report and appearance tests and a Windows CI build of the optional plugin against WinRust v0.9.1.

## [0.5.0 RC2](https://github.com/RexBellum/WinRust-Storage/releases/tag/v0.5.0-rc.2)

Unsigned portable preview with live scanning, linked file-type highlights, configurable panes, application inventory and cleanup review.
