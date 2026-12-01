import * as React from "react";
import type { Watchlist } from "@/types";
import { WatchlistApi } from "@/services/api";

interface WatchlistContextValue {
  watchlists: Watchlist[];
  isLoading: boolean;
  error: string | null;
  refresh: () => Promise<void>;
  createWatchlist: (name: string) => Promise<Watchlist>;
  renameWatchlist: (id: string, name: string) => Promise<void>;
  deleteWatchlist: (id: string) => Promise<void>;
  addSymbol: (id: string, symbol: string) => Promise<void>;
  removeSymbol: (id: string, symbol: string) => Promise<void>;
}

const WatchlistContext = React.createContext<WatchlistContextValue | null>(null);

export function WatchlistProvider({ children }: { children: React.ReactNode }) {
  const [watchlists, setWatchlists] = React.useState<Watchlist[]>([]);
  const [isLoading, setIsLoading] = React.useState(true);
  const [error, setError] = React.useState<string | null>(null);

  const refresh = React.useCallback(async () => {
    setIsLoading(true);
    try {
      const data = await WatchlistApi.getAll();
      setWatchlists(data.map((w) => ({ ...w, items: [...w.items] })));
      setError(null);
    } catch (e) {
      setError(e instanceof Error ? e.message : "Failed to load watchlists.");
    } finally {
      setIsLoading(false);
    }
  }, []);

  React.useEffect(() => {
    refresh();
  }, [refresh]);

  const createWatchlist = React.useCallback(
    async (name: string) => {
      const watchlist = await WatchlistApi.create({ name });
      await refresh();
      return watchlist;
    },
    [refresh]
  );

  const renameWatchlist = React.useCallback(
    async (id: string, name: string) => {
      await WatchlistApi.rename(id, name);
      await refresh();
    },
    [refresh]
  );

  const deleteWatchlist = React.useCallback(
    async (id: string) => {
      await WatchlistApi.remove(id);
      await refresh();
    },
    [refresh]
  );

  const addSymbol = React.useCallback(
    async (id: string, symbol: string) => {
      await WatchlistApi.addSymbol(id, symbol);
      await refresh();
    },
    [refresh]
  );

  const removeSymbol = React.useCallback(
    async (id: string, symbol: string) => {
      await WatchlistApi.removeSymbol(id, symbol);
      await refresh();
    },
    [refresh]
  );

  const value: WatchlistContextValue = {
    watchlists, isLoading, error, refresh,
    createWatchlist, renameWatchlist, deleteWatchlist, addSymbol, removeSymbol,
  };

  return <WatchlistContext.Provider value={value}>{children}</WatchlistContext.Provider>;
}

export function useWatchlists(): WatchlistContextValue {
  const ctx = React.useContext(WatchlistContext);
  if (!ctx) throw new Error("useWatchlists must be used within WatchlistProvider");
  return ctx;
}
