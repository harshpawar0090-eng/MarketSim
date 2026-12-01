// Core domain types shared across the app and the future API layer.
// These mirror concepts in the C++ backend (Market, Portfolio, Execution, Risk, Analytics)
// without depending on its implementation.

export type DataMode = "synthetic" | "historical" | "live";

export interface Instrument {
  symbol: string;
  name: string;
  sector: string;
  exchange: "NSE" | "BSE";
  isin?: string;
}

export interface Quote {
  symbol: string;
  ltp: number;
  prevClose: number;
  change: number;
  changePercent: number;
  open: number;
  high: number;
  low: number;
  volume: number;
  avgPrice?: number;
  dayHigh52: number;
  dayLow52: number;
  bid?: number;
  ask?: number;
  marketCapCr?: number;
  peRatio?: number;
  updatedAt: string;
  hasLiveQuote?: boolean;
  isStale?: boolean;
  isSynthetic?: boolean;
  dataMode?: string;
  source?: string;
  lastQuoteAt?: number;
  diagnosticReason?: string;
}

export type ChartTimeframe = "1D" | "1W" | "1M" | "3M" | "6M" | "1Y" | "MAX";

export interface CandleResponse {
  symbol: string;
  exchange: string;
  timeframe: ChartTimeframe;
  interval: string;
  dataMode: string;
  source: string;
  available: boolean;
  reason: string;
  candles: OhlcBar[];
}

export interface IndexQuote {
  code: string;
  name: string;
  value: number;
  change: number;
  changePercent: number;
  dayHigh: number;
  dayLow: number;
  hasLiveQuote?: boolean;
  isSimulatedBenchmark?: boolean;
}

export interface OhlcBar {
  time: number; // unix seconds
  open: number;
  high: number;
  low: number;
  close: number;
  volume: number;
}

export type OrderSide = "BUY" | "SELL";
export type OrderType = "MARKET" | "LIMIT" | "STOP" | "STOP_LIMIT" | "STOP_LOSS" | "TAKE_PROFIT";
export type OrderStatus = "PENDING" | "OPEN" | "PARTIALLY_FILLED" | "FILLED" | "CANCELLED" | "REJECTED" | "TRIGGERED";
export type ProductType = "DELIVERY" | "INTRADAY";

export interface OrderRecord {
  id: string;
  symbol: string;
  side: OrderSide;
  type: OrderType;
  product: ProductType;
  quantity: number;
  filledQuantity: number;
  limitPrice?: number;
  triggerPrice?: number;
  status: OrderStatus;
  placedAt: string;
  updatedAt: string;
  avgFillPrice?: number;
}

export interface TradeRecord {
  id: string;
  orderId: string;
  symbol: string;
  side: OrderSide;
  quantity: number;
  price: number;
  value: number;
  charges: number;
  executedAt: string;
}

export interface Holding {
  symbol: string;
  quantity: number;
  avgPrice: number;
  ltp: number;
  investedValue: number;
  currentValue: number;
  pnl: number;
  pnlPercent: number;
  dayChangePercent: number | null;
  sector: string;
  side: "LONG" | "SHORT";
}

export interface PortfolioSummary {
  totalValue: number;
  investedAmount: number;
  cashBalance: number; // unreserved cash available to place new orders
  totalCashBalance: number; // cash including funds reserved by open buy limit orders
  reservedCash: number;
  realisedPnl: number;
  unrealisedPnl: number;
  totalPnl: number;
  totalPnlPercent: number;
  dayPnl: number;
  dayPnlPercent: number;
  marginUsed: number;
  marginAvailable: number;
}

export interface SectorAllocation {
  sector: string;
  value: number;
  percent: number;
}

export interface WatchlistItem {
  symbol: string;
}

export interface Watchlist {
  id: string;
  name: string;
  items: WatchlistItem[];
}

export interface PortfolioHistoryPoint {
  date: string;
  value: number;
  invested: number;
}

export interface User {
  id: string;
  username: string;
  displayName: string;
  accountCreatedAt: string;
}

export interface RiskWarning {
  id: string;
  severity: "LOW" | "MEDIUM" | "HIGH";
  message: string;
}

export interface SectorPerformance {
  sector: string;
  changePercent: number;
  advances: number;
  declines: number;
}

export interface CompanyProfile {
  symbol: string;
  description: string;
  sector: string;
  industry: string;
  founded: number;
  employees: number;
  website: string;
  marketCapCr: number;
  peRatio: number;
  week52High: number;
  week52Low: number;
}

// Inputs the trading context passes to the mock order-placement service.
export interface PlaceOrderInput {
  symbol: string;
  side: OrderSide;
  type: Extract<OrderType, "MARKET" | "LIMIT">;
  product: ProductType;
  quantity: number;
  limitPrice?: number;
  idempotencyKey?: string;
}

export interface PlaceOrderResult {
  order: OrderRecord;
  trade?: TradeRecord;
}

export interface CreateWatchlistInput {
  name: string;
}

// --- Stage 5: Backtesting -----------------------------------------------------------------
// These types describe the request/response contract for the real C++ BacktestEngine /
// HistoricalData modules once they are exposed over REST (cpp-httplib). The frontend never
// computes a backtest itself — see src/services/backtestApi.ts.

export type StrategyParamType = "number" | "select";

export interface StrategyParamOption {
  label: string;
  value: string;
}

export interface StrategyParamDef {
  key: string;
  label: string;
  type: StrategyParamType;
  defaultValue: number | string;
  min?: number;
  max?: number;
  step?: number;
  options?: StrategyParamOption[];
  help?: string;
}

export interface StrategyDefinition {
  id: string;
  name: string;
  description: string;
  parameters: StrategyParamDef[];
}

export interface BacktestConfig {
  symbol: string;
  strategyId: string;
  startDate: string; // YYYY-MM-DD
  endDate: string; // YYYY-MM-DD
  initialCapital: number;
  benchmarkSymbol?: string;
  parameters: Record<string, number | string>;
}

export interface BacktestEquityPoint {
  date: string;
  equity: number;
  benchmarkEquity?: number;
}

export interface BacktestDrawdownPoint {
  date: string;
  drawdownPercent: number;
}

export interface BacktestTradeRecord {
  id: string;
  symbol: string;
  side: OrderSide;
  quantity: number;
  entryDate: string;
  entryPrice: number;
  exitDate?: string;
  exitPrice?: number;
  pnl?: number;
  pnlPercent?: number;
}

export interface BacktestSummary {
  totalReturnPercent: number;
  cagrPercent: number;
  maxDrawdownPercent: number;
  sharpeRatio: number;
  winRatePercent: number;
  totalTrades: number;
  finalEquity: number;
  benchmarkReturnPercent?: number;
}

export interface BacktestResult {
  config: BacktestConfig;
  summary: BacktestSummary;
  equityCurve: BacktestEquityPoint[];
  drawdownCurve: BacktestDrawdownPoint[];
  trades: BacktestTradeRecord[];
}

// --- Stage 5: Settings ---------------------------------------------------------------------
// Preferences with no corresponding backend endpoint yet are explicitly local-only and are
// persisted to localStorage (see src/context/PreferencesContext.tsx), never presented as if
// they were synced to the C++ backend/SQLite.

export interface TradingPreferences {
  defaultOrderType: Extract<OrderType, "MARKET" | "LIMIT">;
  defaultProduct: ProductType;
  skipOrderConfirmation: boolean;
}

export interface MarketDataPreferences {
  preferredDataMode: DataMode;
  autoRefreshQuotes: boolean;
  refreshIntervalSeconds: number;
}

export interface ApplicationPreferences {
  notificationsEnabled: boolean;
  compactTables: boolean;
}

export interface UserPreferences {
  trading: TradingPreferences;
  marketData: MarketDataPreferences;
  application: ApplicationPreferences;
}
