import ReactECharts from "echarts-for-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { SectorAllocation } from "@/types";
import { formatCurrency } from "@/lib/utils";

function formatSectorTooltip(params: unknown): string {
  const firstParam = Array.isArray(params) ? params[0] : params;
  if (typeof firstParam !== "object" || firstParam === null) return "";

  const item = firstParam as Record<string, unknown>;
  const name = typeof item.name === "string" ? item.name : "Sector";
  const rawValue = item.value;
  const value = typeof rawValue === "number" ? rawValue : Number(rawValue ?? 0);
  const rawPercent = item.percent;
  const percent = typeof rawPercent === "number" ? rawPercent : Number(rawPercent ?? 0);

  return `${name}<br/>${formatCurrency(Number.isFinite(value) ? value : 0)} (${Number.isFinite(percent) ? percent : 0}%)`;
}

const PALETTE = ["#373080", "#6257A6", "#8B7FC7", "#F2B632", "#16864B", "#4BA6A6", "#D64545", "#9494A8", "#2C2766", "#B8ABDC"];

export function SectorPerformance({ sectors }: { sectors: SectorAllocation[] }) {
  const option = {
    tooltip: {
      trigger: "item",
      formatter: formatSectorTooltip,
      backgroundColor: "#FFFFFF",
      borderColor: "#E4E6F0",
      textStyle: { color: "#1B1A33", fontSize: 12 },
    },
    legend: { show: false },
    series: [
      {
        type: "pie",
        radius: ["55%", "80%"],
        avoidLabelOverlap: true,
        itemStyle: { borderColor: "#FFFFFF", borderWidth: 2 },
        label: { show: false },
        labelLine: { show: false },
        data: sectors.map((s, i) => ({ name: s.sector, value: s.value, itemStyle: { color: PALETTE[i % PALETTE.length] } })),
      },
    ],
  };

  return (
    <Card>
      <CardHeader>
        <CardTitle>Sector Allocation</CardTitle>
      </CardHeader>
      <CardContent>
        <div className="flex flex-col gap-4 sm:flex-row sm:items-center">
          <ReactECharts option={option} style={{ height: 180, width: 180 }} />
          <div className="flex-1 space-y-2">
            {sectors.slice(0, 6).map((s, i) => (
              <div key={s.sector} className="flex items-center justify-between text-sm">
                <span className="flex items-center gap-2 text-ink-muted">
                  <span className="h-2.5 w-2.5 rounded-full" style={{ background: PALETTE[i % PALETTE.length] }} />
                  {s.sector}
                </span>
                <span className="font-semibold tabular-nums text-ink">{s.percent}%</span>
              </div>
            ))}
          </div>
        </div>
      </CardContent>
    </Card>
  );
}
