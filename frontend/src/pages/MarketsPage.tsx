import { useAsync } from "@/hooks/useAsync";
import { MarketApi } from "@/services/api";
import { useWatchlists } from "@/context/WatchlistContext";
import { useTrading } from "@/context/TradingContext";
import { IndicesStrip } from "@/components/dashboard/IndicesStrip";
import { MarketBreadth } from "@/components/dashboard/MarketBreadth";
import { GainersLosers } from "@/components/dashboard/GainersLosers";
import { SectorPerformanceList } from "@/components/markets/SectorPerformanceList";
import { StockTable } from "@/components/markets/StockTable";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { useToast } from "@/components/ui/toast";

function SectionSkeleton({ className = "h-40" }: { className?: string }) {
  return <div className={`animate-pulse rounded-lg border border-border bg-surface ${className}`} />;
}

export function MarketsPage() {
  const { marketRevision } = useTrading();
  const indices = useAsync(() => MarketApi.getIndices(), [marketRevision]);
  const breadth = useAsync(() => MarketApi.getMarketBreadth(), [marketRevision]);
  const gainers = useAsync(() => MarketApi.getGainers(), [marketRevision]);
  const losers = useAsync(() => MarketApi.getLosers(), [marketRevision]);
  const sectors = useAsync(() => MarketApi.getSectorPerformance(), [marketRevision]);
  const active = useAsync(() => MarketApi.getActiveStocks(), [marketRevision]);
  const instruments = useAsync(() => MarketApi.getInstruments(), []);
  const quotes = useAsync(() => MarketApi.getQuotes(), [marketRevision]);
  const { watchlists, addSymbol, removeSymbol } = useWatchlists();
  const { push } = useToast();

  const nameOf = (symbol: string) => instruments.data?.find((i) => i.symbol === symbol)?.name;
  const defaultWatchlist = watchlists[0];
  const isWatched = (symbol: string) => !!defaultWatchlist?.items.some((i) => i.symbol === symbol);

  async function toggleWatch(symbol: string) {
    if (!defaultWatchlist) return;
    try {
      if (isWatched(symbol)) {
        await removeSymbol(defaultWatchlist.id, symbol);
        push({ title: `Removed ${symbol}`, description: `Taken off ${defaultWatchlist.name}.`, tone: "info" });
      } else {
        await addSymbol(defaultWatchlist.id, symbol);
        push({ title: `Added ${symbol}`, description: `Added to ${defaultWatchlist.name}.`, tone: "success" });
      }
    } catch (e) {
      push({ title: "Could not update watchlist", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Markets</h1>
        <p className="text-sm text-ink-muted">Live-style snapshot of NSE indices, breadth and sector moves.</p>
      </div>

      {indices.isLoading ? (
        <div className="grid grid-cols-2 gap-3 sm:grid-cols-3 lg:grid-cols-5">
          {Array.from({ length: 5 }).map((_, i) => <SectionSkeleton key={i} className="h-20" />)}
        </div>
      ) : indices.data ? (
        <IndicesStrip indices={indices.data} />
      ) : null}

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        {breadth.isLoading ? <SectionSkeleton className="h-64" /> : breadth.data ? <MarketBreadth breadth={breadth.data} /> : null}
        {sectors.isLoading ? <SectionSkeleton className="h-64" /> : sectors.data ? <SectorPerformanceList sectors={sectors.data} /> : null}
        {gainers.isLoading || losers.isLoading ? (
          <SectionSkeleton className="h-64" />
        ) : gainers.data && losers.data ? (
          <GainersLosers gainers={gainers.data} losers={losers.data} />
        ) : null}
      </div>

      <Card>
        <CardHeader>
          <CardTitle>Most Active Stocks</CardTitle>
        </CardHeader>
        <CardContent>
          {active.isLoading || instruments.isLoading ? (
            <SectionSkeleton className="h-64" />
          ) : active.data ? (
            <StockTable quotes={active.data} nameOf={nameOf} onToggleWatch={toggleWatch} isWatched={isWatched} searchable={false} />
          ) : null}
        </CardContent>
      </Card>

      <Card>
        <CardHeader>
          <CardTitle>All Instruments</CardTitle>
        </CardHeader>
        <CardContent>
          {quotes.isLoading || instruments.isLoading ? (
            <SectionSkeleton className="h-64" />
          ) : quotes.data ? (
            <StockTable quotes={quotes.data} nameOf={nameOf} onToggleWatch={toggleWatch} isWatched={isWatched} />
          ) : null}
        </CardContent>
      </Card>
    </div>
  );
}
