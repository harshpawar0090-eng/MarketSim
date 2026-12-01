import * as React from "react";
import { Search, Download } from "lucide-react";
import type { TradeRecord } from "@/types";
import { Input } from "@/components/ui/input";
import { Button } from "@/components/ui/button";
import { cn, formatCurrency } from "@/lib/utils";
import { exportToCsv } from "@/lib/csv";

export function TradesTable({ trades }: { trades: TradeRecord[] }) {
  const [query, setQuery] = React.useState("");

  const filtered = trades.filter(
    (t) => !query || t.symbol.includes(query.toUpperCase()) || t.id.toUpperCase().includes(query.toUpperCase())
  );

  function handleExport() {
    exportToCsv(
      `marketsim-trades-${new Date().toISOString().slice(0, 10)}.csv`,
      filtered.map((t) => ({
        TradeID: t.id, OrderID: t.orderId, Symbol: t.symbol, Side: t.side,
        Quantity: t.quantity, Price: t.price, Value: t.value, Charges: t.charges, ExecutedAt: t.executedAt,
      }))
    );
  }

  return (
    <div>
      <div className="mb-4 flex flex-wrap items-center gap-3">
        <div className="relative max-w-xs flex-1">
          <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
          <Input value={query} onChange={(e) => setQuery(e.target.value)} placeholder="Search symbol or trade ID..." className="h-9 pl-9" />
        </div>
        <Button variant="outline" size="sm" className="ml-auto" onClick={handleExport} disabled={filtered.length === 0}>
          <Download className="h-3.5 w-3.5" /> Export CSV
        </Button>
      </div>

      <div className="max-h-[520px] overflow-y-auto rounded-md border border-border">
        <table className="fin-table">
          <thead>
            <tr>
              <th>Trade ID</th>
              <th>Order ID</th>
              <th>Symbol</th>
              <th>Side</th>
              <th className="text-right">Qty</th>
              <th className="text-right">Price</th>
              <th className="text-right">Value</th>
              <th className="text-right">Charges</th>
              <th className="text-right">Executed At</th>
            </tr>
          </thead>
          <tbody>
            {filtered.map((t) => (
              <tr key={t.id}>
                <td className="font-mono text-xs text-ink-muted">{t.id}</td>
                <td className="font-mono text-xs text-ink-faint">{t.orderId}</td>
                <td className="font-semibold text-ink">{t.symbol}</td>
                <td className={cn("font-medium", t.side === "BUY" ? "text-positive" : "text-negative")}>{t.side}</td>
                <td className="text-right">{t.quantity}</td>
                <td className="text-right">{formatCurrency(t.price)}</td>
                <td className="text-right font-medium">{formatCurrency(t.value)}</td>
                <td className="text-right text-ink-muted">{formatCurrency(t.charges)}</td>
                <td className="text-right text-xs text-ink-faint">{new Date(t.executedAt).toLocaleString("en-IN")}</td>
              </tr>
            ))}
            {filtered.length === 0 && (
              <tr><td colSpan={9} className="py-8 text-center text-sm text-ink-faint">No trades match your search.</td></tr>
            )}
          </tbody>
        </table>
      </div>
    </div>
  );
}
