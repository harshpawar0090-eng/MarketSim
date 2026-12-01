import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { TradeRecord } from "@/types";
import { formatCurrency } from "@/lib/utils";
import { formatDistanceToNow } from "date-fns";

export function RecentTransactions({ trades }: { trades: TradeRecord[] }) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Recent Transactions</CardTitle>
      </CardHeader>
      <CardContent className="p-0">
        <table className="fin-table">
          <thead>
            <tr>
              <th>Symbol</th>
              <th>Side</th>
              <th className="text-right">Qty</th>
              <th className="text-right">Price</th>
              <th className="text-right">Value</th>
              <th className="text-right">When</th>
            </tr>
          </thead>
          <tbody>
            {trades.map((t) => (
              <tr key={t.id}>
                <td className="font-semibold text-ink">{t.symbol}</td>
                <td>
                  <Badge variant={t.side === "BUY" ? "positive" : "negative"}>{t.side}</Badge>
                </td>
                <td className="text-right">{t.quantity}</td>
                <td className="text-right">{formatCurrency(t.price)}</td>
                <td className="text-right font-medium">{formatCurrency(t.value)}</td>
                <td className="text-right text-ink-faint text-xs">{formatDistanceToNow(new Date(t.executedAt), { addSuffix: true })}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </CardContent>
    </Card>
  );
}
