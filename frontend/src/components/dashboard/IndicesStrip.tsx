import type { IndexQuote } from "@/types";
import { cn, formatNumber, formatPercent } from "@/lib/utils";

export function IndicesStrip({ indices }: { indices: IndexQuote[] }) {
  return (
    <div className="grid grid-cols-2 gap-3 sm:grid-cols-3 lg:grid-cols-5">
      {indices.map((idx) => {
        const positive = idx.change >= 0;
        const isSimulated = idx.isSimulatedBenchmark || idx.code === "MARKETSIM50";
        const isUnavailable = idx.value === 0 || isNaN(idx.value);
        return (
          <div key={idx.code} className="rounded-lg border border-border bg-surface p-3.5 shadow-card">
            <div className="flex items-center justify-between gap-1">
              <p className="text-xs font-semibold text-ink-muted truncate">{idx.name}</p>
              {isSimulated && (
                <span className="shrink-0 rounded bg-ink/10 px-1.5 py-0.5 text-[9px] font-bold uppercase tracking-wide text-ink-muted">
                  Simulated
                </span>
              )}
            </div>
            {isUnavailable ? (
              <p className="mt-1.5 text-xs font-medium text-ink-muted italic">Awaiting Market Data</p>
            ) : (
              <>
                <p className="mt-1 text-lg font-bold tabular-nums text-ink">{formatNumber(idx.value)}</p>
                <p className={cn("mt-0.5 text-xs font-semibold tabular-nums", positive ? "text-positive" : "text-negative")}>
                  {positive ? "+" : ""}{formatNumber(idx.change)} ({formatPercent(idx.changePercent)})
                </p>
              </>
            )}
          </div>
        );
      })}
    </div>
  );
}
