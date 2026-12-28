param([switch]$PackageOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$publish = Join-Path $root 'dist/native'
$zip = Join-Path $root 'dist/CatCursor-Windows-x64.zip'
if (!$PackageOnly) {
    & "$PSScriptRoot/native/build.cmd"
    if ($LASTEXITCODE -ne 0) { throw 'Native build failed' }
}
$check = Start-Process "$publish/CatCursor.exe" -ArgumentList '--check-packs' -WorkingDirectory $publish -PassThru -Wait
if ($check.ExitCode -ne 0) { throw "Pack verification failed. See $publish/pack-check.txt" }

# PNG frames are already compressed. Stream them to the ZIP, excluding
# partial files and the compiler's intermediates.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$part = "$zip.$PID.part"
try {
    $archive = [IO.Compression.ZipFile]::Open($part, 'Create')
    try {
        foreach ($file in @("$publish/CatCursor.exe", "$root/LICENSE", "$PSScriptRoot/native/README.md")) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file, [IO.Path]::GetFileName($file))
        }
        foreach ($file in Get-ChildItem -File "$publish/pets/*" -Include *.ccp,*.cca) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, "pets/$($file.Name)", 'NoCompression')
        }
    } finally {
        $archive.Dispose()
    }
    Move-Item -LiteralPath $part -Destination $zip -Force
} finally {
    if (Test-Path -LiteralPath $part) { Remove-Item -LiteralPath $part }
}
Get-FileHash -LiteralPath $zip -Algorithm SHA256
