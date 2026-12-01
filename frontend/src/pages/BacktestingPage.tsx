import * as React from "react";
import { History } from "lucide-react";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi } from "@/services/api";
import { BacktestApi } from "@/services/backtestApi";
import type { BacktestConfig, BacktestResult } from "@/types";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { BacktestConfigForm } from "@/components/backtesting/BacktestConfigForm";
import { BacktestResults } from "@/components/backtesting/BacktestResults";
import { BacktestUnavailableNotice } from "@/components/backtesting/BacktestUnavailableNotice";

type RunState =
  | { status: "idle" }
  | { status: "running" }
  | { status: "error"; message: string }
  | { status: "success"; result: BacktestResult };

export function BacktestingPage() {
  const instruments = useAsync(() => MarketApi.getInstruments(), []);
  const strategies = useAsync(() => BacktestApi.getStrategies(), []);
  const [lastConfig, setLastConfig] = React.useState<BacktestConfig | null>(null);
  const [runState, setRunState] = React.useState<RunState>({ status: "idle" });

  async function handleRun(config: BacktestConfig) {
    setLastConfig(config);
    setRunState({ status: "running" });
    try {
      const result = await BacktestApi.run(config);
      setRunState({ status: "success", result });
    } catch (e) {
      setRunState({ status: "error", message: e instanceof Error ? e.message : "The backtest could not be run." });
    }
  }

  function retry() {
    if (lastConfig) handleRun(lastConfig);
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Backtesting</h1>
        <p className="text-sm text-ink-muted">
          Configure and run a strategy against historical NSE price data via the C++ BacktestEngine.
        </p>
      </div>

      <div className="flex items-start gap-2.5 rounded-md border border-secondary/30 bg-secondary/5 px-4 py-3 text-xs text-ink-muted">
        <History className="mt-0.5 h-4 w-4 shrink-0 text-secondary" />
        <span>
          This screen calls the real backtesting backend only — it never runs a second, JavaScript strategy
          engine in the browser. If the backend isn't configured or reachable, that is shown explicitly below
          instead of a fabricated result.
        </span>
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-3">
        <Card className="lg:col-span-1 h-fit">
          <CardHeader>
            <CardTitle>Configuration</CardTitle>
          </CardHeader>
          <CardContent>
            {instruments.isLoading || strategies.isLoading ? (
              <div className="h-64 animate-pulse rounded-md bg-ink/[0.03]" />
            ) : instruments.data && strategies.data ? (
              <BacktestConfigForm
                instruments={instruments.data}
                strategies={strategies.data}
                isRunning={runState.status === "running"}
                onRun={handleRun}
              />
            ) : null}
          </CardContent>
        </Card>

        <div className="lg:col-span-2">
          {runState.status === "idle" && (
            <div className="flex h-full min-h-[320px] flex-col items-center justify-center rounded-lg border border-dashed border-border bg-surface/50 text-center">
              <History className="h-8 w-8 text-ink-faint" />
              <p className="mt-3 text-sm font-medium text-ink">No backtest run yet</p>
              <p className="mt-1 max-w-sm text-sm text-ink-muted">
                Configure an instrument, date range and strategy on the left, then run it.
              </p>
            </div>
          )}
          {runState.status === "running" && (
            <div className="flex h-full min-h-[320px] flex-col items-center justify-center rounded-lg border border-border bg-surface text-center">
              <div className="h-8 w-8 animate-spin rounded-full border-2 border-primary/30 border-t-primary" />
              <p className="mt-3 text-sm font-medium text-ink">Running backtest against the backend...</p>
            </div>
          )}
          {runState.status === "error" && <BacktestUnavailableNotice message={runState.message} onRetry={retry} />}
          {runState.status === "success" && <BacktestResults result={runState.result} />}
        </div>
      </div>
    </div>
  );
}
