import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { SectorPerformance } from "@/types";
import { cn, formatPercent } from "@/lib/utils";

export function SectorPerformanceList({ sectors }: { sectors: SectorPerformance[] }) {
  if (sectors.length === 0) {
    return (
      <Card>
        <CardHeader>
          <CardTitle>Sector Performance</CardTitle>
        </CardHeader>
        <CardContent className="py-8 text-center">
          <p className="text-xs font-medium text-ink-muted italic">Awaiting Live Market Data</p>
        </CardContent>
      </Card>
    );
  }

  const maxAbs = Math.max(1, ...sectors.map((s) => Math.abs(s.changePercent)));
  return (
    <Card>
      <CardHeader>
        <CardTitle>Sector Performance</CardTitle>
      </CardHeader>
      <CardContent className="space-y-2.5">
        {sectors.map((s) => {
          const positive = s.changePercent >= 0;
          const width = (Math.abs(s.changePercent) / maxAbs) * 100;
          return (
            <div key={s.sector} className="flex items-center gap-3">
              <span className="w-32 shrink-0 truncate text-sm text-ink-muted">{s.sector}</span>
              <div className="relative h-5 flex-1 rounded bg-ink/[0.04]">
                <div
                  className={cn("h-full rounded", positive ? "bg-positive/70" : "bg-negative/70")}
                  style={{ width: `${width}%` }}
                />
              </div>
              <span className={cn("w-16 shrink-0 text-right text-sm font-semibold tabular-nums", positive ? "text-positive" : "text-negative")}>
                {formatPercent(s.changePercent)}
              </span>
            </div>
          );
        })}
      </CardContent>
    </Card>
  );
}
