import * as React from "react";
import { useNavigate } from "react-router-dom";
import { ArrowUpDown, Search, Star } from "lucide-react";
import type { Quote } from "@/types";
import { cn, formatCurrency, formatPercent, formatNumber } from "@/lib/utils";
import { Input } from "@/components/ui/input";

type SortKey = "symbol" | "ltp" | "changePercent" | "volume" | "marketCapCr";

interface StockTableProps {
  quotes: Quote[];
  nameOf?: (symbol: string) => string | undefined;
  onToggleWatch?: (symbol: string) => void;
  isWatched?: (symbol: string) => boolean;
  searchable?: boolean;
  emptyLabel?: string;
}

export function StockTable({ quotes, nameOf, onToggleWatch, isWatched, searchable = true, emptyLabel }: StockTableProps) {
  const navigate = useNavigate();
  const [query, setQuery] = React.useState("");
  const [sortKey, setSortKey] = React.useState<SortKey>("marketCapCr");
  const [sortDir, setSortDir] = React.useState<1 | -1>(-1);

  const filtered = React.useMemo(() => {
    const q = query.trim().toUpperCase();
    const base = q
      ? quotes.filter((row) => row.symbol.includes(q) || (nameOf?.(row.symbol) ?? "").toUpperCase().includes(q))
      : quotes;
    return [...base].sort((a, b) => {
      const av = a[sortKey] ?? 0;
      const bv = b[sortKey] ?? 0;
      if (typeof av === "string" || typeof bv === "string") {
        return sortDir * String(av).localeCompare(String(bv));
      }
      return sortDir * ((av as number) - (bv as number));
    });
  }, [quotes, query, sortKey, sortDir, nameOf]);

  function toggleSort(key: SortKey) {
    if (key === sortKey) {
      setSortDir((d) => (d === 1 ? -1 : 1));
    } else {
      setSortKey(key);
      setSortDir(key === "symbol" ? 1 : -1);
    }
  }

  function SortHeader({ label, k, align = "left" }: { label: string; k: SortKey; align?: "left" | "right" }) {
    return (
      <th
        role="button"
        tabIndex={0}
        onClick={() => toggleSort(k)}
        onKeyDown={(e) => (e.key === "Enter" || e.key === " ") && toggleSort(k)}
        className={cn("select-none cursor-pointer", align === "right" && "text-right")}
        aria-sort={sortKey === k ? (sortDir === 1 ? "ascending" : "descending") : "none"}
      >
        <span className={cn("inline-flex items-center gap-1", align === "right" && "flex-row-reverse")}>
          {label}
          <ArrowUpDown className={cn("h-3 w-3", sortKey === k ? "text-primary" : "text-ink-faint/60")} />
        </span>
      </th>
    );
  }

  return (
    <div>
      {searchable && (
        <div className="relative mb-3 max-w-xs">
          <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
          <Input
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search symbol or name..."
            className="h-9 pl-9"
            aria-label="Search instruments"
          />
        </div>
      )}
      <div className="max-h-[520px] overflow-y-auto rounded-md border border-border">
        <table className="fin-table">
          <thead>
            <tr>
              {onToggleWatch && <th className="w-8" aria-label="Watch" />}
              <SortHeader label="Symbol" k="symbol" />
              <SortHeader label="LTP" k="ltp" align="right" />
              <SortHeader label="Chg %" k="changePercent" align="right" />
              <SortHeader label="Volume" k="volume" align="right" />
              <SortHeader label="Mkt Cap (Cr)" k="marketCapCr" align="right" />
            </tr>
          </thead>
          <tbody>
            {filtered.map((row) => (
              <tr key={row.symbol} onClick={() => navigate(`/stocks/${row.symbol}`)}>
                {onToggleWatch && (
                  <td
                    onClick={(e) => {
                      e.stopPropagation();
                      onToggleWatch(row.symbol);
                    }}
                    className="text-center"
                  >
                    <Star
                      className={cn(
                        "h-4 w-4 mx-auto transition-colors",
                        isWatched?.(row.symbol) ? "fill-accent text-accent" : "text-ink-faint hover:text-accent"
                      )}
                    />
                  </td>
                )}
                <td>
                  <p className="font-semibold text-ink">{row.symbol}</p>
                  {nameOf && <p className="text-xs text-ink-faint truncate max-w-[180px]">{nameOf(row.symbol)}</p>}
                </td>
                <td className="text-right font-medium">
                  {row.ltp === 0 ? (
                    <span className="text-xs text-ink-muted italic">Awaiting Quote</span>
                  ) : (
                    formatCurrency(row.ltp)
                  )}
                </td>
                <td className={cn("text-right font-semibold", row.changePercent >= 0 ? "text-positive" : "text-negative")}>
                  {row.ltp === 0 ? "—" : formatPercent(row.changePercent)}
                </td>
                <td className="text-right text-ink-muted">{new Intl.NumberFormat("en-IN", { notation: "compact" }).format(row.volume)}</td>
                <td className="text-right text-ink-muted">{formatNumber(row.marketCapCr ?? 0, 0)}</td>
              </tr>
            ))}
            {filtered.length === 0 && (
              <tr>
                <td colSpan={onToggleWatch ? 6 : 5} className="py-8 text-center text-sm text-ink-faint">
                  {emptyLabel ?? "No instruments match your search."}
                </td>
              </tr>
            )}
          </tbody>
        </table>
      </div>
    </div>
  );
}
