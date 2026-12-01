import * as React from "react";
import { useSearchParams } from "react-router-dom";
import { useAsync } from "@/hooks/useAsync";
import { useTrading } from "@/context/TradingContext";
import { MarketApi } from "@/services/api";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { OrderTicket } from "@/components/trading/OrderTicket";
import { StockPriceChart } from "@/components/charts/StockPriceChart";
import type { OrderSide } from "@/types";

export function TradePage() {
  const [params, setParams] = useSearchParams();
  const { marketRevision } = useTrading();
  const quotes = useAsync(() => MarketApi.getQuotes(), [marketRevision]);

  const initialSymbol = params.get("symbol") ?? "RELIANCE";
  const [symbol, setSymbol] = React.useState(initialSymbol);
  const side = (params.get("side") as OrderSide) ?? "BUY";

  React.useEffect(() => {
    if (quotes.data && quotes.data.length > 0 && !quotes.data.some((q) => q.symbol === symbol)) {
      setSymbol(quotes.data[0].symbol);
    }
  }, [quotes.data, symbol]);

  const quote = quotes.data?.find((q) => q.symbol === symbol);

  function selectSymbol(s: string) {
    setSymbol(s);
    setParams({ symbol: s });
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Trade</h1>
        <p className="text-sm text-ink-muted">Place simulated market or limit orders against the C++ matching engine.</p>
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <div className="lg:col-span-2">
          <StockPriceChart
            symbol={symbol}
            onSymbolChange={selectSymbol}
            allowSymbolSwitch
            height={440}
          />
        </div>

        <Card>
          <CardHeader>
            <CardTitle>Order Ticket</CardTitle>
          </CardHeader>
          <CardContent>
            {quote ? <OrderTicket quote={quote} initialSide={side} /> : <p className="text-sm text-ink-muted">Select an instrument to trade.</p>}
          </CardContent>
        </Card>
      </div>
    </div>
  );
}
