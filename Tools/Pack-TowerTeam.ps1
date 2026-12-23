param([ValidatePattern('^[A-Za-z0-9][A-Za-z0-9_-]{0,39}$')][string]$Label)
$ErrorActionPreference='Stop'
$base = Join-Path (Split-Path -Parent $PSScriptRoot) 'Builds\Tower-0.11-Team'
if ($Label) { $base = Join-Path $base $Label }
$root = "$base\Windows"
$suffix = if ($Label) { "-$Label" } else { '' }
$zip = "$base\Tower-v0.11-Team-API$suffix-Win64.zip"
$files = @(Get-ChildItem -LiteralPath $root -File -Recurse -Force)
if ($files | Where-Object { $_.Name -match 'OpenAI_API_Key|^\.env|\.(log|ps1|cmd|pdb)$' -or $_.FullName.Contains('\Saved\') }) {throw 'Unexpected files in package'}
foreach ($file in ($files | Where-Object { $_.Extension -in '.json','.txt','.ini','.md' })) {
    if (Select-String -LiteralPath $file.FullName -Pattern 'sk-[a-zA-Z0-9_-]{30,}' -Quiet) {throw 'Key-like text in package'}
}
$cfg = Get-Content -Raw -LiteralPath "$root\ProjectSande\TowerTeam.json" | ConvertFrom-Json
if ($cfg.endpoint -cnotmatch '^https://[a-z0-9.-]+/v1/tower/phone$' -or $cfg.access -cnotmatch '^(?!sk-)[a-zA-Z0-9_-]{32,96}$') { throw 'Relay not connected.' }
if (Test-Path -LiteralPath $zip) { $zip = $zip.Replace('.zip', ('-' + (Get-Date -Format 'yyyyMMddHHmmss') + '.zip')) }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($root,$zip,[IO.Compression.CompressionLevel]::Fastest,$false)
$archive = [IO.Compression.ZipFile]::OpenRead($zip)
try {
    if ($archive.Entries.Count -ne $files.Count) { throw 'Unexpected entry count' }
    foreach ($file in $files) {
        $rel = $file.FullName.Substring($root.Length+1).Replace('\','/')
        $entry = $archive.GetEntry($rel)
        if (!$entry -or $entry.Length -ne $file.Length) { throw 'Archive check failed' }
        $stream = $entry.Open()
        try { $stream.CopyTo([IO.Stream]::Null) } finally { $stream.Dispose() }
    }
    Write-Output "ZIP checked $($files.Count) files"
} finally { $archive.Dispose() }
Write-Output $zip
Write-Output "Archive size $((Get-Item $zip).Length) bytes"
(Get-FileHash $zip -Algorithm SHA256).Hash
