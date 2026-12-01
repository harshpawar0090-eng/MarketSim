// Stage 5 adapter for the C++ backtesting REST endpoint. It uses the existing
// authenticated API client and never runs a JavaScript backtesting engine or fabricates results.
import { apiFetch, getStoredToken } from "@/lib/apiClient";
import type { StrategyDefinition, BacktestConfig, BacktestResult } from "@/types";

export class BacktestUnavailableError extends Error {
  constructor(message = "The backtesting backend is not available yet.") {
    super(message);
    this.name = "BacktestUnavailableError";
  }
}

// These are form definitions only. Running a strategy always requires the C++ backend.
const STRATEGIES: StrategyDefinition[] = [
  {
    id: "SMA_CROSSOVER",
    name: "SMA Crossover",
    description: "Goes long when a fast simple moving average crosses above a slow one, and exits when it crosses back below.",
    parameters: [
      { key: "fastPeriod", label: "Fast SMA period", type: "number", defaultValue: 20, min: 2, max: 100, step: 1 },
      { key: "slowPeriod", label: "Slow SMA period", type: "number", defaultValue: 50, min: 5, max: 250, step: 1 },
    ],
  },
  {
    id: "RSI_MEAN_REVERSION",
    name: "RSI Mean Reversion",
    description: "Buys when RSI falls below the oversold threshold and sells when it rises above the overbought threshold.",
    parameters: [
      { key: "rsiPeriod", label: "RSI period", type: "number", defaultValue: 14, min: 2, max: 50, step: 1 },
      { key: "oversold", label: "Oversold threshold", type: "number", defaultValue: 30, min: 1, max: 49, step: 1 },
      { key: "overbought", label: "Overbought threshold", type: "number", defaultValue: 70, min: 51, max: 99, step: 1 },
    ],
  },
  {
    id: "BUY_AND_HOLD",
    name: "Buy & Hold",
    description: "Buys at the start of the period and holds through the end — the baseline every active strategy should be compared against.",
    parameters: [],
  },
];

export const BacktestApi = {
  async getStrategies(): Promise<StrategyDefinition[]> {
    return STRATEGIES;
  },

  async run(config: BacktestConfig): Promise<BacktestResult> {
    try {
      return await apiFetch<BacktestResult>(
        "/api/v1/backtest",
        { method: "POST", body: JSON.stringify(config) },
        getStoredToken()
      );
    } catch (error) {
      const detail = error instanceof Error ? error.message : "Unknown backend error.";
      throw new BacktestUnavailableError(
        `The C++ backtesting endpoint is unavailable: ${detail}. No simulated result has been generated.`
      );
    }
  },
};
