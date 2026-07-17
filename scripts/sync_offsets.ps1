<#
.SYNOPSIS
    EZCS2 offset sync - pull latest CS2 offsets from cs2-dumper, generate include/offsets.hpp

.DESCRIPTION
    Data source: https://github.com/a2x/cs2-dumper (output/ dir)
      - offsets.json      global offsets (dwLocalPlayerPawn etc.)
      - client_dll.json   schema member offsets (m_ prefix, organized as class.fields.name)
      - info.json         build number + timestamp

    Strategy:
      - global offsets taken directly from offsets.json
      - schema member offsets: search preferred class first, fall back to global search
        * unique hit        -> use it
        * multi same-value  -> use it
        * ambiguous/missing -> keep old fallback value, tag STALE, print warning
      - preserve hand-written WeaponID enum + GetWeaponName (dumper does not provide)

    NOTE: this script is intentionally ASCII-only. Windows PowerShell 5.1 reads
    script files as ANSI/GBK by default; non-ASCII (Chinese) string literals get
    mis-parsed and produce ParserError. Keep all output/comments in English.

    Compliance: only pulls public offset constant tables. No online/enemy data. Local tool.

.PARAMETER Ref
    cs2-dumper git ref (branch/tag/commit), default main

.PARAMETER DryRun
    only print a summary of what would be generated, do not write the file

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts/sync_offsets.ps1
    powershell -ExecutionPolicy Bypass -File scripts/sync_offsets.ps1 -DryRun
#>
[CmdletBinding()]
param(
    [string]$Ref = "main",
    [switch]$DryRun
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

# ---- paths ----
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot  = Split-Path -Parent $ScriptDir
$OutFile   = Join-Path $RepoRoot "include\offsets.hpp"

$BaseUrl = "https://raw.githubusercontent.com/a2x/cs2-dumper/$Ref/output"

Write-Host "[EZCS2] offset sync start (ref=$Ref)" -ForegroundColor Cyan
Write-Host "[EZCS2] source: $BaseUrl"

# ---- fetch JSON ----
function Get-Json([string]$name) {
    $url = "$BaseUrl/$name"
    Write-Host "  fetching $name ..." -NoNewline
    try {
        $resp = Invoke-WebRequest -Uri $url -UseBasicParsing -TimeoutSec 30
        Write-Host " OK" -ForegroundColor Green
        return $resp.Content | ConvertFrom-Json
    } catch {
        Write-Host " FAILED" -ForegroundColor Red
        throw "fetch $url failed: $($_.Exception.Message)"
    }
}

$offsets   = Get-Json "offsets.json"
$clientDll = Get-Json "client_dll.json"
$info      = Get-Json "info.json"

$buildNumber = $info.build_number
$dumpTime    = $info.timestamp
Write-Host "[EZCS2] cs2-dumper build=$buildNumber time=$dumpTime" -ForegroundColor Cyan

# ---- global offset lookup (with existence check) ----
$warnings = New-Object System.Collections.Generic.List[string]

function Get-GlobalOffset([object]$moduleObj, [string]$key, [long]$fallback) {
    if ($null -ne $moduleObj -and ($moduleObj.PSObject.Properties.Name -contains $key)) {
        return [long]$moduleObj.$key
    }
    $script:warnings.Add(("missing global offset: {0} (keep old 0x{1:X})" -f $key, $fallback))
    return $fallback
}

$client   = $offsets.'client.dll'
$engine   = $offsets.'engine2.dll'
$inputSys = $offsets.'inputsystem.dll'

# global offsets (name, value). fallback = old value from current offsets.hpp
$g_dwEntityList            = Get-GlobalOffset $client   "dwEntityList"             0x1A1F1E8
$g_dwGlobalVars           = Get-GlobalOffset $client   "dwGlobalVars"             0x1B7D408
$g_dwLocalPlayerController = Get-GlobalOffset $client   "dwLocalPlayerController"  0x1A6F480
$g_dwLocalPlayerPawn      = Get-GlobalOffset $client   "dwLocalPlayerPawn"        0x186FF30
$g_dwViewAngles           = Get-GlobalOffset $client   "dwViewAngles"             0x1BAD9D8
$g_dwViewMatrix           = Get-GlobalOffset $client   "dwViewMatrix"             0x1A1FCB0
$g_dwBuildNumber          = Get-GlobalOffset $engine   "dwBuildNumber"            0x562D4
$g_dwWindowHeight         = Get-GlobalOffset $engine   "dwWindowHeight"           0x601E44
$g_dwWindowWidth          = Get-GlobalOffset $engine   "dwWindowWidth"            0x601E40
$g_dwInputSystem          = Get-GlobalOffset $inputSys "dwInputSystem"            0x356E0

# ---- schema member offset lookup ----
# build index: fieldName -> [ {Class, Offset}, ... ]
$fieldIndex = @{}
foreach ($clsProp in $clientDll.'client.dll'.classes.PSObject.Properties) {
    $clsName = $clsProp.Name
    $fields  = $clsProp.Value.fields
    if ($null -eq $fields) { continue }
    foreach ($f in $fields.PSObject.Properties) {
        if (-not $fieldIndex.ContainsKey($f.Name)) {
            $fieldIndex[$f.Name] = New-Object System.Collections.Generic.List[object]
        }
        $fieldIndex[$f.Name].Add([pscustomobject]@{ Class = $clsName; Offset = [long]$f.Value })
    }
}

# resolve a single schema field:
#   preferredClass may be empty; fallback = old value
# returns [pscustomobject]@{ Value; Stale; Note }
function Resolve-Field([string]$fieldName, [string]$preferredClass, [long]$fallback) {
    if (-not $fieldIndex.ContainsKey($fieldName)) {
        $script:warnings.Add(("field missing: {0} -> keep old 0x{1:X} [STALE]" -f $fieldName, $fallback))
        return [pscustomobject]@{ Value = $fallback; Stale = $true; Note = "MISSING, kept old value" }
    }
    $cands = $fieldIndex[$fieldName]

    # preferred class hit
    if ($preferredClass) {
        $hit = $cands | Where-Object { $_.Class -eq $preferredClass }
        if ($hit) {
            return [pscustomobject]@{ Value = $hit.Offset; Stale = $false; Note = $preferredClass }
        }
        $classList = ($cands | ForEach-Object { $_.Class }) -join ', '
        $script:warnings.Add(("field {0} not in preferred class {1}, using global search (candidates: {2})" -f $fieldName, $preferredClass, $classList))
    }

    # global unique hit
    if ($cands.Count -eq 1) {
        return [pscustomobject]@{ Value = $cands[0].Offset; Stale = $false; Note = "$($cands[0].Class) (global unique)" }
    }

    # multi candidate but same value -> use it
    $distinct = $cands | Select-Object -ExpandProperty Offset -Unique
    if ($distinct.Count -eq 1) {
        $classList = ($cands | ForEach-Object { $_.Class }) -join ', '
        return [pscustomobject]@{ Value = $cands[0].Offset; Stale = $false; Note = "multi-class same value: $classList" }
    }

    # multi candidate different values -> ambiguous, keep old
    $detail = ($cands | ForEach-Object { "$($_.Class)=0x{0:X}" -f $_.Offset }) -join ', '
    $script:warnings.Add(("field {0} ambiguous (multi-class diff value): {1} -> keep old 0x{2:X} [STALE]" -f $fieldName, $detail, $fallback))
    return [pscustomobject]@{ Value = $fallback; Stale = $true; Note = "AMBIGUOUS, kept old value" }
}

# schema field spec: name, preferred class, old fallback value
# preferred class based on CS2 standard schema; leave "" to rely on global search
$entitySpecs = @(
    @{ Name = "m_iTeamNum";                   Class = "C_BaseEntity";           Fallback = 0x3CB  },
    @{ Name = "m_vecOrigin";                  Class = "";                       Fallback = 0x1224 },
    @{ Name = "m_vOldOrigin";                 Class = "C_BasePlayerPawn";       Fallback = 0x127C },
    @{ Name = "m_vecVelocity";                Class = "C_BaseEntity";           Fallback = 0x400  },
    @{ Name = "m_aimPunchAngle";              Class = "C_CSPlayerPawn";         Fallback = 0x1780 },
    @{ Name = "m_iShotsFired";                Class = "C_CSPlayerPawn";         Fallback = 0x23FC },
    @{ Name = "m_iHealth";                    Class = "C_BaseEntity";           Fallback = 0x344  },
    @{ Name = "m_fFlags";                     Class = "C_BaseEntity";           Fallback = 0x3D4  },
    @{ Name = "m_pWeaponServices";            Class = "C_BasePlayerPawn";       Fallback = 0x13C0 },
    @{ Name = "m_pClippingWeapon";            Class = "C_CSPlayerPawnBase";     Fallback = 0x12B8 },
    @{ Name = "m_flFOV";                      Class = "";                       Fallback = 0x210  },
    @{ Name = "m_flFOVSensitivityMultiplier"; Class = "";                       Fallback = 0x23C  },
    @{ Name = "m_hActiveWeapon";              Class = "CPlayer_WeaponServices"; Fallback = 0x58   },
    @{ Name = "m_iAmmo";                      Class = "CPlayer_WeaponServices"; Fallback = 0x7C8  }
)

$weaponSpecs = @(
    @{ Name = "m_iItemDefinitionIndex";       Class = "";                       Fallback = 0x1BA  },
    @{ Name = "m_iClip1";                     Class = "C_BasePlayerWeapon";     Fallback = 0x15B8 },
    @{ Name = "m_pReserveAmmo";               Class = "C_BasePlayerWeapon";     Fallback = 0x15BC },
    @{ Name = "m_zoomLevel";                  Class = "";                       Fallback = 0x150  }
)

function Resolve-Specs($specs) {
    $out = @{}
    foreach ($s in $specs) {
        $r = Resolve-Field $s.Name $s.Class ([long]$s.Fallback)
        $out[$s.Name] = $r
    }
    return $out
}

$entity = Resolve-Specs $entitySpecs
$weapon = Resolve-Specs $weaponSpecs

# ---- generate offsets.hpp ----
$sb = New-Object System.Text.StringBuilder

function AddLine([string]$s = "") { [void]$sb.AppendLine($s) }

function EmitConst($map, [string]$name) {
    $r = $map[$name]
    if ($r.Stale) { $staleTag = "  // [STALE] " } else { $staleTag = "  // " }
    AddLine ("    constexpr std::ptrdiff_t {0} = 0x{1:X};{2}{3}" -f $name, $r.Value, $staleTag, $r.Note)
}

AddLine "#pragma once"
AddLine ""
AddLine "#include <cstddef>"
AddLine "#include <cstdint>"
AddLine ""
AddLine "// ============================================================================"
AddLine "// CS2 offsets - auto-generated by scripts/sync_offsets.ps1 from cs2-dumper"
AddLine "// source: https://github.com/a2x/cs2-dumper"
AddLine ("// cs2-dumper build number : {0}" -f $buildNumber)
AddLine ("// cs2-dumper timestamp     : {0}" -f $dumpTime)
AddLine ("// this sync generated at   : {0}" -f (Get-Date -Format "yyyy-MM-ddTHH:mm:sszzz"))
AddLine "//"
AddLine "// !! Do NOT edit by hand - re-run the sync script to update."
AddLine "// !! Items tagged [STALE] could not be located in dumper; still old values, verify manually."
AddLine "// ============================================================================"
AddLine ""
AddLine "// build number recorded at compile time, for runtime compare vs engine2.dll!dwBuildNumber"
AddLine ("#define EZCS2_EXPECTED_BUILD_NUMBER {0}" -f $buildNumber)
AddLine ""
AddLine "namespace cs2_dumper {"
AddLine "namespace offsets {"
AddLine ""
AddLine "// Client.dll global offsets"
AddLine "namespace client_dll {"
AddLine ("    constexpr std::ptrdiff_t dwEntityList = 0x{0:X};" -f $g_dwEntityList)
AddLine ("    constexpr std::ptrdiff_t dwGlobalVars = 0x{0:X};" -f $g_dwGlobalVars)
AddLine ("    constexpr std::ptrdiff_t dwLocalPlayerController = 0x{0:X};" -f $g_dwLocalPlayerController)
AddLine ("    constexpr std::ptrdiff_t dwLocalPlayerPawn = 0x{0:X};" -f $g_dwLocalPlayerPawn)
AddLine ("    constexpr std::ptrdiff_t dwViewAngles = 0x{0:X};" -f $g_dwViewAngles)
AddLine ("    constexpr std::ptrdiff_t dwViewMatrix = 0x{0:X};" -f $g_dwViewMatrix)
AddLine "}"
AddLine ""
AddLine "// Engine2.dll offsets"
AddLine "namespace engine2_dll {"
AddLine ("    constexpr std::ptrdiff_t dwBuildNumber = 0x{0:X};" -f $g_dwBuildNumber)
AddLine ("    constexpr std::ptrdiff_t dwWindowHeight = 0x{0:X};" -f $g_dwWindowHeight)
AddLine ("    constexpr std::ptrdiff_t dwWindowWidth = 0x{0:X};" -f $g_dwWindowWidth)
AddLine "}"
AddLine ""
AddLine "// InputSystem.dll offsets"
AddLine "namespace inputsystem_dll {"
AddLine ("    constexpr std::ptrdiff_t dwInputSystem = 0x{0:X};" -f $g_dwInputSystem)
AddLine "}"
AddLine ""
AddLine "} // namespace offsets"
AddLine "} // namespace cs2_dumper"
AddLine ""
AddLine "// Entity offsets - for reading player entity data (schema members, from client_dll.json)"
AddLine "namespace EntityOffsets {"
foreach ($s in $entitySpecs) { EmitConst $entity $s.Name }
AddLine "}"
AddLine ""
AddLine "// Weapon offsets (schema members)"
AddLine "namespace WeaponOffsets {"
foreach ($s in $weaponSpecs) { EmitConst $weapon $s.Name }
AddLine "}"
AddLine ""

# ---- append hand-written WeaponID enum + GetWeaponName (preserved verbatim from old file) ----
AddLine "// ---- below: hand-written business logic, not provided by dumper, preserved on sync ----"
AddLine ""

$oldContent = Get-Content -Raw -LiteralPath $OutFile -ErrorAction SilentlyContinue
$enumBlock = $null
if ($oldContent) {
    $marker = "enum class WeaponID"
    $idx = $oldContent.IndexOf($marker)
    if ($idx -ge 0) {
        # back up to the comment line right above the enum if present
        $lineStart = $oldContent.LastIndexOf("`n", $idx)
        if ($lineStart -ge 0) { $idx = $lineStart + 1 }
        $enumBlock = $oldContent.Substring($idx)
    }
}
if ($enumBlock) {
    [void]$sb.Append($enumBlock.TrimEnd())
    AddLine ""
} else {
    $warnings.Add("could not extract WeaponID enum from old offsets.hpp; generated file lacks the enum, restore manually")
}

$result = $sb.ToString()

# ---- output ----
Write-Host ""
Write-Host "[EZCS2] parse result:" -ForegroundColor Cyan
Write-Host ("  global: dwLocalPlayerPawn=0x{0:X}  dwEntityList=0x{1:X}" -f $g_dwLocalPlayerPawn, $g_dwEntityList)
Write-Host ("  schema fields: entity={0} weapon={1}" -f $entity.Count, $weapon.Count)

if ($warnings.Count -gt 0) {
    Write-Host ""
    Write-Host "[EZCS2] warnings ($($warnings.Count)):" -ForegroundColor Yellow
    foreach ($w in $warnings) { Write-Host "  ! $w" -ForegroundColor Yellow }
}

if ($DryRun) {
    Write-Host ""
    Write-Host "[EZCS2] DryRun - not writing file. Generated content preview:" -ForegroundColor Magenta
    Write-Host $result
    exit 0
}

# back up old file
if (Test-Path $OutFile) {
    $bak = "$OutFile.bak"
    Copy-Item -LiteralPath $OutFile -Destination $bak -Force
    Write-Host "[EZCS2] old file backed up to $bak"
}

Set-Content -LiteralPath $OutFile -Value $result -Encoding UTF8 -NoNewline
Write-Host "[EZCS2] written to $OutFile" -ForegroundColor Green

if ($warnings.Count -gt 0) {
    Write-Host "[EZCS2] done, but $($warnings.Count) warnings need manual review (see [STALE] above)." -ForegroundColor Yellow
    exit 2
} else {
    Write-Host "[EZCS2] all fields synced successfully." -ForegroundColor Green
    exit 0
}
