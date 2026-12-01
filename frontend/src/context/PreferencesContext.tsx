import * as React from "react";
import type { UserPreferences } from "@/types";

// Local-only preferences (Settings page). There is no backend endpoint for these yet, so they
// are explicitly persisted to localStorage on this device/browser only — never presented as
// synced to the C++ backend/SQLite. See SettingsPage for the "Local only" labelling.
const STORAGE_KEY = "marketsim.preferences.v1";

const DEFAULT_PREFERENCES: UserPreferences = {
  trading: {
    defaultOrderType: "MARKET",
    defaultProduct: "DELIVERY",
    skipOrderConfirmation: false,
  },
  marketData: {
    preferredDataMode: "synthetic",
    autoRefreshQuotes: true,
    refreshIntervalSeconds: 10,
  },
  application: {
    notificationsEnabled: true,
    compactTables: false,
  },
};

function loadPreferences(): UserPreferences {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (!raw) return DEFAULT_PREFERENCES;
    const parsed = JSON.parse(raw);
    return {
      trading: { ...DEFAULT_PREFERENCES.trading, ...parsed.trading },
      marketData: { ...DEFAULT_PREFERENCES.marketData, ...parsed.marketData },
      application: { ...DEFAULT_PREFERENCES.application, ...parsed.application },
    };
  } catch {
    return DEFAULT_PREFERENCES;
  }
}

interface PreferencesContextValue {
  preferences: UserPreferences;
  updateTrading: (patch: Partial<UserPreferences["trading"]>) => void;
  updateMarketData: (patch: Partial<UserPreferences["marketData"]>) => void;
  updateApplication: (patch: Partial<UserPreferences["application"]>) => void;
  resetToDefaults: () => void;
}

const PreferencesContext = React.createContext<PreferencesContextValue | null>(null);

export function PreferencesProvider({ children }: { children: React.ReactNode }) {
  const [preferences, setPreferences] = React.useState<UserPreferences>(() => loadPreferences());

  const persist = React.useCallback((next: UserPreferences) => {
    setPreferences(next);
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(next));
    } catch {
      // Best-effort only: a full/blocked localStorage should not crash the Settings page.
    }
  }, []);

  const updateTrading = React.useCallback(
    (patch: Partial<UserPreferences["trading"]>) =>
      persist({ ...preferences, trading: { ...preferences.trading, ...patch } }),
    [preferences, persist]
  );
  const updateMarketData = React.useCallback(
    (patch: Partial<UserPreferences["marketData"]>) =>
      persist({ ...preferences, marketData: { ...preferences.marketData, ...patch } }),
    [preferences, persist]
  );
  const updateApplication = React.useCallback(
    (patch: Partial<UserPreferences["application"]>) =>
      persist({ ...preferences, application: { ...preferences.application, ...patch } }),
    [preferences, persist]
  );
  const resetToDefaults = React.useCallback(() => persist(DEFAULT_PREFERENCES), [persist]);

  const value: PreferencesContextValue = { preferences, updateTrading, updateMarketData, updateApplication, resetToDefaults };

  return <PreferencesContext.Provider value={value}>{children}</PreferencesContext.Provider>;
}

export function usePreferences(): PreferencesContextValue {
  const ctx = React.useContext(PreferencesContext);
  if (!ctx) throw new Error("usePreferences must be used within PreferencesProvider");
  return ctx;
}
