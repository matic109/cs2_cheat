param(
    [switch]$Test,
    [ValidatePattern('^CS2External(?:\.[A-Za-z0-9_-]+)?\.exe$')]
    [string]$OutputName = 'CS2External.exe'
)

$ErrorActionPreference = 'Stop'
$espCompiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path -LiteralPath $espCompiler)) {
    throw 'Install the .NET Framework 4.8 runtime, then run Build.cmd again.'
}
$espOutput = Join-Path $PSScriptRoot 'bin'
New-Item -ItemType Directory -Force -Path $espOutput | Out-Null
$espSources = @('src\NativeMemory.cs', 'src\Configuration.cs', 'src\GuiTheme.cs', 'src\AimControls.cs', 'src\GameReader.cs', 'src\Visuals.cs',
    'src\LayeredSurface.cs', 'src\DesktopApp.cs') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$espCommon = @('/nologo', '/platform:x64', '/optimize+', '/checked+', '/warn:4', '/warnaserror+',
    '/langversion:5', '/codepage:65001', '/reference:System.dll', '/reference:System.Core.dll',
    '/reference:System.Drawing.dll', '/reference:System.Windows.Forms.dll')
$espArguments = $espCommon + @('/target:winexe',
    ('/win32manifest:' + (Join-Path $PSScriptRoot 'app.manifest')),
    ('/out:' + (Join-Path $espOutput $OutputName))) + $espSources
& $espCompiler @espArguments
if ($LASTEXITCODE -ne 0) { throw 'Application compilation failed.' }
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'offsets.ini') -Destination $espOutput -Force
if (-not (Test-Path -LiteralPath (Join-Path $espOutput 'settings.ini'))) {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'settings.ini') -Destination $espOutput
}
Write-Output ('Built: ' + (Join-Path $espOutput $OutputName))
if ($Test) {
    $espTestArguments = $espCommon + @('/target:exe', '/main:Cs2External.Tests.SmokeTests',
        ('/out:' + (Join-Path $espOutput 'CS2External.Tests.exe'))) + $espSources +
        @((Join-Path $PSScriptRoot 'tests\SmokeTests.cs'))
    & $espCompiler @espTestArguments
    if ($LASTEXITCODE -ne 0) { throw 'Test compilation failed.' }
    & (Join-Path $espOutput 'CS2External.Tests.exe') $PSScriptRoot
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
}
