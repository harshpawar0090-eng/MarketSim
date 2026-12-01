import * as React from "react";
import { Plus, Pencil, Trash2, X, Search, Star } from "lucide-react";
import { useNavigate } from "react-router-dom";
import { useWatchlists } from "@/context/WatchlistContext";
import { useTrading } from "@/context/TradingContext";
import { useAsync } from "@/hooks/useAsync";
import { MarketApi } from "@/services/api";
import { useToast } from "@/components/ui/toast";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { Card, CardContent } from "@/components/ui/card";
import {
  Dialog, DialogContent, DialogHeader, DialogTitle, DialogDescription, DialogFooter,
} from "@/components/ui/dialog";
import { cn, formatCurrency, formatPercent } from "@/lib/utils";

export function WatchlistsPage() {
  const { watchlists, isLoading, createWatchlist, renameWatchlist, deleteWatchlist, addSymbol, removeSymbol } = useWatchlists();
  const { marketRevision } = useTrading();
  const quotes = useAsync(() => MarketApi.getQuotes(), [marketRevision]);
  const instruments = useAsync(() => MarketApi.getInstruments(), []);
  const { push } = useToast();
  const navigate = useNavigate();

  const [activeId, setActiveId] = React.useState<string | null>(null);
  const [createOpen, setCreateOpen] = React.useState(false);
  const [newName, setNewName] = React.useState("");
  const [renamingId, setRenamingId] = React.useState<string | null>(null);
  const [renameValue, setRenameValue] = React.useState("");
  const [deleteTarget, setDeleteTarget] = React.useState<string | null>(null);
  const [addQuery, setAddQuery] = React.useState("");

  React.useEffect(() => {
    if (!activeId && watchlists.length > 0) setActiveId(watchlists[0].id);
  }, [activeId, watchlists]);

  const active = watchlists.find((w) => w.id === activeId) ?? watchlists[0];

  const quoteFor = (symbol: string) => quotes.data?.find((q) => q.symbol === symbol);
  const nameFor = (symbol: string) => instruments.data?.find((i) => i.symbol === symbol)?.name ?? symbol;

  const searchResults = React.useMemo(() => {
    const q = addQuery.trim().toUpperCase();
    if (!q || !instruments.data) return [];
    return instruments.data
      .filter((i) => (i.symbol.includes(q) || i.name.toUpperCase().includes(q)) && !active?.items.some((item) => item.symbol === i.symbol))
      .slice(0, 6);
  }, [addQuery, instruments.data, active]);

  async function handleCreate() {
    try {
      const wl = await createWatchlist(newName);
      setNewName("");
      setCreateOpen(false);
      setActiveId(wl.id);
      push({ title: "Watchlist created", description: `"${wl.name}" is ready to use.`, tone: "success" });
    } catch (e) {
      push({ title: "Couldn't create watchlist", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  async function handleRename(id: string) {
    try {
      await renameWatchlist(id, renameValue);
      setRenamingId(null);
      push({ title: "Watchlist renamed", tone: "success" });
    } catch (e) {
      push({ title: "Couldn't rename", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  async function handleDelete() {
    if (!deleteTarget) return;
    const wl = watchlists.find((w) => w.id === deleteTarget);
    try {
      await deleteWatchlist(deleteTarget);
      if (activeId === deleteTarget) setActiveId(null);
      push({ title: "Watchlist deleted", description: wl ? `"${wl.name}" has been removed.` : undefined, tone: "info" });
    } catch (e) {
      push({ title: "Couldn't delete", description: e instanceof Error ? e.message : undefined, tone: "error" });
    } finally {
      setDeleteTarget(null);
    }
  }

  async function handleAdd(symbol: string) {
    if (!active) return;
    try {
      await addSymbol(active.id, symbol);
      setAddQuery("");
      push({ title: `Added ${symbol}`, description: `Added to ${active.name}.`, tone: "success" });
    } catch (e) {
      push({ title: "Couldn't add symbol", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  async function handleRemove(symbol: string) {
    if (!active) return;
    try {
      await removeSymbol(active.id, symbol);
      push({ title: `Removed ${symbol}`, tone: "info" });
    } catch (e) {
      push({ title: "Couldn't remove symbol", description: e instanceof Error ? e.message : undefined, tone: "error" });
    }
  }

  return (
    <div className="space-y-6">
      <div className="flex items-center justify-between">
        <div>
          <h1 className="text-xl font-bold text-ink">Watchlists</h1>
          <p className="text-sm text-ink-muted">Organise the instruments you're tracking into named lists.</p>
        </div>
        <Button onClick={() => setCreateOpen(true)}>
          <Plus className="h-4 w-4" /> New watchlist
        </Button>
      </div>

      <div className="grid grid-cols-1 gap-5 lg:grid-cols-4">
        {/* Watchlist tabs */}
        <Card className="lg:col-span-1 h-fit">
          <CardContent className="p-2">
            <ul className="space-y-1">
              {watchlists.map((w) => (
                <li key={w.id}>
                  {renamingId === w.id ? (
                    <div className="flex items-center gap-1 p-1">
                      <Input
                        autoFocus
                        value={renameValue}
                        onChange={(e) => setRenameValue(e.target.value)}
                        onKeyDown={(e) => e.key === "Enter" && handleRename(w.id)}
                        className="h-8 text-sm"
                      />
                      <Button size="sm" onClick={() => handleRename(w.id)}>Save</Button>
                      <button onClick={() => setRenamingId(null)} className="p-1 text-ink-faint hover:text-ink">
                        <X className="h-3.5 w-3.5" />
                      </button>
                    </div>
                  ) : (
                    <button
                      onClick={() => setActiveId(w.id)}
                      className={cn(
                        "group flex w-full items-center justify-between rounded-md px-3 py-2 text-left text-sm font-medium transition-colors",
                        active?.id === w.id ? "bg-primary/[0.08] text-primary" : "text-ink-muted hover:bg-ink/[0.04] hover:text-ink"
                      )}
                    >
                      <span className="truncate">{w.name} <span className="text-xs text-ink-faint">({w.items.length})</span></span>
                      <span className="hidden items-center gap-1 group-hover:flex">
                        <Pencil
                          className="h-3.5 w-3.5 hover:text-primary"
                          onClick={(e) => {
                            e.stopPropagation();
                            setRenamingId(w.id);
                            setRenameValue(w.name);
                          }}
                        />
                        <Trash2
                          className="h-3.5 w-3.5 hover:text-negative"
                          onClick={(e) => {
                            e.stopPropagation();
                            setDeleteTarget(w.id);
                          }}
                        />
                      </span>
                    </button>
                  )}
                </li>
              ))}
            </ul>
          </CardContent>
        </Card>

        {/* Active watchlist contents */}
        <Card className="lg:col-span-3">
          <CardContent className="p-5">
            {active ? (
              <>
                <div className="relative mb-4 max-w-sm">
                  <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-ink-faint" />
                  <Input
                    value={addQuery}
                    onChange={(e) => setAddQuery(e.target.value)}
                    placeholder={`Add a symbol to ${active.name}...`}
                    className="h-9 pl-9"
                  />
                  {searchResults.length > 0 && (
                    <div className="absolute z-20 mt-1 w-full rounded-md border border-border bg-surface shadow-popover animate-slide-up">
                      {searchResults.map((i) => (
                        <button
                          key={i.symbol}
                          onClick={() => handleAdd(i.symbol)}
                          className="flex w-full items-center justify-between px-3 py-2 text-left text-sm hover:bg-primary/[0.05]"
                        >
                          <span className="font-semibold text-ink">{i.symbol}</span>
                          <span className="truncate text-xs text-ink-faint">{i.name}</span>
                        </button>
                      ))}
                    </div>
                  )}
                </div>

                {isLoading || quotes.isLoading ? (
                  <div className="animate-pulse h-64 rounded-md bg-ink/[0.03]" />
                ) : active.items.length === 0 ? (
                  <div className="flex flex-col items-center justify-center rounded-md border border-dashed border-border py-12 text-center">
                    <Star className="h-6 w-6 text-ink-faint" />
                    <p className="mt-2 text-sm font-medium text-ink">No symbols yet</p>
                    <p className="text-xs text-ink-muted">Use the search box above to add your first stock.</p>
                  </div>
                ) : (
                  <table className="fin-table">
                    <thead>
                      <tr>
                        <th>Symbol</th>
                        <th className="text-right">LTP</th>
                        <th className="text-right">Chg %</th>
                        <th className="w-10" />
                      </tr>
                    </thead>
                    <tbody>
                      {active.items.map((item) => {
                        const q = quoteFor(item.symbol);
                        return (
                          <tr key={item.symbol} onClick={() => navigate(`/stocks/${item.symbol}`)}>
                            <td>
                              <p className="font-semibold text-ink">{item.symbol}</p>
                              <p className="text-xs text-ink-faint truncate max-w-[220px]">{nameFor(item.symbol)}</p>
                            </td>
                            <td className="text-right font-medium">{q ? formatCurrency(q.ltp) : "—"}</td>
                            <td className={cn("text-right font-semibold", (q?.changePercent ?? 0) >= 0 ? "text-positive" : "text-negative")}>
                              {q ? formatPercent(q.changePercent) : "—"}
                            </td>
                            <td
                              className="text-right"
                              onClick={(e) => {
                                e.stopPropagation();
                                handleRemove(item.symbol);
                              }}
                            >
                              <button aria-label={`Remove ${item.symbol}`} className="text-ink-faint hover:text-negative">
                                <X className="h-4 w-4" />
                              </button>
                            </td>
                          </tr>
                        );
                      })}
                    </tbody>
                  </table>
                )}
              </>
            ) : (
              <p className="py-10 text-center text-sm text-ink-muted">Create a watchlist to get started.</p>
            )}
          </CardContent>
        </Card>
      </div>

      {/* Create watchlist dialog */}
      <Dialog open={createOpen} onOpenChange={setCreateOpen}>
        <DialogContent>
          <DialogHeader>
            <DialogTitle>New watchlist</DialogTitle>
            <DialogDescription>Give it a short, memorable name.</DialogDescription>
          </DialogHeader>
          <div className="px-6 pb-2">
            <Label htmlFor="wl-name">Name</Label>
            <Input
              id="wl-name"
              autoFocus
              value={newName}
              onChange={(e) => setNewName(e.target.value)}
              onKeyDown={(e) => e.key === "Enter" && handleCreate()}
              placeholder="e.g. Banking Watch"
              className="mt-1.5"
            />
          </div>
          <DialogFooter>
            <Button variant="outline" onClick={() => setCreateOpen(false)}>Cancel</Button>
            <Button onClick={handleCreate} disabled={!newName.trim()}>Create</Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>

      {/* Delete confirmation — easy reversal / error prevention */}
      <Dialog open={!!deleteTarget} onOpenChange={(open) => !open && setDeleteTarget(null)}>
        <DialogContent>
          <DialogHeader>
            <DialogTitle>Delete this watchlist?</DialogTitle>
            <DialogDescription>
              This removes "{watchlists.find((w) => w.id === deleteTarget)?.name}" and its symbols. This cannot be undone.
            </DialogDescription>
          </DialogHeader>
          <DialogFooter>
            <Button variant="outline" onClick={() => setDeleteTarget(null)}>Cancel</Button>
            <Button variant="negative" onClick={handleDelete}>Delete watchlist</Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </div>
  );
}
