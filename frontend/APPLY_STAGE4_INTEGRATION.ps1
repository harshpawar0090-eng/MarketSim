$ErrorActionPreference = "Stop"

# Run this script from the extracted patch at <repo>\frontend\APPLY_STAGE4_INTEGRATION.ps1.
$frontend = $PSScriptRoot
$repo = Split-Path -Parent $frontend
$appPath = Join-Path $frontend "src\App.tsx"
$navPath = Join-Path $frontend "src\components\layout\navItems.ts"
$mockPath = Join-Path $frontend "src\data\mockData.ts"

foreach ($path in @($appPath, $navPath)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "Required current-project file not found: $path. Do not overlay the full Stage 4 ZIP; inspect your frontend layout first."
    }
}

$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$backupDir = Join-Path $env:TEMP "MarketSim-Stage4-Backup-$stamp"
New-Item -ItemType Directory -Path $backupDir -Force | Out-Null
Copy-Item -LiteralPath $appPath -Destination (Join-Path $backupDir "App.tsx")
Copy-Item -LiteralPath $navPath -Destination (Join-Path $backupDir "navItems.ts")
if (Test-Path -LiteralPath $mockPath) {
    Copy-Item -LiteralPath $mockPath -Destination (Join-Path $backupDir "mockData.ts")
}

# Add imports without replacing any existing authentication/setup imports.
$app = Get-Content -LiteralPath $appPath -Raw
$marker = "export default function App"
if (-not $app.Contains($marker)) {
    throw "Could not find the App component declaration in App.tsx. No route changes were applied."
}
$imports = @()
if ($app -notmatch 'from ["'']@/pages/AnalyticsPage["'']') {
    $imports += 'import { AnalyticsPage } from "@/pages/AnalyticsPage";'
}
if ($app -notmatch 'from ["'']@/pages/ScenarioLabPage["'']') {
    $imports += 'import { ScenarioLabPage } from "@/pages/ScenarioLabPage";'
}
if ($imports.Count -gt 0) {
    $app = $app.Replace($marker, (($imports -join "`r`n") + "`r`n`r`n" + $marker))
}

function Set-Stage4Route([string]$source, [string]$routePath, [string]$pageName) {
    $lines = [System.Collections.Generic.List[string]]::new()
    foreach ($line in ($source -split "`r?`n")) { [void]$lines.Add($line) }
    $matchIndex = -1
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match [regex]::Escape("path=`"$routePath`"")) {
            $matchIndex = $i
            break
        }
    }
    $route = "<Route path=`"$routePath`" element={<$pageName />} />"
    if ($matchIndex -ge 0) {
        $existing = $lines[$matchIndex]
        if ($existing -notmatch '<Route') {
            throw "Route $routePath appears to be multi-line or has an unexpected format. No automatic replacement was made. Inspect App.tsx manually."
        }
        if ($existing -notmatch [regex]::Escape("<$pageName />")) {
            $indent = ([regex]::Match($existing, '^\s*')).Value
            $lines[$matchIndex] = $indent + $route
        }
    }
    else {
        $insertIndex = -1
        for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -match 'path="/backtesting"') { $insertIndex = $i; break }
        }
        if ($insertIndex -lt 0) {
            for ($i = 0; $i -lt $lines.Count; $i++) {
                if ($lines[$i] -match 'path="/orders"') { $insertIndex = $i + 1; break }
            }
        }
        if ($insertIndex -lt 0) {
            throw "Could not find a safe insertion point for $routePath in App.tsx. Inspect routes manually."
        }
        $indent = "          "
        if ($insertIndex -gt 0) { $indent = ([regex]::Match($lines[$insertIndex - 1], '^\s*')).Value }
        $lines.Insert($insertIndex, $indent + $route)
    }
    return ($lines -join "`r`n")
}

$app = Set-Stage4Route $app "/analytics" "AnalyticsPage"
$app = Set-Stage4Route $app "/scenario-lab" "ScenarioLabPage"
Set-Content -LiteralPath $appPath -Value $app -Encoding UTF8

# Remove only the "coming soon" marker from these two nav entries; preserve all other nav changes.
$nav = Get-Content -LiteralPath $navPath -Raw
foreach ($label in @("Analytics", "Scenario Lab")) {
    $found = $false
    $navLines = [System.Collections.Generic.List[string]]::new()
    foreach ($line in ($nav -split "`r?`n")) {
        if ($line -match ('label:\s*["'']' + [regex]::Escape($label) + '["'']') -and $line -match 'path:') {
            $found = $true
            $line = $line -replace ',\s*comingSoon:\s*true', ''
            $line = $line -replace 'comingSoon:\s*true,\s*', ''
        }
        [void]$navLines.Add($line)
    }
    if (-not $found) { throw "Could not find the $label navigation item in navItems.ts. Review this file manually." }
    $nav = $navLines -join "`r`n"
}
Set-Content -LiteralPath $navPath -Value $nav -Encoding UTF8

# Stage 4's source ZIP fixed a missing required reservedCash field in the mock summary.
# Apply only that property, never replace the integrated project's mockData.ts.
if (Test-Path -LiteralPath $mockPath) {
    $mock = Get-Content -LiteralPath $mockPath -Raw
    $summaryStart = $mock.IndexOf('export const PORTFOLIO_SUMMARY')
    if ($summaryStart -ge 0) {
        $summaryEnd = $mock.IndexOf('};', $summaryStart)
        if ($summaryEnd -ge 0) {
            $summaryBlock = $mock.Substring($summaryStart, $summaryEnd - $summaryStart)
            if ($summaryBlock -notmatch '\breservedCash\s*:') {
                $blockLines = [System.Collections.Generic.List[string]]::new()
                foreach ($line in ($summaryBlock -split "`r?`n")) { [void]$blockLines.Add($line) }
                $marginIndex = -1
                for ($i = 0; $i -lt $blockLines.Count; $i++) {
                    if ($blockLines[$i] -match '^(\s*)marginAvailable\s*:') { $marginIndex = $i; $indent = $Matches[1]; break }
                }
                if ($marginIndex -ge 0) {
                    $blockLines.Insert($marginIndex + 1, $indent + 'reservedCash: 0,')
                    $newBlock = $blockLines -join "`r`n"
                    $mock = $mock.Substring(0, $summaryStart) + $newBlock + $mock.Substring($summaryEnd)
                    Set-Content -LiteralPath $mockPath -Value $mock -Encoding UTF8
                    Write-Host "Added the missing reservedCash: 0 field to PORTFOLIO_SUMMARY."
                }
                else {
                    Write-Warning "Could not locate marginAvailable in PORTFOLIO_SUMMARY. Check the TypeScript build output."
                }
            }
        }
    }
}

Write-Host "Stage 4 source files are in place and App.tsx/navItems.ts were merged."
Write-Host "Backups saved to: $backupDir"
Write-Host "Next run from the frontend directory: npm run build; npm run lint"
