import { Tabs, TabsList, TabsTrigger, TabsContent } from "@/components/ui/tabs";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import type { Quote } from "@/types";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

function MoversTable({ quotes }: { quotes: Quote[] }) {
  if (quotes.length === 0) {
    return (
      <div className="py-8 text-center">
        <p className="text-xs font-medium text-ink-muted italic">Awaiting Live Market Data</p>
      </div>
    );
  }

  return (
    <table className="fin-table">
      <thead>
        <tr>
          <th>Symbol</th>
          <th className="text-right">LTP</th>
          <th className="text-right">Chg %</th>
        </tr>
      </thead>
      <tbody>
        {quotes.map((q) => (
          <tr key={q.symbol}>
            <td className="font-semibold text-ink">{q.symbol}</td>
            <td className="text-right">
              {q.ltp === 0 ? <span className="text-xs text-ink-muted italic">Awaiting Quote</span> : formatCurrency(q.ltp)}
            </td>
            <td className={cn("text-right font-semibold", q.changePercent >= 0 ? "text-positive" : "text-negative")}>
              {q.ltp === 0 ? "—" : formatPercent(q.changePercent)}
            </td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}

export function GainersLosers({ gainers, losers }: { gainers: Quote[]; losers: Quote[] }) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Top Movers</CardTitle>
      </CardHeader>
      <CardContent className="p-0">
        <Tabs defaultValue="gainers" className="p-5 pb-0">
          <TabsList>
            <TabsTrigger value="gainers">Gainers</TabsTrigger>
            <TabsTrigger value="losers">Losers</TabsTrigger>
          </TabsList>
          <TabsContent value="gainers" className="-mx-5 mt-3 max-h-80 overflow-y-auto">
            <MoversTable quotes={gainers} />
          </TabsContent>
          <TabsContent value="losers" className="-mx-5 mt-3 max-h-80 overflow-y-auto">
            <MoversTable quotes={losers} />
          </TabsContent>
        </Tabs>
        <div className="h-4" />
      </CardContent>
    </Card>
  );
}
