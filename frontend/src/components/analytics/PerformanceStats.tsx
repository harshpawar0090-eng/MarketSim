import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { PerformanceAnalytics } from "@/lib/analytics";
import { cn, formatPercent } from "@/lib/utils";

function Stat({ label, value, tone }: { label: string; value: string; tone?: "positive" | "negative" | "neutral" }) {
  return (
    <div className="rounded-md border border-border bg-surface p-3.5">
      <p className="text-xs font-semibold uppercase tracking-wide text-ink-muted">{label}</p>
      <p
        className={cn(
          "mt-1.5 text-lg font-bold tabular-nums",
          tone === "positive" ? "text-positive" : tone === "negative" ? "text-negative" : "text-ink"
        )}
      >
        {value}
      </p>
    </div>
  );
}

export function PerformanceStats({ perf }: { perf: PerformanceAnalytics }) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Performance (Simulated)</CardTitle>
      </CardHeader>
      <CardContent className="grid grid-cols-2 gap-3 sm:grid-cols-4">
        <Stat label="Cumulative Return" value={formatPercent(perf.cumulativeReturnPercent)} tone={perf.cumulativeReturnPercent >= 0 ? "positive" : "negative"} />
        <Stat label="Max Drawdown" value={formatPercent(perf.maxDrawdownPercent)} tone="negative" />
        <Stat label="Best Day" value={formatPercent(perf.bestDayPercent)} tone="positive" />
        <Stat label="Worst Day" value={formatPercent(perf.worstDayPercent)} tone="negative" />
        <Stat label="Daily Volatility" value={formatPercent(perf.volatilityPercent)} />
        <Stat label="Annualized Volatility" value={formatPercent(perf.annualizedVolatilityPercent)} />
        <Stat label="Return/Risk Ratio" value={perf.sharpeLike.toFixed(2)} />
        <Stat label="Up Days / Down Days" value={`${perf.positiveDays} / ${perf.negativeDays}`} />
      </CardContent>
    </Card>
  );
}
