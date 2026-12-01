import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";

interface Breadth {
  advances: number;
  declines: number;
  unchanged: number;
}

export function MarketBreadth({ breadth }: { breadth: Breadth }) {
  const total = breadth.advances + breadth.declines + breadth.unchanged;
  const advPct = total > 0 ? (breadth.advances / total) * 100 : 0;
  const decPct = total > 0 ? (breadth.declines / total) * 100 : 0;
  const uncPct = total > 0 ? 100 - advPct - decPct : 0;

  return (
    <Card>
      <CardHeader>
        <CardTitle>Market Breadth</CardTitle>
      </CardHeader>
      <CardContent>
        {total === 0 ? (
          <div className="py-6 text-center">
            <p className="text-xs font-medium text-ink-muted italic">Awaiting Live Market Data</p>
            <p className="mt-1 text-[11px] text-ink-muted">Market breadth updates as live price ticks arrive</p>
          </div>
        ) : (
          <>
            <div className="flex h-2.5 w-full overflow-hidden rounded-full bg-ink/[0.06]">
              <div className="bg-positive" style={{ width: `${advPct}%` }} title={`Advances: ${breadth.advances}`} />
              <div className="bg-ink-faint/50" style={{ width: `${uncPct}%` }} title={`Unchanged: ${breadth.unchanged}`} />
              <div className="bg-negative" style={{ width: `${decPct}%` }} title={`Declines: ${breadth.declines}`} />
            </div>
            <div className="mt-4 grid grid-cols-3 gap-3 text-center">
              <div>
                <p className="text-lg font-bold tabular-nums text-positive">{breadth.advances}</p>
                <p className="text-xs text-ink-muted">Advances</p>
              </div>
              <div>
                <p className="text-lg font-bold tabular-nums text-ink-muted">{breadth.unchanged}</p>
                <p className="text-xs text-ink-muted">Unchanged</p>
              </div>
              <div>
                <p className="text-lg font-bold tabular-nums text-negative">{breadth.declines}</p>
                <p className="text-xs text-ink-muted">Declines</p>
              </div>
            </div>
          </>
        )}
      </CardContent>
    </Card>
  );
}
