import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import { Label } from "@/components/ui/label";
import { Tabs, TabsList, TabsTrigger } from "@/components/ui/tabs";
import type { TradingPreferences } from "@/types";

interface TradingPreferencesSectionProps {
  preferences: TradingPreferences;
  onChange: (patch: Partial<TradingPreferences>) => void;
}

export function TradingPreferencesSection({ preferences, onChange }: TradingPreferencesSectionProps) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Trading Preferences</CardTitle>
        <Badge variant="accent">Local only</Badge>
      </CardHeader>
      <CardContent className="space-y-5">
        <div>
          <Label>Default order type</Label>
          <Tabs value={preferences.defaultOrderType} onValueChange={(v) => onChange({ defaultOrderType: v as TradingPreferences["defaultOrderType"] })}>
            <TabsList className="mt-1.5 grid grid-cols-2">
              <TabsTrigger value="MARKET">Market</TabsTrigger>
              <TabsTrigger value="LIMIT">Limit</TabsTrigger>
            </TabsList>
          </Tabs>
        </div>

        <div>
          <Label>Default product</Label>
          <Tabs value={preferences.defaultProduct} onValueChange={(v) => onChange({ defaultProduct: v as TradingPreferences["defaultProduct"] })}>
            <TabsList className="mt-1.5 grid grid-cols-2">
              <TabsTrigger value="DELIVERY">Delivery</TabsTrigger>
              <TabsTrigger value="INTRADAY">Intraday</TabsTrigger>
            </TabsList>
          </Tabs>
        </div>

        <label className="flex items-start gap-3 rounded-md border border-border p-3.5">
          <input
            type="checkbox"
            checked={preferences.skipOrderConfirmation}
            onChange={(e) => onChange({ skipOrderConfirmation: e.target.checked })}
            className="mt-0.5 h-4 w-4 rounded border-border text-primary focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-primary/30"
          />
          <span>
            <span className="block text-sm font-medium text-ink">Skip the confirmation dialog for orders</span>
            <span className="block text-xs text-ink-muted">
              Not recommended. Order Prevention is one of this app's core usability rules — leave this off unless
              you specifically want faster, single-click order placement.
            </span>
          </span>
        </label>

        <p className="text-xs text-ink-faint">
          Saved to this browser only (local storage). There is no backend preferences endpoint yet, so this does
          not sync across devices.
        </p>
      </CardContent>
    </Card>
  );
}
