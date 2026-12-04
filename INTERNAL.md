Built by Olivia — https://discord.gg/TuYdwURgMH

`bin\internal-matictf\Matictf.exe` starts the dark/red **Matictf** menu inside CS2's Direct3D 11 frames, with the existing **Visuals** and **Aim helper** pages and settings. There is no separate control-panel window or attribution footer. Keep the complete folder together: the launcher calls `CS2Internal.Loader.exe` to start the adjacent `CS2Internal.dll`. `CS2Internal.exe` remains a compatible launcher for existing shortcuts. Vulkan is unsupported. Loading a DLL into CS2 can crash the game and risk a VAC ban; use a local practice session.

1. Start CS2 with Direct3D 11 and load a map. Unload any older internal build with **End** and exit its control panel first.
2. Open `bin\internal-matictf\Matictf.exe`, then focus CS2. The menu appears inside the game; **Insert** shows or hides it.
3. On **Aim helper**, use the header switch, select body parts, and choose **Hold** or **Toggle**. Click the key button and press a keyboard key or mouse button to bind it; Escape cancels. Insert, End, navigation keys and F6–F10 remain reserved. Click or drag the red sliders to change numeric settings.
4. Click **Hide menu** or press **Insert**, release the activation key once, then use the selected key. Defaults are **Right mouse / Hold**, with aiming disabled; existing settings are preserved.

Changes save and apply immediately. Reopening the launcher requests the menu inside CS2. **Unload helper** or **End** unloads the DLL; the launcher can exit after startup without unloading it. The menu shows why aiming is disabled, paused, missing game data, or blocked by cover. The helper clears activation when focus is lost, the local player dies, or game data becomes unavailable. Opening the menu releases SDL3's relative mouse mode and mouse grab on the game's event thread. Mouse movement, clicks, wheel events and key presses are withheld from the game, and polled mouse/keyboard state is neutral while the menu is open. Attempts to recapture or recenter its mouse are suppressed. Closing the menu, losing focus or unloading restores the preceding mouse mode and event filter. Held actions are released on opening; a mouse button held while closing must be released before the game sees it again. The menu draws its own cursor.

Head, neck, chest, pelvis, arms and legs can be enabled independently. The nearest enabled joint inside the aim circle is selected, including another enabled joint when the closest one is covered. Radius is measured in screen pixels; larger smoothing values move more slowly. The distance limit is shared with visuals. The aim teammate check and ESP teammate switch are independent. Aim also works with ESP switched off. Aim submits bounded, smoothed relative mouse movement through Windows `SendInput`; it does not fire or write the game's view angles. Invalid view data, a camera/view mismatch, or rejected input stops assistance. There is no fallback to view-angle writes. Response depends on CS2 accepting synthetic mouse input and on mouse sensitivity; acceptance and responsiveness still need observation in a local session.

This input change does not establish lower VAC detection or ban risk. The helper still loads a DLL into CS2, reads game memory, and hooks Direct3D rendering. Synthetic input is also observable; this build is not verified as undetected.

**Wall check** compares the candidate with rendered scene depth, allowing the small radius between a joint and its model surface. It supports immediate and deferred rendering, normal and reversed depth, 16/24/32-bit depth, scaled buffers with the same aspect ratio, and multisampled depth using a GPU resolve. Missing, empty, incompatible or unrelated depth blocks assistance. This checks rendered opaque cover; smoke and bullet penetration are not modeled. A different projection in a rendering pass can still make the result unavailable. GPU synchronization while wall checking can add frame time. The menu and in-game HUD report blocked or unavailable depth; live aim response still needs observation in a local game session.

Runtime preferences are in `settings.ini` beside the launcher. `aim_parts` is a bitmask: head `1`, neck `2`, chest `4`, pelvis `8`, arms `16`, legs `32`; add values for multiple parts. `aim_key` is a Windows virtual-key code (`2` = right mouse, `5` = Mouse 4). `aim_toggle`, `aim_wall_check`, and `aim_team_check` accept `True`/`False`; `aim_fov_px` accepts `10..600`, and `aim_smoothing` accepts `1..30`. No selected parts means no aiming.

The Visuals page retains ESP, boxes, names, health, distance, teammates, glow and spotting colors. Green/orange represent the local player's network spotting state; these colors can lag behind cover and remain separate from the aim wall check. F6 toggles ESP, F7 visual teammates, F8 names, F9 reloads offsets, and F10 body glow. The native menu also supports keyboard controls: Tab changes its page, Up/Down selects, Left/Right/Enter changes a value, and Escape closes the menu or cancels a binding.

To unload without opening the menu:

```powershell
.\bin\internal-matictf\Matictf.exe --unload
```

The DLL disables its rendering/depth hooks, restores the game window's input procedure, waits for callbacks, verifies that callback threads have left its code, releases graphics and status resources, then unloads. If it cannot verify a clean detach, it retains the disabled module and records that CS2 needs a restart. Startup and detach errors are in `internal.log` beside the EXE. A loaded older build is reported by the launcher rather than silently reused.

Build and test with Zig 0.15.2 and .NET Framework 4.8:

```powershell
.\Build-Internal.cmd -Test -OutputName internal-matictf
```

The build discovers `zig.exe` on PATH or the compiler cache used in this workspace. Pass `-ZigPath C:\tools\zig.exe` to select a compiler. The default output without `-OutputName` is `bin\internal`; an alternate output folder allows an older loaded DLL to remain intact during a build. MinHook 1.3.4 source and its license are in `third_party\minhook`. Project compiler warnings are errors.

Refresh offsets with `Update-Offsets.ps1`, then use **Reload offsets** or F9. The updater includes `dwViewAngles` and updates the default internal, `internal-aim`, `internal-mouse`, and `internal-matictf` runtime files. The view-angle offset remains read-only and is used to check camera consistency.

Tests cover visible GUI controls and settings persistence, start/unload button wiring, live configuration/status handshakes, body-part and teammate selection, activation transitions, camera reconstruction, bounded mouse movement, captured input events, unchanged view-angle fixture memory, input rejection, scaled/deferred/MSAA GPU depth, graphics-state restoration, resize, repeated DLL unload, and remote loading into a disposable child host. Aim tests capture events through a substitute input sender; they do not send real mouse input, load the DLL into CS2, or move the live game's view.

Native tests cover menu page navigation, original settings, bounded sliders, key binding, input capture and release, window-procedure restoration, menu requests, scaling and backbuffer rendering. When the installed SDL3 library is available, a temporary test window checks relative mouse release, blocked gameplay events and state, recapture prevention, event-filter preservation, and restoration on close, focus loss and unload. Set `MATICTF_SDL3_TEST_PATH` to test another SDL3 installation; without an installed SDL3 library, that integration check reports a skip. Tests save native menu previews under `build\internal` and do not start the helper in live CS2.
