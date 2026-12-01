import type { LucideIcon } from "lucide-react";
import { ArrowUpRight, ArrowDownRight } from "lucide-react";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

interface MetricCardProps {
  label: string;
  value: number;
  changePercent?: number;
  changeValue?: number;
  icon?: LucideIcon;
  subtext?: string;
}

export function MetricCard({ label, value, changePercent, changeValue, icon: Icon, subtext }: MetricCardProps) {
  const tone = changePercent === undefined ? "neutral" : changePercent >= 0 ? "positive" : "negative";
  return (
    <div className="rounded-lg border border-border bg-surface p-4 shadow-card">
      <div className="flex items-center justify-between">
        <p className="text-xs font-semibold uppercase tracking-wide text-ink-muted">{label}</p>
        {Icon && (
          <div className="flex h-7 w-7 items-center justify-center rounded-md bg-primary/[0.06] text-primary">
            <Icon className="h-3.5 w-3.5" />
          </div>
        )}
      </div>
      <p className="mt-2.5 text-2xl font-bold tabular-nums text-ink">{formatCurrency(value)}</p>
      <div className="mt-1.5 flex items-center gap-1.5 text-xs">
        {changePercent !== undefined && (
          <span
            className={cn(
              "inline-flex items-center gap-0.5 font-semibold tabular-nums",
              tone === "positive" ? "text-positive" : tone === "negative" ? "text-negative" : "text-ink-muted"
            )}
          >
            {tone === "positive" ? <ArrowUpRight className="h-3 w-3" /> : tone === "negative" ? <ArrowDownRight className="h-3 w-3" /> : null}
            {changeValue !== undefined ? `${changeValue >= 0 ? "+" : ""}${formatCurrency(changeValue)} ` : ""}
            ({formatPercent(changePercent)})
          </span>
        )}
        {subtext && <span className="text-ink-faint">{subtext}</span>}
      </div>
    </div>
  );
}
