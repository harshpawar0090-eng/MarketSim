import * as React from "react";
import { Plus, Trash2, Play } from "lucide-react";
import type { Instrument, Quote, OrderSide } from "@/types";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { Tabs, TabsList, TabsTrigger } from "@/components/ui/tabs";

export type ScenarioKind = "TRADE" | "STRESS" | "REBALANCE" | "MONTE_CARLO";

export interface TradeItem {
  symbol: string;
  side: OrderSide;
  qty: number;
  price: number;
}

export interface ShockItem {
  targetType: "SYMBOL" | "SECTOR" | "MARKET";
  symbol: string;
  sector: string;
  pct: number;
}

export interface ScenarioFormProps {
  instruments: Instrument[];
  quotes: Quote[];
  holdingsSymbols?: string[];
  isLoading?: boolean;
  onRunTrades: (trades: TradeItem[]) => void;
  onRunStress: (shocks: Array<{ symbol?: string; sector?: string; pct: number }>) => void;
  onRunRebalance: (targets: Record<string, number>) => void;
  onRunMonteCarlo: (sims: number, days: number, conf: number) => void;
}

const SECTORS = ["Technology", "Finance", "Energy", "Healthcare", "Consumer", "Industrial", "Materials", "Telecom", "Utilities"];

export function ScenarioForm({
  quotes,
  isLoading = false,
  onRunTrades,
  onRunStress,
  onRunRebalance,
  onRunMonteCarlo,
}: ScenarioFormProps) {
  const [kind, setKind] = React.useState<ScenarioKind>("TRADE");

  // Multi-Trade state
  const [trades, setTrades] = React.useState<TradeItem[]>([
    { symbol: "RELIANCE", side: "BUY", qty: 10, price: 2885.0 },
  ]);

  // Stress testing state
  const [shocks, setShocks] = React.useState<ShockItem[]>([
    { targetType: "MARKET", symbol: "", sector: "", pct: -10.0 },
  ]);

  // Rebalancing state
  const [rebalanceTargets, setRebalanceTargets] = React.useState<Array<{ symbol: string; weight: number }>>([
    { symbol: "RELIANCE", weight: 40.0 },
    { symbol: "TCS", weight: 30.0 },
    { symbol: "INFY", weight: 30.0 },
  ]);

  // Monte Carlo state
  const [mcSims, setMcSims] = React.useState("1000");
  const [mcDays, setMcDays] = React.useState("252");
  const [mcConf, setMcConf] = React.useState("0.95");

  function getLtp(sym: string): number {
    return quotes.find((q) => q.symbol === sym)?.ltp || 100.0;
  }

  function handleAddTrade() {
    setTrades([...trades, { symbol: "TCS", side: "BUY", qty: 10, price: getLtp("TCS") }]);
  }

  function handleRemoveTrade(idx: number) {
    if (trades.length <= 1) return;
    setTrades(trades.filter((_, i) => i !== idx));
  }

  function handleAddShock() {
    setShocks([...shocks, { targetType: "SECTOR", symbol: "", sector: "Technology", pct: -15.0 }]);
  }

  function handleRemoveShock(idx: number) {
    if (shocks.length <= 1) return;
    setShocks(shocks.filter((_, i) => i !== idx));
  }

  function handleAddTarget() {
    setRebalanceTargets([...rebalanceTargets, { symbol: "HDFCBANK", weight: 0.0 }]);
  }

  function handleRemoveTarget(idx: number) {
    if (rebalanceTargets.length <= 1) return;
    setRebalanceTargets(rebalanceTargets.filter((_, i) => i !== idx));
  }

  function handleRun() {
    if (kind === "TRADE") {
      onRunTrades(trades.filter((t) => t.qty > 0 && t.price > 0));
    } else if (kind === "STRESS") {
      const formattedShocks = shocks.map((s) => ({
        symbol: s.targetType === "SYMBOL" ? s.symbol : undefined,
        sector: s.targetType === "SECTOR" ? s.sector : undefined,
        pct: s.pct,
      }));
      onRunStress(formattedShocks);
    } else if (kind === "REBALANCE") {
      const targetsMap: Record<string, number> = {};
      rebalanceTargets.forEach((t) => {
        if (t.symbol && t.weight > 0) targetsMap[t.symbol] = t.weight;
      });
      onRunRebalance(targetsMap);
    } else if (kind === "MONTE_CARLO") {
      const sims = Number(mcSims) || 1000;
      const days = Number(mcDays) || 252;
      const conf = Number(mcConf) || 0.95;
      onRunMonteCarlo(sims, days, conf);
    }
  }

  const rebalanceSum = rebalanceTargets.reduce((sum, t) => sum + (t.weight || 0), 0);

  return (
    <div className="space-y-5">
      <div>
        <Label>Simulation Engine Mode</Label>
        <Tabs value={kind} onValueChange={(v) => setKind(v as ScenarioKind)}>
          <TabsList className="mt-1.5 grid grid-cols-2 gap-1 sm:grid-cols-4">
            <TabsTrigger value="TRADE" className="text-xs">What-If</TabsTrigger>
            <TabsTrigger value="STRESS" className="text-xs">Stress Test</TabsTrigger>
            <TabsTrigger value="REBALANCE" className="text-xs">Rebalance</TabsTrigger>
            <TabsTrigger value="MONTE_CARLO" className="text-xs">Monte Carlo</TabsTrigger>
          </TabsList>
        </Tabs>
      </div>

      {/* --- MULTI-TRADE WHAT-IF --- */}
      {kind === "TRADE" && (
        <div className="space-y-4">
          <div className="flex items-center justify-between">
            <Label>Hypothetical Trades ({trades.length})</Label>
            <Button variant="outline" size="sm" onClick={handleAddTrade} className="h-7 text-xs">
              <Plus className="mr-1 h-3 w-3" /> Add Trade
            </Button>
          </div>

          <div className="space-y-3">
            {trades.map((t, idx) => (
              <div key={idx} className="rounded-md border border-border bg-surface p-3 space-y-2.5">
                <div className="flex items-center justify-between">
                  <span className="text-xs font-semibold text-ink-muted">Trade #{idx + 1}</span>
                  {trades.length > 1 && (
                    <button onClick={() => handleRemoveTrade(idx)} className="text-ink-faint hover:text-negative">
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  )}
                </div>

                <div className="grid grid-cols-2 gap-2">
                  <div>
                    <Label className="text-[11px]">Symbol</Label>
                    <Input
                      value={t.symbol}
                      onChange={(e) => {
                        const newSym = e.target.value.toUpperCase();
                        const updated = [...trades];
                        updated[idx].symbol = newSym;
                        updated[idx].price = getLtp(newSym);
                        setTrades(updated);
                      }}
                      className="mt-1 h-8 text-xs font-mono font-semibold"
                    />
                  </div>
                  <div>
                    <Label className="text-[11px]">Side</Label>
                    <Tabs
                      value={t.side}
                      onValueChange={(v) => {
                        const updated = [...trades];
                        updated[idx].side = v as OrderSide;
                        setTrades(updated);
                      }}
                    >
                      <TabsList className="mt-1 grid grid-cols-2 h-8">
                        <TabsTrigger value="BUY" className="text-xs data-[state=active]:!text-positive">BUY</TabsTrigger>
                        <TabsTrigger value="SELL" className="text-xs data-[state=active]:!text-negative">SELL</TabsTrigger>
                      </TabsList>
                    </Tabs>
                  </div>
                </div>

                <div className="grid grid-cols-2 gap-2">
                  <div>
                    <Label className="text-[11px]">Quantity</Label>
                    <Input
                      type="number"
                      min={1}
                      value={t.qty}
                      onChange={(e) => {
                        const updated = [...trades];
                        updated[idx].qty = Number(e.target.value) || 0;
                        setTrades(updated);
                      }}
                      className="mt-1 h-8 text-xs font-mono"
                    />
                  </div>
                  <div>
                    <Label className="text-[11px]">Execution Price (₹)</Label>
                    <Input
                      type="number"
                      step="0.05"
                      value={t.price}
                      onChange={(e) => {
                        const updated = [...trades];
                        updated[idx].price = Number(e.target.value) || 0;
                        setTrades(updated);
                      }}
                      className="mt-1 h-8 text-xs font-mono"
                    />
                  </div>
                </div>
              </div>
            ))}
          </div>
        </div>
      )}

      {/* --- STRESS TESTING --- */}
      {kind === "STRESS" && (
        <div className="space-y-4">
          <div className="flex items-center justify-between">
            <Label>Price Shocks ({shocks.length})</Label>
            <Button variant="outline" size="sm" onClick={handleAddShock} className="h-7 text-xs">
              <Plus className="mr-1 h-3 w-3" /> Add Shock
            </Button>
          </div>

          <div className="space-y-3">
            {shocks.map((s, idx) => (
              <div key={idx} className="rounded-md border border-border bg-surface p-3 space-y-2.5">
                <div className="flex items-center justify-between">
                  <span className="text-xs font-semibold text-ink-muted">Shock #{idx + 1}</span>
                  {shocks.length > 1 && (
                    <button onClick={() => handleRemoveShock(idx)} className="text-ink-faint hover:text-negative">
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  )}
                </div>

                <div>
                  <Label className="text-[11px]">Target Scope</Label>
                  <Tabs
                    value={s.targetType}
                    onValueChange={(v) => {
                      const updated = [...shocks];
                      updated[idx].targetType = v as "SYMBOL" | "SECTOR" | "MARKET";
                      setShocks(updated);
                    }}
                  >
                    <TabsList className="mt-1 grid grid-cols-3 h-8">
                      <TabsTrigger value="MARKET" className="text-xs">Market-Wide</TabsTrigger>
                      <TabsTrigger value="SECTOR" className="text-xs">Sector</TabsTrigger>
                      <TabsTrigger value="SYMBOL" className="text-xs">Stock</TabsTrigger>
                    </TabsList>
                  </Tabs>
                </div>

                {s.targetType === "SYMBOL" && (
                  <div>
                    <Label className="text-[11px]">Symbol</Label>
                    <Input
                      value={s.symbol}
                      placeholder="e.g. RELIANCE"
                      onChange={(e) => {
                        const updated = [...shocks];
                        updated[idx].symbol = e.target.value.toUpperCase();
                        setShocks(updated);
                      }}
                      className="mt-1 h-8 text-xs font-mono"
                    />
                  </div>
                )}

                {s.targetType === "SECTOR" && (
                  <div>
                    <Label className="text-[11px]">Sector</Label>
                    <select
                      value={s.sector}
                      onChange={(e) => {
                        const updated = [...shocks];
                        updated[idx].sector = e.target.value;
                        setShocks(updated);
                      }}
                      className="mt-1 h-8 w-full rounded-md border border-border bg-surface px-2 text-xs font-medium text-ink"
                    >
                      {SECTORS.map((sec) => (
                        <option key={sec} value={sec}>{sec}</option>
                      ))}
                    </select>
                  </div>
                )}

                <div>
                  <Label className="text-[11px]">Percentage Shock (%)</Label>
                  <Input
                    type="number"
                    step="0.5"
                    value={s.pct}
                    onChange={(e) => {
                      const updated = [...shocks];
                      updated[idx].pct = Number(e.target.value) || 0;
                      setShocks(updated);
                    }}
                    className="mt-1 h-8 text-xs font-mono"
                  />
                  <span className="text-[10px] text-ink-faint">Negative = price drop (e.g. -20%)</span>
                </div>
              </div>
            ))}
          </div>
        </div>
      )}

      {/* --- PORTFOLIO REBALANCING --- */}
      {kind === "REBALANCE" && (
        <div className="space-y-4">
          <div className="flex items-center justify-between">
            <div>
              <Label>Target Weights (% of Portfolio)</Label>
              <p className={`text-xs ${Math.abs(rebalanceSum - 100) < 0.1 ? "text-positive" : "text-negative"}`}>
                Sum: {rebalanceSum.toFixed(1)}% / 100%
              </p>
            </div>
            <Button variant="outline" size="sm" onClick={handleAddTarget} className="h-7 text-xs">
              <Plus className="mr-1 h-3 w-3" /> Add Symbol
            </Button>
          </div>

          <div className="space-y-2">
            {rebalanceTargets.map((t, idx) => (
              <div key={idx} className="flex items-center gap-2">
                <Input
                  value={t.symbol}
                  onChange={(e) => {
                    const updated = [...rebalanceTargets];
                    updated[idx].symbol = e.target.value.toUpperCase();
                    setRebalanceTargets(updated);
                  }}
                  className="h-8 w-32 font-mono text-xs font-semibold"
                />
                <Input
                  type="number"
                  min={0}
                  max={100}
                  step="1"
                  value={t.weight}
                  onChange={(e) => {
                    const updated = [...rebalanceTargets];
                    updated[idx].weight = Number(e.target.value) || 0;
                    setRebalanceTargets(updated);
                  }}
                  className="h-8 font-mono text-xs"
                />
                <span className="text-xs text-ink-muted">%</span>
                {rebalanceTargets.length > 1 && (
                  <button onClick={() => handleRemoveTarget(idx)} className="text-ink-faint hover:text-negative">
                    <Trash2 className="h-3.5 w-3.5" />
                  </button>
                )}
              </div>
            ))}
          </div>
        </div>
      )}

      {/* --- MONTE CARLO --- */}
      {kind === "MONTE_CARLO" && (
        <div className="space-y-3.5">
          <div>
            <Label htmlFor="mc-sims">Simulations (Paths)</Label>
            <Input id="mc-sims" type="number" min={100} max={5000} value={mcSims} onChange={(e) => setMcSims(e.target.value)} className="mt-1 h-8 text-xs font-mono" />
            <p className="mt-1 text-[10px] text-ink-faint">Range: 100 to 5,000 runs (bounded for memory)</p>
          </div>
          <div>
            <Label htmlFor="mc-days">Time Horizon (Trading Days)</Label>
            <Input id="mc-days" type="number" min={10} max={1260} value={mcDays} onChange={(e) => setMcDays(e.target.value)} className="mt-1 h-8 text-xs font-mono" />
            <p className="mt-1 text-[10px] text-ink-faint">252 days ~ 1 year</p>
          </div>
          <div>
            <Label htmlFor="mc-conf">Confidence Level</Label>
            <select
              id="mc-conf"
              value={mcConf}
              onChange={(e) => setMcConf(e.target.value)}
              className="mt-1 h-8 w-full rounded-md border border-border bg-surface px-2 text-xs font-medium text-ink"
            >
              <option value="0.95">95% Confidence (Standard VaR)</option>
              <option value="0.99">99% Confidence (Basel Extreme Tail)</option>
              <option value="0.90">90% Confidence</option>
            </select>
          </div>
        </div>
      )}

      <Button
        className="w-full"
        size="lg"
        disabled={isLoading || (kind === "REBALANCE" && Math.abs(rebalanceSum - 100) > 1.0)}
        onClick={handleRun}
      >
        <Play className="mr-1.5 h-4 w-4" />
        {isLoading ? "Running Simulation..." : "Run C++ Simulation"}
      </Button>
    </div>
  );
}
