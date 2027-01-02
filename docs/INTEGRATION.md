# WinRust Storage • Maintainer handoff

Storage is an independent proposal. Adding it to a public WinRust release requires upstream acceptance, a build of WinRust with the integration applied, and distribution through the maintainers' normal release process. No existing installation is altered by downloading a patch.

## Apply after approval

The [self-contained patch](https://github.com/RexBellum/WinRust-Storage/releases/download/v0.9.5.2/WinRust-Storage-0.9.5.2.patch) includes the plugin source, binary icon, resource script, notices and all host changes. The baseline is [HuhDept/WinRust at bf4b412ec7](https://github.com/HuhDept/WinRust/commit/bf4b412ec7bbc18fe053818cda26f765a281c5ea). Use a fresh clone, PowerShell 7, Git, stable Rust for MSVC, Visual Studio C++ and a Windows SDK. Put the patch beside the clone.

~~~powershell
git clone https://github.com/HuhDept/WinRust.git WinRust-review
Set-Location WinRust-review
git switch -c review/storage bf4b412ec7bbc18fe053818cda26f765a281c5ea
git apply --check --index ../WinRust-Storage-0.9.5.2.patch
git apply --index ../WinRust-Storage-0.9.5.2.patch
git diff --cached --stat
.\scripts\build-all.ps1
.\scripts\check.ps1
~~~

Stop on a failed command. Review the staged diff and run upstream checks again after rebasing to a newer commit. The tested baseline and earlier release tags have different installer and updater layouts. Avoid forcing a failed patch.

## What activation changes

| Area | Behavior |
| --- | --- |
| Installer | Adds a separate Storage entry in desktop and list views. A fresh install and the default CLI selection leave it unchecked. |
| Install | WinRust deploys its embedded executable to `%ProgramFiles%\winrust-storage\winrust-storage.exe` and creates a machine-wide Start menu link. |
| File manager | The patched WinRust Explorer background menu offers Storage for a real folder when the managed binary is present. The path is passed as a separate argument. The existing disk analyzer stays available. |
| Shortcuts | Storage registers four local commands with WinRust Shortcuts. Scan folder, rescan, export and switch layout default to Ctrl+O, F5, Ctrl+E and Ctrl+L. |
| Appearance | The Cargo build consumes WinRust's palette and language settings. Manual overrides and Windows contrast themes still apply. |
| Update | The workspace, embedded payload, update targets, installed component inventory, backup paths and developer update script include Storage. Release signing and distribution remain with WinRust. |
| Removal | WinRust removes its own executable and matched Start link. Keep reports, preferences, unrelated files and any separately installed Bellum Labs edition. |

The standalone installer has its own per-user identity and shortcut. For testing, use one installation channel at a time. Remove the standalone edition through Installed Apps when switching to the managed version. Do not copy its executable into Program Files to simulate a managed installation.

## Rebuild the patch from the Storage repository

Use this alternative **instead of applying the downloaded patch**. From this repository root, point the scripts at an untouched checkout of the pinned commit.

~~~powershell
.\integrate.ps1 -Checkout ..\WinRust-review -PatchOut "$pwd\WinRust-Storage-0.9.5.2.patch"
.\verify-plugin.ps1 -Checkout ..\WinRust-review
~~~

The first script validates the revision and working tree and changes only that checkout plus the specified patch output. It uses a temporary Git index. The smaller `winrust.patch` in this repository contains host edits alone. The script supplies the crate, resources and build settings. The second script builds the component, runs hidden window tests, tests installer logic and checks Explorer and Shortcuts. The unit-test launcher uses WinRust's test payload mode. Only the separate full build should be used for installation.

## Review on a disposable VM

1. Build the full launcher. Compare `install all --dry-run --json` with `install winrust-storage --dry-run --json`. Only the explicit preview should include Storage.
2. In the elevated launcher select only Storage. Check the Start shortcut and launch as a standard user. Test a Unicode folder containing spaces and verify no shell replacement occurred.
3. In a VM with WinRust Explorer enabled, open Storage from a real folder. Remap a key, change the host theme, then restore both. Verify an ordinary Windows Explorer install is unaffected.
4. Test the Storage-specific update and removal commands. Preserve a user report, check the unrelated disk utility and compare the Start menu and installed state before and after.
5. Before official distribution, review localized copy, test the signed release channel across actual versions and run WinRust's release checks. No signing key is part of this project.
