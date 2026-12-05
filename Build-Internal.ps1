# Built by Olivia — https://discord.gg/TuYdwURgMH
param([switch]$Test, [string]$ZigPath,
    [ValidatePattern('^internal(?:-[A-Za-z0-9_-]+)?$')]
    [string]$OutputName = 'internal')

$ErrorActionPreference = 'Stop'
if (-not $ZigPath) {
    $espZigCommand = Get-Command zig.exe -ErrorAction SilentlyContinue
    if ($espZigCommand) { $ZigPath = $espZigCommand.Source }
    else {
        $ZigPath = Join-Path $env:LOCALAPPDATA 'Temp\opencode\cs2-native-tools\zig-x86_64-windows-0.15.2\zig.exe'
    }
}
if (-not (Test-Path -LiteralPath $ZigPath)) {
    throw 'Install Zig 0.15.2 and pass -ZigPath C:\path\to\zig.exe. See INTERNAL.md.'
}
$espCompilerVersion = & $ZigPath version
if ($LASTEXITCODE -ne 0) { throw 'The Zig compiler could not run.' }
$espOutput = Join-Path $PSScriptRoot ('bin\' + $OutputName)
$espObjects = Join-Path $PSScriptRoot 'build\internal'
New-Item -ItemType Directory -Force -Path $espOutput,$espObjects | Out-Null
$espInclude = Join-Path $PSScriptRoot 'third_party\minhook\include'
$espCommon = @('-target', 'x86_64-windows-gnu', '-O2', '-DNDEBUG', '-DUNICODE', '-D_UNICODE',
    '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX', '-I', $espInclude)
$espCpp = $espCommon + @('-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-ignored-attributes', '-fno-rtti')
$espHookObjects = @()
foreach ($espSourceName in @('buffer.c', 'hook.c', 'trampoline.c', 'hde\hde64.c')) {
    $espSource = Join-Path $PSScriptRoot ('third_party\minhook\src\' + $espSourceName)
    $espObject = Join-Path $espObjects (([IO.Path]::GetFileNameWithoutExtension($espSourceName)) + '.o')
    & $ZigPath cc @espCommon '-c' $espSource '-o' $espObject
    if ($LASTEXITCODE -ne 0) { throw ('MinHook compilation failed: ' + $espSourceName) }
    $espHookObjects += $espObject
}
$espLibrarySources = @('internal\Config.cpp','internal\Game.cpp','internal\Aim.cpp','internal\Visibility.cpp','internal\Menu.cpp','internal\MenuInput.cpp','internal\SdlInput.cpp','internal\SceneDepth.cpp','internal\Renderer.cpp','internal\StreamerOverlay.cpp','internal\Runtime.cpp') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$espLibraries = @('-ld3d11','-ldxgi','-ld3dcompiler_47','-ldcomp','-ldwmapi','-lgdi32','-luser32')
& $ZigPath 'c++' @espCpp '-shared' @espLibrarySources @espHookObjects @espLibraries '-o' (Join-Path $espOutput 'CS2Internal.dll')
if ($LASTEXITCODE -ne 0) { throw 'Internal DLL compilation failed.' }
& $ZigPath 'c++' @espCpp '-municode' '-Wl,--subsystem,windows' (Join-Path $PSScriptRoot 'internal\Loader.cpp') '-luser32' '-o' (Join-Path $espOutput 'CS2Internal.Loader.exe')
if ($LASTEXITCODE -ne 0) { throw 'Internal launcher compilation failed.' }
$espGuiCompiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$espGuiSources = @('src\NativeMemory.cs','src\Configuration.cs','src\GuiTheme.cs','src\AimControls.cs','src\GameReader.cs',
    'src\Visuals.cs','src\LayeredSurface.cs','src\DesktopApp.cs','src\InternalLauncher.cs') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$espGuiFlags = @('/nologo','/platform:x64','/optimize+','/checked+','/warn:4','/warnaserror+','/langversion:5','/codepage:65001',
    '/reference:System.dll','/reference:System.Core.dll','/reference:System.Drawing.dll','/reference:System.Windows.Forms.dll')
& $espGuiCompiler @espGuiFlags '/target:winexe' '/main:Cs2External.InternalProgram' ('/win32manifest:' + (Join-Path $PSScriptRoot 'app.manifest')) ('/out:' + (Join-Path $espOutput 'CS2Internal.exe')) @espGuiSources
if ($LASTEXITCODE -ne 0) { throw 'Internal control panel compilation failed.' }
Copy-Item -LiteralPath (Join-Path $espOutput 'CS2Internal.exe') -Destination (Join-Path $espOutput 'Matictf.exe') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'offsets.ini') -Destination $espOutput -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'third_party\minhook\LICENSE.txt') -Destination (Join-Path $espOutput 'MinHook-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'INTERNAL.md') -Destination (Join-Path $espOutput 'README.md') -Force
if (-not (Test-Path -LiteralPath (Join-Path $espOutput 'settings.ini'))) {
    $espSettings = Join-Path $PSScriptRoot 'bin\internal\settings.ini'
    if (-not (Test-Path -LiteralPath $espSettings)) { $espSettings = Join-Path $PSScriptRoot 'bin\settings.ini' }
    if (-not (Test-Path -LiteralPath $espSettings)) { $espSettings = Join-Path $PSScriptRoot 'settings.ini' }
    Copy-Item -LiteralPath $espSettings -Destination (Join-Path $espOutput 'settings.ini')
}
Write-Output ('Built internal DLL and EXE with Zig ' + $espCompilerVersion + ': ' + $espOutput)
if ($Test) {
    $espTestSources = @('internal\Config.cpp','internal\Game.cpp','internal\Aim.cpp','internal\Visibility.cpp','internal\Menu.cpp','internal\MenuInput.cpp','internal\SdlInput.cpp','internal\SceneDepth.cpp','internal\Renderer.cpp','internal\StreamerOverlay.cpp','tests\NativeTests.cpp') |
        ForEach-Object { Join-Path $PSScriptRoot $_ }
    & $ZigPath 'c++' @espCpp '-municode' @espTestSources @espHookObjects @espLibraries '-o' (Join-Path $espOutput 'CS2Internal.Tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Internal tests compilation failed.' }
    & (Join-Path $espOutput 'CS2Internal.Tests.exe') $PSScriptRoot $espOutput
    if ($LASTEXITCODE -ne 0) { throw 'Internal tests failed.' }
    & $espGuiCompiler @espGuiFlags '/target:exe' '/main:Cs2External.Tests.GuiTests' ('/out:' + (Join-Path $espOutput 'CS2Internal.GuiTests.exe')) @espGuiSources (Join-Path $PSScriptRoot 'tests\GuiTests.cs')
    if ($LASTEXITCODE -ne 0) { throw 'GUI tests compilation failed.' }
    & (Join-Path $espOutput 'CS2Internal.GuiTests.exe') $PSScriptRoot
    if ($LASTEXITCODE -ne 0) { throw 'GUI tests failed.' }
}
