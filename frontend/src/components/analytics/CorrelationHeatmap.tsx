import { Info } from "lucide-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { BackendCorrelationResult } from "@/services/api";

interface CorrelationHeatmapProps {
  correlation: BackendCorrelationResult | null;
  isLoading: boolean;
}

export function CorrelationHeatmap({ correlation, isLoading }: CorrelationHeatmapProps) {
  if (isLoading) {
    return <div className="h-56 animate-pulse rounded-lg border border-border bg-surface" />;
  }

  return (
    <Card>
      <CardHeader className="flex flex-row items-center justify-between pb-2">
        <div>
          <CardTitle>Historical Correlation Matrix</CardTitle>
          <p className="text-xs text-ink-muted">Asset return co-movements across portfolio positions</p>
        </div>
        <Badge variant={correlation?.available ? "positive" : "neutral"}>
          {correlation?.available ? "Calculated" : "Requires Tick Series"}
        </Badge>
      </CardHeader>
      <CardContent>
        {correlation && correlation.available ? (
          <div className="overflow-x-auto">
            <p className="text-xs text-ink-muted">Correlation matrix computed across {correlation.symbols.length} assets.</p>
          </div>
        ) : (
          <div className="space-y-3">
            <div className="flex items-start gap-2.5 rounded-md border border-border bg-surface p-3.5 text-xs text-ink-muted">
              <Info className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
              <span>
                {correlation?.unavailable_reason ||
                  "Per-symbol historical price time-series is not yet stored in the backend. Correlation will be available when Angel One live data is integrated."}
              </span>
            </div>
            {correlation?.symbols && correlation.symbols.length > 0 && (
              <div className="rounded-md border border-dashed border-border p-3 text-xs">
                <span className="font-semibold text-ink">Active portfolio symbols queued for correlation:</span>
                <div className="mt-2 flex flex-wrap gap-1.5">
                  {correlation.symbols.map((sym) => (
                    <span key={sym} className="rounded border border-border bg-surface px-2 py-0.5 font-mono text-[11px] text-ink">
                      {sym}
                    </span>
                  ))}
                </div>
              </div>
            )}
          </div>
        )}
      </CardContent>
    </Card>
  );
}
