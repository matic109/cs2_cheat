# Built by Olivia — https://discord.gg/TuYdwURgMH
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

# Resolve one commit before downloading so all three documents describe one dump.
$espHeaders = @{ 'User-Agent' = 'CS2External-OffsetUpdater'; 'Accept' = 'application/vnd.github+json' }
$espCommit = Invoke-RestMethod -Uri 'https://api.github.com/repos/a2x/cs2-dumper/commits/main' -Headers $espHeaders -TimeoutSec 30
$espSha = [string]$espCommit.sha
if ($espSha -notmatch '^[0-9a-f]{40}$') { throw 'GitHub returned an invalid commit.' }
$espBase = 'https://raw.githubusercontent.com/a2x/cs2-dumper/' + $espSha + '/output/'
$espGlobals = Invoke-RestMethod -Uri ($espBase + 'offsets.json') -Headers $espHeaders -TimeoutSec 30
$espSchema = Invoke-RestMethod -Uri ($espBase + 'client_dll.json') -Headers $espHeaders -TimeoutSec 30
$espInfo = Invoke-RestMethod -Uri ($espBase + 'info.json') -Headers $espHeaders -TimeoutSec 30
$espClasses = $espSchema.'client.dll'.classes
$espValues = [ordered]@{
    dwEntityList = $espGlobals.'client.dll'.dwEntityList
    dwLocalPlayerPawn = $espGlobals.'client.dll'.dwLocalPlayerPawn
    dwLocalPlayerController = $espGlobals.'client.dll'.dwLocalPlayerController
    dwViewMatrix = $espGlobals.'client.dll'.dwViewMatrix
    dwViewAngles = $espGlobals.'client.dll'.dwViewAngles
    m_hPlayerPawn = $espClasses.CCSPlayerController.fields.m_hPlayerPawn
    m_hController = $espClasses.C_BasePlayerPawn.fields.m_hController
    m_iHealth = $espClasses.C_BaseEntity.fields.m_iHealth
    m_iMaxHealth = $espClasses.C_BaseEntity.fields.m_iMaxHealth
    m_iTeamNum = $espClasses.C_BaseEntity.fields.m_iTeamNum
    m_lifeState = $espClasses.C_BaseEntity.fields.m_lifeState
    m_pGameSceneNode = $espClasses.C_BaseEntity.fields.m_pGameSceneNode
    m_vecAbsOrigin = $espClasses.CGameSceneNode.fields.m_vecAbsOrigin
    m_bDormant = $espClasses.CGameSceneNode.fields.m_bDormant
    m_iszPlayerName = $espClasses.CBasePlayerController.fields.m_iszPlayerName
    m_pCollision = $espClasses.C_BaseEntity.fields.m_pCollision
    m_vecMins = $espClasses.CCollisionProperty.fields.m_vecMins
    m_vecMaxs = $espClasses.CCollisionProperty.fields.m_vecMaxs
    m_modelState = $espClasses.CSkeletonInstance.fields.m_modelState
    m_entitySpottedState = $espClasses.C_CSPlayerPawn.fields.m_entitySpottedState
    m_bSpottedByMask = $espClasses.EntitySpottedState_t.fields.m_bSpottedByMask
    m_flFlashOverlayAlpha = $espClasses.C_CSPlayerPawnBase.fields.m_flFlashOverlayAlpha
    m_flFlashScreenshotAlpha = $espClasses.C_CSPlayerPawnBase.fields.m_flFlashScreenshotAlpha
}
$espTimestamp = [string]$espInfo.timestamp
$espBuild = [string]$espInfo.build_number
if ($espTimestamp -notmatch '^\d{4}-\d{2}-\d{2}T[^\r\n]{1,60}$' -or $espBuild -notmatch '^\d{1,10}$') {
    throw 'Invalid dump metadata. Existing offsets were preserved.'
}
$espLines = @(('# Built by Olivia ' + [char]0x2014 + ' https://discord.gg/TuYdwURgMH'),
    '# Downloaded from a2x/cs2-dumper. Not verified against a live CS2 client.',
    ('source_commit=' + $espSha), ('dump_timestamp=' + $espTimestamp), ('build_number=' + $espBuild))
$espIndex = 0
foreach ($espPair in $espValues.GetEnumerator()) {
    $espNumber = 0L
    $espCeiling = if ($espIndex -lt 5) { 0x20000000L } else { 0x100000L }
    if ($null -eq $espPair.Value -or -not [long]::TryParse([string]$espPair.Value, [ref]$espNumber) -or
        $espNumber -le 0 -or $espNumber -gt $espCeiling) {
        throw ('Missing or invalid offset: ' + $espPair.Key + '. Existing offsets were preserved.')
    }
    $espLines += $espPair.Key + '=0x' + $espNumber.ToString('X', [Globalization.CultureInfo]::InvariantCulture)
    $espIndex++
}
$espLines += @('entity_chunk_offset=0x10', 'entity_stride_candidates=0x70,0x78', 'max_players=64')
$espLines += @('# Bone-array member and joint order are runtime layout constants, not schema fields.',
    'bone_array_offset=0x80', 'bone_stride=0x20', 'bone_indices=7,6,4,1,9,10,11,13,14,15,17,18,19,20,21,22')
$espTarget = Join-Path $PSScriptRoot 'offsets.ini'
$espTemporary = $espTarget + '.download'
$espUtf8 = New-Object Text.UTF8Encoding($false)
[IO.File]::WriteAllLines($espTemporary, [string[]]$espLines, $espUtf8)
if (Test-Path -LiteralPath $espTarget) {
    [IO.File]::Replace($espTemporary, $espTarget, [System.Management.Automation.Language.NullString]::Value)
}
else { [IO.File]::Move($espTemporary, $espTarget) }
$espBuiltOffsets = Join-Path $PSScriptRoot 'bin\offsets.ini'
if (Test-Path -LiteralPath $espBuiltOffsets) { Copy-Item -LiteralPath $espTarget -Destination $espBuiltOffsets -Force }
$espInternalOffsets = Join-Path $PSScriptRoot 'bin\internal\offsets.ini'
if (Test-Path -LiteralPath $espInternalOffsets) { Copy-Item -LiteralPath $espTarget -Destination $espInternalOffsets -Force }
$espGuiOffsets = Join-Path $PSScriptRoot 'bin\internal-aim\offsets.ini'
if (Test-Path -LiteralPath $espGuiOffsets) { Copy-Item -LiteralPath $espTarget -Destination $espGuiOffsets -Force }
$espMouseOffsets = Join-Path $PSScriptRoot 'bin\internal-mouse\offsets.ini'
if (Test-Path -LiteralPath $espMouseOffsets) { Copy-Item -LiteralPath $espTarget -Destination $espMouseOffsets -Force }
$espMatictfOffsets = Join-Path $PSScriptRoot 'bin\internal-matictf\offsets.ini'
if (Test-Path -LiteralPath $espMatictfOffsets) { Copy-Item -LiteralPath $espTarget -Destination $espMatictfOffsets -Force }
Write-Output ('Offsets updated: build ' + $espBuild + ', ' + $espTimestamp + '. Press F9 in the app to reload.')
