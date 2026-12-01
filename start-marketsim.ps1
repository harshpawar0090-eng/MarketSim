# start-marketsim.ps1
# Loads credentials from local .env file into the process environment
# and starts the MarketSim C++ backend server.
#
# NOTE: Credentials are NEVER echoed, logged, or printed to the console.

$ErrorActionPreference = "Stop"

$projectRoot = $PSScriptRoot
$envFile = Join-Path $projectRoot ".env"

if (Test-Path $envFile) {
    Write-Host "[MarketSim] Loading environment configuration from .env..." -ForegroundColor Cyan
    Get-Content $envFile | ForEach-Object {
        $line = $_.Trim()
        if ($line -and -not $line.StartsWith('#') -and ($line -match '^([A-Za-z0-9_]+)=(.*)$')) {
            $key = $Matches[1]
            $val = $Matches[2].Trim()
            # Strip enclosing quotes if present
            if (($val.StartsWith('"') -and $val.EndsWith('"')) -or ($val.StartsWith("'") -and $val.EndsWith("'"))) {
                $val = $val.Substring(1, $val.Length - 2)
            }
            [System.Environment]::SetEnvironmentVariable($key, $val, 'Process')
        }
    }
    Write-Host "[MarketSim] Credentials loaded into process environment (values kept secret)." -ForegroundColor Green
} else {
    Write-Host "[MarketSim] Notice: .env file not found. Running in SYNTHETIC market data mode." -ForegroundColor Yellow
}

$backendExe = Join-Path $projectRoot "build\backend\marketsim_backend.exe"

if (-not (Test-Path $backendExe)) {
    Write-Error "[MarketSim] Backend binary not found at: $backendExe`nPlease build the project first: cmake --build build --target marketsim_backend"
    exit 1
}

Write-Host "[MarketSim] Starting MarketSim Backend..." -ForegroundColor Green
& $backendExe
