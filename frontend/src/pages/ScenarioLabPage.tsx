import * as React from "react";
import { FlaskConical, RotateCcw } from "lucide-react";
import { useTrading } from "@/context/TradingContext";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi, AnalyticsApi } from "@/services/api";
import { ScenarioForm, type TradeItem } from "@/components/scenario/ScenarioForm";
import { ScenarioComparison, type ActiveScenarioResult } from "@/components/scenario/ScenarioComparison";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Button } from "@/components/ui/button";

// What-If Scenario Lab: powered by C++ quantitative engine.
// All calculations are executed in-memory against hypothetical clones.
// Actual cash, orders, holdings and ledger are NEVER mutated.
export function ScenarioLabPage() {
  const { holdings, isLoading } = useTrading();
  const instruments = useAsync(() => MarketApi.getInstruments(), []);
  const quotes = useAsync(() => MarketApi.getQuotes(), []);
  const [result, setResult] = React.useState<ActiveScenarioResult | null>(null);
  const [isSimulating, setIsSimulating] = React.useState(false);

  async function handleRunTrades(trades: TradeItem[]) {
    try {
      setIsSimulating(true);
      const res = await AnalyticsApi.runWhatIf(trades);
      setResult({ type: "WHAT_IF", data: res });
    } finally {
      setIsSimulating(false);
    }
  }

  async function handleRunStress(shocks: Array<{ symbol?: string; sector?: string; pct: number }>) {
    try {
      setIsSimulating(true);
      const res = await AnalyticsApi.runStressTest(shocks);
      setResult({ type: "STRESS", data: res });
    } finally {
      setIsSimulating(false);
    }
  }

  async function handleRunRebalance(targets: Record<string, number>) {
    try {
      setIsSimulating(true);
      const res = await AnalyticsApi.runRebalance(targets);
      setResult({ type: "REBALANCE", data: res });
    } finally {
      setIsSimulating(false);
    }
  }

  async function handleRunMonteCarlo(sims: number, days: number, conf: number) {
    try {
      setIsSimulating(true);
      const res = await AnalyticsApi.runMonteCarlo(sims, days, conf);
      setResult({ type: "MONTE_CARLO", data: res });
    } finally {
      setIsSimulating(false);
    }
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">What-If Scenario Lab</h1>
        <p className="text-sm text-ink-muted">
          Portfolio impact sandbox powered by C++ Quantitative Analytics engine — not a forecast or investment advice.
        </p>
      </div>

      <div className="flex items-start gap-2.5 rounded-md border border-accent/40 bg-accent/10 px-4 py-3 text-xs text-ink">
        <FlaskConical className="mt-0.5 h-4 w-4 shrink-0 text-accent-foreground" />
        <span>
          Scenarios here are fully isolated: running What-If trades, stress testing, rebalancing, or Monte Carlo
          never places a real order, never alters your actual cash or holdings, and never modifies the transaction ledger.
        </span>
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <Card className="lg:col-span-1 h-fit">
          <CardHeader>
            <CardTitle>Configure Simulation</CardTitle>
          </CardHeader>
          <CardContent>
            {isLoading || instruments.isLoading || quotes.isLoading ? (
              <div className="h-64 animate-pulse rounded-md bg-ink/[0.03]" />
            ) : instruments.data && quotes.data ? (
              <ScenarioForm
                instruments={instruments.data}
                quotes={quotes.data}
                holdingsSymbols={holdings.map((h) => h.symbol)}
                isLoading={isSimulating}
                onRunTrades={handleRunTrades}
                onRunStress={handleRunStress}
                onRunRebalance={handleRunRebalance}
                onRunMonteCarlo={handleRunMonteCarlo}
              />
            ) : null}
          </CardContent>
        </Card>

        <div className="lg:col-span-2">
          {result ? (
            <div className="space-y-3">
              <div className="flex justify-end">
                <Button variant="outline" size="sm" onClick={() => setResult(null)}>
                  <RotateCcw className="h-3.5 w-3.5" /> Clear scenario
                </Button>
              </div>
              <ScenarioComparison result={result} />
            </div>
          ) : (
            <div className="flex h-full min-h-[320px] flex-col items-center justify-center rounded-lg border border-dashed border-border bg-surface/50 text-center">
              <FlaskConical className="h-8 w-8 text-ink-faint" />
              <p className="mt-3 text-sm font-medium text-ink">No simulation run yet</p>
              <p className="mt-1 max-w-sm text-sm text-ink-muted">
                Configure a What-If trade sequence, stress test, rebalancing target, or Monte Carlo simulation on the left to see C++ engine outputs here.
              </p>
            </div>
          )}
        </div>
      </div>
    </div>
  );
}
