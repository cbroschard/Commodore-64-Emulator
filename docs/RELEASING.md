# CB64 — Packaging and Release Management

This guide covers Windows x64 distribution packages, GitHub Actions and the maintainer's release process. See [Building from Source](BUILDING.md) for development setup and [Getting Started](GETTING_STARTED.md) for user installation instructions.

## Distribution formats

- Windows Setup executable: installs application files, shortcuts and an uninstaller.
- Portable ZIP: contains `portable.flag` and runs from a writable extracted directory.

Packages include runtime DLLs, a clean default configuration, project documentation, available license files and build provenance when available. Proprietary Commodore firmware and personal user data must not be distributed.

## Version management

The shared version is defined in `include/Version.h` using `COMMODORE_VERSION_MAJOR`, `COMMODORE_VERSION_MINOR`, `COMMODORE_VERSION_PATCH`, `COMMODORE_VERSION_BUILD`, `COMMODORE_VERSION_SUFFIX` and `COMMODORE_VERSION_PRERELEASE`. The executable, packaging scripts and installer derive version information from this header. A Git release tag must match the full version including the leading `v` and any suffix.

## Manual packaging

Compile a Release build first, using the certificate configuration described in [BUILDING.md](BUILDING.md) if needed:

```powershell
cmake --preset windows-auto-release
cmake --build --preset windows-auto-release --parallel 4
```

Generate the standard package, portable ZIP and installer:

```powershell
.\scripts\package-windows.ps1 -BuildSystem CMakeAuto
.\scripts\package-windows.ps1 -BuildSystem CMakeAuto -Portable -Zip
.\scripts\build-installer.ps1
```

The installer requires Inno Setup with `ISCC.exe` installed. The standard package must exist before building the installer. All packages are written to `dist/`.

| `-BuildSystem` | Release binaries |
| --- | --- |
| `CodeBlocks` (default) | `bin/Release` |
| `CMake` | `build/windows-release/bin` |
| `CMakeAuto` | `build/windows-release-fetch/bin` |

The packaging script refuses to overwrite existing package directories or ZIP archives. Move previous local packages and installers to a backup location before rebuilding. Do not replace previously published release assets with different binaries using the same version tag.

If Inno Setup reports a resource update/file access error, close any running installer and Explorer windows displaying the output, check for incomplete output and retry. Do not disable antivirus protection.

## GitHub Actions

The workflow at `.github/workflows/windows-build.yml` runs on pushes to `main`, pull requests targeting `main`, manual dispatches and `v*` tag pushes. It provisions MSYS2 UCRT64 and builds the Release and Debug configurations using automatic CMake presets.

Release compilation is followed by distribution packaging, installer compilation, portable archive validation and SHA-256 checksum generation. A successful CI build checks compilation and file presence, not emulator accuracy or full installation behavior.

| Artifact | Contents |
| --- | --- |
| `CB64-Windows-x64-Release` | Release output directory |
| `CB64-Windows-x64-Debug` | Debug output directory |
| `CB64-Windows-x64-Distribution` | Portable ZIP, Setup executable and `SHA256SUMS.txt` |

Artifacts are available from the relevant [Actions run](https://github.com/cbroschard/Commodore-64-Emulator/actions). CI artifacts have a configured retention period of 30 days; keep original release packages separately.

## Creating a new release

1. Update the version definitions in `include/Version.h` and review release notes.
2. Compile and test the changes locally.
3. Commit and push to `main`.
4. Verify both CI builds and the distribution artifact.
5. Create and push a new, matching version tag.

Example only, assuming the next version is `v0.9.0.2-alpha`:

```powershell
git add include/Version.h
git commit -m "Prepare v0.9.0.2-alpha release"
git push origin main
```

After confirming CI passes for that commit and the tag does not already exist:

```powershell
git tag -a v0.9.0.2-alpha -m "CB64 v0.9.0.2-alpha"
git push origin v0.9.0.2-alpha
```

Use the actual version from the header. Do not reuse an existing release tag. A normal branch push must not create a release.

## Automated draft releases

The tagged workflow is designed to validate the tag against the header, compile both configurations, generate packages and independently verify the release assets against their checksums. It checks for an existing release and refuses to overwrite it. On success, GitHub CLI creates a draft with generated notes and the portable ZIP, installer and checksum file. The prerelease flag follows the version header.

Draft creation must be validated with a real new tag before relying on this path for public releases. Inspect the draft and manually publish only after completing the checklist below. If draft creation fails after creating a partial draft, inspect the existing draft rather than blindly rerunning or deleting a published release.

## Release validation checklist

- [ ] Release and Debug jobs pass; tag matches `Version.h`.
- [ ] Portable ZIP and installer are present and nonempty; SHA-256 checksums match.
- [ ] Extracted package contains all required runtime DLLs, `BUILD_INFO.txt`, default configuration and licenses.
- [ ] License notices and redistribution obligations for SDL3, SDL3_net, Boost, ImGui, MinGW runtime libraries and other bundled components have been reviewed.
- [ ] No proprietary ROMs, personal configuration, saved states or private build data are included.
- [ ] Portable build starts on a clean Windows machine without SDKs on PATH and stores its data locally.
- [ ] Installer works on a clean Windows machine; shortcuts and uninstaller function.
- [ ] First-run ROM wizard works using legally obtained firmware.
- [ ] BASIC screen, audio, video, media loading, ML Monitor and save/load states work.
- [ ] Restart preserves configuration; installation upgrade preserves user data.
- [ ] Installer refuses installation over a portable directory; uninstallation preserves intended user data.
- [ ] Installer signing/security status and release notes are accurate.
- [ ] Draft contains the correct assets, version and prerelease designation; existing releases remain unchanged.

Clean-machine and tagged-release testing must not be assumed complete solely from a successful CI build.

## Checksums

After downloading the files and `SHA256SUMS.txt` from the official release, compare each computed digest with the matching filename in the checksum file:

```powershell
Get-FileHash .\Commodore-*-Portable.zip -Algorithm SHA256
Get-FileHash .\Commodore-*-Setup.exe -Algorithm SHA256
Get-Content .\SHA256SUMS.txt
```

For manual packages, generate a checksum file from the actual two release assets (adjust the version):

```powershell
$base = 'Commodore-v0.9.0.2-alpha-Windows-x64'
$files = Get-Item "dist/$base-Portable.zip", "dist/$base-Setup.exe"
$files | ForEach-Object {
    $hash = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $($_.Name)"
} | Set-Content -LiteralPath dist/SHA256SUMS.txt -Encoding ascii
```

Checksums detect corruption or mismatches; they do not substitute for code signing or a trusted download source.

## Provenance and licensing

Automatic builds can resolve newer dependencies even when CB64 source is unchanged. Retain original artifacts and their build manifests. Record the source commit, exact dependency revisions, compiler/toolchain versions and build configuration when reconstructing a historical release. Pin revisions where appropriate; provenance alone does not guarantee identical binaries.

CMake collects the primary license texts of downloaded dependencies, and the packaging script merges them with repository license notices. This does not establish complete redistribution compliance, particularly for the compiler runtime and additional bundled notices. Review applicable obligations before public distribution.

## Publish

Open the [GitHub Releases page](https://github.com/cbroschard/Commodore-64-Emulator/releases), inspect the draft and publish it manually after validation. Retain the original assets and checksums; use a new version for changed binaries.
