import * as React from "react";
import { Search, Play, Loader2 } from "lucide-react";
import type { Instrument, StrategyDefinition, BacktestConfig } from "@/types";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { Button } from "@/components/ui/button";

interface BacktestConfigFormProps {
  instruments: Instrument[];
  strategies: StrategyDefinition[];
  isRunning: boolean;
  onRun: (config: BacktestConfig) => void;
}

function defaultStartDate(): string {
  const d = new Date();
  d.setFullYear(d.getFullYear() - 1);
  return d.toISOString().slice(0, 10);
}
function defaultEndDate(): string {
  return new Date().toISOString().slice(0, 10);
}

export function BacktestConfigForm({ instruments, strategies, isRunning, onRun }: BacktestConfigFormProps) {
  const [query, setQuery] = React.useState("");
  const [symbol, setSymbol] = React.useState(instruments[0]?.symbol ?? "");
  const [strategyId, setStrategyId] = React.useState(strategies[0]?.id ?? "");
  const [startDate, setStartDate] = React.useState(defaultStartDate());
  const [endDate, setEndDate] = React.useState(defaultEndDate());
  const [initialCapital, setInitialCapital] = React.useState("100000");
  const [benchmarkSymbol, setBenchmarkSymbol] = React.useState("NIFTY50");
  const [paramValues, setParamValues] = React.useState<Record<string, string>>({});
  const [formError, setFormError] = React.useState<string | null>(null);

  const strategy = strategies.find((s) => s.id === strategyId);

  const results = React.useMemo(() => {
    const q = query.trim().toUpperCase();
    if (!q) return [];
    return instruments.filter((i) => i.symbol.includes(q) || i.name.toUpperCase().includes(q)).slice(0, 6);
  }, [query, instruments]);

  React.useEffect(() => {
    if (!strategy) return;
    setParamValues((prev) => {
      const next = { ...prev };
      strategy.parameters.forEach((p) => {
        if (!(p.key in next)) next[p.key] = String(p.defaultValue);
      });
      return next;
    });
  }, [strategy]);

  function validate(): string | null {
    if (!symbol) return "Choose an instrument to backtest.";
    if (!strategyId) return "Choose a strategy.";
    if (!startDate || !endDate) return "Choose a start and end date.";
    if (new Date(startDate) >= new Date(endDate)) return "The start date must be before the end date.";
    const capital = Number(initialCapital);
    if (!Number.isFinite(capital) || capital <= 0) return "Enter a valid initial capital amount.";
    return null;
  }

  function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    const error = validate();
    setFormError(error);
    if (error) return;

    const parameters: Record<string, number | string> = {};
    strategy?.parameters.forEach((p) => {
      const raw = paramValues[p.key] ?? String(p.defaultValue);
      parameters[p.key] = p.type === "number" ? Number(raw) : raw;
    });

    onRun({
      symbol,
      strategyId,
      startDate,
      endDate,
      initialCapital: Number(initialCapital),
      benchmarkSymbol: benchmarkSymbol || undefined,
      parameters,
    });
  }

  return (
    <form onSubmit={handleSubmit} className="space-y-5">
      <div className="relative">
        <Label htmlFor="bt-symbol">Instrument</Label>
        <div className="relative mt-1.5">
          <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
          <Input
            id="bt-symbol"
            value={query || symbol}
            onFocus={() => setQuery(symbol)}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search NSE symbol..."
            className="pl-9"
          />
        </div>
        {results.length > 0 && (
          <div className="absolute z-20 mt-1 w-full rounded-md border border-border bg-surface shadow-popover">
            {results.map((i) => (
              <button
                key={i.symbol}
                type="button"
                onClick={() => {
                  setSymbol(i.symbol);
                  setQuery("");
                }}
                className="flex w-full items-center justify-between px-3 py-2 text-left text-sm hover:bg-primary/[0.05]"
              >
                <span className="font-semibold text-ink">{i.symbol}</span>
                <span className="truncate text-xs text-ink-faint">{i.name}</span>
              </button>
            ))}
          </div>
        )}
      </div>

      <div className="grid grid-cols-2 gap-3">
        <div>
          <Label htmlFor="bt-start">Start date</Label>
          <Input id="bt-start" type="date" value={startDate} onChange={(e) => setStartDate(e.target.value)} className="mt-1.5" />
        </div>
        <div>
          <Label htmlFor="bt-end">End date</Label>
          <Input id="bt-end" type="date" value={endDate} onChange={(e) => setEndDate(e.target.value)} className="mt-1.5" />
        </div>
      </div>

      <div>
        <Label htmlFor="bt-strategy">Strategy</Label>
        <select
          id="bt-strategy"
          value={strategyId}
          onChange={(e) => setStrategyId(e.target.value)}
          className="mt-1.5 h-10 w-full rounded-md border border-border bg-surface px-3 text-sm text-ink focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
        >
          {strategies.map((s) => (
            <option key={s.id} value={s.id}>{s.name}</option>
          ))}
        </select>
        {strategy && <p className="mt-1.5 text-xs text-ink-faint">{strategy.description}</p>}
      </div>

      {strategy && strategy.parameters.length > 0 && (
        <div className="grid grid-cols-2 gap-3">
          {strategy.parameters.map((p) => (
            <div key={p.key}>
              <Label htmlFor={`bt-param-${p.key}`}>{p.label}</Label>
              {p.type === "select" ? (
                <select
                  id={`bt-param-${p.key}`}
                  value={paramValues[p.key] ?? String(p.defaultValue)}
                  onChange={(e) => setParamValues((prev) => ({ ...prev, [p.key]: e.target.value }))}
                  className="mt-1.5 h-10 w-full rounded-md border border-border bg-surface px-3 text-sm text-ink"
                >
                  {p.options?.map((opt) => (
                    <option key={opt.value} value={opt.value}>{opt.label}</option>
                  ))}
                </select>
              ) : (
                <Input
                  id={`bt-param-${p.key}`}
                  type="number"
                  min={p.min}
                  max={p.max}
                  step={p.step ?? 1}
                  value={paramValues[p.key] ?? String(p.defaultValue)}
                  onChange={(e) => setParamValues((prev) => ({ ...prev, [p.key]: e.target.value }))}
                  className="mt-1.5"
                />
              )}
            </div>
          ))}
        </div>
      )}

      <div className="grid grid-cols-2 gap-3">
        <div>
          <Label htmlFor="bt-capital">Initial capital (₹)</Label>
          <Input id="bt-capital" type="number" min={1000} step={1000} value={initialCapital} onChange={(e) => setInitialCapital(e.target.value)} className="mt-1.5" />
        </div>
        <div>
          <Label htmlFor="bt-benchmark">Benchmark (optional)</Label>
          <Input id="bt-benchmark" value={benchmarkSymbol} onChange={(e) => setBenchmarkSymbol(e.target.value)} placeholder="e.g. NIFTY50" className="mt-1.5" />
        </div>
      </div>

      {formError && (
        <div role="alert" className="rounded-md border border-negative/30 bg-negative-bg px-3 py-2.5 text-xs text-negative">
          {formError}
        </div>
      )}

      <Button type="submit" className="w-full" size="lg" disabled={isRunning}>
        {isRunning ? <Loader2 className="h-4 w-4 animate-spin" /> : <Play className="h-4 w-4" />}
        {isRunning ? "Running backtest..." : "Run Backtest"}
      </Button>
    </form>
  );
}
