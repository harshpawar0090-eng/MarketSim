import { ShieldAlert } from "lucide-react";
import { Card, CardHeader, CardTitle, CardContent } from "@/components/ui/card";
import { Badge } from "@/components/ui/badge";
import type { RiskWarning } from "@/types";
import type { ConcentrationWarning } from "@/lib/analytics";

const SEVERITY_VARIANT = { LOW: "neutral", MEDIUM: "accent", HIGH: "negative" } as const;

export function RiskPanel({ warnings, concentration }: { warnings: RiskWarning[]; concentration: ConcentrationWarning[] }) {
  return (
    <Card>
      <CardHeader>
        <CardTitle>Risk Warnings (Simulated)</CardTitle>
      </CardHeader>
      <CardContent className="space-y-3">
        {warnings.length === 0 ? (
          <p className="text-sm text-ink-muted">No concentration or risk warnings from the current simulated holdings.</p>
        ) : (
          warnings.map((w) => (
            <div key={w.id} className="flex items-start gap-2.5 rounded-md border border-border p-3">
              <ShieldAlert className="mt-0.5 h-4 w-4 shrink-0 text-ink-faint" />
              <div className="flex-1">
                <p className="text-sm text-ink">{w.message}</p>
              </div>
              <Badge variant={SEVERITY_VARIANT[w.severity]}>{w.severity}</Badge>
            </div>
          ))
        )}
        {concentration.length > 0 && (
          <div className="pt-1">
            <p className="text-xs font-semibold uppercase tracking-wide text-ink-faint">Sector concentration</p>
            <ul className="mt-2 space-y-1.5">
              {concentration.map((c) => (
                <li key={c.sector} className="flex items-center justify-between text-sm">
                  <span className="text-ink-muted">{c.sector}</span>
                  <span className="font-semibold tabular-nums text-ink">{c.percent}%</span>
                </li>
              ))}
            </ul>
          </div>
        )}
      </CardContent>
    </Card>
  );
}
