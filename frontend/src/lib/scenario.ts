// What-If Scenario Lab — pure, isolated calculations only.
//
// This NEVER touches the real session store (src/data/store.ts) or calls OrdersApi. A scenario
// is a hypothetical: "what would my portfolio look like if I bought/sold X, or if Y moved by Z%".
// It is described in the UI as a portfolio impact sandbox, not a prediction, a digital twin, or
// investment advice (per DECISIONS.md D-014: conservative terminology, no novelty claims).

import type { Holding, PortfolioSummary } from "@/types";

export interface ScenarioTradeInput {
  kind: "TRADE";
  symbol: string;
  side: "BUY" | "SELL";
  quantity: number;
  price: number;
}

export interface ScenarioShockInput {
  kind: "PRICE_SHOCK";
  symbol: string;
  shockPercent: number; // e.g. -10 for a hypothetical 10% drop
}

export type ScenarioInput = ScenarioTradeInput | ScenarioShockInput;

export interface ScenarioSnapshot {
  cashBalance: number;
  investedAmount: number;
  holdingsValue: number;
  totalValue: number;
  totalPnl: number;
  totalPnlPercent: number;
  holdings: Holding[];
}

function snapshotFrom(cashBalance: number, holdings: Holding[]): ScenarioSnapshot {
  const investedAmount = holdings.reduce((sum, h) => sum + h.investedValue, 0);
  const holdingsValue = holdings.reduce((sum, h) => sum + h.currentValue, 0);
  const totalPnl = holdingsValue - investedAmount;
  return {
    cashBalance: +cashBalance.toFixed(2),
    investedAmount: +investedAmount.toFixed(2),
    holdingsValue: +holdingsValue.toFixed(2),
    totalValue: +(cashBalance + holdingsValue).toFixed(2),
    totalPnl: +totalPnl.toFixed(2),
    totalPnlPercent: investedAmount ? +((totalPnl / investedAmount) * 100).toFixed(2) : 0,
    holdings,
  };
}

export interface ScenarioResult {
  before: ScenarioSnapshot;
  after: ScenarioSnapshot;
  note: string;
}

const CHARGE_RATE = 0.0015;

export function runScenario(
  input: ScenarioInput,
  currentCash: number,
  currentHoldings: Holding[]
): ScenarioResult {
  const before = snapshotFrom(currentCash, currentHoldings.map((h) => ({ ...h })));
  const workingHoldings = currentHoldings.map((h) => ({ ...h }));
  let workingCash = currentCash;
  let note = "";

  if (input.kind === "TRADE") {
    const { symbol, side, quantity, price } = input;
    const value = quantity * price;
    const charges = value * CHARGE_RATE;
    const existingIdx = workingHoldings.findIndex((h) => h.symbol === symbol);

    if (side === "BUY") {
      workingCash -= value + charges;
      if (existingIdx >= 0) {
        const existing = workingHoldings[existingIdx];
        const totalQty = existing.quantity + quantity;
        const totalCost = existing.avgPrice * existing.quantity + value;
        existing.avgPrice = +(totalCost / totalQty).toFixed(2);
        existing.quantity = totalQty;
        existing.investedValue = +(existing.avgPrice * totalQty).toFixed(2);
        existing.currentValue = +(existing.ltp * totalQty).toFixed(2);
        existing.pnl = +(existing.currentValue - existing.investedValue).toFixed(2);
      } else {
        workingHoldings.push({
          symbol, quantity, avgPrice: price, ltp: price,
          investedValue: +value.toFixed(2), currentValue: +value.toFixed(2),
          pnl: 0, pnlPercent: 0, dayChangePercent: 0,
          sector: currentHoldings.find((h) => h.symbol === symbol)?.sector ?? "Other",
          side: "LONG",
        });
      }
      note = `Hypothetical: buying ${quantity} ${symbol} at ${price.toFixed(2)} would cost about ₹${(value + charges).toFixed(2)} including simulated charges.`;
    } else {
      const existing = workingHoldings[existingIdx];
      const availableQty = existing?.quantity ?? 0;
      const sellQty = Math.min(quantity, availableQty);
      workingCash += sellQty * price - sellQty * price * CHARGE_RATE;
      if (existing) {
        existing.quantity -= sellQty;
        existing.investedValue = +(existing.avgPrice * existing.quantity).toFixed(2);
        existing.currentValue = +(existing.ltp * existing.quantity).toFixed(2);
        existing.pnl = +(existing.currentValue - existing.investedValue).toFixed(2);
        if (existing.quantity <= 0) workingHoldings.splice(existingIdx, 1);
      }
      note = sellQty < quantity
        ? `Hypothetical: you asked to sell ${quantity} ${symbol}, but only ${availableQty} are held — the scenario sells ${sellQty}.`
        : `Hypothetical: selling ${sellQty} ${symbol} at ${price.toFixed(2)} would release about ₹${(sellQty * price).toFixed(2)} in cash.`;
    }
  } else {
    const { symbol, shockPercent } = input;
    const holding = workingHoldings.find((h) => h.symbol === symbol);
    if (holding) {
      holding.ltp = +(holding.ltp * (1 + shockPercent / 100)).toFixed(2);
      holding.currentValue = +(holding.ltp * holding.quantity).toFixed(2);
      holding.pnl = +(holding.currentValue - holding.investedValue).toFixed(2);
      holding.pnlPercent = holding.investedValue ? +((holding.pnl / holding.investedValue) * 100).toFixed(2) : 0;
      note = `Hypothetical: if ${symbol} moved ${shockPercent >= 0 ? "+" : ""}${shockPercent}% from its current price, your portfolio value would change as shown below. No real price has moved.`;
    } else {
      note = `${symbol} is not currently held, so a price shock has no portfolio impact in this scenario.`;
    }
  }

  const after = snapshotFrom(workingCash, workingHoldings);
  return { before, after, note };
}

export function summaryDelta(before: ScenarioSnapshot, after: ScenarioSnapshot): Partial<PortfolioSummary> {
  return {
    totalValue: +(after.totalValue - before.totalValue).toFixed(2),
    cashBalance: +(after.cashBalance - before.cashBalance).toFixed(2),
    totalPnl: +(after.totalPnl - before.totalPnl).toFixed(2),
  };
}
