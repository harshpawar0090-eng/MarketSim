# Frontend lint corrections

This package includes a follow-up correction for the lint output found on Windows.

- `CandlestickChart.tsx`: replaced untyped `any` casts with Lightweight Charts' `UTCTimestamp` type (the input timestamps are Unix seconds, matching `OhlcBar.time`).
- `SectorPerformance.tsx`: replaced an `any` tooltip parameter with an `unknown`-safe formatter that validates the ECharts callback payload before reading fields.
- `OrderTicket.tsx`: corrected the quote effect dependency warning while preserving user-entered limit prices during ordinary quote ticks; the default price refreshes only when the selected symbol changes.
- `eslint.config.js`: explicitly allow the six intentional named helper/hook exports that are colocated with their corresponding UI component/provider. The React Fast Refresh rule remains enabled for the rest of the project.

Run `npm run lint` and `npm run build` on the Windows development machine after extracting this package. This environment did not have the project's dependencies installed and its dependency installation attempt timed out, so a complete local ESLint/Vite run is not claimed here.
