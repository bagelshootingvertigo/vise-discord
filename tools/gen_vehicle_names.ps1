# Regenerates src/vehicle_names.hpp from VISE's vise-menu vehicle catalog.
# Usage: powershell -File tools/gen_vehicle_names.ps1 <path\to\VISE\plugins\vise-menu\src\vehicle_catalog.hpp>
param([Parameter(Mandatory = $true)][string]$Catalog)

$src = Get-Content -Raw -Encoding UTF8 $Catalog
$rx = [regex]'\{"([^"]+)",\s*"([^"]+)",\s*"veh_cat_[^"]+",\s*(0x[0-9A-Fa-f]+)ULL'
$seen = @{}
$lines = New-Object System.Collections.Generic.List[string]
foreach ($m in $rx.Matches($src)) {
    $hash = $m.Groups[3].Value
    if ($seen.ContainsKey($hash)) { continue }
    $seen[$hash] = $true
    $name = $m.Groups[2].Value.Replace('"', '\"')
    $lines.Add("    {$($hash)ULL, `"$name`"},")
}

$out = @"
// Generated from VISE plugins/vise-menu/src/vehicle_catalog.hpp (MIT, letilav0/VISE).
// Model hash (GET_ENTITY_MODEL) -> display name. Regenerate with tools/gen_vehicle_names.ps1.
#pragma once

#include <cstdint>

namespace vise_discord {

struct VehicleName {
    std::uint64_t model;
    const char* name;
};

inline constexpr VehicleName kVehicleNames[] = {
$($lines -join "`n")
};

} // namespace vise_discord

"@
$target = Join-Path $PSScriptRoot '..\src\vehicle_names.hpp'
[IO.File]::WriteAllText($target, $out.Replace("`r`n", "`n"), (New-Object Text.UTF8Encoding $false))
Write-Output "$($lines.Count) vehicles -> $target"
