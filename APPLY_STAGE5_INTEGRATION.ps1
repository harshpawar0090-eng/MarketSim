$ErrorActionPreference = "Stop"

$repoRoot = (Get-Location).Path
$frontendRoot = Join-Path $repoRoot "frontend"
$payloadZip = Join-Path $PSScriptRoot "STAGE5_PATCH_PAYLOAD.zip"

if (-not (Test-Path (Join-Path $frontendRoot "package.json"))) {
    throw "Run this script from the MarketSim repository root (the folder containing frontend/package.json)."
}
if (-not (Test-Path $payloadZip)) {
    throw "STAGE5_PATCH_PAYLOAD.zip was not found next to this script. Extract the complete integration ZIP first."
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("marketsim-stage5-" + [guid]::NewGuid().ToString("N"))
$backupRoot = Join-Path $repoRoot (".stage5-backup-" + (Get-Date -Format "yyyyMMdd-HHmmss"))

try {
    Expand-Archive -LiteralPath $payloadZip -DestinationPath $tempRoot -Force
    $patchRoot = Join-Path $tempRoot "frontend"
    if (-not (Test-Path $patchRoot)) { throw "The patch payload does not contain a frontend folder." }

    $files = Get-ChildItem -Path $patchRoot -File -Recurse
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($patchRoot.Length).TrimStart([char[]]@([System.IO.Path]::DirectorySeparatorChar, [System.IO.Path]::AltDirectorySeparatorChar))
        $destination = Join-Path $frontendRoot $relative
        New-Item -ItemType Directory -Force -Path (Split-Path $destination -Parent) | Out-Null

        if (Test-Path $destination) {
            $backupPath = Join-Path $backupRoot $relative
            New-Item -ItemType Directory -Force -Path (Split-Path $backupPath -Parent) | Out-Null
            Copy-Item -LiteralPath $destination -Destination $backupPath -Force
        }

        Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
        Write-Host "Integrated: frontend/$relative" -ForegroundColor Green
    }

    if (Test-Path $backupRoot) {
        Write-Host "Backups of replaced files: $backupRoot" -ForegroundColor Yellow
    }
    Write-Host "Stage 5 integration complete. Files are now in the existing frontend folder." -ForegroundColor Green
}
finally {
    if (Test-Path $tempRoot) { Remove-Item -LiteralPath $tempRoot -Recurse -Force }
}
