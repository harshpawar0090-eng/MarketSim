# MarketSim Stage 5 Integration Patch

This is a selective integration patch for the existing backend-connected MarketSim frontend. It does not contain or replace the entire frontend.

## Included
- Backtesting page, configuration/results/unavailable components and API adapter.
- Settings page, preference sections and local-only PreferencesContext.
- App routes and navigation updates.
- Stage 5 TypeScript types appended to the existing project types.
- Backtest API uses the existing authenticated `apiFetch` client.
- Settings labels Angel One SmartAPI as the selected future provider; it does not claim the provider is connected.

## Deliberately preserved
- Existing `services/api.ts` and `lib/apiClient.ts`.
- Existing AuthContext, TradingContext, WatchlistContext and SetupPage.
- Existing Stage 1–4 pages and components.
- Existing package.json, package-lock.json, Vite config, environment files and CSS.

## Backtesting status
The page calls `POST /api/v1/backtest` through the existing authenticated API client. If the C++ endpoint is not implemented, it shows an explicit unavailable state; no client-side backtest results are generated.

## Apply
Extract this ZIP into the repository root, run `APPLY_STAGE5_INTEGRATION.ps1` from the repository root, then run the frontend build and lint commands. The script backs up replaced files into a timestamped `.stage5-backup-*` folder.
