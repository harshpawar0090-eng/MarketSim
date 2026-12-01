import { AlertTriangle, ShieldCheck } from "lucide-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { BackendRiskMetrics } from "@/services/api";
import { formatPercent } from "@/lib/utils";

interface RiskMetricsCardsProps {
  metrics: BackendRiskMetrics | null;
  isLoading: boolean;
}

export function RiskMetricsCards({ metrics, isLoading }: RiskMetricsCardsProps) {
  if (isLoading) {
    return <div className="h-44 animate-pulse rounded-lg border border-border bg-surface" />;
  }

  if (!metrics || !metrics.available) {
    return (
      <Card>
        <CardHeader className="flex flex-row items-center justify-between pb-2">
          <CardTitle className="text-base font-semibold">Quantitative Risk Analytics</CardTitle>
          <Badge variant="accent">Awaiting Snapshots</Badge>
        </CardHeader>
        <CardContent className="space-y-3">
          <div className="flex items-start gap-2.5 rounded-md border border-border bg-surface p-3 text-xs text-ink-muted">
            <AlertTriangle className="mt-0.5 h-4 w-4 shrink-0 text-accent-foreground" />
            <span>
              {metrics?.unavailable_reason ||
                "VaR, CVaR, Sharpe, and Sortino calculations require at least 10 portfolio snapshot observations. Place trades to build history."}
            </span>
          </div>
          <div className="grid grid-cols-2 gap-3 sm:grid-cols-4 pt-1">
            <div className="rounded-md border border-dashed border-border p-3 text-center">
              <span className="text-xs text-ink-muted">Sharpe Ratio</span>
              <p className="mt-1 font-mono text-sm text-ink-faint">--</p>
            </div>
            <div className="rounded-md border border-dashed border-border p-3 text-center">
              <span className="text-xs text-ink-muted">Sortino Ratio</span>
              <p className="mt-1 font-mono text-sm text-ink-faint">--</p>
            </div>
            <div className="rounded-md border border-dashed border-border p-3 text-center">
              <span className="text-xs text-ink-muted">1-Day VaR (95%)</span>
              <p className="mt-1 font-mono text-sm text-ink-faint">--</p>
            </div>
            <div className="rounded-md border border-dashed border-border p-3 text-center">
              <span className="text-xs text-ink-muted">Annual Volatility</span>
              <p className="mt-1 font-mono text-sm text-ink-faint">--</p>
            </div>
          </div>
        </CardContent>
      </Card>
    );
  }

  return (
    <Card>
      <CardHeader className="flex flex-row items-center justify-between pb-2">
        <CardTitle className="text-base font-semibold">Quantitative Risk Analytics (C++ Backend)</CardTitle>
        <div className="flex items-center gap-1.5 text-xs text-positive">
          <ShieldCheck className="h-4 w-4" />
          <span>{metrics.snapshot_count} snapshots evaluated</span>
        </div>
      </CardHeader>
      <CardContent>
        <div className="grid grid-cols-2 gap-3 sm:grid-cols-4">
          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">Sharpe Ratio</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-ink">{metrics.sharpe?.toFixed(2) ?? "0.00"}</p>
            <span className="text-[10px] text-ink-faint">Annualized (Rf = 6.5%)</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">Sortino Ratio</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-ink">{metrics.sortino?.toFixed(2) ?? "0.00"}</p>
            <span className="text-[10px] text-ink-faint">Downside deviation only</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">Annual Volatility</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-ink">
              {metrics.volatility_annual !== undefined ? formatPercent(metrics.volatility_annual * 100) : "0.00%"}
            </p>
            <span className="text-[10px] text-ink-faint">252 trading days sqrt scale</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">1-Day VaR (95%)</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-negative">
              {metrics.var_95 !== undefined ? formatPercent(metrics.var_95 * 100) : "0.00%"}
            </p>
            <span className="text-[10px] text-ink-faint">Historical percentile loss</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">1-Day CVaR (95%)</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-negative">
              {metrics.cvar_95 !== undefined ? formatPercent(metrics.cvar_95 * 100) : "0.00%"}
            </p>
            <span className="text-[10px] text-ink-faint">Expected shortfall beyond VaR</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">1-Day VaR (99%)</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-negative">
              {metrics.var_99 !== undefined ? formatPercent(metrics.var_99 * 100) : "0.00%"}
            </p>
            <span className="text-[10px] text-ink-faint">Tail risk at 99% confidence</span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">Max Drawdown</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-negative">
              {metrics.drawdown?.max_drawdown_pct ? `${metrics.drawdown.max_drawdown_pct}%` : "0.00%"}
            </p>
            <span className="text-[10px] text-ink-faint">
              {metrics.drawdown?.max_drawdown_inr ? `₹${metrics.drawdown.max_drawdown_inr}` : ""}
            </span>
          </div>

          <div className="rounded-md border border-border bg-surface p-3.5">
            <span className="text-xs font-semibold uppercase tracking-wide text-ink-muted">Peak Equity</span>
            <p className="mt-1 text-xl font-bold tabular-nums text-ink">
              {metrics.drawdown?.peak_equity_inr ? `₹${metrics.drawdown.peak_equity_inr}` : "₹0.00"}
            </p>
            <span className="text-[10px] text-ink-faint">Highest observed portfolio value</span>
          </div>
        </div>
      </CardContent>
    </Card>
  );
}
