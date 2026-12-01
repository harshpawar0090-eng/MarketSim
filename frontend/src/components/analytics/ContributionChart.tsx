import ReactECharts from "echarts-for-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { PositionContribution } from "@/lib/analytics";
import { formatCurrency } from "@/lib/utils";

export function ContributionChart({ contributions }: { contributions: PositionContribution[] }) {
  const sorted = [...contributions].sort((a, b) => a.pnl - b.pnl);
  const option = {
    grid: { left: 90, right: 24, top: 10, bottom: 24 },
    tooltip: {
      trigger: "axis",
      axisPointer: { type: "shadow" },
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
      valueFormatter: (v: number) => formatCurrency(v),
    },
    xAxis: {
      type: "value",
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: (v: number) => formatCurrency(v, { compact: true }) },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    yAxis: {
      type: "category",
      data: sorted.map((c) => c.symbol),
      axisLabel: { color: "#1B1A33", fontSize: 11, fontWeight: 600 },
      axisLine: { lineStyle: { color: "#E4E6F0" } },
    },
    series: [
      {
        type: "bar",
        data: sorted.map((c) => ({ value: c.pnl, itemStyle: { color: c.pnl >= 0 ? "#16864B" : "#D64545", borderRadius: [0, 3, 3, 0] } })),
        barWidth: 14,
      },
    ],
  };

  return (
    <Card>
      <CardHeader>
        <CardTitle>P&L Contribution by Position (Simulated)</CardTitle>
      </CardHeader>
      <CardContent>
        <ReactECharts option={option} style={{ height: Math.max(180, sorted.length * 32), width: "100%" }} />
      </CardContent>
    </Card>
  );
}
