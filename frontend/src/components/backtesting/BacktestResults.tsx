import ReactECharts from "echarts-for-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { BacktestResult } from "@/types";
import { cn, formatCurrency, formatPercent, formatNumber } from "@/lib/utils";

function Stat({ label, value, tone }: { label: string; value: string; tone?: "positive" | "negative" | "neutral" }) {
  return (
    <div className="rounded-md border border-border bg-surface p-3.5">
      <p className="text-xs font-semibold uppercase tracking-wide text-ink-muted">{label}</p>
      <p className={cn("mt-1.5 text-lg font-bold tabular-nums", tone === "positive" ? "text-positive" : tone === "negative" ? "text-negative" : "text-ink")}>
        {value}
      </p>
    </div>
  );
}

export function BacktestResults({ result }: { result: BacktestResult }) {
  const { summary, equityCurve, drawdownCurve, trades, config } = result;
  const hasBenchmark = equityCurve.some((p) => p.benchmarkEquity !== undefined);

  const equityOption = {
    grid: { left: 56, right: 20, top: 30, bottom: 28 },
    legend: hasBenchmark ? { top: 0, textStyle: { color: "#6B6B85", fontSize: 11 } } : undefined,
    tooltip: {
      trigger: "axis",
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
      valueFormatter: (v: number) => formatCurrency(v),
    },
    xAxis: {
      type: "category",
      data: equityCurve.map((p) => p.date),
      axisLine: { lineStyle: { color: "#E4E6F0" } },
      axisLabel: { color: "#9494A8", fontSize: 10 },
    },
    yAxis: {
      type: "value",
      scale: true,
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: (v: number) => formatCurrency(v, { compact: true }) },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    series: [
      {
        name: "Strategy",
        type: "line",
        data: equityCurve.map((p) => p.equity),
        smooth: true,
        symbol: "none",
        lineStyle: { color: "#373080", width: 2 },
      },
      ...(hasBenchmark
        ? [
            {
              name: config.benchmarkSymbol ?? "Benchmark",
              type: "line" as const,
              data: equityCurve.map((p) => p.benchmarkEquity ?? null),
              smooth: true,
              symbol: "none",
              lineStyle: { color: "#F2B632", width: 2, type: "dashed" as const },
            },
          ]
        : []),
    ],
  };

  const drawdownOption = {
    grid: { left: 56, right: 20, top: 16, bottom: 28 },
    tooltip: {
      trigger: "axis",
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
      valueFormatter: (v: number) => `${v.toFixed(2)}%`,
    },
    xAxis: {
      type: "category",
      data: drawdownCurve.map((p) => p.date),
      axisLine: { lineStyle: { color: "#E4E6F0" } },
      axisLabel: { color: "#9494A8", fontSize: 10 },
    },
    yAxis: {
      type: "value",
      max: 0,
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: "{value}%" },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    series: [
      {
        type: "line",
        data: drawdownCurve.map((p) => p.drawdownPercent),
        smooth: true,
        symbol: "none",
        lineStyle: { color: "#D64545", width: 1.5 },
        areaStyle: { color: "rgba(214,69,69,0.18)" },
      },
    ],
  };

  return (
    <div className="space-y-5">
      <Card>
        <CardHeader>
          <CardTitle>Backtest Summary</CardTitle>
          <Badge variant="neutral">{config.symbol} · {config.startDate} → {config.endDate}</Badge>
        </CardHeader>
        <CardContent className="grid grid-cols-2 gap-3 sm:grid-cols-4">
          <Stat label="Total Return" value={formatPercent(summary.totalReturnPercent)} tone={summary.totalReturnPercent >= 0 ? "positive" : "negative"} />
          <Stat label="CAGR" value={formatPercent(summary.cagrPercent)} tone={summary.cagrPercent >= 0 ? "positive" : "negative"} />
          <Stat label="Max Drawdown" value={formatPercent(summary.maxDrawdownPercent)} tone="negative" />
          <Stat label="Sharpe Ratio" value={summary.sharpeRatio.toFixed(2)} />
          <Stat label="Win Rate" value={formatPercent(summary.winRatePercent)} />
          <Stat label="Total Trades" value={formatNumber(summary.totalTrades, 0)} />
          <Stat label="Final Equity" value={formatCurrency(summary.finalEquity)} />
          {summary.benchmarkReturnPercent !== undefined && (
            <Stat label={`${config.benchmarkSymbol ?? "Benchmark"} Return`} value={formatPercent(summary.benchmarkReturnPercent)} />
          )}
        </CardContent>
      </Card>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-2">
        <Card>
          <CardHeader><CardTitle>Equity Curve{hasBenchmark ? " vs. Benchmark" : ""}</CardTitle></CardHeader>
          <CardContent><ReactECharts option={equityOption} style={{ height: 280, width: "100%" }} /></CardContent>
        </Card>
        <Card>
          <CardHeader><CardTitle>Drawdown</CardTitle></CardHeader>
          <CardContent><ReactECharts option={drawdownOption} style={{ height: 280, width: "100%" }} /></CardContent>
        </Card>
      </div>

      <Card>
        <CardHeader>
          <CardTitle>Trade History</CardTitle>
          <span className="text-xs font-medium text-ink-faint">{trades.length} trades</span>
        </CardHeader>
        <CardContent className="p-0">
          {trades.length === 0 ? (
            <p className="p-5 text-sm text-ink-muted">No trades were generated for this configuration.</p>
          ) : (
            <table className="fin-table">
              <thead>
                <tr>
                  <th>Symbol</th>
                  <th>Side</th>
                  <th className="text-right">Qty</th>
                  <th>Entry</th>
                  <th className="text-right">Entry Price</th>
                  <th>Exit</th>
                  <th className="text-right">Exit Price</th>
                  <th className="text-right">P&L</th>
                </tr>
              </thead>
              <tbody>
                {trades.map((t) => (
                  <tr key={t.id}>
                    <td className="font-semibold text-ink">{t.symbol}</td>
                    <td className={cn("font-medium", t.side === "BUY" ? "text-positive" : "text-negative")}>{t.side}</td>
                    <td className="text-right">{t.quantity}</td>
                    <td className="text-xs text-ink-faint">{t.entryDate}</td>
                    <td className="text-right">{formatCurrency(t.entryPrice)}</td>
                    <td className="text-xs text-ink-faint">{t.exitDate ?? "—"}</td>
                    <td className="text-right">{t.exitPrice !== undefined ? formatCurrency(t.exitPrice) : "—"}</td>
                    <td className={cn("text-right font-semibold", (t.pnl ?? 0) >= 0 ? "text-positive" : "text-negative")}>
                      {t.pnl !== undefined ? formatCurrency(t.pnl) : "—"}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
