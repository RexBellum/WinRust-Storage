# Contributing

Start with the [build instructions](README.md#build-and-run). Use a small generated folder tree and a standard Windows account. Keep real filenames, reports, registry data and personal paths out of commits and issue reports.

Run `build.cmd`, then `test.ps1`, `regression.ps1` and `package.ps1` in PowerShell 7. Include your Windows build, commands and results in the pull request. For UI changes, check both pane orientations, light and dark themes, and 100% and 150% scaling. For scanner changes, include expected file counts and logical bytes.

Use a clean WinRust v0.9.1 checkout for integration work. Follow the [wrapper instructions](README.md#experimental-winrust-integration). Reserve installer testing for a disposable VM.

Keep changes focused and explain why a behavior changed. Preserve the MIT OR Apache-2.0 license choice and upstream notices.
