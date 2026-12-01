import * as React from "react";
import { Search, Bell, ChevronDown, LogOut, User as UserIcon } from "lucide-react";
import * as DropdownMenu from "@radix-ui/react-dropdown-menu";
import { useAuth } from "@/context/AuthContext";
import { useNavigate } from "react-router-dom";
import { Input } from "@/components/ui/input";
import { cn } from "@/lib/utils";
import { MarketApi, type MarketLiveStatus } from "@/services/api";

export type MarketDataStatusState =
  | "SIMULATED"
  | "LIVE — CONNECTED"
  | "LIVE — AWAITING MARKET DATA"
  | "LIVE — RECEIVING QUOTES"
  | "LIVE — FEED STALE"
  | "DISCONNECTED";

interface StatusDetails {
  label: MarketDataStatusState;
  pillClass: string;
  dotClass: string;
  tooltip: string;
}

function getStatusDetails(status: MarketLiveStatus | null): StatusDetails {
  if (!status || status.data_mode !== "LIVE" || !status.credentials_configured) {
    return {
      label: "SIMULATED",
      pillClass: "bg-accent/15 text-ink",
      dotClass: "bg-accent",
      tooltip: "Running in synthetic simulation mode. Exchange credentials not active.",
    };
  }

  if (!status.live_connected) {
    return {
      label: "DISCONNECTED",
      pillClass: "bg-negative/15 text-negative",
      dotClass: "bg-negative",
      tooltip: status.diagnostic_reason || `Angel One connection inactive (Provider: ${status.provider_status}).`,
    };
  }

  if (status.is_feed_stale) {
    return {
      label: "LIVE — FEED STALE",
      pillClass: "bg-negative/15 text-negative",
      dotClass: "bg-negative animate-pulse",
      tooltip: status.diagnostic_reason || `Feed stale: last quote ${status.feed_age_sec ?? "?"}s ago.`,
    };
  }

  if (status.quotes_actively_receiving) {
    return {
      label: "LIVE — RECEIVING QUOTES",
      pillClass: "bg-emerald-500/15 text-emerald-600 dark:text-emerald-400",
      dotClass: "bg-emerald-500 animate-pulse",
      tooltip: `Streaming active (WS connected, feed age ${status.feed_age_sec ?? 0}s). Accepted ${status.pipeline_total_accepted} quotes.`,
    };
  }

  if (
    status.session_state === "CLOSED" ||
    status.session_state === "HOLIDAY" ||
    status.subscriptions_established ||
    (status.subscribed_symbols_count !== undefined && status.subscribed_symbols_count > 0)
  ) {
    return {
      label: "LIVE — AWAITING MARKET DATA",
      pillClass: "bg-amber-500/15 text-amber-600 dark:text-amber-400",
      dotClass: "bg-amber-500 animate-pulse",
      tooltip: status.diagnostic_reason || `Connected & subscribed to ${status.subscribed_symbols_count ?? 0} NSE instruments. Session: ${status.session_state ?? "CLOSED"}.`,
    };
  }

  return {
    label: "LIVE — CONNECTED",
    pillClass: "bg-sky-500/15 text-sky-600 dark:text-sky-400",
    dotClass: "bg-sky-500 animate-pulse",
    tooltip: status.diagnostic_reason || "Connected to Angel One SmartStream WebSocket.",
  };
}

export function Topbar() {
  const { user, logout } = useAuth();
  const navigate = useNavigate();
  const [query, setQuery] = React.useState("");
  const [liveStatus, setLiveStatus] = React.useState<MarketLiveStatus | null>(null);

  React.useEffect(() => {
    let mounted = true;
    const checkStatus = async () => {
      try {
        const s = await MarketApi.getLiveStatus();
        if (mounted) setLiveStatus(s);
      } catch {
        // non-fatal
      }
    };
    void checkStatus();
    const timer = window.setInterval(checkStatus, 3000);
    return () => {
      mounted = false;
      window.clearInterval(timer);
    };
  }, []);

  const handleLogout = async () => {
    await logout();
    navigate("/login", { replace: true });
  };

  const status = getStatusDetails(liveStatus);

  return (
    <header className="sticky top-0 z-30 flex h-16 items-center gap-4 border-b border-border bg-surface/95 px-5 backdrop-blur">
      <div className="relative flex-1 max-w-md">
        <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
        <Input
          value={query}
          onChange={(e) => setQuery(e.target.value)}
          placeholder="Search stocks, e.g. RELIANCE, TCS..."
          className="pl-9 h-9 bg-background"
          aria-label="Search instruments"
        />
      </div>

      <div className="ml-auto flex items-center gap-3">
        <span
          className={cn("hidden sm:inline-flex items-center gap-1.5 rounded-full px-2.5 py-1 text-xs font-semibold", status.pillClass)}
          title={status.tooltip}
        >
          <span className={cn("h-1.5 w-1.5 rounded-full", status.dotClass)} />
          {status.label}
        </span>

        <button
          type="button"
          className="relative flex h-9 w-9 items-center justify-center rounded-md text-ink-muted hover:bg-ink/[0.05] hover:text-ink"
          aria-label="Notifications"
        >
          <Bell className="h-4.5 w-4.5" />
          <span className="absolute right-1.5 top-1.5 h-2 w-2 rounded-full bg-negative ring-2 ring-surface" />
        </button>

        <DropdownMenu.Root>
          <DropdownMenu.Trigger asChild>
            <button className="flex items-center gap-2 rounded-md px-2 py-1.5 hover:bg-ink/[0.05] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30">
              <div className="flex h-8 w-8 items-center justify-center rounded-full bg-primary text-xs font-bold text-white">
                {(user?.displayName ?? "U").slice(0, 1)}
              </div>
              <span className="hidden text-sm font-medium text-ink md:inline">{user?.displayName ?? "User"}</span>
              <ChevronDown className="h-3.5 w-3.5 text-ink-faint" />
            </button>
          </DropdownMenu.Trigger>
          <DropdownMenu.Portal>
            <DropdownMenu.Content
              align="end"
              sideOffset={8}
              className="z-50 w-56 rounded-md border border-border bg-surface p-1.5 shadow-popover animate-slide-up"
            >
              <div className="px-2.5 py-2">
                <p className="text-sm font-semibold text-ink">{user?.displayName}</p>
                <p className="text-xs text-ink-muted">@{user?.username}</p>
              </div>
              <DropdownMenu.Separator className="my-1 h-px bg-border" />
              <DropdownMenu.Item
                onSelect={() => navigate("/settings")}
                className="flex cursor-pointer items-center gap-2 rounded-sm px-2.5 py-2 text-sm text-ink outline-none hover:bg-ink/[0.05]"
              >
                <UserIcon className="h-4 w-4 text-ink-faint" /> Profile & settings
              </DropdownMenu.Item>
              <DropdownMenu.Item
                onSelect={handleLogout}
                className="flex cursor-pointer items-center gap-2 rounded-sm px-2.5 py-2 text-sm text-negative outline-none hover:bg-negative-bg"
              >
                <LogOut className="h-4 w-4" /> Sign out
              </DropdownMenu.Item>
            </DropdownMenu.Content>
          </DropdownMenu.Portal>
        </DropdownMenu.Root>
      </div>
    </header>
  );
}
