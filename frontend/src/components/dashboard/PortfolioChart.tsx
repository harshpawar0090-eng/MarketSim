import * as React from "react";
import ReactECharts from "echarts-for-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Tabs, TabsList, TabsTrigger } from "@/components/ui/tabs";
import type { PortfolioHistoryPoint } from "@/types";
import { formatCurrency } from "@/lib/utils";

const RANGES = [
  { label: "1M", days: 30 },
  { label: "3M", days: 90 },
  { label: "6M", days: 180 },
  { label: "1Y", days: 365 },
];

export function PortfolioChart({ history }: { history: PortfolioHistoryPoint[] }) {
  const [range, setRange] = React.useState("3M");
  const days = RANGES.find((r) => r.label === range)?.days ?? 90;
  const sliced = history.slice(-days);

  const option = {
    grid: { left: 48, right: 16, top: 16, bottom: 28 },
    tooltip: {
      trigger: "axis",
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
      valueFormatter: (v: number) => formatCurrency(v),
    },
    xAxis: {
      type: "category",
      data: sliced.map((p) => p.date),
      axisLine: { lineStyle: { color: "#E4E6F0" } },
      axisLabel: { color: "#9494A8", fontSize: 10, interval: Math.floor(sliced.length / 6) },
      axisTick: { show: false },
    },
    yAxis: {
      type: "value",
      scale: true,
      axisLabel: { color: "#9494A8", fontSize: 10, formatter: (v: number) => formatCurrency(v, { compact: true }) },
      splitLine: { lineStyle: { color: "#EFEFF6" } },
    },
    series: [
      {
        type: "line",
        data: sliced.map((p) => p.value),
        smooth: true,
        symbol: "none",
        lineStyle: { color: "#373080", width: 2 },
        areaStyle: {
          color: {
            type: "linear", x: 0, y: 0, x2: 0, y2: 1,
            colorStops: [
              { offset: 0, color: "rgba(55,48,128,0.18)" },
              { offset: 1, color: "rgba(55,48,128,0.00)" },
            ],
          },
        },
      },
    ],
  };

  return (
    <Card>
      <CardHeader>
        <CardTitle>Portfolio Value</CardTitle>
        <Tabs value={range} onValueChange={setRange}>
          <TabsList>
            {RANGES.map((r) => (
              <TabsTrigger key={r.label} value={r.label}>{r.label}</TabsTrigger>
            ))}
          </TabsList>
        </Tabs>
      </CardHeader>
      <CardContent>
        {sliced.length < 2 ? (
          <div className="flex h-[260px] flex-col items-center justify-center text-center p-6">
            <p className="text-sm font-semibold text-ink">Building portfolio history</p>
            <p className="mt-1 text-xs text-ink-muted max-w-sm">
              Performance curve will plot as daily account snapshots and trading activity are recorded.
            </p>
          </div>
        ) : (
          <ReactECharts option={option} style={{ height: 260, width: "100%" }} />
        )}
      </CardContent>
    </Card>
  );
}
