import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { Watchlist, Quote } from "@/types";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

export function WatchlistWidget({ watchlist, quotes }: { watchlist: Watchlist; quotes: Quote[] }) {
  const rows = watchlist.items
    .map((item) => quotes.find((q) => q.symbol === item.symbol))
    .filter((q): q is Quote => !!q);

  return (
    <Card>
      <CardHeader>
        <CardTitle>{watchlist.name}</CardTitle>
        <span className="text-xs font-medium text-ink-faint">{rows.length} symbols</span>
      </CardHeader>
      <CardContent className="p-0">
        <ul className="divide-y divide-border">
          {rows.map((q) => (
            <li key={q.symbol} className="flex items-center justify-between px-5 py-2.5 hover:bg-primary/[0.03] cursor-pointer transition-colors">
              <div>
                <p className="text-sm font-semibold text-ink">{q.symbol}</p>
                <p className="text-xs text-ink-faint">Vol {new Intl.NumberFormat("en-IN", { notation: "compact" }).format(q.volume)}</p>
              </div>
              <div className="text-right">
                <p className="text-sm font-semibold tabular-nums text-ink">
                  {q.ltp === 0 ? <span className="text-xs text-ink-muted italic">Awaiting Quote</span> : formatCurrency(q.ltp)}
                </p>
                <p className={cn("text-xs font-semibold tabular-nums", q.changePercent >= 0 ? "text-positive" : "text-negative")}>
                  {q.ltp === 0 ? "—" : formatPercent(q.changePercent)}
                </p>
              </div>
            </li>
          ))}
        </ul>
      </CardContent>
    </Card>
  );
}
