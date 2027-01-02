# WinRust Storage 0.9.6

Unsigned Windows x64 preview • Bellum Labs

Press F11 to toggle fullscreen on the current monitor. Windowed and fullscreen views remember separate sizes. See GUIDE.md for controller shortcuts. Automated tests cover window restoration, simulated controller input and changes during scans. Physical handhelds, mixed-DPI monitors and Steam Big Picture still need hands-on validation. The preview includes a per-user setup with Start menu and Installed Apps registration. The standalone and portable editions work independently. The maintainer patch adds a separate, opt-in Storage component to a pinned WinRust checkout. This release does not distribute a modified WinRust launcher.

## Verification

Compare the SHA-256 hash of the extracted executable with SHA256SUMS.txt. This detects changed bytes and does not authenticate the publisher. Run the app as a standard user.

The native test suite checks duplicate groups, matching headers and tails, duplicate report contents, focused context menus, simulated contrast mode, cancellation of repeat comparisons, known file sizes, nested export scope, cancellation, Unicode, type highlighting, appearance, navigation, display scaling and scan lifecycle. Packaging verifies the extracted application and license notices. The Windows workflow also builds the optional Cargo entry point and checks it in the pinned WinRust workspace.

## Before a stable release

- Validate upgrades across signed versions in a disposable Windows VM. Check Explorer, Settings, keyboard and screen reader behavior and real mixed-DPI monitors.
- Compare independently identified SSD and HDD volumes. Check hard links, junctions, cloud placeholders and disconnected shares.
- Review remaining English strings with native speakers. Verify long labels and high contrast.
- Review branding with the upstream maintainers. Decide on signing before stable distribution and regenerate hashes for any new binaries.

The code is available under MIT or Apache-2.0. WinRust-MIT.txt preserves the notice for upstream material.
