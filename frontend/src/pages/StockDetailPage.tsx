import * as React from "react";
import { useNavigate, useParams } from "react-router-dom";
import { ArrowLeft, Star, TrendingUp, TrendingDown, Building2, Users, Globe, Calendar } from "lucide-react";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi } from "@/services/api";
import { useWatchlists } from "@/context/WatchlistContext";
import { useTrading } from "@/context/TradingContext";
import { useToast } from "@/components/ui/toast";
import { Button } from "@/components/ui/button";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { StockPriceChart } from "@/components/charts/StockPriceChart";
import { cn, formatCurrency, formatPercent, formatNumber } from "@/lib/utils";

function SectionSkeleton({ className = "h-40" }: { className?: string }) {
  return <div className={`animate-pulse rounded-lg border border-border bg-surface ${className}`} />;
}

export function StockDetailPage() {
  const { symbol = "" } = useParams<{ symbol: string }>();
  const navigate = useNavigate();
  const { push } = useToast();
  const { watchlists, addSymbol, removeSymbol } = useWatchlists();
  const { marketRevision } = useTrading();

  const quote = useAsync(() => MarketApi.getQuote(symbol), [symbol, marketRevision]);
  const profile = useAsync(() => MarketApi.getCompanyProfile(symbol), [symbol]);

  const defaultWatchlist = watchlists[0];
  const isWatched = !!defaultWatchlist?.items.some((i) => i.symbol === symbol);

  async function toggleWatch() {
    if (!defaultWatchlist) return;
    try {
      if (isWatched) {
        await removeSymbol(defaultWatchlist.id, symbol);
        push({ title: `Removed ${symbol} from ${defaultWatchlist.name}`, tone: "info" });
      } else {
        await addSymbol(defaultWatchlist.id, symbol);
        push({ title: `Added ${symbol} to ${defaultWatchlist.name}`, tone: "success" });
      }
    } catch (e) {
      push({ title: "Could not update watchlist", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  if (!quote.isLoading && !quote.data) {
    return (
      <div className="flex min-h-[50vh] flex-col items-center justify-center text-center">
        <p className="text-sm font-semibold text-ink">We couldn't find "{symbol}"</p>
        <p className="mt-1 text-sm text-ink-muted">Check the symbol or go back to Markets.</p>
        <Button variant="outline" className="mt-4" onClick={() => navigate("/markets")}>
          Back to Markets
        </Button>
      </div>
    );
  }

  const q = quote.data;
  const positive = (q?.changePercent ?? 0) >= 0;

  return (
    <div className="space-y-6">
      <button
        onClick={() => navigate("/markets")}
        className="flex items-center gap-1.5 text-sm font-medium text-ink-muted hover:text-primary"
      >
        <ArrowLeft className="h-4 w-4" /> Back to Markets
      </button>

      {quote.isLoading ? (
        <SectionSkeleton className="h-24" />
      ) : q ? (
        <div className="flex flex-col gap-4 sm:flex-row sm:items-center sm:justify-between">
          <div className="flex items-center gap-3">
            <div>
              <div className="flex items-center gap-2">
                <h1 className="text-2xl font-bold text-ink">{symbol}</h1>
                <button onClick={toggleWatch} aria-label="Toggle watchlist" aria-pressed={isWatched}>
                  <Star className={cn("h-5 w-5", isWatched ? "fill-accent text-accent" : "text-ink-faint hover:text-accent")} />
                </button>
              </div>
              <p className="text-sm text-ink-muted">{profile.data?.description.split(",")[0] ?? "NSE listed instrument"}</p>
            </div>
          </div>
          <div className="flex items-center gap-6">
            <div>
              <p className="text-3xl font-bold tabular-nums text-ink">{formatCurrency(q.ltp)}</p>
              <p className={cn("flex items-center gap-1 text-sm font-semibold", positive ? "text-positive" : "text-negative")}>
                {positive ? <TrendingUp className="h-4 w-4" /> : <TrendingDown className="h-4 w-4" />}
                {q.change >= 0 ? "+" : ""}{formatCurrency(q.change)} ({formatPercent(q.changePercent)})
              </p>
            </div>
            <div className="flex gap-2">
              <Button variant="positive" onClick={() => navigate(`/trade?symbol=${symbol}&side=BUY`)}>Buy</Button>
              <Button variant="negative" onClick={() => navigate(`/trade?symbol=${symbol}&side=SELL`)}>Sell</Button>
            </div>
          </div>
        </div>
      ) : null}

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-4">
        <div className="lg:col-span-3">
          <StockPriceChart symbol={symbol} height={400} />
        </div>

        <Card>
          <CardHeader>
            <CardTitle>Key Stats</CardTitle>
          </CardHeader>
          <CardContent className="space-y-3 text-sm">
            {q && (
              <>
                <Stat label="Open" value={formatCurrency(q.open)} />
                <Stat label="High" value={formatCurrency(q.high)} />
                <Stat label="Low" value={formatCurrency(q.low)} />
                <Stat label="Prev. Close" value={formatCurrency(q.prevClose)} />
                <Stat label="Volume" value={formatNumber(q.volume, 0)} />
                <Stat label="52W High" value={formatCurrency(q.dayHigh52)} />
                <Stat label="52W Low" value={formatCurrency(q.dayLow52)} />
                <Stat label="P/E Ratio" value={formatNumber(q.peRatio ?? 0, 1)} />
                <Stat label="Market Cap" value={`₹${formatNumber(q.marketCapCr ?? 0, 0)} Cr`} />
              </>
            )}
          </CardContent>
        </Card>
      </div>

      <Card>
        <CardHeader>
          <CardTitle>Company Information</CardTitle>
        </CardHeader>
        <CardContent>
          {profile.isLoading ? (
            <SectionSkeleton className="h-28" />
          ) : profile.data ? (
            <div className="grid grid-cols-1 gap-5 sm:grid-cols-2">
              <p className="text-sm leading-relaxed text-ink-muted sm:col-span-2">{profile.data.description}</p>
              <InfoRow icon={Building2} label="Sector" value={profile.data.sector} />
              <InfoRow icon={Calendar} label="Founded" value={String(profile.data.founded)} />
              <InfoRow icon={Users} label="Employees" value={formatNumber(profile.data.employees, 0)} />
              <InfoRow icon={Globe} label="Website" value={profile.data.website} />
            </div>
          ) : null}
        </CardContent>
      </Card>
    </div>
  );
}

function Stat({ label, value }: { label: string; value: string }) {
  return (
    <div className="flex items-center justify-between">
      <span className="text-ink-muted">{label}</span>
      <span className="font-semibold tabular-nums text-ink">{value}</span>
    </div>
  );
}

function InfoRow({ icon: Icon, label, value }: { icon: React.ElementType; label: string; value: string }) {
  return (
    <div className="flex items-center gap-3">
      <div className="flex h-8 w-8 shrink-0 items-center justify-center rounded-md bg-primary/[0.06] text-primary">
        <Icon className="h-4 w-4" />
      </div>
      <div>
        <p className="text-xs text-ink-faint">{label}</p>
        <p className="text-sm font-medium text-ink">{value}</p>
      </div>
    </div>
  );
}
