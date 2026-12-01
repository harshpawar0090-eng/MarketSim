import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { ApplicationPreferences } from "@/types";

interface ApplicationPreferencesSectionProps {
  preferences: ApplicationPreferences;
  onChange: (patch: Partial<ApplicationPreferences>) => void;
}

export function ApplicationPreferencesSection({ preferences, onChange }: ApplicationPreferencesSectionProps) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Application</CardTitle>
        <Badge variant="accent">Local only</Badge>
      </CardHeader>
      <CardContent className="space-y-5">
        <div className="flex items-center justify-between rounded-md border border-border p-3.5">
          <div>
            <p className="text-sm font-medium text-ink">Theme</p>
            <p className="text-xs text-ink-muted">MarketSim ships with one premium light theme by design.</p>
          </div>
          <Badge variant="neutral">Light (fixed)</Badge>
        </div>

        <label className="flex items-start gap-3 rounded-md border border-border p-3.5">
          <input
            type="checkbox"
            checked={preferences.notificationsEnabled}
            onChange={(e) => onChange({ notificationsEnabled: e.target.checked })}
            className="mt-0.5 h-4 w-4 rounded border-border text-primary focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
          />
          <span>
            <span className="block text-sm font-medium text-ink">In-app toast notifications</span>
            <span className="block text-xs text-ink-muted">Order confirmations, watchlist changes and errors.</span>
          </span>
        </label>

        <label className="flex items-start gap-3 rounded-md border border-border p-3.5">
          <input
            type="checkbox"
            checked={preferences.compactTables}
            onChange={(e) => onChange({ compactTables: e.target.checked })}
            className="mt-0.5 h-4 w-4 rounded border-border text-primary focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
          />
          <span>
            <span className="block text-sm font-medium text-ink">Compact tables</span>
            <span className="block text-xs text-ink-muted">Reserved for a future density option across Markets, Orders and Portfolio tables.</span>
          </span>
        </label>
      </CardContent>
    </Card>
  );
}
