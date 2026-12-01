import { Construction } from "lucide-react";

export function PlaceholderPage({ title }: { title: string }) {
  return (
    <div className="flex min-h-[60vh] flex-col items-center justify-center rounded-lg border border-dashed border-border bg-surface/50 text-center">
      <Construction className="h-8 w-8 text-ink-faint" />
      <h2 className="mt-3 text-base font-semibold text-ink">{title}</h2>
      <p className="mt-1 max-w-sm text-sm text-ink-muted">
        This screen ships in a later build stage. The navigation entry is here now so the
        application structure is consistent from day one.
      </p>
    </div>
  );
}
