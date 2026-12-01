import * as React from "react";
import { useNavigate } from "react-router-dom";
import { CandlestickChart as CandleIcon, LineChart as LineIcon, TrendingUp, TrendingDown, Search } from "lucide-react";
import { CandlestickChart, type ChartIndicators, type ChartMode } from "@/components/charts/CandlestickChart";
import { Card, CardContent, CardHeader } from "@/components/ui/card";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Tabs, TabsList, TabsTrigger } from "@/components/ui/tabs";
import { useAsync } from "@/hooks/useAsync";
import { useTrading } from "@/context/TradingContext";
import { MarketApi } from "@/services/api";
import type { ChartTimeframe, OhlcBar, Quote } from "@/types";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

const TIMEFRAMES: ChartTimeframe[] = ["1D", "1W", "1M", "3M", "6M", "1Y", "MAX"];

interface StockPriceChartProps {
  symbol: string;
  onSymbolChange?: (symbol: string) => void;
  allowSymbolSwitch?: boolean;
  showQuickTrade?: boolean;
  height?: number;
}

export function StockPriceChart({
  symbol,
  onSymbolChange,
  allowSymbolSwitch = false,
  showQuickTrade = false,
  height = 420,
}: StockPriceChartProps) {
  const navigate = useNavigate();
  const { marketRevision, latestTick } = useTrading();
  const [timeframe, setTimeframe] = React.useState<ChartTimeframe>("3M");
  const [chartMode, setChartMode] = React.useState<ChartMode>("candlestick");
  const [indicators, setIndicators] = React.useState<ChartIndicators>({
    sma20: false,
    ema20: false,
    rsi14: false,
  });
  const [searchQuery, setSearchQuery] = React.useState("");

  const instruments = useAsync(() => MarketApi.getInstruments(), []);
  const quoteRes = useAsync(() => MarketApi.getQuote(symbol), [symbol, marketRevision]);
  const candleRes = useAsync(() => MarketApi.getCandles(symbol, timeframe), [symbol, timeframe]);

  const [liveBars, setLiveBars] = React.useState<OhlcBar[]>([]);

  React.useEffect(() => {
    setLiveBars(candleRes.data?.candles ?? []);
  }, [candleRes.data]);

  // Merge real-time WebSocket ticks into the active candle without fabricating history
  React.useEffect(() => {
    if (!latestTick || latestTick.symbol !== symbol || latestTick.isStale || latestTick.ltp <= 0) {
      return;
    }
    const bucketSec = timeframe === "1D" ? 300 : timeframe === "1W" ? 1800 : 86400;
    const tickTs = latestTick.timestamp > 0 ? latestTick.timestamp : Math.floor(Date.now() / 1000);
    const bucketTs = tickTs - (tickTs % bucketSec);

    setLiveBars((prev) => {
      if (prev.length === 0) return prev;
      const next = [...prev];
      const last = next[next.length - 1];
      if (last.time === bucketTs) {
        next[next.length - 1] = {
          ...last,
          high: Math.max(last.high, latestTick.ltp),
          low: Math.min(last.low, latestTick.ltp),
          close: latestTick.ltp,
        };
      } else if (bucketTs > last.time) {
        next.push({
          time: bucketTs,
          open: latestTick.ltp,
          high: latestTick.ltp,
          low: latestTick.ltp,
          close: latestTick.ltp,
          volume: 0,
        });
      }
      return next;
    });
  }, [latestTick, symbol, timeframe]);

  const searchResults = React.useMemo(() => {
    const q = searchQuery.trim().toUpperCase();
    if (!q || !instruments.data) return [];
    return instruments.data
      .filter((i) => i.symbol.toUpperCase().includes(q) || i.name.toUpperCase().includes(q))
      .slice(0, 6);
  }, [searchQuery, instruments.data]);

  const quote: Quote | undefined = quoteRes.data ?? undefined;
  const inst = instruments.data?.find((i) => i.symbol === symbol);
  const exchange = inst?.exchange ?? candleRes.data?.exchange ?? "NSE";
  const hasQuotePrice = Boolean(quote && quote.ltp > 0 && quote.hasLiveQuote !== false);
  const positive = (quote?.changePercent ?? 0) >= 0;

  const toggleIndicator = (key: keyof ChartIndicators) => {
    setIndicators((prev) => ({ ...prev, [key]: !prev[key] }));
  };

  return (
    <Card>
      <CardHeader className="space-y-4 pb-3">
        <div className="flex flex-col gap-4 lg:flex-row lg:items-center lg:justify-between">
          <div className="flex flex-wrap items-center gap-4">
            <div>
              <div className="flex items-center gap-2">
                <h2 className="text-xl font-bold text-ink">{symbol}</h2>
                <span className="rounded bg-ink/[0.06] px-2 py-0.5 text-[11px] font-semibold text-ink-muted">
                  {exchange}
                </span>
                {quote?.isSynthetic && (
                  <span className="rounded bg-accent/15 px-2 py-0.5 text-[11px] font-semibold text-ink">
                    SIMULATED
                  </span>
                )}
                {quote?.isStale && (
                  <span className="rounded bg-negative/15 px-2 py-0.5 text-[11px] font-semibold text-negative">
                    STALE
                  </span>
                )}
              </div>
              <p className="text-xs text-ink-muted">{inst?.name ?? "NSE Equity Instrument"}</p>
            </div>

            {hasQuotePrice && quote ? (
              <div className="flex items-baseline gap-3">
                <span className="text-2xl font-bold tabular-nums text-ink">{formatCurrency(quote.ltp)}</span>
                <span className={cn("inline-flex items-center gap-1 text-sm font-semibold tabular-nums", positive ? "text-positive" : "text-negative")}>
                  {positive ? <TrendingUp className="h-4 w-4" /> : <TrendingDown className="h-4 w-4" />}
                  {quote.change >= 0 ? "+" : ""}{formatCurrency(quote.change)} ({formatPercent(quote.changePercent)})
                </span>
              </div>
            ) : (
              <span className="text-xs font-medium text-ink-muted">
                {quote?.diagnosticReason || "Awaiting live market quote"}
              </span>
            )}
          </div>

          <div className="flex flex-wrap items-center gap-2">
            {allowSymbolSwitch && onSymbolChange && (
              <div className="relative w-48 sm:w-56">
                <Search className="pointer-events-none absolute left-2.5 top-1/2 h-3.5 w-3.5 -translate-y-1/2 text-ink-faint" />
                <Input
                  value={searchQuery}
                  onChange={(e) => setSearchQuery(e.target.value)}
                  placeholder="Switch symbol..."
                  className="h-8 pl-8 text-xs"
                />
                {searchResults.length > 0 && (
                  <div className="absolute z-30 mt-1 w-full rounded-md border border-border bg-surface shadow-popover">
                    {searchResults.map((item) => (
                      <button
                        key={item.symbol}
                        type="button"
                        onClick={() => {
                          onSymbolChange(item.symbol);
                          setSearchQuery("");
                        }}
                        className="flex w-full items-center justify-between px-3 py-1.5 text-left text-xs hover:bg-primary/[0.05]"
                      >
                        <span className="font-semibold text-ink">{item.symbol}</span>
                        <span className="truncate text-ink-faint ml-2">{item.name}</span>
                      </button>
                    ))}
                  </div>
                )}
              </div>
            )}

            {showQuickTrade && (
              <div className="flex items-center gap-1.5">
                <Button size="sm" variant="positive" onClick={() => navigate(`/trade?symbol=${symbol}&side=BUY`)}>
                  Quick Buy
                </Button>
                <Button size="sm" variant="negative" onClick={() => navigate(`/trade?symbol=${symbol}&side=SELL`)}>
                  Quick Sell
                </Button>
              </div>
            )}
          </div>
        </div>

        <div className="flex flex-wrap items-center justify-between gap-2 border-t border-border/70 pt-3">
          <Tabs value={timeframe} onValueChange={(v) => setTimeframe(v as ChartTimeframe)}>
            <TabsList>
              {TIMEFRAMES.map((tf) => (
                <TabsTrigger key={tf} value={tf} className="text-xs px-2.5">
                  {tf}
                </TabsTrigger>
              ))}
            </TabsList>
          </Tabs>

          <div className="flex flex-wrap items-center gap-1.5">
            <Button
              type="button"
              size="sm"
              variant={chartMode === "candlestick" ? "default" : "outline"}
              className="h-7 px-2.5 text-xs"
              onClick={() => setChartMode("candlestick")}
            >
              <CandleIcon className="mr-1 h-3.5 w-3.5" /> Candles
            </Button>
            <Button
              type="button"
              size="sm"
              variant={chartMode === "line" ? "default" : "outline"}
              className="h-7 px-2.5 text-xs"
              onClick={() => setChartMode("line")}
            >
              <LineIcon className="mr-1 h-3.5 w-3.5" /> Line
            </Button>

            <span className="mx-1 h-4 w-px bg-border" />

            <Button
              type="button"
              size="sm"
              variant={indicators.sma20 ? "default" : "outline"}
              className="h-7 px-2 text-xs"
              onClick={() => toggleIndicator("sma20")}
            >
              SMA 20
            </Button>
            <Button
              type="button"
              size="sm"
              variant={indicators.ema20 ? "default" : "outline"}
              className="h-7 px-2 text-xs"
              onClick={() => toggleIndicator("ema20")}
            >
              EMA 20
            </Button>
            <Button
              type="button"
              size="sm"
              variant={indicators.rsi14 ? "default" : "outline"}
              className="h-7 px-2 text-xs"
              onClick={() => toggleIndicator("rsi14")}
            >
              RSI 14
            </Button>
          </div>
        </div>
      </CardHeader>

      <CardContent>
        {candleRes.isLoading ? (
          <div className="animate-pulse rounded-md border border-border bg-ink/[0.03]" style={{ height }} />
        ) : liveBars.length > 0 ? (
          <CandlestickChart
            bars={liveBars}
            height={height}
            chartMode={chartMode}
            indicators={indicators}
            intraday={timeframe === "1D" || timeframe === "1W"}
          />
        ) : (
          <div
            className="flex flex-col items-center justify-center rounded-md border border-dashed border-border px-4 text-center"
            style={{ height }}
          >
            <p className="text-sm font-semibold text-ink">
              Historical candlestick data unavailable for {symbol} ({timeframe})
            </p>
            <p className="mt-1 max-w-md text-xs text-ink-muted">
              {candleRes.data?.reason ||
                "No genuine OHLCV candles are currently stored or returned by the provider. Synthetic fallback is disabled in LIVE mode."}
            </p>
          </div>
        )}
      </CardContent>
    </Card>
  );
}
