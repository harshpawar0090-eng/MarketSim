import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import { Label } from "@/components/ui/label";
import { Input } from "@/components/ui/input";
import type { DataMode, MarketDataPreferences } from "@/types";

interface MarketDataPreferencesSectionProps {
  preferences: MarketDataPreferences;
  currentDataMode: DataMode | null;
  onChange: (patch: Partial<MarketDataPreferences>) => void;
}

const MODE_LABEL: Record<DataMode, string> = {
  synthetic: "Synthetic (simulated ticks)",
  historical: "Historical replay",
  live: "Live (real NSE feed)",
};

export function MarketDataPreferencesSection({ preferences, currentDataMode, onChange }: MarketDataPreferencesSectionProps) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Market Data</CardTitle>
      </CardHeader>
      <CardContent className="space-y-5">
        <div className="rounded-md border border-border bg-ink/[0.02] p-3.5">
          <p className="text-xs font-semibold uppercase tracking-wide text-ink-faint">Current data mode</p>
          <p className="mt-1 text-sm font-semibold text-ink">{currentDataMode ? MODE_LABEL[currentDataMode] : "Unknown"}</p>
          <p className="mt-1.5 text-xs text-ink-muted">
            Live NSE data is planned through Angel One SmartAPI. The provider is not connected yet; this preference does not activate a live feed.
          </p>
        </div>

        <div>
          <Label>Preferred data mode</Label>
          <select
            value={preferences.preferredDataMode}
            onChange={(e) => onChange({ preferredDataMode: e.target.value as DataMode })}
            className="mt-1.5 h-10 w-full rounded-md border border-border bg-surface px-3 text-sm text-ink max-w-xs"
          >
            <option value="synthetic">Synthetic</option>
            <option value="historical">Historical replay</option>
            <option value="live">Live (when available)</option>
          </select>
          <p className="mt-1.5 text-xs text-ink-faint">
            <Badge variant="accent">Local only</Badge>{" "}
            Stored in this browser only. The backend determines the active data mode; changing this preference does not switch the market feed.
          </p>
        </div>

        <label className="flex items-start gap-3 rounded-md border border-border p-3.5">
          <input
            type="checkbox"
            checked={preferences.autoRefreshQuotes}
            onChange={(e) => onChange({ autoRefreshQuotes: e.target.checked })}
            className="mt-0.5 h-4 w-4 rounded border-border text-primary focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
          />
          <span>
            <span className="block text-sm font-medium text-ink">Auto-refresh quotes</span>
            <span className="block text-xs text-ink-muted">Local preference for future polling/streaming behaviour.</span>
          </span>
        </label>

        <div className="max-w-xs">
          <Label htmlFor="refresh-interval">Refresh interval (seconds)</Label>
          <Input
            id="refresh-interval"
            type="number"
            min={5}
            max={120}
            step={5}
            value={preferences.refreshIntervalSeconds}
            onChange={(e) => onChange({ refreshIntervalSeconds: Number(e.target.value) || preferences.refreshIntervalSeconds })}
            disabled={!preferences.autoRefreshQuotes}
            className="mt-1.5"
          />
        </div>
      </CardContent>
    </Card>
  );
}
