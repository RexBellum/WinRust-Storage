# WinRust Storage 0.6.0

Unsigned Windows x64 preview • Bellum Labs

This release adds WinRust palette support, three interface language choices, CSV and JSON reports, and a fix for sizes that round across unit boundaries. The portable executable runs independently. No installer modifications are included in the portable package.

## Verification

Compare the SHA-256 hash of the extracted executable with SHA256SUMS.txt. This detects changed bytes and does not authenticate the publisher. Run the app as a standard user.

The native test suite checks known file sizes, nested export scope, cancellation, Unicode, type highlighting, appearance, navigation, display scaling and scan lifecycle. Packaging verifies the extracted application and license notices. The Windows workflow also builds the optional Cargo entry point and checks it in a patched WinRust v0.9.1 workspace.

## Before a stable release

- Exercise installation, upgrade and removal in an isolated Windows VM. Check Explorer, Settings, keyboard and screen reader behavior and real mixed-DPI monitors.
- Compare independently identified SSD and HDD volumes. Check hard links, junctions, cloud placeholders and disconnected shares.
- Review remaining English strings with native speakers. Verify long labels and high contrast.
- Review branding with the upstream maintainers. Decide on signing before stable distribution and regenerate hashes for any new binaries.

The code is available under MIT or Apache-2.0. WinRust-MIT.txt preserves the notice for upstream material.
