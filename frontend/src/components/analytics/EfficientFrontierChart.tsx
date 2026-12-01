import ReactECharts from "echarts-for-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { BackendEfficientFrontierResult } from "@/services/api";
import { formatPercent } from "@/lib/utils";

interface EfficientFrontierChartProps {
  frontier: BackendEfficientFrontierResult | null;
  isLoading: boolean;
}

export function EfficientFrontierChart({ frontier, isLoading }: EfficientFrontierChartProps) {
  if (isLoading) {
    return <div className="h-80 animate-pulse rounded-lg border border-border bg-surface" />;
  }

  if (!frontier || !frontier.available || !frontier.points || frontier.points.length === 0) {
    return (
      <Card>
        <CardHeader className="flex flex-row items-center justify-between pb-2">
          <CardTitle>Mean-Variance Efficient Frontier</CardTitle>
          <Badge variant="neutral">Markowitz MPT</Badge>
        </CardHeader>
        <CardContent>
          <div className="flex h-56 flex-col items-center justify-center rounded-lg border border-dashed border-border p-6 text-center text-sm text-ink-muted">
            <p className="font-medium text-ink">Efficient Frontier Unavailable</p>
            <p className="mt-1 text-xs">
              {frontier?.unavailable_reason || "Requires at least 2 distinct holdings to compute the optimal risk-return curve."}
            </p>
          </div>
        </CardContent>
      </Card>
    );
  }

  const curveData = frontier.points.map((p) => [p.volatility, p.expected_return, p.sharpe_ratio]);
  const minVarData = frontier.min_variance ? [[frontier.min_variance.volatility, frontier.min_variance.expected_return]] : [];
  const maxSharpeData = frontier.max_sharpe ? [[frontier.max_sharpe.volatility, frontier.max_sharpe.expected_return]] : [];

  const option = {
    grid: { left: 55, right: 30, top: 25, bottom: 40 },
    tooltip: {
      trigger: "item",
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
      formatter: (params: { value: [number, number, number?]; seriesName: string }) => {
        const [vol, ret, sharpe] = params.value;
        const name = params.seriesName;
        return `
          <div class="space-y-1">
            <p class="font-bold text-ink">${name}</p>
            <p class="text-xs text-ink-muted">Expected Return: <span class="font-semibold text-ink">${formatPercent(ret)}</span></p>
            <p class="text-xs text-ink-muted">Risk (Volatility): <span class="font-semibold text-ink">${formatPercent(vol)}</span></p>
            ${sharpe !== undefined ? `<p class="text-xs text-ink-muted">Sharpe Ratio: <span class="font-semibold text-ink">${Number(sharpe).toFixed(2)}</span></p>` : ""}
          </div>
        `;
      },
    },
    xAxis: {
      type: "value",
      name: "Volatility (%)",
      nameLocation: "middle",
      nameGap: 25,
      nameTextStyle: { color: "#9494A8", fontSize: 11 },
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: "{value}%" },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    yAxis: {
      type: "value",
      name: "Expected Return (%)",
      nameLocation: "middle",
      nameGap: 35,
      nameTextStyle: { color: "#9494A8", fontSize: 11 },
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: "{value}%" },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    series: [
      {
        name: "Efficient Frontier",
        type: "line",
        smooth: true,
        data: curveData,
        lineStyle: { color: "#4F46E5", width: 2.5 },
        showSymbol: false,
      },
      {
        name: "Min Variance Portfolio",
        type: "scatter",
        data: minVarData,
        symbolSize: 12,
        itemStyle: { color: "#059669", borderColor: "#FFFFFF", borderWidth: 2 },
      },
      {
        name: "Max Sharpe Ratio (Tangency)",
        type: "scatter",
        data: maxSharpeData,
        symbolSize: 14,
        itemStyle: { color: "#D97706", borderColor: "#FFFFFF", borderWidth: 2 },
      },
    ],
  };

  return (
    <Card>
      <CardHeader className="flex flex-row items-center justify-between pb-2">
        <div>
          <CardTitle>Mean-Variance Efficient Frontier</CardTitle>
          <p className="text-xs text-ink-muted">Optimal risk vs. return trade-offs calculated by C++ solver</p>
        </div>
        <div className="flex items-center gap-2">
          <span className="flex items-center gap-1 text-[11px] text-positive">
            <span className="inline-block h-2 w-2 rounded-full bg-emerald-600" /> Min Variance
          </span>
          <span className="flex items-center gap-1 text-[11px] text-amber-600">
            <span className="inline-block h-2 w-2 rounded-full bg-amber-500" /> Max Sharpe
          </span>
        </div>
      </CardHeader>
      <CardContent>
        <ReactECharts option={option} style={{ height: 280, width: "100%" }} />

        {frontier.max_sharpe && (
          <div className="mt-3 rounded-md border border-border bg-surface/60 p-3 text-xs">
            <p className="font-semibold text-ink">Max Sharpe Allocation (Sharpe: {frontier.max_sharpe.sharpe_ratio.toFixed(2)}):</p>
            <div className="mt-1.5 flex flex-wrap gap-2">
              {Object.entries(frontier.max_sharpe.weights).map(([sym, w]) => (
                <span key={sym} className="rounded bg-surface px-2 py-0.5 font-mono text-[11px] text-ink border border-border">
                  {sym}: {w.toFixed(1)}%
                </span>
              ))}
            </div>
          </div>
        )}
      </CardContent>
    </Card>
  );
}
