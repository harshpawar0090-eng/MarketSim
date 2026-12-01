import * as React from "react";
import { Search, Download, X, Loader2 } from "lucide-react";
import type { OrderRecord, OrderStatus } from "@/types";
import { Input } from "@/components/ui/input";
import { Button } from "@/components/ui/button";
import { Badge, type BadgeProps } from "@/components/ui/badge";
import {
  Dialog, DialogContent, DialogHeader, DialogTitle, DialogDescription, DialogFooter,
} from "@/components/ui/dialog";
import { cn, formatCurrency } from "@/lib/utils";
import { exportToCsv } from "@/lib/csv";

const STATUS_FILTERS: (OrderStatus | "ALL")[] = ["ALL", "OPEN", "PENDING", "PARTIALLY_FILLED", "FILLED", "CANCELLED", "REJECTED", "TRIGGERED"];

const STATUS_VARIANT: Record<OrderStatus, BadgeProps["variant"]> = {
  OPEN: "primary",
  PENDING: "accent",
  PARTIALLY_FILLED: "accent",
  FILLED: "positive",
  CANCELLED: "neutral",
  REJECTED: "negative",
  TRIGGERED: "primary",
};

interface OrdersTableProps {
  orders: OrderRecord[];
  onCancel: (orderId: string) => Promise<void>;
  isCancelling: boolean;
}

export function OrdersTable({ orders, onCancel, isCancelling }: OrdersTableProps) {
  const [query, setQuery] = React.useState("");
  const [statusFilter, setStatusFilter] = React.useState<OrderStatus | "ALL">("ALL");
  const [cancelTarget, setCancelTarget] = React.useState<OrderRecord | null>(null);

  const filtered = orders.filter((o) => {
    const matchesQuery = !query || o.symbol.includes(query.toUpperCase()) || o.id.toUpperCase().includes(query.toUpperCase());
    const matchesStatus = statusFilter === "ALL" || o.status === statusFilter;
    return matchesQuery && matchesStatus;
  });

  function handleExport() {
    exportToCsv(
      `marketsim-orders-${new Date().toISOString().slice(0, 10)}.csv`,
      filtered.map((o) => ({
        OrderID: o.id, Symbol: o.symbol, Side: o.side, Type: o.type, Product: o.product,
        Quantity: o.quantity, Filled: o.filledQuantity, LimitPrice: o.limitPrice ?? "",
        TriggerPrice: o.triggerPrice ?? "", AvgFillPrice: o.avgFillPrice ?? "", Status: o.status,
        PlacedAt: o.placedAt, UpdatedAt: o.updatedAt,
      }))
    );
  }

  async function confirmCancel() {
    if (!cancelTarget) return;
    await onCancel(cancelTarget.id);
    setCancelTarget(null);
  }

  return (
    <div>
      <div className="mb-4 flex flex-wrap items-center gap-3">
        <div className="relative max-w-xs flex-1">
          <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
          <Input value={query} onChange={(e) => setQuery(e.target.value)} placeholder="Search symbol or order ID..." className="h-9 pl-9" />
        </div>
        <select
          value={statusFilter}
          onChange={(e) => setStatusFilter(e.target.value as OrderStatus | "ALL")}
          className="h-9 rounded-md border border-border bg-surface px-3 text-sm text-ink focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
          aria-label="Filter by status"
        >
          {STATUS_FILTERS.map((s) => (
            <option key={s} value={s}>{s === "ALL" ? "All statuses" : s.replace("_", " ")}</option>
          ))}
        </select>
        <Button variant="outline" size="sm" className="ml-auto" onClick={handleExport} disabled={filtered.length === 0}>
          <Download className="h-3.5 w-3.5" /> Export CSV
        </Button>
      </div>

      <div className="max-h-[520px] overflow-y-auto rounded-md border border-border">
        <table className="fin-table">
          <thead>
            <tr>
              <th>Order ID</th>
              <th>Symbol</th>
              <th>Side</th>
              <th>Type</th>
              <th className="text-right">Qty</th>
              <th className="text-right">Filled</th>
              <th className="text-right">Price</th>
              <th>Status</th>
              <th className="w-20" />
            </tr>
          </thead>
          <tbody>
            {filtered.map((o) => {
              const cancellable = o.status === "OPEN" || o.status === "PENDING" || o.status === "PARTIALLY_FILLED";
              return (
                <tr key={o.id}>
                  <td className="font-mono text-xs text-ink-muted">{o.id}</td>
                  <td className="font-semibold text-ink">{o.symbol}</td>
                  <td className={cn("font-medium", o.side === "BUY" ? "text-positive" : "text-negative")}>{o.side}</td>
                  <td className="text-ink-muted">{o.type.replace("_", " ")}</td>
                  <td className="text-right">{o.quantity}</td>
                  <td className="text-right">{o.filledQuantity}</td>
                  <td className="text-right">{formatCurrency(o.avgFillPrice ?? o.limitPrice ?? 0)}</td>
                  <td><Badge variant={STATUS_VARIANT[o.status]}>{o.status.replace("_", " ")}</Badge></td>
                  <td className="text-right">
                    {cancellable && (
                      <button
                        onClick={() => setCancelTarget(o)}
                        className="inline-flex items-center gap-1 text-xs font-medium text-negative hover:underline"
                      >
                        <X className="h-3 w-3" /> Cancel
                      </button>
                    )}
                  </td>
                </tr>
              );
            })}
            {filtered.length === 0 && (
              <tr><td colSpan={9} className="py-8 text-center text-sm text-ink-faint">No orders match your filters.</td></tr>
            )}
          </tbody>
        </table>
      </div>

      <Dialog open={!!cancelTarget} onOpenChange={(open) => !open && setCancelTarget(null)}>
        <DialogContent>
          <DialogHeader>
            <DialogTitle>Cancel this order?</DialogTitle>
            <DialogDescription>
              {cancelTarget && `${cancelTarget.side} ${cancelTarget.quantity} ${cancelTarget.symbol} (${cancelTarget.id}) will be cancelled. Any filled quantity stays in your portfolio.`}
            </DialogDescription>
          </DialogHeader>
          <DialogFooter>
            <Button variant="outline" onClick={() => setCancelTarget(null)} disabled={isCancelling}>Keep order</Button>
            <Button variant="negative" onClick={confirmCancel} disabled={isCancelling}>
              {isCancelling && <Loader2 className="h-4 w-4 animate-spin" />}
              Cancel order
            </Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </div>
  );
}
