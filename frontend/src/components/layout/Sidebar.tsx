import * as React from "react";
import { NavLink } from "react-router-dom";
import { TrendingUp } from "lucide-react";
import { cn } from "@/lib/utils";
import { NAV_ITEMS } from "./navItems";
import { MarketApi } from "@/services/api";

export function Sidebar() {
  const [dataMode, setDataMode] = React.useState<"LIVE" | "SIMULATED" | "DISCONNECTED">("SIMULATED");

  React.useEffect(() => {
    let mounted = true;
    const fetchStatus = async () => {
      try {
        const s = await MarketApi.getLiveStatus();
        if (!mounted) return;
        if (s.data_mode === "LIVE") {
          setDataMode(s.live_connected ? "LIVE" : "DISCONNECTED");
        } else {
          setDataMode("SIMULATED");
        }
      } catch {
        if (mounted) setDataMode("SIMULATED");
      }
    };
    fetchStatus();
    const interval = setInterval(fetchStatus, 5000);
    return () => {
      mounted = false;
      clearInterval(interval);
    };
  }, []);

  return (
    <aside className="hidden lg:flex lg:w-60 lg:shrink-0 lg:flex-col border-r border-border bg-surface">
      <div className="flex items-center gap-2 px-5 h-16 border-b border-border">
        <div className="flex h-8 w-8 items-center justify-center rounded-md bg-primary text-white">
          <TrendingUp className="h-4.5 w-4.5" />
        </div>
        <div className="leading-tight">
          <p className="text-sm font-bold text-ink tracking-tight">MarketSim</p>
          <p className="text-[10px] font-medium text-ink-faint uppercase tracking-wider">Paper Trading Terminal</p>
        </div>
      </div>

      <nav className="flex-1 overflow-y-auto px-3 py-4 scrollbar-none">
        <ul className="space-y-0.5">
          {NAV_ITEMS.map((item) => (
            <li key={item.path}>
              <NavLink
                to={item.path}
                className={({ isActive }) =>
                  cn(
                    "group flex items-center gap-3 rounded-md px-3 py-2.5 text-sm font-medium transition-colors",
                    isActive
                      ? "bg-primary/[0.08] text-primary"
                      : "text-ink-muted hover:bg-ink/[0.04] hover:text-ink"
                  )
                }
              >
                {({ isActive }) => (
                  <>
                    <item.icon className={cn("h-4.5 w-4.5 shrink-0", isActive ? "text-primary" : "text-ink-faint group-hover:text-ink-muted")} />
                    <span className="flex-1 truncate">{item.label}</span>
                    {item.comingSoon && (
                      <span className="rounded-full bg-accent/15 px-1.5 py-0.5 text-[9px] font-bold uppercase tracking-wide text-accent-foreground">
                        Soon
                      </span>
                    )}
                  </>
                )}
              </NavLink>
            </li>
          ))}
        </ul>
      </nav>

      <div className="border-t border-border p-3.5 space-y-2">
        <div className="rounded-md bg-ink/[0.03] p-2.5 border border-border">
          <div className="flex items-center justify-between">
            <span className="text-[11px] font-medium text-ink-muted">Trading mode</span>
            <span className="rounded bg-primary/10 px-1.5 py-0.5 text-[10px] font-bold text-primary tracking-wide">
              PAPER TRADING
            </span>
          </div>
          <div className="mt-1.5 flex items-center justify-between">
            <span className="text-[11px] font-medium text-ink-muted">Market data</span>
            <span
              className={cn(
                "rounded px-1.5 py-0.5 text-[10px] font-bold tracking-wide",
                dataMode === "LIVE"
                  ? "bg-positive/10 text-positive"
                  : dataMode === "DISCONNECTED"
                  ? "bg-negative/10 text-negative"
                  : "bg-ink/10 text-ink-muted"
              )}
            >
              {dataMode}
            </span>
          </div>
          <p className="mt-2 text-[10px] text-ink-muted leading-tight">
            {dataMode === "LIVE"
              ? "Orders executed via local simulation engine. Live exchange prices active."
              : dataMode === "DISCONNECTED"
              ? "Orders executed via local simulation engine. Live exchange feed disconnected."
              : "Orders executed via local simulation engine. Simulated market prices active."}
          </p>
        </div>
      </div>
    </aside>
  );
}
