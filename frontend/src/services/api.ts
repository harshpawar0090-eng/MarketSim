// Typed service layer. Every call returns a Promise so it can be replaced with
// fetch() / WebSocket calls against the MarketSim C++ HTTP API (cpp-httplib + SQLite)
// without changing any component.
//
// Automatically connects to the C++ backend when authenticated, with graceful
// fallback to client-side mock store when unauthenticated or offline.

import {
  QUOTES, INDEX_QUOTES, RISK_WARNINGS,
  generateOhlcHistory, getQuote, getCompanyProfile, advanceSyntheticMarketQuotes,
} from "@/data/mockData";
import { apiFetch, getStoredToken, storeToken, clearToken } from "@/lib/apiClient";
import { INSTRUMENTS } from "@/data/instruments";
import {
  sessionStore, nextOrderId, nextTradeId, nextWatchlistId, sectorOf, computeSummary, recomputeAllHoldings,
  persistSessionStore, recordPortfolioSnapshot, getAvailableCash, getReservedCash, getReservedSellQuantity,
  remainingQuantity,
} from "@/data/store";
import type {
  Quote, IndexQuote, Instrument, OhlcBar, CandleResponse, ChartTimeframe, OrderRecord, TradeRecord,
  Holding, PortfolioSummary, SectorAllocation, Watchlist, PortfolioHistoryPoint,
  User, RiskWarning, DataMode, SectorPerformance, CompanyProfile,
  PlaceOrderInput, PlaceOrderResult, CreateWatchlistInput, OrderStatus, OrderSide, OrderType,
} from "@/types";

const LATENCY_MS = 260;

function delay<T>(value: T, ms = LATENCY_MS): Promise<T> {
  return new Promise((resolve) => setTimeout(() => resolve(value), ms));
}
function fail(message: string, ms = 180): Promise<never> {
  return new Promise((_, reject) => setTimeout(() => reject(new Error(message)), ms));
}

export interface LoginCredentials {
  username: string;
  password: string;
}

export const AuthApi = {
  async login(credentials: LoginCredentials): Promise<User> {
    const data = await apiFetch<{
      token: string;
      expires_at: number;
      user: { id: number; username: string; email?: string };
    }>('/api/v1/auth/login', {
      method: 'POST',
      body: JSON.stringify({ username: credentials.username, password: credentials.password }),
    });
    storeToken(data.token);
    // Fetch full profile for created_at
    let accountCreatedAt = new Date().toISOString();
    try {
      const me = await apiFetch<{ id: number; username: string; email: string; created_at: number; is_active: boolean }>(
        '/api/v1/auth/me',
        {},
        data.token
      );
      accountCreatedAt = new Date(me.created_at * 1000).toISOString();
    } catch {
      // non-fatal
    }
    return {
      id: String(data.user.id),
      username: data.user.username,
      displayName: data.user.username,
      accountCreatedAt,
    };
  },
  async logout(): Promise<void> {
    const token = getStoredToken();
    if (token) {
      await apiFetch<{ status: string }>('/api/v1/auth/logout', { method: 'POST' }, token).catch(() => {});
    }
    clearToken();
  },
};

export interface MarketLiveStatus {
  live_connected: boolean;
  credentials_configured: boolean;
  provider_status: string;
  connection_state?: string;
  worker_running?: boolean;
  auth_succeeded?: boolean;
  ws_connected?: boolean;
  subscriptions_established?: boolean;
  last_heartbeat_at?: number;
  last_quote_at?: number;
  feed_age_sec?: number;
  is_feed_stale?: boolean;
  quotes_actively_receiving?: boolean;
  data_mode: "SYNTHETIC" | "LIVE" | "HISTORICAL";
  pipeline_total_accepted: number;
  pipeline_total_ingested: number;
  pipeline_total_rejected: number;
  pipeline_total_stale: number;
  pipeline_total_rejected_stale?: number;
  pipeline_total_rejected_duplicate?: number;
  subscribed_symbols_count?: number;
  subscribed_stocks_count?: number;
  subscribed_indices_count?: number;
  resolved_subscriptions_count?: number;
  session_state?: string;
  is_trading_allowed?: boolean;
  diagnostic_reason?: string;
}

export const MarketApi = {
  async getLiveStatus(): Promise<MarketLiveStatus> {
    try {
      const data = await apiFetch<MarketLiveStatus>('/api/v1/market/live-status');
      if (data && typeof data.live_connected === 'boolean') {
        return data;
      }
    } catch {
      // fallback
    }
    return {
      live_connected: false,
      credentials_configured: false,
      provider_status: "Unavailable",
      data_mode: "SYNTHETIC",
      pipeline_total_accepted: 0,
      pipeline_total_ingested: 0,
      pipeline_total_rejected: 0,
      pipeline_total_stale: 0,
    };
  },

  async getIndices(): Promise<IndexQuote[]> {
    try {
      const data = await apiFetch<Array<{
        code: string;
        name: string;
        value: number;
        change: number;
        change_percent: number;
        day_high: number;
        day_low: number;
        has_live_quote?: boolean;
        is_simulated_benchmark?: boolean;
      }>>('/api/v1/market/indices');

      if (Array.isArray(data) && data.length > 0) {
        return data.map((idx) => ({
          code: idx.code,
          name: idx.name,
          value: idx.value,
          change: idx.change,
          changePercent: idx.change_percent,
          dayHigh: idx.day_high,
          dayLow: idx.day_low,
          hasLiveQuote: idx.has_live_quote,
          isSimulatedBenchmark: idx.is_simulated_benchmark,
        }));
      }
    } catch {
      // If backend unavailable, check mode: only fall back to mock in SYNTHETIC mode.
      // In LIVE mode, return empty to prevent hardcoded values being displayed as genuine.
    }
    // Determine data mode: if backend is reachable and says LIVE, return empty.
    // Otherwise return mock indices so the UI still works in SYNTHETIC / unauthenticated mode.
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') return [];
    } catch {
      // backend unreachable — treat as SYNTHETIC
    }
    return delay(INDEX_QUOTES);
  },

  async getInstruments(): Promise<Instrument[]> {
    try {
      const data = await apiFetch<Array<{
        symbol: string;
        name: string;
        sector: string;
        exchange: string;
      }>>('/api/v1/market/stocks');
      if (Array.isArray(data) && data.length > 0) {
        return data.map((s) => ({
          symbol: s.symbol,
          name: s.name || s.symbol,
          sector: s.sector || "Other",
          exchange: (s.exchange === "BSE" ? "BSE" : "NSE") as "NSE" | "BSE",
        }));
      }
    } catch {
      // Check mode before fallback
    }
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') return [];
    } catch {
      // backend unreachable
    }
    return delay(INSTRUMENTS);
  },

  async getQuotes(): Promise<Quote[]> {
    try {
      const data = await apiFetch<Array<{
        symbol: string;
        name: string;
        sector: string;
        exchange: string;
        ltp: number;
        prev_close: number;
        change: number;
        change_percent: number;
        open?: number;
        high?: number;
        low?: number;
        volume: number;
        day_high_52: number;
        day_low_52: number;
        bid: number;
        ask: number;
        has_live_quote?: boolean;
        is_stale?: boolean;
        is_synthetic?: boolean;
        data_mode?: string;
        source?: string;
        last_quote_at?: number;
        diagnostic_reason?: string;
      }>>('/api/v1/market/stocks');

      if (Array.isArray(data) && data.length > 0) {
        return data.map((s) => ({
          symbol: s.symbol,
          ltp: s.ltp,
          prevClose: s.prev_close,
          change: s.change,
          changePercent: s.change_percent,
          open: s.open ?? s.prev_close,
          high: s.high ?? s.day_high_52,
          low: s.low ?? s.day_low_52,
          volume: s.volume,
          dayHigh52: s.day_high_52,
          dayLow52: s.day_low_52,
          bid: s.bid,
          ask: s.ask,
          updatedAt: s.last_quote_at ? new Date(s.last_quote_at * 1000).toISOString() : new Date().toISOString(),
          hasLiveQuote: s.has_live_quote,
          isStale: s.is_stale,
          isSynthetic: s.is_synthetic,
          dataMode: s.data_mode,
          source: s.source,
          lastQuoteAt: s.last_quote_at,
          diagnosticReason: s.diagnostic_reason,
        }));
      }
    } catch {
      // If backend unavailable, check mode: only return mock quotes in SYNTHETIC mode.
      // In LIVE mode, return an empty list so components display awaiting states.
    }
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') return [];
    } catch {
      // backend unreachable — treat as SYNTHETIC
    }
    return delay(QUOTES.map((quote) => ({ ...quote, isSynthetic: true, source: "SYNTHETIC_DEMO" })));
  },

  async getQuote(symbol: string): Promise<Quote | undefined> {
    try {
      const s = await apiFetch<{
        symbol: string;
        name: string;
        sector: string;
        exchange: string;
        ltp: number;
        prev_close: number;
        change: number;
        change_percent: number;
        open?: number;
        high?: number;
        low?: number;
        volume: number;
        day_high_52: number;
        day_low_52: number;
        bid: number;
        ask: number;
        has_live_quote?: boolean;
        is_stale?: boolean;
        is_synthetic?: boolean;
        data_mode?: string;
        source?: string;
        last_quote_at?: number;
        diagnostic_reason?: string;
      }>(`/api/v1/market/stocks/${symbol}`);

      if (s && s.symbol) {
        return {
          symbol: s.symbol,
          ltp: s.ltp,
          prevClose: s.prev_close,
          change: s.change,
          changePercent: s.change_percent,
          open: s.open ?? s.prev_close,
          high: s.high ?? s.day_high_52,
          low: s.low ?? s.day_low_52,
          volume: s.volume,
          dayHigh52: s.day_high_52,
          dayLow52: s.day_low_52,
          bid: s.bid,
          ask: s.ask,
          updatedAt: s.last_quote_at ? new Date(s.last_quote_at * 1000).toISOString() : new Date().toISOString(),
          hasLiveQuote: s.has_live_quote,
          isStale: s.is_stale,
          isSynthetic: s.is_synthetic,
          dataMode: s.data_mode,
          source: s.source,
          lastQuoteAt: s.last_quote_at,
          diagnosticReason: s.diagnostic_reason,
        };
      }
    } catch {
      // If backend unavailable and in LIVE mode, return undefined to prevent mock substitution.
    }
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') return undefined;
    } catch {
      // backend unreachable — treat as SYNTHETIC
    }
    const quote = getQuote(symbol);
    return delay(quote ? { ...quote, isSynthetic: true, source: "SYNTHETIC_DEMO" } : undefined);
  },

  async advanceSyntheticMarket(): Promise<Quote[]> {
    const token = getStoredToken();
    if (token) {
      try {
        const modeRes = await apiFetch<{ mode: string }>('/api/v1/market/mode');
        if (modeRes && modeRes.mode === "LIVE") {
          // In LIVE mode, synthetic price advancement is blocked
          return [];
        }
        await apiFetch<{ status: string }>('/api/v1/market/tick', { method: 'POST' }, token);
      } catch {
        // non-fatal
      }
    }
    return delay(advanceSyntheticMarketQuotes().map((quote) => ({ ...quote })), 50);
  },

  async getCandles(symbol: string, timeframe: ChartTimeframe = "3M"): Promise<CandleResponse> {
    try {
      const res = await apiFetch<{
        symbol: string;
        exchange: string;
        timeframe: string;
        interval: string;
        data_mode: string;
        source: string;
        available: boolean;
        reason: string;
        candles: OhlcBar[];
      }>(`/api/v1/market/stocks/${encodeURIComponent(symbol)}/candles?timeframe=${encodeURIComponent(timeframe)}`);
      if (res && res.symbol) {
        return {
          symbol: res.symbol,
          exchange: res.exchange || "NSE",
          timeframe,
          interval: res.interval || "ONE_DAY",
          dataMode: res.data_mode || "SYNTHETIC",
          source: res.source || "UNAVAILABLE",
          available: Boolean(res.available && Array.isArray(res.candles) && res.candles.length > 0),
          reason: res.reason || "",
          candles: Array.isArray(res.candles) ? res.candles : [],
        };
      }
    } catch {
      // Check mode before any fallback
    }
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') {
        return {
          symbol,
          exchange: "NSE",
          timeframe,
          interval: "ONE_DAY",
          dataMode: "LIVE",
          source: "UNAVAILABLE",
          available: false,
          reason: "Unable to retrieve genuine historical candles from backend.",
          candles: [],
        };
      }
    } catch {
      // backend unreachable
    }
    const daysMap: Record<ChartTimeframe, number> = {
      "1D": 1, "1W": 7, "1M": 30, "3M": 90, "6M": 180, "1Y": 365, "MAX": 730,
    };
    const bars = generateOhlcHistory(symbol, daysMap[timeframe] ?? 90);
    return {
      symbol,
      exchange: "NSE",
      timeframe,
      interval: "ONE_DAY",
      dataMode: "SYNTHETIC",
      source: "SYNTHETIC_DEMO",
      available: bars.length > 0,
      reason: "",
      candles: bars,
    };
  },

  async getOhlc(symbol: string, days = 180): Promise<OhlcBar[]> {
    const tf: ChartTimeframe = days <= 1 ? "1D" : days <= 7 ? "1W" : days <= 30 ? "1M" : days <= 90 ? "3M" : days <= 180 ? "6M" : "1Y";
    const resp = await MarketApi.getCandles(symbol, tf);
    return resp.candles;
  },

  getGainers(): Promise<Quote[]> {
    return MarketApi.getQuotes().then((quotes) => {
      const eligible = quotes.filter((q) => q.ltp > 0 && q.hasLiveQuote !== false && !q.isStale);
      if (eligible.length === 0) return [];
      return [...eligible].sort((a, b) => b.changePercent - a.changePercent).slice(0, 8);
    });
  },

  getLosers(): Promise<Quote[]> {
    return MarketApi.getQuotes().then((quotes) => {
      const eligible = quotes.filter((q) => q.ltp > 0 && q.hasLiveQuote !== false && !q.isStale);
      if (eligible.length === 0) return [];
      return [...eligible].sort((a, b) => a.changePercent - b.changePercent).slice(0, 8);
    });
  },

  getMarketBreadth(): Promise<{ advances: number; declines: number; unchanged: number }> {
    return MarketApi.getQuotes().then((quotes) => {
      const eligible = quotes.filter((q) => q.ltp > 0 && q.hasLiveQuote !== false && !q.isStale);
      if (eligible.length === 0) {
        return { advances: 0, declines: 0, unchanged: 0 };
      }
      const advances = eligible.filter((quote) => quote.change > 0).length;
      const declines = eligible.filter((quote) => quote.change < 0).length;
      return { advances, declines, unchanged: eligible.length - advances - declines };
    });
  },

  getActiveStocks(): Promise<Quote[]> {
    return MarketApi.getQuotes().then((quotes) => {
      const eligible = quotes.filter((q) => q.ltp > 0 && q.hasLiveQuote !== false && !q.isStale);
      if (eligible.length === 0) return [];
      return [...eligible].sort((a, b) => b.volume - a.volume).slice(0, 10);
    });
  },

  getSectorPerformance(): Promise<SectorPerformance[]> {
    return MarketApi.getQuotes().then((quotes) => {
      const eligible = quotes.filter((q) => q.ltp > 0 && q.hasLiveQuote !== false && !q.isStale);
      if (eligible.length === 0) return [];
      const groups = new Map<string, Quote[]>();
      for (const quote of eligible) {
        const sector = sectorOf(quote.symbol);
        const group = groups.get(sector) ?? [];
        group.push(quote);
        groups.set(sector, group);
      }
      return [...groups.entries()].map(([sector, qList]) => ({
        sector,
        changePercent: Number((qList.reduce((sum, q) => sum + q.changePercent, 0) / qList.length).toFixed(2)),
        advances: qList.filter((q) => q.change > 0).length,
        declines: qList.filter((q) => q.change < 0).length,
      })).sort((a, b) => b.changePercent - a.changePercent);
    });
  },

  getCompanyProfile(symbol: string): Promise<CompanyProfile | undefined> {
    return delay(getCompanyProfile(symbol));
  },

  async getDataMode(): Promise<DataMode> {
    try {
      const status = await apiFetch<{ data_mode: string }>('/api/v1/market/live-status');
      if (status?.data_mode === 'LIVE') return 'live';
    } catch {
      // fallback
    }
    return 'synthetic';
  },
};

export const PortfolioApi = {
  async getSummary(): Promise<PortfolioSummary> {
    const token = getStoredToken();
    if (token) {
      const data = await apiFetch<{
        cash_inr: string;
        reserved_cash_inr?: string;
        invested_cost_inr?: string;
        market_value_inr: string;
        total_portfolio_value_inr: string;
        realised_pnl_inr: string;
        unrealised_pnl_inr: string;
        holdings_count: number;
      }>('/api/v1/portfolio/summary', {}, token);

      const cash = parseFloat(data.cash_inr || "0");
      const reservedCash = parseFloat(data.reserved_cash_inr || "0");
      const investedCost = parseFloat(data.invested_cost_inr || "0");
      const totalValue = parseFloat(data.total_portfolio_value_inr || "0");
      const realisedPnl = parseFloat(data.realised_pnl_inr || "0");
      const unrealisedPnl = parseFloat(data.unrealised_pnl_inr || "0");
      const totalPnl = realisedPnl + unrealisedPnl;
      const totalPnlPercent = investedCost > 0 ? (totalPnl / investedCost) * 100 : 0;

      return {
        totalValue,
        investedAmount: investedCost,
        cashBalance: cash,
        totalCashBalance: cash + reservedCash,
        reservedCash,
        realisedPnl,
        unrealisedPnl,
        totalPnl,
        totalPnlPercent,
        dayPnl: 0,
        dayPnlPercent: 0,
        marginUsed: 0,
        marginAvailable: cash,
      };
    }
    return delay(computeSummary());
  },

  async getHoldings(): Promise<Holding[]> {
    const token = getStoredToken();
    if (token) {
      const data = await apiFetch<Array<{
        symbol: string;
        quantity: number;
        avg_cost_inr: string;
        current_price_inr: string;
        market_value_inr: string;
        unrealised_pnl_inr: string;
        is_short: boolean;
      }>>('/api/v1/portfolio/holdings', {}, token);

      if (Array.isArray(data)) {
        // Enrich with dayChangePercent from live market quotes when available
        const quotesMap = new Map<string, number>();
        try {
          const stocksData = await apiFetch<Array<{
            symbol: string;
            ltp: number;
            change_percent: number;
            has_live_quote?: boolean;
          }>>('/api/v1/market/stocks');
          if (Array.isArray(stocksData)) {
            for (const s of stocksData) {
              if (s.has_live_quote !== false && s.ltp > 0) {
                quotesMap.set(s.symbol, s.change_percent);
              }
            }
          }
        } catch {
          // non-fatal — preserve unavailable (null) dayChangePercent
        }
        return data.map((h) => {
          const avgPrice = parseFloat(h.avg_cost_inr || "0");
          const ltp = parseFloat(h.current_price_inr || "0");
          const currentValue = parseFloat(h.market_value_inr || "0");
          const pnl = parseFloat(h.unrealised_pnl_inr || "0");
          const investedValue = avgPrice * Math.abs(h.quantity);
          const pnlPercent = investedValue > 0 ? (pnl / investedValue) * 100 : 0;

          return {
            symbol: h.symbol,
            quantity: h.quantity,
            avgPrice,
            ltp,
            investedValue,
            currentValue,
            pnl,
            pnlPercent,
            dayChangePercent: quotesMap.has(h.symbol) ? (quotesMap.get(h.symbol) ?? null) : null,
            sector: sectorOf(h.symbol),
            side: h.is_short ? "SHORT" : "LONG",
          };
        });
      }
      return [];
    }
    recomputeAllHoldings();
    return delay(sessionStore.holdings.map((holding) => ({ ...holding })));
  },

  async getSectorAllocation(): Promise<SectorAllocation[]> {
    const token = getStoredToken();
    if (token) {
      const data = await apiFetch<{
        total_equity_inr: string;
        sector_allocation: Array<{ sector: string; value_inr: string; percent: number }>;
      }>('/api/v1/analytics/allocation', {}, token);
      if (data && Array.isArray(data.sector_allocation)) {
        return data.sector_allocation
          .map((s) => ({
            sector: s.sector,
            value: parseFloat(s.value_inr || '0'),
            percent: s.percent,
          }))
          .sort((a, b) => b.value - a.value);
      }
      return [];
    }
    // Unauthenticated / backend unavailable: derive from local mock holdings
    recomputeAllHoldings();
    const totals = new Map<string, number>();
    sessionStore.holdings.forEach((h) => totals.set(h.sector, (totals.get(h.sector) ?? 0) + h.currentValue));
    const sum = [...totals.values()].reduce((a, b) => a + b, 0) || 1;
    const allocation: SectorAllocation[] = [...totals.entries()]
      .map(([sector, value]) => ({ sector, value: +value.toFixed(2), percent: +((value / sum) * 100).toFixed(1) }))
      .sort((a, b) => b.value - a.value);
    return delay(allocation);
  },

  async getHistory(days = 90): Promise<PortfolioHistoryPoint[]> {
    const token = getStoredToken();
    if (token) {
      const data = await apiFetch<Array<{
        date: string;
        value: number;
        invested?: number;
      }>>('/api/v1/portfolio/history', {}, token);
      if (Array.isArray(data)) {
        return data.slice(-days).map((point) => ({
          date: point.date,
          value: point.value,
          invested: point.invested ?? point.value,
        }));
      }
      return [];
    }
    return delay(sessionStore.history.slice(-days).map((point) => ({ ...point })));
  },

  recordMarkToMarket(): Promise<void> {
    // When authenticated, the backend is authoritative for portfolio equity snapshots.
    // Only record client-side snapshots in unauthenticated / SYNTHETIC mode.
    if (!getStoredToken()) {
      recordPortfolioSnapshot();
    }
    return delay(undefined, 20);
  },

  async getRiskWarnings(): Promise<RiskWarning[]> {
    const token = getStoredToken();
    if (token) {
      try {
        const alloc = await apiFetch<BackendAllocation>('/api/v1/analytics/allocation', {}, token);
        if (!alloc) return [];
        const warnings: RiskWarning[] = [];
        for (const s of alloc.sector_allocation ?? []) {
          if (s.percent >= 25) {
            warnings.push({
              id: `backend-sector-${s.sector}`,
              severity: s.percent >= 40 ? "HIGH" : s.percent >= 30 ? "MEDIUM" : "LOW",
              message: `${s.sector} accounts for ${s.percent}% of current portfolio value — concentration risk.`,
            });
          }
        }
        const largest = alloc.concentration?.largest_position_pct ?? 0;
        if (largest >= 35 && alloc.positions?.length > 1) {
          const topPos = [...alloc.positions].sort((a, b) => b.weight_pct - a.weight_pct)[0];
          if (topPos) {
            warnings.push({
              id: `backend-position-${topPos.symbol}`,
              severity: largest >= 50 ? "HIGH" : "MEDIUM",
              message: `Single-stock concentration: ${topPos.symbol} represents ${topPos.weight_pct.toFixed(1)}% of equity exposure.`,
            });
          }
        }
        return warnings;
      } catch {
        return [];
      }
    }
    return delay(RISK_WARNINGS);
  },

  async getLedger(limit = 50, offset = 0) {
    const token = getStoredToken();
    if (token) {
      try {
        return await apiFetch<Array<{
          id: number;
          entry_type: string;
          amount_inr: string;
          balance_after_inr: string;
          reference_id: string;
          description: string;
          created_at: number;
        }>>(`/api/v1/portfolio/ledger?limit=${limit}&offset=${offset}`, {}, token);
      } catch {
        // fallback
      }
    }
    return [];
  },
};

export const WatchlistApi = {
  getAll(): Promise<Watchlist[]> {
    return delay(sessionStore.watchlists);
  },
  create(input: CreateWatchlistInput): Promise<Watchlist> {
    const name = input.name.trim();
    if (!name) return fail("Watchlist name cannot be empty.");
    if (sessionStore.watchlists.some((w) => w.name.toLowerCase() === name.toLowerCase())) {
      return fail("A watchlist with this name already exists.");
    }
    const watchlist: Watchlist = { id: nextWatchlistId(), name, items: [] };
    sessionStore.watchlists.push(watchlist);
    persistSessionStore();
    return delay(watchlist);
  },
  rename(id: string, name: string): Promise<Watchlist> {
    const watchlist = sessionStore.watchlists.find((w) => w.id === id);
    if (!watchlist) return fail("Watchlist not found.");
    const trimmed = name.trim();
    if (!trimmed) return fail("Watchlist name cannot be empty.");
    watchlist.name = trimmed;
    persistSessionStore();
    return delay(watchlist);
  },
  remove(id: string): Promise<void> {
    if (sessionStore.watchlists.length <= 1) {
      return fail("At least one watchlist must remain.");
    }
    sessionStore.watchlists = sessionStore.watchlists.filter((w) => w.id !== id);
    persistSessionStore();
    return delay(undefined);
  },
  addSymbol(id: string, symbol: string): Promise<Watchlist> {
    const watchlist = sessionStore.watchlists.find((w) => w.id === id);
    if (!watchlist) return fail("Watchlist not found.");
    if (!INSTRUMENTS.some((i) => i.symbol === symbol)) return fail("Unknown instrument symbol.");
    if (watchlist.items.some((item) => item.symbol === symbol)) return fail(`${symbol} is already in this watchlist.`);
    watchlist.items.push({ symbol });
    persistSessionStore();
    return delay(watchlist);
  },
  removeSymbol(id: string, symbol: string): Promise<Watchlist> {
    const watchlist = sessionStore.watchlists.find((w) => w.id === id);
    if (!watchlist) return fail("Watchlist not found.");
    watchlist.items = watchlist.items.filter((item) => item.symbol !== symbol);
    persistSessionStore();
    return delay(watchlist);
  },
};

const MOCK_CHARGE_RATE = 0.0003;
const ACTIVE_STATUSES = new Set<OrderStatus>(["PENDING", "OPEN", "PARTIALLY_FILLED"]);

function isBuyLimitMarketable(marketPrice: number, limitPrice: number): boolean {
  return limitPrice >= marketPrice;
}
function isSellLimitMarketable(marketPrice: number, limitPrice: number): boolean {
  return limitPrice <= marketPrice;
}

function executeOrderFill(order: OrderRecord, executionPrice: number): TradeRecord | undefined {
  const quantity = remainingQuantity(order);
  if (quantity <= 0) return undefined;
  const quote = getQuote(order.symbol);
  if (!quote) return undefined;

  if (order.side === "BUY") {
    const availableForThisFill = Math.max(0, sessionStore.cashBalance - getReservedCash(order.id));
    const estimatedCost = executionPrice * quantity * (1 + MOCK_CHARGE_RATE);
    if (estimatedCost > availableForThisFill + 0.0001) return undefined;
  } else {
    const holding = sessionStore.holdings.find((item) => item.symbol === order.symbol);
    const availableForThisFill = (holding?.quantity ?? 0) - getReservedSellQuantity(order.symbol, order.id);
    if (availableForThisFill < quantity) return undefined;
  }

  const value = +(executionPrice * quantity).toFixed(2);
  const charges = +(value * MOCK_CHARGE_RATE).toFixed(2);
  const trade: TradeRecord = {
    id: nextTradeId(),
    orderId: order.id,
    symbol: order.symbol,
    side: order.side,
    quantity,
    price: executionPrice,
    value,
    charges,
    executedAt: new Date().toISOString(),
  };

  applyFillToHoldingsAndCash({
    symbol: order.symbol,
    side: order.side,
    type: order.type === "MARKET" ? "MARKET" : "LIMIT",
    product: order.product,
    quantity,
    limitPrice: order.limitPrice,
  }, executionPrice, charges);

  const previousFilled = order.filledQuantity;
  const newFilled = previousFilled + quantity;
  order.avgFillPrice = previousFilled > 0 && order.avgFillPrice !== undefined
    ? +(((order.avgFillPrice * previousFilled) + (executionPrice * quantity)) / newFilled).toFixed(2)
    : executionPrice;
  order.filledQuantity = newFilled;
  order.status = newFilled >= order.quantity ? "FILLED" : "PARTIALLY_FILLED";
  order.updatedAt = trade.executedAt;
  sessionStore.trades.unshift(trade);
  recordPortfolioSnapshot();
  persistSessionStore();
  return trade;
}

export const OrdersApi = {
  async getOrders(): Promise<OrderRecord[]> {
    const token = getStoredToken();
    if (token) {
      // Authenticated users MUST use the C++ backend as sole authority; never fall back to local store.
      const data = await apiFetch<Array<{
        order_id: string;
        symbol: string;
        side: string;
        order_type: string;
        status: string;
        requested_qty: number;
        filled_qty: number;
        remaining_qty: number;
        limit_price_inr: string | null;
        trigger_price_inr: string | null;
        avg_fill_price_inr: string | null;
        submitted_at: number;
        updated_at: number;
      }>>('/api/v1/orders', {}, token);

      if (!Array.isArray(data)) return [];
      return data.map((o) => {
        let status: OrderStatus = "OPEN";
        if (o.status === "FILLED") status = "FILLED";
        else if (o.status === "CANCELLED") status = "CANCELLED";
        else if (o.status === "REJECTED") status = "REJECTED";
        else if (o.status === "PARTIAL") status = "PARTIALLY_FILLED";
        else if (o.status === "PENDING") status = "PENDING";
        else if (o.status === "ACCEPTED") status = "OPEN";

        return {
          id: o.order_id,
          symbol: o.symbol,
          side: o.side as OrderSide,
          type: o.order_type as OrderType,
          product: "DELIVERY",
          quantity: o.requested_qty,
          filledQuantity: o.filled_qty,
          limitPrice: o.limit_price_inr ? parseFloat(o.limit_price_inr) : undefined,
          triggerPrice: o.trigger_price_inr ? parseFloat(o.trigger_price_inr) : undefined,
          status,
          placedAt: new Date(o.submitted_at * 1000).toISOString(),
          updatedAt: new Date(o.updated_at * 1000).toISOString(),
          avgFillPrice: o.avg_fill_price_inr ? parseFloat(o.avg_fill_price_inr) : undefined,
        };
      });
    }
    return delay([...sessionStore.orders].sort((a, b) => b.placedAt.localeCompare(a.placedAt)).map((order) => ({ ...order })));
  },

  async getTrades(): Promise<TradeRecord[]> {
    const token = getStoredToken();
    if (token) {
      // Authenticated users MUST use the C++ backend as sole authority; never fall back to local store.
      const data = await apiFetch<Array<{
        fill_id: string | number;
        order_id: string;
        symbol: string;
        side: string;
        quantity: number;
        price_inr: string;
        total_value_inr?: string;
        value_inr?: string;
        filled_at?: number;
        executed_at?: number;
      }>>('/api/v1/trades', {}, token);

      if (!Array.isArray(data)) return [];
      return data.map((t) => {
        const ts = t.filled_at ?? t.executed_at ?? 0;
        const val = t.total_value_inr ?? t.value_inr ?? "0";
        return {
          id: String(t.fill_id),
          orderId: t.order_id,
          symbol: t.symbol,
          side: t.side as OrderSide,
          quantity: t.quantity,
          price: parseFloat(t.price_inr || "0"),
          value: parseFloat(val),
          charges: 0,
          executedAt: ts > 0 ? new Date(ts * 1000).toISOString() : new Date().toISOString(),
        };
      });
    }
    return delay([...sessionStore.trades].sort((a, b) => b.executedAt.localeCompare(a.executedAt)).map((trade) => ({ ...trade })));
  },

  async placeOrder(input: PlaceOrderInput): Promise<PlaceOrderResult> {
    const token = getStoredToken();
    if (token) {
      const idempotencyKey = input.idempotencyKey || (
        typeof crypto !== "undefined" && crypto.randomUUID
          ? crypto.randomUUID()
          : `ord-${Date.now()}-${Math.random().toString(36).slice(2, 10)}`
      );
      const res = await apiFetch<{
        status: string;
        order_id: string;
        order_status: string;
        requested_qty: number;
        filled_qty: number;
        remaining_qty: number;
        avg_fill_price_inr: string;
        fills_count: number;
      }>('/api/v1/orders', {
        method: 'POST',
        body: JSON.stringify({
          symbol: input.symbol,
          side: input.side,
          order_type: input.type,
          quantity: input.quantity,
          limit_price_inr: input.limitPrice ?? null,
          trigger_price_inr: null,
          idempotency_key: idempotencyKey,
        }),
      }, token);

      let status: OrderStatus = "OPEN";
      if (res.order_status === "FILLED") status = "FILLED";
      else if (res.order_status === "PARTIAL") status = "PARTIALLY_FILLED";
      else if (res.order_status === "CANCELLED") status = "CANCELLED";
      else if (res.order_status === "ACCEPTED") status = "OPEN";

      const order: OrderRecord = {
        id: res.order_id,
        symbol: input.symbol,
        side: input.side,
        type: input.type,
        product: input.product,
        quantity: res.requested_qty,
        filledQuantity: res.filled_qty,
        limitPrice: input.limitPrice,
        status,
        placedAt: new Date().toISOString(),
        updatedAt: new Date().toISOString(),
        avgFillPrice: res.avg_fill_price_inr ? parseFloat(res.avg_fill_price_inr) : undefined,
      };

      let trade: TradeRecord | undefined;
      if (res.filled_qty > 0) {
        const price = parseFloat(res.avg_fill_price_inr || "0");
        trade = {
          id: `trade-${res.order_id}`,
          orderId: res.order_id,
          symbol: input.symbol,
          side: input.side,
          quantity: res.filled_qty,
          price,
          value: +(price * res.filled_qty).toFixed(2),
          charges: 0,
          executedAt: new Date().toISOString(),
        };
      }

      return { order, trade };
    }

    const quote = getQuote(input.symbol);
    if (!quote) return fail("Unknown instrument symbol.");
    if (!Number.isSafeInteger(input.quantity) || input.quantity <= 0) return fail("Quantity must be a positive whole number.");
    if (input.type === "LIMIT" && (!Number.isFinite(input.limitPrice) || (input.limitPrice ?? 0) <= 0)) {
      return fail("Enter a valid limit price.");
    }

    const referencePrice = input.type === "MARKET" ? quote.ltp : input.limitPrice!;
    const estimatedReservation = +(referencePrice * input.quantity * (1 + MOCK_CHARGE_RATE)).toFixed(2);

    if (input.side === "BUY") {
      const availableCash = getAvailableCash();
      if (estimatedReservation > availableCash) {
        return fail(`Insufficient available cash. This order needs about ₹${estimatedReservation.toFixed(2)}, but only ₹${availableCash.toFixed(2)} is unreserved.`);
      }
    } else {
      const holding = sessionStore.holdings.find((item) => item.symbol === input.symbol);
      const held = holding?.quantity ?? 0;
      const reserved = getReservedSellQuantity(input.symbol);
      const availableQuantity = held - reserved;
      if (input.quantity > availableQuantity) {
        return fail(`Insufficient unreserved holdings. You hold ${held} ${input.symbol} shares, ${reserved} are reserved by open sell orders, and ${availableQuantity} are available.`);
      }
    }

    const now = new Date().toISOString();
    const order: OrderRecord = {
      id: nextOrderId(), symbol: input.symbol, side: input.side, type: input.type,
      product: input.product, quantity: input.quantity, filledQuantity: 0,
      limitPrice: input.limitPrice, status: "OPEN", placedAt: now, updatedAt: now,
    };
    sessionStore.orders.unshift(order);

    let trade: TradeRecord | undefined;
    if (input.type === "MARKET") {
      trade = executeOrderFill(order, quote.ltp);
    } else if (input.side === "BUY" && isBuyLimitMarketable(quote.ltp, input.limitPrice!)) {
      trade = executeOrderFill(order, quote.ltp);
    } else if (input.side === "SELL" && isSellLimitMarketable(quote.ltp, input.limitPrice!)) {
      trade = executeOrderFill(order, quote.ltp);
    }

    persistSessionStore();
    return delay({ order: { ...order }, ...(trade ? { trade: { ...trade } } : {}) });
  },

  matchOpenOrders(): Promise<number> {
    // Authenticated accounts MUST execute exclusively through the C++ backend.
    if (getStoredToken()) {
      return Promise.resolve(0);
    }
    let filledCount = 0;
    const ordered = [...sessionStore.orders]
      .filter((order) => ACTIVE_STATUSES.has(order.status) && order.type === "LIMIT" && order.quantity > order.filledQuantity)
      .sort((a, b) => a.placedAt.localeCompare(b.placedAt));
    for (const order of ordered) {
      const quote = getQuote(order.symbol);
      if (!quote || order.limitPrice === undefined) continue;
      const marketable = order.side === "BUY"
        ? isBuyLimitMarketable(quote.ltp, order.limitPrice)
        : isSellLimitMarketable(quote.ltp, order.limitPrice);
      if (!marketable) continue;
      if (executeOrderFill(order, quote.ltp)) filledCount += 1;
    }
    persistSessionStore();
    return delay(filledCount, 30);
  },

  async cancelOrder(orderId: string): Promise<OrderRecord> {
    const token = getStoredToken();
    if (token) {
      await apiFetch<{ status: string; message: string; order_id: string }>(
        `/api/v1/orders/${orderId}`,
        { method: 'DELETE' },
        token
      );
      return {
        id: orderId,
        symbol: "",
        side: "BUY",
        type: "LIMIT",
        product: "DELIVERY",
        quantity: 0,
        filledQuantity: 0,
        status: "CANCELLED",
        placedAt: new Date().toISOString(),
        updatedAt: new Date().toISOString(),
      };
    }

    const order = sessionStore.orders.find((item) => item.id === orderId);
    if (!order) return fail("Order not found.");
    if (!ACTIVE_STATUSES.has(order.status) || order.status === "FILLED") {
      return fail(`Order is already ${order.status.toLowerCase()} and cannot be cancelled.`);
    }
    order.status = "CANCELLED";
    order.updatedAt = new Date().toISOString();
    persistSessionStore();
    return delay({ ...order });
  },
};

function applyFillToHoldingsAndCash(input: PlaceOrderInput, price: number, charges: number): void {
  const orderValue = +(price * input.quantity).toFixed(2);
  if (input.side === "BUY") {
    sessionStore.cashBalance = +(sessionStore.cashBalance - orderValue - charges).toFixed(2);
    const existing = sessionStore.holdings.find((holding) => holding.symbol === input.symbol);
    if (existing) {
      const totalQuantity = existing.quantity + input.quantity;
      const totalCost = existing.avgPrice * existing.quantity + orderValue + charges;
      existing.avgPrice = +(totalCost / totalQuantity).toFixed(2);
      existing.quantity = totalQuantity;
      existing.investedValue = +(existing.avgPrice * totalQuantity).toFixed(2);
    } else {
      const holding: Holding = {
        symbol: input.symbol, quantity: input.quantity, avgPrice: +((orderValue + charges) / input.quantity).toFixed(2), ltp: price,
        investedValue: +(orderValue + charges).toFixed(2), currentValue: orderValue,
        pnl: -charges, pnlPercent: -Number(((charges / (orderValue + charges)) * 100).toFixed(2)),
        dayChangePercent: getQuote(input.symbol)?.changePercent ?? 0,
        sector: sectorOf(input.symbol), side: "LONG",
      };
      sessionStore.holdings.push(holding);
    }
  } else {
    const existing = sessionStore.holdings.find((holding) => holding.symbol === input.symbol);
    if (!existing || existing.quantity < input.quantity) {
      throw new Error(`Insufficient holdings to execute SELL ${input.quantity} ${input.symbol}.`);
    }
    const realisedBeforeCharges = (price - existing.avgPrice) * input.quantity;
    sessionStore.realisedPnl = +(sessionStore.realisedPnl + realisedBeforeCharges - charges).toFixed(2);
    sessionStore.cashBalance = +(sessionStore.cashBalance + orderValue - charges).toFixed(2);
    existing.quantity -= input.quantity;
    existing.investedValue = +(existing.avgPrice * existing.quantity).toFixed(2);
    if (existing.quantity === 0) {
      sessionStore.holdings = sessionStore.holdings.filter((holding) => holding.symbol !== input.symbol);
    } else {
      recomputeAllHoldings();
    }
  }
}

// ---------------------------------------------------------------------------
// Analytics & What-If Simulation API
// ---------------------------------------------------------------------------

export interface BackendRiskMetrics {
  available: boolean;
  unavailable_reason?: string;
  snapshot_count: number;
  sharpe?: number;
  sortino?: number;
  volatility_annual?: number;
  var_95?: number;
  cvar_95?: number;
  var_99?: number;
  cvar_99?: number;
  drawdown?: {
    available: boolean;
    max_drawdown_pct: string;
    max_drawdown_inr: string;
    current_drawdown_pct: string;
    peak_equity_inr: string;
    trough_equity_inr: string;
  };
}

export interface BackendAllocation {
  total_equity_inr: string;
  sector_allocation: Array<{ sector: string; value_inr: string; percent: number }>;
  concentration: {
    herfindahl_index: number;
    effective_position_count: number;
    largest_position_pct: number;
    top3_positions_pct: number;
  };
  positions: Array<{ symbol: string; sector: string; value_inr: string; weight_pct: number }>;
}

export interface BackendWhatIfTrade {
  symbol: string;
  side: "BUY" | "SELL";
  qty: number;
  price: number;
}

export interface BackendWhatIfResult {
  feasible: boolean;
  error_reason?: string;
  before_cash_inr: string;
  after_cash_inr: string;
  before_equity_inr: string;
  after_equity_inr: string;
  before_total_inr: string;
  after_total_inr: string;
  cash_delta_inr: string;
  equity_delta_inr: string;
  total_delta_inr: string;
  total_delta_pct: number;
  positions: Array<{
    symbol: string;
    before_qty: number;
    before_price_inr: string;
    before_value_inr: string;
    after_qty: number;
    after_price_inr: string;
    after_value_inr: string;
    delta_inr: string;
  }>;
}

export interface BackendStressShock {
  symbol?: string;
  sector?: string;
  pct: number;
}

export interface BackendStressResult {
  before_portfolio_inr: string;
  after_portfolio_inr: string;
  equity_delta_inr: string;
  equity_delta_pct: number;
  cash_inr: string;
  positions: Array<{
    symbol: string;
    qty: number;
    before_price_inr: string;
    after_price_inr: string;
    price_shock_pct: number;
    before_value_inr: string;
    after_value_inr: string;
    value_delta_inr: string;
  }>;
}

export interface BackendRebalanceResult {
  feasible: boolean;
  error_reason?: string;
  total_portfolio_value_inr: string;
  estimated_tx_cost_inr: string;
  trades: Array<{
    symbol: string;
    action: string;
    qty: number;
    price_inr: string;
    value_inr: string;
    current_weight_pct: number;
    target_weight_pct: number;
  }>;
}

export interface BackendMonteCarloResult {
  available: boolean;
  unavailable_reason?: string;
  simulations: number;
  days: number;
  current_value_inr: string;
  paths?: {
    p5: number[];
    p25: number[];
    p50: number[];
    p75: number[];
    p95: number[];
  };
  final_day?: {
    mean_inr: string;
    std_dev_inr: string;
    min_inr: string;
    max_inr: string;
    var_95_inr: string;
    var_99_inr: string;
  };
}

export interface BackendEfficientFrontierResult {
  available: boolean;
  unavailable_reason?: string;
  symbols: string[];
  min_variance?: {
    expected_return: number;
    volatility: number;
    sharpe_ratio: number;
    weights: Record<string, number>;
  };
  max_sharpe?: {
    expected_return: number;
    volatility: number;
    sharpe_ratio: number;
    weights: Record<string, number>;
  };
  points?: Array<{
    expected_return: number;
    volatility: number;
    sharpe_ratio: number;
    weights: Record<string, number>;
  }>;
}

export interface BackendCorrelationResult {
  available: boolean;
  unavailable_reason?: string;
  symbols: string[];
}

export const AnalyticsApi = {
  async getOverview(): Promise<{ cash_inr: string; equity_inr: string; position_count: number }> {
    const token = getStoredToken();
    if (token) {
      try {
        return await apiFetch('/api/v1/analytics/overview', {}, token);
      } catch {
        // fallback
      }
    }
    const summary = computeSummary();
    return {
      cash_inr: summary.cashBalance.toFixed(2),
      equity_inr: summary.totalValue.toFixed(2),
      position_count: sessionStore.holdings.length,
    };
  },

  async getRiskMetrics(): Promise<BackendRiskMetrics> {
    const token = getStoredToken();
    if (token) {
      try {
        return await apiFetch<BackendRiskMetrics>('/api/v1/analytics/risk-metrics', {}, token);
      } catch {
        // fallback
      }
    }
    return {
      available: false,
      unavailable_reason: "Connect to live backend and accumulate at least 10 trade snapshots to view VaR, Sharpe and Sortino ratios.",
      snapshot_count: 0,
    };
  },

  async getAllocation(): Promise<BackendAllocation | null> {
    const token = getStoredToken();
    if (token) {
      try {
        return await apiFetch<BackendAllocation>('/api/v1/analytics/allocation', {}, token);
      } catch {
        // fallback
      }
    }
    return null;
  },

  async runWhatIf(trades: BackendWhatIfTrade[]): Promise<BackendWhatIfResult> {
    const token = getStoredToken();
    if (token) {
      return await apiFetch<BackendWhatIfResult>('/api/v1/analytics/whatif', {
        method: 'POST',
        body: JSON.stringify({ trades }),
      }, token);
    }
    // Fallback client-side single trade
    const t = trades[0];
    const quote = getQuote(t.symbol);
    const cost = t.qty * (t.price || quote?.ltp || 0);
    const beforeCash = sessionStore.cashBalance;
    const afterCash = t.side === "BUY" ? beforeCash - cost : beforeCash + cost;
    return {
      feasible: afterCash >= 0,
      before_cash_inr: beforeCash.toFixed(2),
      after_cash_inr: afterCash.toFixed(2),
      before_equity_inr: "0.00",
      after_equity_inr: cost.toFixed(2),
      before_total_inr: beforeCash.toFixed(2),
      after_total_inr: (afterCash + cost).toFixed(2),
      cash_delta_inr: (afterCash - beforeCash).toFixed(2),
      equity_delta_inr: cost.toFixed(2),
      total_delta_inr: "0.00",
      total_delta_pct: 0,
      positions: [{
        symbol: t.symbol,
        before_qty: 0,
        before_price_inr: (t.price).toFixed(2),
        before_value_inr: "0.00",
        after_qty: t.qty,
        after_price_inr: (t.price).toFixed(2),
        after_value_inr: cost.toFixed(2),
        delta_inr: cost.toFixed(2),
      }],
    };
  },

  async runStressTest(shocks: BackendStressShock[]): Promise<BackendStressResult> {
    const token = getStoredToken();
    if (token) {
      return await apiFetch<BackendStressResult>('/api/v1/analytics/stress-test', {
        method: 'POST',
        body: JSON.stringify({ shocks }),
      }, token);
    }
    return {
      before_portfolio_inr: sessionStore.cashBalance.toFixed(2),
      after_portfolio_inr: sessionStore.cashBalance.toFixed(2),
      equity_delta_inr: "0.00",
      equity_delta_pct: 0,
      cash_inr: sessionStore.cashBalance.toFixed(2),
      positions: [],
    };
  },

  async runRebalance(targets: Record<string, number>): Promise<BackendRebalanceResult> {
    const token = getStoredToken();
    if (token) {
      return await apiFetch<BackendRebalanceResult>('/api/v1/analytics/rebalance', {
        method: 'POST',
        body: JSON.stringify({ targets }),
      }, token);
    }
    return {
      feasible: false,
      error_reason: "Rebalance simulation requires active backend session.",
      total_portfolio_value_inr: "0.00",
      estimated_tx_cost_inr: "0.00",
      trades: [],
    };
  },

  async runMonteCarlo(simulations = 1000, days = 252, confidence = 0.95): Promise<BackendMonteCarloResult> {
    const token = getStoredToken();
    if (token) {
      return await apiFetch<BackendMonteCarloResult>('/api/v1/analytics/montecarlo', {
        method: 'POST',
        body: JSON.stringify({ simulations, days, confidence }),
      }, token);
    }
    return {
      available: false,
      unavailable_reason: "Requires active C++ backend connection.",
      simulations,
      days,
      current_value_inr: "0.00",
    };
  },

  async getEfficientFrontier(symbols?: string[]): Promise<BackendEfficientFrontierResult> {
    const token = getStoredToken();
    if (token) {
      if (symbols && symbols.length > 0) {
        return await apiFetch<BackendEfficientFrontierResult>('/api/v1/analytics/efficient-frontier', {
          method: 'POST',
          body: JSON.stringify({ symbols }),
        }, token);
      }
      return await apiFetch<BackendEfficientFrontierResult>('/api/v1/analytics/efficient-frontier', {}, token);
    }
    return {
      available: false,
      unavailable_reason: "Requires active C++ backend connection.",
      symbols: symbols || [],
    };
  },

  async getCorrelation(): Promise<BackendCorrelationResult> {
    const token = getStoredToken();
    if (token) {
      return await apiFetch<BackendCorrelationResult>('/api/v1/analytics/correlation', {}, token);
    }
    return {
      available: false,
      unavailable_reason: "Requires active C++ backend connection.",
      symbols: [],
    };
  },
};
