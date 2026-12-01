import * as React from "react";
import { AlertCircle, Loader2 } from "lucide-react";
import type { OrderSide, OrderType, ProductType, Quote } from "@/types";
import { Button } from "@/components/ui/button";
import { Input } from "@/components/ui/input";
import { Label } from "@/components/ui/label";
import { Tabs, TabsList, TabsTrigger } from "@/components/ui/tabs";
import {
  Dialog, DialogContent, DialogHeader, DialogTitle, DialogDescription, DialogFooter,
} from "@/components/ui/dialog";
import { useTrading } from "@/context/TradingContext";
import { useToast } from "@/components/ui/toast";
import { cn, formatCurrency } from "@/lib/utils";

interface OrderTicketProps {
  quote: Quote;
  initialSide?: OrderSide;
}

export function OrderTicket({ quote, initialSide = "BUY" }: OrderTicketProps) {
  const { summary, holdings, orders, placeOrder } = useTrading();
  const { push } = useToast();

  const [side, setSide] = React.useState<OrderSide>(initialSide);
  const [orderType, setOrderType] = React.useState<OrderType>("MARKET");
  const [product, setProduct] = React.useState<ProductType>("DELIVERY");
  const [quantity, setQuantity] = React.useState("1");
  const [limitPrice, setLimitPrice] = React.useState(quote.ltp.toFixed(2));
  const lastSymbolRef = React.useRef(quote.symbol);
  const idempotencyKeyRef = React.useRef<string>("");
  const [confirmOpen, setConfirmOpen] = React.useState(false);
  const [isSubmitting, setIsSubmitting] = React.useState(false);
  const [formError, setFormError] = React.useState<string | null>(null);

  React.useEffect(() => setSide(initialSide), [initialSide]);
  React.useEffect(() => {
    // Refresh the default price only when the selected instrument changes.
    // Ordinary quote ticks must not overwrite a limit price the user is editing.
    if (lastSymbolRef.current !== quote.symbol) {
      lastSymbolRef.current = quote.symbol;
      setLimitPrice(quote.ltp.toFixed(2));
    }
  }, [quote.symbol, quote.ltp]);

  const qty = Number(quantity) || 0;
  const price = orderType === "MARKET" ? quote.ltp : Number(limitPrice) || 0;
  const estimatedValue = qty * price;
  const holding = holdings.find((h) => h.symbol === quote.symbol);
  const heldQty = holding?.quantity ?? 0;
  const reservedSellQty = orders
    .filter((order) => order.symbol === quote.symbol && order.side === "SELL" &&
      ["OPEN", "PENDING", "PARTIALLY_FILLED", "TRIGGERED"].includes(order.status))
    .reduce((sum, order) => sum + Math.max(0, order.quantity - order.filledQuantity), 0);
  const availableQty = Math.max(0, heldQty - reservedSellQty);

  function validate(): string | null {
    if (qty <= 0) return "Quantity must be greater than zero.";
    if (orderType === "LIMIT" && price <= 0) return "Enter a valid limit price.";
    if (side === "SELL" && qty > availableQty) return `Only ${availableQty} ${quote.symbol} shares are available to sell. ${reservedSellQty} shares are reserved by open sell orders.`;
    if (side === "BUY" && summary && estimatedValue * 1.0015 > summary.cashBalance) {
      return `Estimated cost ${formatCurrency(estimatedValue * 1.0015)} exceeds available cash ${formatCurrency(summary.cashBalance)}.`;
    }
    return null;
  }

  function handleReview() {
    const error = validate();
    setFormError(error);
    if (!error) {
      idempotencyKeyRef.current = typeof crypto !== "undefined" && crypto.randomUUID
        ? crypto.randomUUID()
        : `ord-${Date.now()}-${Math.random().toString(36).slice(2, 10)}`;
      setConfirmOpen(true);
    }
  }

  async function handleConfirm() {
    setIsSubmitting(true);
    try {
      const result = await placeOrder({
        symbol: quote.symbol,
        side,
        type: orderType as "MARKET" | "LIMIT",
        product,
        quantity: qty,
        limitPrice: orderType === "LIMIT" ? price : undefined,
        idempotencyKey: idempotencyKeyRef.current || undefined,
      });
      setConfirmOpen(false);
      push({
        title: result.trade ? `Order filled: ${side} ${qty} ${quote.symbol}` : `Order placed: ${side} ${qty} ${quote.symbol}`,
        description: result.trade
          ? `Executed at ${formatCurrency(result.trade.price)} per share.`
          : `Resting as an open ${orderType.toLowerCase()} order at ${formatCurrency(price)}.`,
        tone: "success",
      });
    } catch (e) {
      setConfirmOpen(false);
      push({ title: "Order rejected", description: e instanceof Error ? e.message : "Something went wrong.", tone: "error" });
    } finally {
      setIsSubmitting(false);
    }
  }

  return (
    <div className="space-y-5">
      <Tabs value={side} onValueChange={(v) => setSide(v as OrderSide)}>
        <TabsList className="grid w-full grid-cols-2">
          <TabsTrigger value="BUY" className="data-[state=active]:!text-positive">Buy</TabsTrigger>
          <TabsTrigger value="SELL" className="data-[state=active]:!text-negative">Sell</TabsTrigger>
        </TabsList>
      </Tabs>

      <div className="grid grid-cols-2 gap-3">
        <div>
          <Label>Order Type</Label>
          <Tabs value={orderType} onValueChange={(v) => setOrderType(v as OrderType)}>
            <TabsList className="mt-1.5 grid grid-cols-2">
              <TabsTrigger value="MARKET">Market</TabsTrigger>
              <TabsTrigger value="LIMIT">Limit</TabsTrigger>
            </TabsList>
          </Tabs>
        </div>
        <div>
          <Label>Product</Label>
          <Tabs value={product} onValueChange={(v) => setProduct(v as ProductType)}>
            <TabsList className="mt-1.5 grid grid-cols-2">
              <TabsTrigger value="DELIVERY">Delivery</TabsTrigger>
              <TabsTrigger value="INTRADAY">Intraday</TabsTrigger>
            </TabsList>
          </Tabs>
        </div>
      </div>

      <div className="grid grid-cols-2 gap-3">
        <div>
          <Label htmlFor="qty">Quantity</Label>
          <Input id="qty" type="number" min={1} value={quantity} onChange={(e) => setQuantity(e.target.value)} className="mt-1.5" />
          {side === "SELL" && <p className="mt-1 text-xs text-ink-faint">Held: {heldQty} · Reserved: {reservedSellQty} · Available: {availableQty}</p>}
        </div>
        <div>
          <Label htmlFor="price">Price</Label>
          <Input
            id="price"
            type="number"
            step="0.05"
            value={orderType === "MARKET" ? quote.ltp.toFixed(2) : limitPrice}
            onChange={(e) => setLimitPrice(e.target.value)}
            disabled={orderType === "MARKET"}
            className="mt-1.5"
          />
        </div>
      </div>

      {formError && (
        <div role="alert" className="flex items-start gap-2 rounded-md border border-negative/30 bg-negative-bg px-3 py-2.5 text-xs text-negative">
          <AlertCircle className="mt-0.5 h-3.5 w-3.5 shrink-0" />
          <span>{formError}</span>
        </div>
      )}

      <div className="rounded-md bg-ink/[0.03] p-3.5 text-sm">
        <div className="flex justify-between text-ink-muted"><span>Estimated value</span><span className="font-semibold text-ink tabular-nums">{formatCurrency(estimatedValue)}</span></div>
        <div className="mt-1 flex justify-between text-ink-muted"><span>Available cash</span><span className="tabular-nums">{summary ? formatCurrency(summary.cashBalance) : "—"}</span></div>
        <div className="mt-1 flex justify-between text-ink-muted"><span>Reserved for open buys</span><span className="tabular-nums">{summary ? formatCurrency(summary.reservedCash) : "—"}</span></div>
        {orderType === "LIMIT" && side === "BUY" && <div className="mt-1 flex justify-between text-ink-muted"><span>Estimated reservation</span><span className="tabular-nums">{formatCurrency(estimatedValue * 1.0015)}</span></div>}
      </div>

      <Button
        className="w-full"
        size="lg"
        variant={side === "BUY" ? "positive" : "negative"}
        onClick={handleReview}
      >
        Review {side === "BUY" ? "Buy" : "Sell"} Order
      </Button>

      <Dialog open={confirmOpen} onOpenChange={setConfirmOpen}>
        <DialogContent>
          <DialogHeader>
            <DialogTitle>Confirm {side === "BUY" ? "buy" : "sell"} order</DialogTitle>
            <DialogDescription>Review the details below before this order is sent for simulated execution.</DialogDescription>
          </DialogHeader>
          <div className="space-y-2 px-6 pb-4 text-sm">
            <Row label="Symbol" value={quote.symbol} />
            <Row label="Side" value={side} className={side === "BUY" ? "text-positive" : "text-negative"} />
            <Row label="Order Type" value={orderType} />
            <Row label="Product" value={product} />
            <Row label="Quantity" value={String(qty)} />
            <Row label="Price" value={orderType === "MARKET" ? `${formatCurrency(quote.ltp)} (market)` : formatCurrency(price)} />
            <div className="my-2 h-px bg-border" />
            <Row label="Estimated Value" value={formatCurrency(estimatedValue)} bold />
          </div>
          <DialogFooter>
            <Button variant="outline" onClick={() => setConfirmOpen(false)} disabled={isSubmitting}>Cancel</Button>
            <Button variant={side === "BUY" ? "positive" : "negative"} onClick={handleConfirm} disabled={isSubmitting}>
              {isSubmitting && <Loader2 className="h-4 w-4 animate-spin" />}
              Confirm Order
            </Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </div>
  );
}

function Row({ label, value, bold, className }: { label: string; value: string; bold?: boolean; className?: string }) {
  return (
    <div className="flex justify-between">
      <span className="text-ink-muted">{label}</span>
      <span className={cn("tabular-nums", bold ? "font-bold text-ink" : "font-medium text-ink", className)}>{value}</span>
    </div>
  );
}
