# MarketSim Stage 4 selective integration

This patch contains only the nine new Stage 4 source files plus a PowerShell merge script. It deliberately does **not** replace the existing integrated `App.tsx`, API client, API service, authentication pages/contexts, trading context, types, or other Stage 1–3 files.

## Apply

1. Extract this ZIP into the MarketSim repository root (`D:\VIT THINGS\OOPS\MARKET_SIM`). It overlays only the nine new Stage 4 files and adds `frontend\APPLY_STAGE4_INTEGRATION.ps1`.
2. Open PowerShell and run:

```powershell
cd "D:\VIT THINGS\OOPS\MARKET_SIM\frontend"
.\APPLY_STAGE4_INTEGRATION.ps1
```

3. Verify the build and lint:

```powershell
npm run build
npm run lint
```

4. Start the app:

```powershell
npm run dev
```

The script backs up `App.tsx`, `navItems.ts`, and (if present) `mockData.ts` under `%TEMP%\MarketSim-Stage4-Backup-*`. It adds the two page imports and routes while preserving the current setup/authentication code. It removes the `comingSoon` marker only from Analytics and Scenario Lab. It adds `reservedCash: 0` only if the current mock portfolio summary is missing it.

## Important

Do not extract Claude's original full 71-file ZIP over the integrated project. It contains pre-integration versions of files that Antigravity has already modified. This selective patch avoids overwriting those files.

Stage 4 Analytics/Scenario Lab calculations are described in the source as simulated/client-side analytics. Portfolio history and some risk metrics may remain synthetic unless corresponding backend endpoints/data are wired. Scenario Lab is designed to be read-only and must not place orders or mutate the actual portfolio.
