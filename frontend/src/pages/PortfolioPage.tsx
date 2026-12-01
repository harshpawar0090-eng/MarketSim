import { useNavigate } from "react-router-dom";
import { Wallet, PiggyBank, TrendingUp, IndianRupee } from "lucide-react";
import { useTrading } from "@/context/TradingContext";
import { useAsync } from "@/hooks/useAsync";
import { PortfolioApi } from "@/services/api";
import { MetricCard } from "@/components/dashboard/MetricCard";
import { PortfolioChart } from "@/components/dashboard/PortfolioChart";
import { SectorPerformance as SectorAllocationPie } from "@/components/dashboard/SectorPerformance";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Button } from "@/components/ui/button";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

function SectionSkeleton({ className = "h-40" }: { className?: string }) {
  return <div className={`animate-pulse rounded-lg border border-border bg-surface ${className}`} />;
}

export function PortfolioPage() {
  const { summary, holdings, trades, isLoading, error, marketRevision } = useTrading();
  const sectors = useAsync(() => PortfolioApi.getSectorAllocation(), [holdings]);
  const history = useAsync(() => PortfolioApi.getHistory(365), [trades.length, marketRevision]);
  const navigate = useNavigate();

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Portfolio & Holdings</h1>
        <p className="text-sm text-ink-muted">Your simulated positions, cash and performance.</p>
      </div>
      {error && <div role="alert" className="rounded-md border border-negative/30 bg-negative-bg px-3 py-2 text-sm text-negative">Some portfolio data could not be refreshed: {error}</div>}

      {isLoading || !summary ? (
        <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-3 xl:grid-cols-6">
          {Array.from({ length: 4 }).map((_, i) => <SectionSkeleton key={i} className="h-28" />)}
        </div>
      ) : (
        <div className="grid grid-cols-1 gap-3 sm:grid-cols-2 lg:grid-cols-3 xl:grid-cols-6">
          <MetricCard label="Portfolio Value" value={summary.totalValue} changePercent={summary.dayPnlPercent} changeValue={summary.dayPnl} icon={Wallet} subtext="today" />
          <MetricCard label="Invested Amount" value={summary.investedAmount} icon={IndianRupee} subtext="capital deployed" />
          <MetricCard label="Available Cash" value={summary.cashBalance} icon={PiggyBank} subtext="after reservations" />
          <MetricCard label="Reserved Cash" value={summary.reservedCash} icon={IndianRupee} subtext="open buy orders" />
          <MetricCard label="Realised P&L" value={summary.realisedPnl} icon={TrendingUp} subtext="closed trades" />
          <MetricCard label="Total P&L" value={summary.totalPnl} changePercent={summary.totalPnlPercent} icon={TrendingUp} subtext={`unrealised ${formatCurrency(summary.unrealisedPnl)}`} />
        </div>
      )}

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <div className="lg:col-span-2">
          {history.isLoading ? <SectionSkeleton className="h-[340px]" /> : history.data ? <PortfolioChart history={history.data} /> : null}
        </div>
        <div>
          {sectors.isLoading ? <SectionSkeleton className="h-[340px]" /> : sectors.data ? <SectorAllocationPie sectors={sectors.data} /> : null}
        </div>
      </div>

      <Card>
        <CardHeader>
          <CardTitle>Holdings</CardTitle>
          <span className="text-xs font-medium text-ink-faint">{holdings.length} positions</span>
        </CardHeader>
        <CardContent className="p-0">
          {isLoading ? (
            <div className="p-5"><SectionSkeleton className="h-64" /></div>
          ) : holdings.length === 0 ? (
            <div className="flex flex-col items-center justify-center py-14 text-center">
              <p className="text-sm font-medium text-ink">No holdings yet</p>
              <p className="mt-1 text-sm text-ink-muted">Place a buy order from Markets or Trade to build your portfolio.</p>
              <Button className="mt-4" onClick={() => navigate("/markets")}>Browse Markets</Button>
            </div>
          ) : (
            <table className="fin-table">
              <thead>
                <tr>
                  <th>Symbol</th>
                  <th className="text-right">Qty</th>
                  <th className="text-right">Avg. Price</th>
                  <th className="text-right">LTP</th>
                  <th className="text-right">Invested</th>
                  <th className="text-right">Current Value</th>
                  <th className="text-right">P&L</th>
                  <th className="text-right">Day Chg</th>
                  <th className="w-16" />
                </tr>
              </thead>
              <tbody>
                {holdings.map((h) => (
                  <tr key={h.symbol}>
                    <td>
                      <p className="font-semibold text-ink">{h.symbol}</p>
                      <p className="text-xs text-ink-faint">{h.sector}</p>
                    </td>
                    <td className="text-right">{h.quantity}</td>
                    <td className="text-right">{formatCurrency(h.avgPrice)}</td>
                    <td className="text-right font-medium">{formatCurrency(h.ltp)}</td>
                    <td className="text-right text-ink-muted">{formatCurrency(h.investedValue)}</td>
                    <td className="text-right font-medium">{formatCurrency(h.currentValue)}</td>
                    <td className={cn("text-right font-semibold", h.pnl >= 0 ? "text-positive" : "text-negative")}>
                      {formatCurrency(h.pnl)} ({formatPercent(h.pnlPercent)})
                    </td>
                    <td className={cn("text-right font-medium", h.dayChangePercent == null ? "text-ink-muted" : h.dayChangePercent >= 0 ? "text-positive" : "text-negative")}>
                      {h.dayChangePercent == null ? "—" : formatPercent(h.dayChangePercent)}
                    </td>
                    <td className="text-right">
                      <Button size="sm" variant="outline" onClick={() => navigate(`/trade?symbol=${h.symbol}&side=SELL`)}>Sell</Button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
