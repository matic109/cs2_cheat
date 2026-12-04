Built by Olivia — https://discord.gg/TuYdwURgMH

# Matictf CS2 client

A Windows x64 client with an internal Direct3D 11 menu and a separate external overlay build.

## Visuals

- ESP enable/disable.
- Player boxes.
- Player names.
- Health bars.
- Distance labels.
- Show teammates.
- Body glow: a translucent silhouette following the player's animated joints.
- Spotting colors: green for spotted by the local player, orange for unspotted, grey when unavailable, and cyan for teammates. Network spotting can lag behind cover.
- Maximum display distance: 0–1,000 metres; 0 means unlimited.

## Aim Helper

- Aim helper enable/disable; disabled by default.
- Configurable keyboard or mouse activation key.
- Hold or Toggle activation mode.
- Independent target selection for head, neck, chest, pelvis, arms, and legs.
- Wall check against rendered scene depth; unavailable depth pauses assistance. Smoke and bullet penetration are not modeled.
- Skip teammates, independent of the Visuals teammate switch.
- Aim radius: 10–600 screen pixels.
- Smoothing: 1–30; higher values move more slowly.
- Show aim circle.
- Maximum target distance, shared with Visuals.

Aim assistance runs in the internal build and submits relative mouse movement without firing or writing view angles. Opening the internal menu frees the cursor and blocks gameplay input; closing it restores game controls. Settings save immediately.

## Build

Requirements:

- Windows x64 and Windows PowerShell 5.1.
- .NET Framework 4.8, including its `csc.exe` compiler, for the launchers, external overlay, and GUI tests.
- [Zig 0.15.2](https://ziglang.org/download/) for the native DLL, loader, and native tests. Add `zig.exe` to `PATH`, or supply `-ZigPath` as shown below.
- MinHook 1.3.4 is included under `third_party/minhook` with its license; no separate download is needed.

Open PowerShell in the repository root. Build both client variants:

```powershell
.\Build-Internal.cmd -OutputName internal-matictf
.\Build.cmd
```

To build every executable and DLL, including all test executables, and run the tests:

```powershell
.\Build-Internal.cmd -Test -OutputName internal-matictf
.\Build.cmd -Test
```

| Generated file | Build command | Purpose |
| --- | --- | --- |
| `bin/internal-matictf/Matictf.exe` | `Build-Internal.cmd -OutputName internal-matictf` | Main internal client launcher. |
| `bin/internal-matictf/CS2Internal.exe` | Same internal command | Identical launcher for existing shortcuts. |
| `bin/internal-matictf/CS2Internal.Loader.exe` | Same internal command | Native DLL loader called by the launcher. |
| `bin/internal-matictf/CS2Internal.dll` | Same internal command | Internal rendering, menu, input handling, and aim helper. |
| `bin/internal-matictf/CS2Internal.Tests.exe` | `Build-Internal.cmd -Test -OutputName internal-matictf` | Native tests. |
| `bin/internal-matictf/CS2Internal.GuiTests.exe` | Same internal test command | GUI and settings tests. |
| `bin/CS2External.exe` | `Build.cmd` | Separate external visuals overlay. |
| `bin/CS2External.Tests.exe` | `Build.cmd -Test` | External reader, rendering, and configuration tests. |

The scripts compile the `.cs`, `.cpp`, and MinHook `.c` sources together; headers are included automatically. Individual source files are not separate applications. Intermediate native objects are generated in `build/internal`. Both scripts copy `offsets.ini` and create `settings.ini` from the default configuration when the output folder has no settings yet. The internal build also copies its README and MinHook license.

Select a Zig installation explicitly:

```powershell
.\Build-Internal.cmd -Test -OutputName internal-matictf -ZigPath .\tools\zig\zig.exe
```

Without `-OutputName`, the internal script writes to `bin/internal`. To build the external overlay alongside an older running executable:

```powershell
.\Build.cmd -Test -OutputName CS2External.Updated.exe
```

Native tests use isolated fixture windows and a disposable child process. The SDL3 integration check uses an installed SDL3 library and reports a skip when none is available. Tests do not load the client into a live game. See [INTERNAL.md](INTERNAL.md) for the optional SDL3 test-library override.

## Run

Start CS2 with Direct3D 11 and load a map, then open `bin/internal-matictf/Matictf.exe`. Keep `CS2Internal.Loader.exe`, `CS2Internal.dll`, `offsets.ini`, `settings.ini`, and `MinHook-LICENSE.txt` beside the launcher. Vulkan is unsupported. Close older client instances before starting another build.

For the external overlay, run `bin/CS2External.exe` with its adjacent configuration files and use windowed or borderless CS2.

| Key | Action |
| --- | --- |
| Insert | Show/hide menu. |
| End | Unload the internal client or exit the external overlay. |
| F6 | Toggle ESP. |
| F7 | Toggle visual teammates. |
| F8 | Toggle names. |
| F9 | Reload offsets. |
| F10 | Toggle body glow. |

Internal menu navigation also supports Tab, arrow keys, Enter, and Escape. See [INTERNAL.md](INTERNAL.md) for configuration and unload details.

## Update offsets

After a game update, run this from the repository root, then press F9:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Update-Offsets.ps1
```

The updater retrieves a validated snapshot from [a2x/cs2-dumper](https://github.com/a2x/cs2-dumper). Runtime layout changes can still require source changes.

## Repository contents

Source, build scripts, default configuration, tests, documentation, and the required MinHook source/license are tracked. Compiled files, build output, logs, local overrides, credentials, and development tools are excluded by `.gitignore`. Build locally to generate the runtime files.
