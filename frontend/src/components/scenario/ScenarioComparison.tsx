import ReactECharts from "echarts-for-react";
import { Info, ArrowRight, AlertCircle } from "lucide-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type {
  BackendWhatIfResult,
  BackendStressResult,
  BackendRebalanceResult,
  BackendMonteCarloResult,
} from "@/services/api";

export type ActiveScenarioResult =
  | { type: "WHAT_IF"; data: BackendWhatIfResult }
  | { type: "STRESS"; data: BackendStressResult }
  | { type: "REBALANCE"; data: BackendRebalanceResult }
  | { type: "MONTE_CARLO"; data: BackendMonteCarloResult };

interface ScenarioComparisonProps {
  result: ActiveScenarioResult;
}

function StatRow({ label, before, after, delta, isPercent }: { label: string; before: string; after: string; delta?: string; isPercent?: boolean }) {
  const bNum = parseFloat(before) || 0;
  const aNum = parseFloat(after) || 0;
  const dNum = delta !== undefined ? parseFloat(delta) : aNum - bNum;
  return (
    <div className="flex items-center justify-between py-2.5">
      <span className="text-sm text-ink-muted">{label}</span>
      <div className="flex items-center gap-2 text-sm">
        <span className="tabular-nums text-ink-faint">{isPercent ? `${bNum.toFixed(2)}%` : `₹${before}`}</span>
        <ArrowRight className="h-3.5 w-3.5 text-ink-faint" />
        <span className="font-semibold tabular-nums text-ink">{isPercent ? `${aNum.toFixed(2)}%` : `₹${after}`}</span>
        <span
          className={`ml-1 rounded-full px-2 py-0.5 text-xs font-semibold tabular-nums ${
            dNum >= 0 ? "bg-positive-bg text-positive" : "bg-negative-bg text-negative"
          }`}
        >
          {dNum >= 0 ? "+" : ""}{isPercent ? `${dNum.toFixed(2)}%` : `₹${dNum.toFixed(2)}`}
        </span>
      </div>
    </div>
  );
}

export function ScenarioComparison({ result }: ScenarioComparisonProps) {
  // 1. WHAT-IF RESULT
  if (result.type === "WHAT_IF") {
    const r = result.data;
    if (!r.feasible) {
      return (
        <div className="rounded-lg border border-negative/30 bg-negative/5 p-4 text-sm text-negative flex items-start gap-2.5">
          <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
          <div>
            <p className="font-semibold">Scenario Infeasible</p>
            <p className="text-xs mt-1">{r.error_reason || "The hypothetical trades exceed available cash or holdings."}</p>
          </div>
        </div>
      );
    }

    return (
      <div className="space-y-5">
        <div className="flex items-start gap-2.5 rounded-md border border-secondary/30 bg-secondary/5 px-4 py-3 text-sm text-ink">
          <Info className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
          <p>
            Hypothetical What-If impact calculated by C++ engine. Real cash and holdings remain 100% isolated and unchanged.
          </p>
        </div>

        <Card>
          <CardHeader>
            <CardTitle>Before vs. After (What-If Simulation)</CardTitle>
          </CardHeader>
          <CardContent className="divide-y divide-border">
            <StatRow label="Cash Balance" before={r.before_cash_inr} after={r.after_cash_inr} delta={r.cash_delta_inr} />
            <StatRow label="Equity Value" before={r.before_equity_inr} after={r.after_equity_inr} delta={r.equity_delta_inr} />
            <StatRow label="Total Portfolio Value" before={r.before_total_inr} after={r.after_total_inr} delta={r.total_delta_inr} />
          </CardContent>
        </Card>

        <Card>
          <CardHeader>
            <CardTitle>Affected Position Impact</CardTitle>
          </CardHeader>
          <CardContent className="p-0">
            <table className="fin-table">
              <thead>
                <tr>
                  <th>Symbol</th>
                  <th className="text-right">Before Qty</th>
                  <th className="text-right">After Qty</th>
                  <th className="text-right">Price</th>
                  <th className="text-right">After Value</th>
                  <th className="text-right">Value Delta</th>
                </tr>
              </thead>
              <tbody>
                {r.positions.map((p) => {
                  const d = parseFloat(p.delta_inr);
                  return (
                    <tr key={p.symbol}>
                      <td className="font-semibold text-ink">{p.symbol}</td>
                      <td className="text-right font-mono text-ink-muted">{p.before_qty}</td>
                      <td className="text-right font-mono font-bold text-ink">{p.after_qty}</td>
                      <td className="text-right font-mono">₹{p.after_price_inr}</td>
                      <td className="text-right font-mono font-semibold">₹{p.after_value_inr}</td>
                      <td className={`text-right font-mono font-semibold ${d >= 0 ? "text-positive" : "text-negative"}`}>
                        {d >= 0 ? "+" : ""}₹{p.delta_inr}
                      </td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </CardContent>
        </Card>
      </div>
    );
  }

  // 2. STRESS TEST RESULT
  if (result.type === "STRESS") {
    const s = result.data;
    return (
      <div className="space-y-5">
        <div className="flex items-start gap-2.5 rounded-md border border-accent/40 bg-accent/10 px-4 py-3 text-sm text-ink">
          <Info className="mt-0.5 h-4 w-4 shrink-0 text-accent-foreground" />
          <p>
            Stress test simulation applied shock scenarios across portfolio equity. Cash balance of ₹{s.cash_inr} is unaffected.
          </p>
        </div>

        <Card>
          <CardHeader>
            <CardTitle>Portfolio Stress Impact</CardTitle>
          </CardHeader>
          <CardContent className="divide-y divide-border">
            <StatRow
              label="Portfolio Value"
              before={s.before_portfolio_inr}
              after={s.after_portfolio_inr}
              delta={s.equity_delta_inr}
            />
            <div className="flex items-center justify-between py-2.5 text-sm">
              <span className="text-ink-muted">Equity Shock Delta (%)</span>
              <span className={`font-bold tabular-nums ${s.equity_delta_pct >= 0 ? "text-positive" : "text-negative"}`}>
                {s.equity_delta_pct >= 0 ? "+" : ""}{s.equity_delta_pct.toFixed(2)}%
              </span>
            </div>
          </CardContent>
        </Card>

        <Card>
          <CardHeader>
            <CardTitle>Position-Level Stress Breakdown</CardTitle>
          </CardHeader>
          <CardContent className="p-0">
            <table className="fin-table">
              <thead>
                <tr>
                  <th>Symbol</th>
                  <th className="text-right">Qty</th>
                  <th className="text-right">Shock (%)</th>
                  <th className="text-right">Before Price</th>
                  <th className="text-right">Shocked Price</th>
                  <th className="text-right">Value Loss/Gain</th>
                </tr>
              </thead>
              <tbody>
                {s.positions.map((p) => {
                  const d = parseFloat(p.value_delta_inr);
                  return (
                    <tr key={p.symbol}>
                      <td className="font-semibold text-ink">{p.symbol}</td>
                      <td className="text-right font-mono">{p.qty}</td>
                      <td className={`text-right font-mono font-bold ${p.price_shock_pct >= 0 ? "text-positive" : "text-negative"}`}>
                        {p.price_shock_pct >= 0 ? "+" : ""}{p.price_shock_pct.toFixed(1)}%
                      </td>
                      <td className="text-right font-mono text-ink-muted">₹{p.before_price_inr}</td>
                      <td className="text-right font-mono font-bold text-ink">₹{p.after_price_inr}</td>
                      <td className={`text-right font-mono font-semibold ${d >= 0 ? "text-positive" : "text-negative"}`}>
                        {d >= 0 ? "+" : ""}₹{p.value_delta_inr}
                      </td>
                    </tr>
                  );
                })}
              </tbody>
            </table>
          </CardContent>
        </Card>
      </div>
    );
  }

  // 3. REBALANCE RESULT
  if (result.type === "REBALANCE") {
    const reb = result.data;
    if (!reb.feasible) {
      return (
        <div className="rounded-lg border border-negative/30 bg-negative/5 p-4 text-sm text-negative flex items-start gap-2.5">
          <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
          <div>
            <p className="font-semibold">Rebalancing Error</p>
            <p className="text-xs mt-1">{reb.error_reason}</p>
          </div>
        </div>
      );
    }

    return (
      <div className="space-y-5">
        <div className="flex items-start gap-2.5 rounded-md border border-secondary/30 bg-secondary/5 px-4 py-3 text-sm text-ink">
          <Info className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
          <p>
            Target-weight rebalancing simulation calculated {reb.trades.length} suggested rebalance order(s) against total portfolio value of ₹{reb.total_portfolio_value_inr}.
          </p>
        </div>

        <div className="grid grid-cols-2 gap-4">
          <Card className="p-4">
            <span className="text-xs text-ink-muted">Total Portfolio Value</span>
            <p className="mt-1 text-xl font-bold font-mono text-ink">₹{reb.total_portfolio_value_inr}</p>
          </Card>
          <Card className="p-4">
            <span className="text-xs text-ink-muted">Estimated Brokerage & Taxes</span>
            <p className="mt-1 text-xl font-bold font-mono text-negative">₹{reb.estimated_tx_cost_inr}</p>
          </Card>
        </div>

        <Card>
          <CardHeader>
            <CardTitle>Suggested Rebalance Orders</CardTitle>
          </CardHeader>
          <CardContent className="p-0">
            <table className="fin-table">
              <thead>
                <tr>
                  <th>Symbol</th>
                  <th>Action</th>
                  <th className="text-right">Shares</th>
                  <th className="text-right">LTP</th>
                  <th className="text-right">Trade Value</th>
                  <th className="text-right">Current Weight</th>
                  <th className="text-right">Target Weight</th>
                </tr>
              </thead>
              <tbody>
                {reb.trades.map((t) => (
                  <tr key={t.symbol}>
                    <td className="font-semibold text-ink">{t.symbol}</td>
                    <td>
                      <Badge variant={t.action === "BUY" ? "positive" : "negative"}>
                        {t.action}
                      </Badge>
                    </td>
                    <td className="text-right font-mono font-bold">{t.qty}</td>
                    <td className="text-right font-mono">₹{t.price_inr}</td>
                    <td className="text-right font-mono font-semibold">₹{t.value_inr}</td>
                    <td className="text-right font-mono text-ink-muted">{t.current_weight_pct.toFixed(1)}%</td>
                    <td className="text-right font-mono font-bold text-ink">{t.target_weight_pct.toFixed(1)}%</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </CardContent>
        </Card>
      </div>
    );
  }

  // 4. MONTE CARLO RESULT
  if (result.type === "MONTE_CARLO") {
    const mc = result.data;
    if (!mc.available || !mc.paths) {
      return (
        <div className="rounded-lg border border-negative/30 bg-negative/5 p-4 text-sm text-negative flex items-start gap-2.5">
          <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
          <div>
            <p className="font-semibold">Monte Carlo Simulation Unavailable</p>
            <p className="text-xs mt-1">{mc.unavailable_reason || "Could not generate simulation paths."}</p>
          </div>
        </div>
      );
    }

    const daysAxis = Array.from({ length: mc.days }, (_, i) => `Day ${i + 1}`);
    const option = {
      grid: { left: 60, right: 30, top: 30, bottom: 30 },
      tooltip: {
        trigger: "axis",
        backgroundColor: "#FFFFFF",
        borderColor: "#E4E6F0",
        textStyle: { color: "#1B1A33", fontSize: 12 },
        valueFormatter: (v: number) => `₹${Number(v).toFixed(2)}`,
      },
      legend: {
        data: ["p95 (Optimistic)", "p75", "p50 (Median)", "p25", "p5 (Bear Case)"],
        top: 0,
        textStyle: { color: "#6B7280", fontSize: 11 },
      },
      xAxis: {
        type: "category",
        data: daysAxis,
        axisLabel: { color: "#9494A8", fontSize: 10 },
        splitLine: { show: false },
      },
      yAxis: {
        type: "value",
        axisLabel: { color: "#9494A8", fontSize: 10, formatter: (v: number) => `₹${(v / 1000).toFixed(0)}k` },
        splitLine: { lineStyle: { color: "#EFEFF6" } },
      },
      series: [
        { name: "p95 (Optimistic)", type: "line", data: mc.paths.p95, lineStyle: { color: "#10B981", width: 2 }, showSymbol: false },
        { name: "p75", type: "line", data: mc.paths.p75, lineStyle: { color: "#34D399", width: 1.5, type: "dashed" }, showSymbol: false },
        { name: "p50 (Median)", type: "line", data: mc.paths.p50, lineStyle: { color: "#4F46E5", width: 2.5 }, showSymbol: false },
        { name: "p25", type: "line", data: mc.paths.p25, lineStyle: { color: "#F87171", width: 1.5, type: "dashed" }, showSymbol: false },
        { name: "p5 (Bear Case)", type: "line", data: mc.paths.p5, lineStyle: { color: "#EF4444", width: 2 }, showSymbol: false },
      ],
    };

    return (
      <div className="space-y-5">
        <div className="flex items-start gap-2.5 rounded-md border border-secondary/30 bg-secondary/5 px-4 py-3 text-sm text-ink">
          <Info className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
          <p>
            Geometric Brownian Motion (GBM) simulation completed {mc.simulations} iterations across {mc.days} trading days.
          </p>
        </div>

        <div className="grid grid-cols-2 sm:grid-cols-4 gap-3">
          <Card className="p-3.5">
            <span className="text-xs text-ink-muted">Expected Mean (Final)</span>
            <p className="mt-1 font-mono font-bold text-lg text-ink">₹{mc.final_day?.mean_inr || "0.00"}</p>
          </Card>
          <Card className="p-3.5">
            <span className="text-xs text-ink-muted">Final Std Dev</span>
            <p className="mt-1 font-mono font-bold text-lg text-ink">₹{mc.final_day?.std_dev_inr || "0.00"}</p>
          </Card>
          <Card className="p-3.5">
            <span className="text-xs text-ink-muted">95% Horizon VaR</span>
            <p className="mt-1 font-mono font-bold text-lg text-negative">₹{mc.final_day?.var_95_inr || "0.00"}</p>
          </Card>
          <Card className="p-3.5">
            <span className="text-xs text-ink-muted">99% Horizon VaR</span>
            <p className="mt-1 font-mono font-bold text-lg text-negative">₹{mc.final_day?.var_99_inr || "0.00"}</p>
          </Card>
        </div>

        <Card>
          <CardHeader>
            <CardTitle>GBM Simulated Distribution Trajectories</CardTitle>
          </CardHeader>
          <CardContent>
            <ReactECharts option={option} style={{ height: 320, width: "100%" }} />
          </CardContent>
        </Card>
      </div>
    );
  }

  return null;
}
