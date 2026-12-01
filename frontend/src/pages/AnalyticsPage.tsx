import { Info } from "lucide-react";
import { useTrading } from "@/context/TradingContext";
import { useAsync } from "@/hooks/useAsync";
import { PortfolioApi, AnalyticsApi } from "@/services/api";
import { computePerformanceAnalytics, computePositionContributions, computeConcentration, mergeRiskWarnings } from "@/lib/analytics";
import { PerformanceStats } from "@/components/analytics/PerformanceStats";
import { ContributionChart } from "@/components/analytics/ContributionChart";
import { RiskPanel } from "@/components/analytics/RiskPanel";
import { RiskMetricsCards } from "@/components/analytics/RiskMetricsCards";
import { EfficientFrontierChart } from "@/components/analytics/EfficientFrontierChart";
import { CorrelationHeatmap } from "@/components/analytics/CorrelationHeatmap";
import { SectorPerformance as SectorAllocationPie } from "@/components/dashboard/SectorPerformance";
import { PortfolioChart } from "@/components/dashboard/PortfolioChart";

function SectionSkeleton({ className = "h-40" }: { className?: string }) {
  return <div className={`animate-pulse rounded-lg border border-border bg-surface ${className}`} />;
}

export function AnalyticsPage() {
  const { holdings, isLoading: tradingLoading } = useTrading();
  const history = useAsync(() => PortfolioApi.getHistory(365), []);
  const sectors = useAsync(() => PortfolioApi.getSectorAllocation(), [holdings.length]);
  const riskWarnings = useAsync(() => PortfolioApi.getRiskWarnings(), []);
  const riskMetrics = useAsync(() => AnalyticsApi.getRiskMetrics(), [holdings.length]);
  const frontier = useAsync(() => AnalyticsApi.getEfficientFrontier(), [holdings.length]);
  const correlation = useAsync(() => AnalyticsApi.getCorrelation(), [holdings.length]);

  const perf = history.data ? computePerformanceAnalytics(history.data) : null;
  const contributions = computePositionContributions(holdings);
  const concentration = computeConcentration(holdings);
  const warnings = riskWarnings.data ? mergeRiskWarnings(riskWarnings.data, concentration) : [];

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Portfolio Analytics</h1>
        <p className="text-sm text-ink-muted">Deeper quantitative performance, risk, and allocation analysis from C++ engine.</p>
      </div>

      <div className="flex items-start gap-2.5 rounded-md border border-secondary/30 bg-secondary/5 px-4 py-3 text-xs text-ink-muted">
        <Info className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
        <span>
          Quantitative risk metrics, Efficient Frontier optimization, and portfolio analytics are computed by the C++ backend.
          They describe simulated paper-trading performance — they are not investment advice.
        </span>
      </div>

      {/* Quantitative Risk Metrics (VaR, CVaR, Sharpe, Sortino, Drawdown) */}
      <RiskMetricsCards metrics={riskMetrics.data || null} isLoading={riskMetrics.isLoading} />

      {history.isLoading || tradingLoading ? (
        <SectionSkeleton className="h-32" />
      ) : perf ? (
        <PerformanceStats perf={perf} />
      ) : null}

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <div className="lg:col-span-2">
          {history.isLoading ? <SectionSkeleton className="h-[320px]" /> : history.data ? <PortfolioChart history={history.data} /> : null}
        </div>
        <div>
          {sectors.isLoading ? <SectionSkeleton className="h-[320px]" /> : sectors.data ? <SectorAllocationPie sectors={sectors.data} /> : null}
        </div>
      </div>

      {/* Efficient Frontier & Correlation Matrix */}
      <div className="grid grid-cols-1 gap-5 lg:grid-cols-2">
        <EfficientFrontierChart frontier={frontier.data || null} isLoading={frontier.isLoading} />
        <CorrelationHeatmap correlation={correlation.data || null} isLoading={correlation.isLoading} />
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-2">
        {tradingLoading ? (
          <SectionSkeleton className="h-64" />
        ) : contributions.length > 0 ? (
          <ContributionChart contributions={contributions} />
        ) : (
          <div className="flex items-center justify-center rounded-lg border border-dashed border-border p-10 text-sm text-ink-muted">
            No holdings yet — P&L contribution will appear once you've placed a trade.
          </div>
        )}
        {riskWarnings.isLoading ? <SectionSkeleton className="h-64" /> : <RiskPanel warnings={warnings} concentration={concentration} />}
      </div>
    </div>
  );
}
