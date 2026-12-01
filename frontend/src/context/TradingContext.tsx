import * as React from "react";
import type { Holding, OrderRecord, PortfolioSummary, TradeRecord, PlaceOrderInput } from "@/types";
import { MarketApi, OrdersApi, PortfolioApi } from "@/services/api";
import { getStoredToken } from "@/lib/apiClient";

export interface LiveTickEvent {
  symbol: string;
  ltp: number;
  volume: number;
  timestamp: number;
  isStale?: boolean;
}

interface TradingContextValue {
  summary: PortfolioSummary | null;
  holdings: Holding[];
  orders: OrderRecord[];
  trades: TradeRecord[];
  isLoading: boolean;
  error: string | null;
  marketRevision: number;
  latestTick: LiveTickEvent | null;
  refresh: (silent?: boolean) => Promise<void>;
  placeOrder: (input: PlaceOrderInput) => Promise<{ order: OrderRecord; trade?: TradeRecord }>;
  cancelOrder: (orderId: string) => Promise<void>;
}

const TradingContext = React.createContext<TradingContextValue | null>(null);

export function TradingProvider({ children }: { children: React.ReactNode }) {
  const [summary, setSummary] = React.useState<PortfolioSummary | null>(null);
  const [holdings, setHoldings] = React.useState<Holding[]>([]);
  const [orders, setOrders] = React.useState<OrderRecord[]>([]);
  const [trades, setTrades] = React.useState<TradeRecord[]>([]);
  const [isLoading, setIsLoading] = React.useState(true);
  const [error, setError] = React.useState<string | null>(null);
  const [marketRevision, setMarketRevision] = React.useState(0);
  const [latestTick, setLatestTick] = React.useState<LiveTickEvent | null>(null);

  const refresh = React.useCallback(async (silent = false) => {
    if (!silent) setIsLoading(true);
    try {
      const results = await Promise.allSettled([
        PortfolioApi.getSummary(),
        PortfolioApi.getHoldings(),
        OrdersApi.getOrders(),
        OrdersApi.getTrades(),
      ] as const);
      const errors: string[] = [];
      const [summaryResult, holdingsResult, ordersResult, tradesResult] = results;
      if (summaryResult.status === "fulfilled") setSummary(summaryResult.value);
      else errors.push(`Portfolio summary: ${summaryResult.reason instanceof Error ? summaryResult.reason.message : "request failed"}`);
      if (holdingsResult.status === "fulfilled") setHoldings(holdingsResult.value);
      else errors.push(`Holdings: ${holdingsResult.reason instanceof Error ? holdingsResult.reason.message : "request failed"}`);
      if (ordersResult.status === "fulfilled") setOrders(ordersResult.value);
      else errors.push(`Orders: ${ordersResult.reason instanceof Error ? ordersResult.reason.message : "request failed"}`);
      if (tradesResult.status === "fulfilled") setTrades(tradesResult.value);
      else errors.push(`Trades: ${tradesResult.reason instanceof Error ? tradesResult.reason.message : "request failed"}`);
      setError(errors.length ? errors.join("; ") : null);
    } catch (e) {
      setError(e instanceof Error ? e.message : "Unable to refresh trading data.");
    } finally {
      // A single rejected API request must never leave the entire trading area loading forever.
      if (!silent) setIsLoading(false);
    }
  }, []);

  React.useEffect(() => {
    void refresh();
  }, [refresh]);

  React.useEffect(() => {
    // 1. WebSocket stream connection to backend quote broadcaster
    const protocol = window.location.protocol === "https:" ? "wss:" : "ws:";
    const host = window.location.hostname || "127.0.0.1";
    const port = "8080";
    const wsUrl = `${protocol}//${host}:${port}/ws/quotes`;

    let ws: WebSocket | null = null;
    let wsReconnectTimer: number | undefined;

    const connectWs = () => {
      try {
        ws = new WebSocket(wsUrl);
        ws.onmessage = (event) => {
          try {
            const data = JSON.parse(event.data);
            if (data && data.type === "quote") {
              if (!data.isStale && typeof data.symbol === "string" && typeof data.ltp === "number") {
                setLatestTick({
                  symbol: data.symbol,
                  ltp: data.ltp,
                  volume: Number(data.volume ?? 0),
                  timestamp: Number(data.timestamp ?? Math.floor(Date.now() / 1000)),
                  isStale: Boolean(data.isStale),
                });
              }
              setMarketRevision((rev) => rev + 1);
              void refresh(true);
            } else if (data && data.type === "session") {
              setMarketRevision((rev) => rev + 1);
              void refresh(true);
            }
          } catch {
            // non-fatal
          }
        };
        ws.onclose = () => {
          ws = null;
          wsReconnectTimer = window.setTimeout(connectWs, 5000);
        };
        ws.onerror = () => {
          if (ws) ws.close();
        };
      } catch {
        wsReconnectTimer = window.setTimeout(connectWs, 5000);
      }
    };

    connectWs();

    // 2. Periodic sync timer (advances synthetic market ONLY in synthetic mode;
    //    browser-local matching runs ONLY when unauthenticated in explicit DEMO mode)
    const timer = window.setInterval(async () => {
      try {
        const liveStatus = await MarketApi.getLiveStatus().catch(() => null);
        if (liveStatus?.data_mode !== "LIVE") {
          await MarketApi.advanceSyntheticMarket();
        }
        if (!getStoredToken()) {
          await OrdersApi.matchOpenOrders();
          await PortfolioApi.recordMarkToMarket();
        }
        setMarketRevision((revision) => revision + 1);
        await refresh(true);
      } catch (e) {
        setError(e instanceof Error ? e.message : "Market sync failed.");
      }
    }, 4000);

    return () => {
      if (ws) ws.close();
      if (wsReconnectTimer) window.clearTimeout(wsReconnectTimer);
      window.clearInterval(timer);
    };
  }, [refresh]);

  const placeOrder = React.useCallback(async (input: PlaceOrderInput) => {
    const result = await OrdersApi.placeOrder(input);
    await refresh(true);
    return result;
  }, [refresh]);

  const cancelOrder = React.useCallback(async (orderId: string) => {
    await OrdersApi.cancelOrder(orderId);
    await refresh(true);
  }, [refresh]);

  const value: TradingContextValue = { summary, holdings, orders, trades, isLoading, error, marketRevision, latestTick, refresh, placeOrder, cancelOrder };
  return <TradingContext.Provider value={value}>{children}</TradingContext.Provider>;
}

export function useTrading(): TradingContextValue {
  const ctx = React.useContext(TradingContext);
  if (!ctx) throw new Error("useTrading must be used within TradingProvider");
  return ctx;
}
