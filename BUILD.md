# Building Enemy Nations (Release 3)

Enemy Nations is being revived as a **64-bit, cross-platform (Windows / Linux / macOS),
SDL2-based** build of the 1996 Windward Studios RTS. No MFC, no DirectDraw. This guide
takes you from a clean checkout to a running game.

> **Just want to play?** Grab a prebuilt archive from the **Releases** page instead. Each
> includes the game, loose data files, and platform runtime files for Windows x64, Linux x64,
> and macOS arm64.
> This guide is for building **from source**.

---

## TL;DR

| Platform | Configure | Build | Output binary |
|----------|-----------|-------|---------------|
| **Windows x64** (MSVC) | `cmake -S . -B cmakeBuild-x64 -A x64` | `./build.ps1 -Release -x64` *(or open `cmakeBuild-x64\Enations.sln` in VS 2022 and build **enations**, `Release`/`x64`)* | `cmakeBuild-x64\enations_latest\src\Release\enations.exe` |
| **Linux x64** (gcc) | `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` | `cmake --build build --target enations -j$(nproc)` | `build/enations_latest/src/enations` |
| **macOS** (Apple Silicon, clang) | `cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release` | `cmake --build build-mac --target enations -j8` | `build-mac/enations_latest/src/enations` |

For source builds, provide either `ENations.dat` or a complete loose `data/` set. Release
archives use loose data files. See [Game data & running](#3-game-data--running).

---

## 0. Prerequisites

**Windows (the primary developer build):**
- **Visual Studio 2022** with the **"Desktop development with C++"** workload (MSVC v143
  toolset + a Windows 10/11 SDK).
- **CMake >= 3.11** (the one bundled with VS works, or install standalone and put it on `PATH`).
- **Git**.
- SDL2 is **vendored** in `tools/sdl2/` (SDL2 2.30.12 + ttf + mixer + glew). **Nothing to install.**

**Linux (x64):**
- `gcc`/`g++` (e.g. `build-essential`), **CMake**, **Ninja** or Make, **pkg-config**.
- SDL2 dev packages: `libsdl2-dev libsdl2-ttf-dev libsdl2-mixer-dev`.
- Debian/Ubuntu: `sudo apt install build-essential cmake ninja-build pkg-config libsdl2-dev libsdl2-ttf-dev libsdl2-mixer-dev`

**macOS (Apple Silicon):**
- Xcode command-line tools (`xcode-select --install`) and **Homebrew**.
- `brew install cmake sdl2 sdl2_ttf sdl2_mixer`

---

## 1. Get the source

```sh
git clone https://github.com/EnemyV/EnemyNationsRevival.git
cd EnemyNationsRevival
```

The repo root holds the top-level `CMakeLists.txt`. The live game code is in
**`enations_latest/src/`**. The old `enations/` snapshot was removed in 017; it is still in git history.

---

## 2. Configure & build

CMake generates everything. **Always configure through CMake; do not open the legacy
`.dsp` / `.mak` / hand-written project files directly** (that's the usual cause of the
errors in section 4).

### Windows

```powershell
# From the repo root. Generates the VS solution into cmakeBuild-x64\ for the 64-bit target.
cmake -S . -B cmakeBuild-x64 -A x64

# Build it, either with the wrapper (Release, x64):
./build.ps1 -Release -x64
#   ...or open cmakeBuild-x64\Enations.sln in Visual Studio 2022,
#   set the configuration to Release / x64, and build the "enations" project.
```

- Result: `cmakeBuild-x64\enations_latest\src\Release\enations.exe`.
- `build.ps1` is a thin MSBuild wrapper that prints the first N parsed errors with source
  context (full flags: `./build.ps1 -h`, or see the header of the script). `-Release` selects
  the Release config; **`-x64`** selects the 64-bit target (the release target; without it
  the wrapper builds the legacy Win32 target in `cmakeBuild\`).
- 32-bit (legacy) instead: `cmake -S . -B cmakeBuild -A Win32` then `./build.ps1 -Release`.
- Available configurations: `Debug`, `Release`, `Profile`, `Sanitize`.

### Linux

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # omit -G Ninja to use Make
cmake --build build --target enations -j"$(nproc)"
```

- Result: `build/enations_latest/src/enations`.
- SDL2 is found via `pkg-config` (the vendored Windows `tools/sdl2` is MSVC-only). Only the
  game (`enations`) and its support library (`wind22`) build on Linux; the Windows-only
  asset/build tools (`rif_converter`, `makeriff`, `sprite`, `cdf`, `compit`, `vdmplay`,
  `iserve` GUI) are skipped automatically.

### macOS (Apple Silicon)

```sh
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release
cmake --build build-mac --target enations -j8
```

- Result: `build-mac/enations_latest/src/enations` (arm64 Mach-O). SDL2 comes from Homebrew
  via `pkg-config`. Same single `enations` target as Linux.
- **Real SDL2 required:** Homebrew's `sdl2` is the sdl2-compat shim, whose colour-key compare
  does not match this game's surfaces (sprites render on magenta). The build therefore repairs
  the link from a real SDL2 copy at build time and fails if it cannot. Point
  `-DEN_MAC_SDL2_DONOR_DIR=<dir containing real SDL2 dylibs>` at one (for example a real
  SDL2 2.30.x install). Configure stops with this instruction if no donor is found; it never
  silently ships a shim-linked binary.

---

## 3. Game data & running

The game needs the original game data, supplied either as `ENations.dat` (~516 MiB) or as a
complete loose `data/` set. The original archive is **not in the repo** (it ships on the 1997
game CD / the later freeware release; a download link is in `readme.adoc`). Release archives
ship the loose set and do not need `ENations.dat`. The renderer also wants the baked GPU terrain
set under `data/terrain_gpu/`.

**Easiest path:** download the matching platform archive from the **Releases** page (it already
contains the loose game data under `data/` and the runtime files), then **drop your freshly-built
binary in over the one in that folder.** Run it from that directory.

For a developer run, you can use the original container:

```sh
# Linux/macOS example
mkdir -p run/data
ln -sfn "$PWD/enations_latest/data/terrain_gpu" run/data/terrain_gpu
cp /path/to/ENATIONS.DAT run/ENations.dat
cd run && ../build/enations_latest/src/enations      # (build-mac/... on macOS)
```

On Windows, run `enations.exe` from a directory that contains `ENations.dat`, the terrain files,
and the SDL2 DLLs. A complete loose set works in place of the container.

### Loose game data (GH #36)

The container is not required any more. `tools/data/dat_extract.py` (discussion repo) splits an
`ENATIONS.DAT` into one byte-identical file per entry under `data/`, in the nested lower-case
layout the loader probes, plus a `data/manifest.txt`. That marker file is what tells the loader a
loose-only install is intended: with it present the loader runs without a container instead of
throwing and offering the "locate ENations.dat" prompt. A loose entry always wins over the
container when both are there, so you can also override single entries.

The release package contains this extracted set under `data/` beside the executable. To make a
build stage the set beside its binary, point the CMake cache entry at the directory that
**contains** `data/`:

```sh
cmake -S . -B cmakeBuild-x64 -A x64 -DEN_LOOSE_DATA_DIR=/path/to/extract-out
```

Configure fails if `<dir>/data/manifest.txt` is missing, counts the files it found, and prints the
count; a POST_BUILD step copies `data/` next to `enations` and echoes the same count into the build
log. The glob is **configure-time**, so re-run configure after a merge and verify the staged file
count before packaging. The release archive is assembled from the staged run directory with
`tools/package_release.py`; it checks the manifest and excludes developer saves, logs, symbols,
and any `ENations.dat` container. Example (Windows PowerShell; use the matching build output and
extracted `data/` directory on other platforms):

```powershell
python tools/package_release.py `
  --runtime-dir cmakeBuild-x64/enations_latest/src/Release `
  --loose-data-dir C:/game-data/data `
  --vdmplay-ini packaging/vdmplay.ini `
  --output release-artifacts/enations-windows-x64-<VER_STRING>.zip  # VER_STRING is in enations_latest/src/version.h
```

The extractor writes `manifest.txt` with one relative path, byte size, and SHA-256 per file.
The package command verifies that inventory and the resulting archive includes a directory named
after the ZIP file, containing the executable and `data/` tree.

In multiplayer the host compares a hash of the GAMEPLAY files only — `units.rif`, `research.rif`,
`version.rif`, `files/stdgta.dat`, `create.rif`'s RACE list and `9.rif`'s text lists — and refuses a
joiner whose set differs. Sprites, bitmaps, music, SFX, fonts, cursors and videos are **not** hashed
and may be replaced freely. The value is printed once at startup as `[DATAHASH] xxxxxxxx`, so two
machines can be compared by eye.

> **Trial-data note (Linux/macOS).** The 1997 CD `ENATIONS.DAT` is the 30-day-trial pressing,
> so the engine checks for an installer-written registry value and tries to play the (VFW/Indeo)
> intro movie. On POSIX the "registry" is a flat file at `~/.config/enations/registry.ini`; seed
> it to emulate a fresh install and skip the intro:
> ```
> HKLM\SOFTWARE\Microsoft\DOS Emulation\xCompatibility\CD-ROM=4:41
> HKCU\Software\Second Chance\Second Chance\Game\NoIntro=4:1
> ```

---

## 4. Troubleshooting (incl. the common first-time errors)

**`wind40d.lib` (or `wind22.lib`) not found / unresolved externals.**
That's the support library (`windward/wind22/`). It is built **as part of the CMake build**, and
CMake wires it as a dependency of `enations`. If it's "missing," you almost certainly opened the
game project file directly instead of building the **CMake-generated** solution/target. Run the
`cmake -S . -B ...` configure step first, then build `enations` from the generated solution (or via
`build.ps1` / `cmake --build`).

**"needs `stdafx.h` at the top of each file" / "compiler options are incompatible."**
These come from trying to compile the **legacy MSVC-6-era project files** (`.dsp`/`.mak`) or a
stale hand-made `.vcxproj`. The current build **does** use `stdafx.h` as a precompiled header (`target_precompile_headers` on MSVC, force-included `-include stdafx.h` on POSIX) and CMake sets all
flags/macros itself, so use the CMake-generated project, not the old ones. The dead `.dsp`/`.mak`
files are kept for history but are **not** the build system.

**MSBuild prints thousands of lines / a hook blocks raw `msbuild`.**
That's a developer-convenience hook in this repo. Use **`./build.ps1`** (the wrapper) or open the
solution in Visual Studio. It does not affect building from a fresh clone elsewhere.

**Linux/macOS: `Could NOT find PkgConfig` / SDL2 packages.**
Install `pkg-config` and the SDL2 dev packages (see section 0). On macOS make sure Homebrew's
`pkg-config` is on `PATH`.

**Want a debug/developer build?** Use the `Debug` configuration (`./build.ps1 -x64` without
`-Release` on Windows, or `-DCMAKE_BUILD_TYPE=Debug` on Linux/macOS). Cheat/debug mode is a
compile-time flag (`-DEN_CHEAT=ON`; it then reads which cheats to enable from runtime settings); it is not enabled
in a stock Release build.

## 5. Tests

Headless tests live under `tests/` and are registered with CTest. Configure with
`-DBUILD_TESTING=ON` (the default), build the test executables with
`cmake --build <build-dir> --config Release --target release_checks`, then run `ctest --test-dir <build-dir> -C Release --output-on-failure`.

- `tests/data` — shipped `datafile.cpp` loader, gameplay-hash walker, net join/publish
  layout, load-join transfer and packet bounds (Windows; compiles the shipped bodies).
- `tests/net` — shipped address-parsing functions, extracted verbatim at run time (Windows).
- `tests/cmake` — source-level checks that run on every platform: every network message
  type has an explicit packet-size rule, and the POSIX string table matches `lastplnt.rc`.

The Windows suites can also be run directly, for example `tests/data/run-data-tests.ps1`.
They compile outside the game build and need no game data except where a check says it
skips without it.

---

*Questions or a step that didn't work? Open an issue. A PR improving this guide is welcome.*
