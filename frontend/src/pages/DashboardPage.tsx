import * as React from "react";
import { Wallet, PiggyBank, TrendingUp, IndianRupee, Loader2, AlertTriangle } from "lucide-react";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi, PortfolioApi } from "@/services/api";
import { MetricCard } from "@/components/dashboard/MetricCard";
import { IndicesStrip } from "@/components/dashboard/IndicesStrip";
import { MarketBreadth } from "@/components/dashboard/MarketBreadth";
import { GainersLosers } from "@/components/dashboard/GainersLosers";
import { SectorPerformance } from "@/components/dashboard/SectorPerformance";
import { PortfolioChart } from "@/components/dashboard/PortfolioChart";
import { WatchlistWidget } from "@/components/dashboard/WatchlistWidget";
import { RecentTransactions } from "@/components/dashboard/RecentTransactions";
import { StockPriceChart } from "@/components/charts/StockPriceChart";
import { useAuth } from "@/context/AuthContext";
import { useTrading } from "@/context/TradingContext";
import { useWatchlists } from "@/context/WatchlistContext";

function SectionSkeleton({ className = "h-40" }: { className?: string }) {
  return <div className={`animate-pulse rounded-lg border border-border bg-surface ${className}`} />;
}

export function DashboardPage() {
  const { user } = useAuth();
  const { summary, trades: tradeHistory, isLoading: tradingLoading, error: tradingError, marketRevision } = useTrading();
  const { watchlists, isLoading: watchlistsLoading } = useWatchlists();
  const [chartSymbol, setChartSymbol] = React.useState("RELIANCE");
  const indices = useAsync(() => MarketApi.getIndices(), [marketRevision]);
  const breadth = useAsync(() => MarketApi.getMarketBreadth(), [marketRevision]);
  const gainers = useAsync(() => MarketApi.getGainers(), [marketRevision]);
  const losers = useAsync(() => MarketApi.getLosers(), [marketRevision]);
  const sectors = useAsync(() => PortfolioApi.getSectorAllocation(), [tradeHistory.length, marketRevision]);
  const history = useAsync(() => PortfolioApi.getHistory(365), [tradeHistory.length, marketRevision]);
  const quotes = useAsync(() => MarketApi.getQuotes(), [marketRevision]);
  const riskWarnings = useAsync(() => PortfolioApi.getRiskWarnings(), []);

  React.useEffect(() => {
    if (quotes.data && quotes.data.length > 0 && !quotes.data.some((q) => q.symbol === chartSymbol)) {
      setChartSymbol(quotes.data[0].symbol);
    }
  }, [quotes.data, chartSymbol]);

  return (
    <div className="space-y-6">
      <div className="flex items-center justify-between">
        <div>
          <h1 className="text-xl font-bold text-ink">Welcome back, {user?.displayName?.split(" ")[0] ?? "Trader"}</h1>
          <p className="text-sm text-ink-muted">Live market chart, portfolio valuation, and paper-trading activity.</p>
        </div>
      </div>

      {riskWarnings.data && riskWarnings.data.length > 0 && (
        <div className="flex items-start gap-2.5 rounded-md border border-accent/40 bg-accent/10 px-4 py-3 text-sm text-ink">
          <AlertTriangle className="mt-0.5 h-4 w-4 shrink-0 text-accent-foreground" />
          <div>
            {riskWarnings.data.map((w) => (
              <p key={w.id}>{w.message}</p>
            ))}
          </div>
        </div>
      )}

      {tradingError && <div role="alert" className="rounded-md border border-negative/30 bg-negative-bg px-3 py-2 text-sm text-negative">Some portfolio data could not be refreshed: {tradingError}</div>}

      {/* Chart-First: Primary Stock Price & Candlestick Chart */}
      <StockPriceChart
        symbol={chartSymbol}
        onSymbolChange={setChartSymbol}
        allowSymbolSwitch
        showQuickTrade
        height={420}
      />

      {/* Indices */}
      {indices.isLoading ? (
        <div className="grid grid-cols-2 gap-3 sm:grid-cols-3 lg:grid-cols-5">
          {Array.from({ length: 5 }).map((_, i) => <SectionSkeleton key={i} className="h-20" />)}
        </div>
      ) : indices.data ? (
        <IndicesStrip indices={indices.data} />
      ) : null}

      {/* Portfolio metrics */}
      {tradingLoading || !summary ? (
        <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-4">
          {Array.from({ length: 4 }).map((_, i) => <SectionSkeleton key={i} className="h-28" />)}
        </div>
      ) : (
        <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-4">
          <MetricCard label="Portfolio Value" value={summary.totalValue} changePercent={summary.dayPnlPercent} changeValue={summary.dayPnl} icon={Wallet} subtext="today" />
          <MetricCard label="Invested Amount" value={summary.investedAmount} icon={IndianRupee} subtext="total capital deployed" />
          <MetricCard label="Cash Balance" value={summary.cashBalance} icon={PiggyBank} subtext="available to trade" />
          <MetricCard label="Total P&L" value={summary.totalPnl} changePercent={summary.totalPnlPercent} icon={TrendingUp} subtext="overall" />
        </div>
      )}

      {/* Chart + side column */}
      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <div className="lg:col-span-2">
          {history.isLoading ? <SectionSkeleton className="h-[340px]" /> : history.data ? <PortfolioChart history={history.data} /> : null}
        </div>
        <div>
          {breadth.isLoading ? <SectionSkeleton className="h-[340px]" /> : breadth.data ? <MarketBreadth breadth={breadth.data} /> : null}
        </div>
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        {gainers.isLoading || losers.isLoading ? (
          <SectionSkeleton className="h-[380px]" />
        ) : gainers.data && losers.data ? (
          <GainersLosers gainers={gainers.data} losers={losers.data} />
        ) : null}

        {sectors.isLoading ? (
          <SectionSkeleton className="h-[380px]" />
        ) : sectors.data ? (
          <SectorPerformance sectors={sectors.data} />
        ) : null}

        {watchlistsLoading || quotes.isLoading ? (
          <SectionSkeleton className="h-[380px]" />
        ) : watchlists[0] && quotes.data ? (
          <WatchlistWidget watchlist={watchlists[0]} quotes={quotes.data} />
        ) : null}
      </div>

      {tradingLoading ? (
        <SectionSkeleton className="h-64" />
      ) : (
        <RecentTransactions trades={tradeHistory.slice(0, 8)} />
      )}

      {indices.error && (
        <div className="flex items-center gap-2 text-sm text-negative">
          <Loader2 className="h-4 w-4" /> Some dashboard data failed to load. Please refresh.
        </div>
      )}
    </div>
  );
}
