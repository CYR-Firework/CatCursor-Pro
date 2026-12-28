param(
    [string]$OutputDir = '..\..\dist\native',
    [switch]$Resume,
    [switch]$Ambient,
    [int]$Part = 0,
    [int]$Parts = 1
)
$ErrorActionPreference = 'Stop'
if ($Part -lt 0 -or $Part -ge $Parts) { throw 'Invalid bake partition' }
Push-Location $PSScriptRoot
try {
    $count = [int](& node bake.cjs $OutputDir --count)
    if ($LASTEXITCODE -ne 0 -or !$count) { throw 'Unable to read pet catalog' }
    $options = @()
    if ($Resume) { $options += '--resume' }
    if ($Ambient) { $options += '--ambient' }
    # Let Windows reclaim all native Canvas allocations between combinations.
    for ($i = $Part; $i -lt $count; $i += $Parts) {
        & node --expose-gc --max-old-space-size=96 bake.cjs $OutputDir $i $count @options
        if ($LASTEXITCODE -ne 0) {
            throw "Combination $i failed. Run bake.ps1 -Resume to continue."
        }
    }
} finally {
    Pop-Location
}
