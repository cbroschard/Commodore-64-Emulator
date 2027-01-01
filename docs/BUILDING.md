# CB64 — Building from Source

This guide covers the documented Windows x64 development environment. For installation and firmware setup, see [Getting Started](GETTING_STARTED.md); for distribution and CI, see [Packaging and Release Management](RELEASING.md).

## Requirements

- Windows x64 and a C++23-capable MinGW-w64 GCC toolchain (UCRT).
- CMake 3.25 or newer, Ninja and Git for CMake builds.
- Internet access to retrieve dependencies and GitHub release metadata.
- `gcc`, `g++`, `windres`, `cmake`, `ninja` and `git` on PATH.

Use a consistent compiler and runtime distribution. GitHub Actions uses MSYS2 UCRT64. The local development build has also been tested with Code::Blocks' GCC 14.2.0 toolchain.

```powershell
gcc --version
g++ --version
windres --version
cmake --version
ninja --version
git --version
```

## Clone and build

```powershell
git clone https://github.com/cbroschard/Commodore-64-Emulator.git
cd Commodore-64-Emulator
cmake --list-presets
cmake --preset windows-auto-release
cmake --build --preset windows-auto-release --parallel 4
.\build\windows-release-fetch\bin\Commodore.exe
```

The automatic presets download and compile SDL3, SDL3_net, Boost.Program_options and Dear ImGui. No manually installed library SDKs are required. Proprietary Commodore ROMs are not included; install legally obtained firmware through the first-run wizard.

## Build presets

| Configure and build preset | Configuration | SDK selection | Output directory |
| --- | --- | --- | --- |
| `windows-auto-release` | Release | Automatic | `build/windows-release-fetch/bin` |
| `windows-auto-debug` | Debug | Automatic | `build/windows-debug-fetch/bin` |
| `windows-release` | Release | Local | `build/windows-release/bin` |
| `windows-debug` | Debug | Local | `build/windows-debug/bin` |

Debug builds include debugging symbols, additional warnings and a diagnostic console.

```powershell
cmake --preset windows-auto-debug
cmake --build --preset windows-auto-debug --parallel 4
.\build\windows-debug-fetch\bin\Commodore.exe
```

## Dependency selection

| Dependency | Automatic default |
| --- | --- |
| SDL3 | Latest stable SDL 3.x release |
| SDL3_net | Latest stable SDL_net 3.x release |
| Boost | Latest stable release, Program_options and required dependencies |
| Dear ImGui | Docking branch |

SDL3 and SDL3_net are built together. Boost.Program_options is linked statically. ImGui is compiled from downloaded source, including the SDL3 and SDLRenderer3 backends.

The automatic presets intentionally track upstream development. A new dependency release can introduce compatibility problems. To override the default selection, specify versions or revisions when configuring. The following are examples from a previously successful local build, not permanent requirements:

```powershell
cmake --preset windows-auto-release `
    -DCOMMODORE_SDL3_VERSION=release-3.4.22 `
    -DCOMMODORE_SDL3_NET_VERSION=release-3.2.0 `
    -DCOMMODORE_BOOST_VERSION=1.93.0 `
    -DCOMMODORE_IMGUI_VERSION=b8287e786bd5003f5c9f6e41949a2bf9f66ed819
cmake --build --preset windows-auto-release --parallel 4
```

Reapply overrides when reconfiguring, because the automatic preset sets the default values again. SDL3 and SDL3_net accept Git revisions; Boost accepts a release version without the `boost-` prefix. A fresh build directory is recommended when changing toolchains. Preserve any personal data before removing a build directory.

## Local SDK builds

The local presets use existing SDKs for SDL3, SDL3_net and Boost; Dear ImGui is still fetched automatically.

| Dependency | Default SDK path | Override |
| --- | --- | --- |
| SDL3 | `C:/SDK/SDL3-3.4.8/x86_64-w64-mingw32` | `SDL3_ROOT` |
| SDL3_net | `C:/SDK/SDL3_net-source` | `SDL3_NET_ROOT` |
| Boost | `C:/SDK/boost` | `BOOST_SDK_ROOT` |

```powershell
cmake --preset windows-release `
    -DSDL3_ROOT="C:/SDK/SDL3" `
    -DSDL3_NET_ROOT="C:/SDK/SDL3_net" `
    -DBOOST_SDK_ROOT="C:/SDK/boost"
cmake --build --preset windows-release --parallel 4
```

Adjust paths to the actual SDKs. Headers, import libraries and runtime DLLs must be compatible with the selected toolchain. The local Boost lookup supports the existing GCC 14/Boost 1.88 library naming and a generic Program_options library name; other SDK layouts may require further configuration.

## HTTPS certificate troubleshooting

Some CMake installations require an explicit CA bundle. Locate the trusted bundle supplied by Git for Windows:

```powershell
Get-ChildItem "C:\Program Files\Git" -Recurse -Filter ca-bundle.crt -ErrorAction SilentlyContinue
```

Use the actual path found on your computer:

```powershell
cmake --preset windows-auto-release `
    -DCMAKE_TLS_VERIFY=ON `
    "-DCMAKE_TLS_CAINFO=C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt"
```

Alternatively, create `CMakeUserPresets.json` beside `CMakePresets.json` for machine-specific settings:

```json
{
  "version": 6,
  "configurePresets": [
    {
      "name": "windows-auto-release-local",
      "inherits": "windows-auto-release",
      "cacheVariables": {
        "CMAKE_TLS_CAINFO": "C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt"
      }
    },
    {
      "name": "windows-auto-debug-local",
      "inherits": "windows-auto-debug",
      "cacheVariables": {
        "CMAKE_TLS_CAINFO": "C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt"
      }
    }
  ]
}
```

Configure using the local alias, then build using the corresponding standard build preset:

```powershell
cmake --preset windows-auto-release-local
cmake --build --preset windows-auto-release --parallel 4
```

Do not commit `CMakeUserPresets.json` or disable certificate verification.

## Runtime output and build provenance

CMake deploys `Commodore.exe`, `SDL3.dll`, `SDL3_net.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll`, a default `commodore.cfg`, `BUILD_INFO.txt` and collected dependency licenses. Windows icon resources and version metadata are compiled into the executable.

```powershell
Get-Content .\build\windows-release-fetch\bin\BUILD_INFO.txt
Get-ChildItem .\build\windows-release-fetch\bin\licenses
```

The manifest records the source commit, configuration, architecture, compiler and CMake versions, SDL release tags and Git commits, Boost release and archive digest (when available), and ImGui revision and commit. Local SDK versions may be unverified. The manifest describes the configured source revision; uncommitted edits and subsequent source changes may not be represented. It assists historical build reconstruction but does not guarantee byte-for-byte reproducibility.

## Code::Blocks

The existing Code::Blocks development workflow remains supported. Install compatible SDL3, SDL3_net and Boost SDKs and obtain matching Dear ImGui docking source files. Configure compiler include directories, library paths, GNU C++23, SDL3/SDL3_net/Boost.Program_options linking and the required ImGui backends. Ensure the executable's runtime DLLs and default configuration are deployed.

The local `.cbp` project and ImGui source directories are ignored by Git, so a fresh clone may require creating or restoring the IDE project locally. CMake is recommended for a fresh checkout.

## Troubleshooting

- **Download fails:** check connectivity, CA bundle and GitHub API availability. Explicit SDL revisions bypass SDL release discovery, but Boost still uses the release API.
- **Upstream compatibility failure:** compare dependency revisions and compiler versions with a previous successful build; try known working revisions. The SDL3_net MinGW `NO_OLDNAMES` workaround is already in CMake.
- **Missing DLLs:** confirm the complete build, including `CommodoreRuntime`, succeeded. Keep the matching DLLs alongside the executable.
- **CMakeLists.txt missing on GitHub:** verify the tracked filename has exactly that capitalization using `git ls-files`.
- **ROM wizard appears:** expected for missing firmware; follow [Getting Started](GETTING_STARTED.md).

## Other platforms and licensing

Windows x64 is the documented build/distribution target. Linux and macOS configurations remain under development.

Refer to the project license and third-party notices in `licenses/`. Public source access does not imply unrestricted redistribution or modification rights. Review the actual dependency and compiler runtime licenses before distributing packages.
