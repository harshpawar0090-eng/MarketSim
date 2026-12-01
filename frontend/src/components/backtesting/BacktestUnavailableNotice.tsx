import { ServerOff, RotateCcw } from "lucide-react";
import { Button } from "@/components/ui/button";

interface BacktestUnavailableNoticeProps {
  message: string;
  onRetry: () => void;
}

// Shown whenever BacktestApi.run() rejects — i.e. whenever the real C++ backend endpoint is
// not configured or not reachable. Deliberately not a chart, not a fake summary: an explicit
// "this isn't working yet" state, per the project's no-fabricated-results requirement.
export function BacktestUnavailableNotice({ message, onRetry }: BacktestUnavailableNoticeProps) {
  return (
    <div className="flex flex-col items-center justify-center rounded-lg border border-dashed border-border bg-surface/50 px-6 py-14 text-center">
      <div className="flex h-12 w-12 items-center justify-center rounded-full bg-negative-bg text-negative">
        <ServerOff className="h-6 w-6" />
      </div>
      <p className="mt-4 text-sm font-semibold text-ink">Backtesting backend unavailable</p>
      <p className="mt-1.5 max-w-md text-sm text-ink-muted">{message}</p>
      <p className="mt-3 max-w-md text-xs text-ink-faint">
        No simulated or fabricated results are shown here. Once the C++ BacktestEngine is exposed through the existing authenticated REST API, this screen will show real equity curve, drawdown and trade data instead of this message.
      </p>
      <Button variant="outline" size="sm" className="mt-5" onClick={onRetry}>
        <RotateCcw className="h-3.5 w-3.5" /> Try again
      </Button>
    </div>
  );
}
