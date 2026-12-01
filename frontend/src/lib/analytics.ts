// Portfolio analytics helpers for the Analytics page.
//
// Everything here is a deterministic calculation over mock/simulated data (current holdings,
// synthetic portfolio-value history). None of it is a forecast, recommendation or prediction —
// it describes what the simulated numbers already show, the same way PortfolioIntelligence
// does read-only analytics over the real backend's Portfolio/Risk state. Labels in the UI
// must make this explicit ("Simulated", "based on mock data").

import type { Holding, PortfolioHistoryPoint, RiskWarning } from "@/types";

export interface DailyReturn {
  date: string;
  returnPercent: number;
}

export function computeDailyReturns(history: PortfolioHistoryPoint[]): DailyReturn[] {
  const returns: DailyReturn[] = [];
  for (let i = 1; i < history.length; i++) {
    const prev = history[i - 1].value;
    const curr = history[i].value;
    if (prev <= 0) continue;
    returns.push({ date: history[i].date, returnPercent: ((curr - prev) / prev) * 100 });
  }
  return returns;
}

export function mean(values: number[]): number {
  if (values.length === 0) return 0;
  return values.reduce((a, b) => a + b, 0) / values.length;
}

export function stdDev(values: number[]): number {
  if (values.length < 2) return 0;
  const m = mean(values);
  const variance = values.reduce((sum, v) => sum + (v - m) ** 2, 0) / (values.length - 1);
  return Math.sqrt(variance);
}

export interface PerformanceAnalytics {
  cumulativeReturnPercent: number;
  bestDayPercent: number;
  worstDayPercent: number;
  avgDailyReturnPercent: number;
  volatilityPercent: number; // daily standard deviation
  annualizedVolatilityPercent: number;
  maxDrawdownPercent: number;
  sharpeLike: number; // mean / stdev of daily returns — a simplified, mock risk-adjusted ratio
  positiveDays: number;
  negativeDays: number;
}

export function computePerformanceAnalytics(history: PortfolioHistoryPoint[]): PerformanceAnalytics {
  const returns = computeDailyReturns(history).map((r) => r.returnPercent);
  const first = history[0]?.value ?? 0;
  const last = history[history.length - 1]?.value ?? 0;
  const cumulativeReturnPercent = first > 0 ? ((last - first) / first) * 100 : 0;

  let peak = history[0]?.value ?? 0;
  let maxDrawdownPercent = 0;
  for (const point of history) {
    if (point.value > peak) peak = point.value;
    const drawdown = peak > 0 ? ((point.value - peak) / peak) * 100 : 0;
    if (drawdown < maxDrawdownPercent) maxDrawdownPercent = drawdown;
  }

  const volatilityPercent = stdDev(returns);
  const avgDailyReturnPercent = mean(returns);

  return {
    cumulativeReturnPercent,
    bestDayPercent: returns.length ? Math.max(...returns) : 0,
    worstDayPercent: returns.length ? Math.min(...returns) : 0,
    avgDailyReturnPercent,
    volatilityPercent,
    annualizedVolatilityPercent: volatilityPercent * Math.sqrt(252),
    maxDrawdownPercent,
    sharpeLike: volatilityPercent > 0 ? avgDailyReturnPercent / volatilityPercent : 0,
    positiveDays: returns.filter((r) => r > 0).length,
    negativeDays: returns.filter((r) => r < 0).length,
  };
}

export interface PositionContribution {
  symbol: string;
  pnl: number;
  weightPercent: number;
  contributionPercent: number; // this position's P&L as a % of total invested amount
}

export function computePositionContributions(holdings: Holding[]): PositionContribution[] {
  const totalInvested = holdings.reduce((sum, h) => sum + h.investedValue, 0) || 1;
  const totalCurrentValue = holdings.reduce((sum, h) => sum + h.currentValue, 0) || 1;
  return holdings
    .map((h) => ({
      symbol: h.symbol,
      pnl: h.pnl,
      weightPercent: +((h.currentValue / totalCurrentValue) * 100).toFixed(2),
      contributionPercent: +((h.pnl / totalInvested) * 100).toFixed(2),
    }))
    .sort((a, b) => b.pnl - a.pnl);
}

export interface ConcentrationWarning {
  sector: string;
  percent: number;
}

export function computeConcentration(holdings: Holding[], thresholdPercent = 25): ConcentrationWarning[] {
  const totals = new Map<string, number>();
  holdings.forEach((h) => totals.set(h.sector, (totals.get(h.sector) ?? 0) + h.currentValue));
  const sum = [...totals.values()].reduce((a, b) => a + b, 0) || 1;
  return [...totals.entries()]
    .map(([sector, value]) => ({ sector, percent: +((value / sum) * 100).toFixed(1) }))
    .filter((c) => c.percent >= thresholdPercent)
    .sort((a, b) => b.percent - a.percent);
}

export function mergeRiskWarnings(base: RiskWarning[], concentration: ConcentrationWarning[]): RiskWarning[] {
  const existingMessages = new Set(base.map((w) => w.message));
  const derived: RiskWarning[] = concentration
    .map((c, i) => ({
      id: `derived-concentration-${i}`,
      severity: (c.percent >= 40 ? "HIGH" : c.percent >= 30 ? "MEDIUM" : "LOW") as RiskWarning["severity"],
      message: `${c.sector} accounts for ${c.percent}% of current portfolio value — concentration risk.`,
    }))
    .filter((d) => !existingMessages.has(d.message));
  return [...base, ...derived];
}
