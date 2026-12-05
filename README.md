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
- Internal body glow: a saturated, shaded body surface with glossy highlights, a bright rim and soft tinted bloom; visible enemies glow green and occluded enemies red, independent of the ESP visibility-color switch. Its outline comes from joined pose volumes and approximates the character rather than replacing the original model material.
- Internal visibility colors: green when any sampled body part is exposed on screen, red behind opaque cover, grey when scene depth or pose data is unavailable, and cyan for teammates. ESP remains drawn regardless of the Aim Helper Wall check; the helper uses the shared current-frame scene depth only for target selection. ESP and aim remain independent of aim activation and body-part selection.
- The separate external overlay retains network spotting colors; it does not capture rendered scene depth.
- Maximum display distance: 0–1,000 metres; 0 means unlimited.

## Aim Helper

- Aim helper enable/disable; disabled by default.
- Configurable keyboard or mouse activation key.
- Hold or Toggle activation mode.
- Choose preferred parts independently: head, neck, chest, pelvis, arms, and legs. With Wall check enabled, covered preferences fall back to another confirmed exposed part of that enemy. No selected preferences means no aiming. With Wall check disabled, only selected parts are used.
- Wall check: track partially exposed enemies by testing for geometry in front of each candidate body point, including small edges and limb samples between joints. Scenery behind an enemy is allowed, including when the character does not write to the scene depth buffer. A wall under the crosshair or elsewhere along the screen movement does not block an exposed target point. Full cover stops movement on the same update. Missing or empty current depth also stops movement. Clear the target, movement remainder and smoothing timer before mouse input. All paths respect aim radius, distance and teammate settings. Rendered visibility is not a ballistic shootability or wall-penetration calculation; smoke is not modeled.
- Preserve completed depth passes before their textures are unbound or cleared for later weapon/effect work. Scene-sized passes with more depth-writing draws take priority. Viewport offsets, sizes and hardware depth ranges are included in sampling. Blocked aim probes log their scene/target depth and viewport beside the launcher for diagnosis.
- Toggle activation stays on through cover, missing targets, menu/focus pauses, death, data/input failures and frame stalls, then resumes movement when a body surface is exposed and gameplay is active. The activation key turns it off; explicitly disabling the helper, changing the key/mode or unloading also resets it. The HUD distinguishes Toggle ON/OFF from temporarily paused tracking.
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

The newest ready-to-run build is [dist/Matictf/Matictf.exe](dist/Matictf/Matictf.exe), packaged with public default settings. Locally compiled builds are written to the output folder selected with `-OutputName`.

For local practice, set **Steam > CS2 > Properties > Launch Options** to include `-allow_third_party_software -dx11`, fully close CS2, and restart it through Steam. CS2's default Trusted Mode blocks third-party DLLs. Then open `Matictf.exe` in the build folder. Keep `CS2Internal.Loader.exe`, `CS2Internal.dll`, `offsets.ini`, `settings.ini`, and `MinHook-LICENSE.txt` beside the launcher. Vulkan is unsupported. Close older client instances before starting another build. Loading failures, including those before DLL startup, are recorded in the adjacent `internal.log`.

**VAC-secured play:** The build produces an unsigned DLL. [Steam's Trusted Mode FAQ](https://help.steampowered.com/en/faqs/view/09A0-4879-4353-EF95) states that unsigned DLL injections cause insecure mode and prevent playing on VAC-secured servers. Removing `-insecure` or adding `-allow_third_party_software` does not resolve this restriction. For normal secured play, remove `-insecure` and restart CS2 through Steam without loading this DLL. Secured-server compatibility and detection protection have not been implemented or verified.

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
