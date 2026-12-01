import * as React from "react";
import { useTrading } from "@/context/TradingContext";
import { useToast } from "@/components/ui/toast";
import { Card, CardContent } from "@/components/ui/card";
import { Tabs, TabsList, TabsTrigger, TabsContent } from "@/components/ui/tabs";
import { OrdersTable } from "@/components/orders/OrdersTable";
import { TradesTable } from "@/components/orders/TradesTable";

export function OrdersPage() {
  const { orders, trades, isLoading, error, cancelOrder } = useTrading();
  const { push } = useToast();
  const [isCancelling, setIsCancelling] = React.useState(false);

  async function handleCancel(orderId: string) {
    setIsCancelling(true);
    try {
      await cancelOrder(orderId);
      push({ title: "Order cancelled", description: `${orderId} has been cancelled.`, tone: "info" });
    } catch (e) {
      push({ title: "Couldn't cancel order", description: e instanceof Error ? e.message : undefined, tone: "error" });
    } finally {
      setIsCancelling(false);
    }
  }

  return (
    <div className="space-y-6">
      <div>
        <h1 className="text-xl font-bold text-ink">Orders & Trade History</h1>
        <p className="text-sm text-ink-muted">Your browser-persisted demo orders and the individual fills behind them.</p>
      </div>

      {error && <div role="alert" className="rounded-md border border-negative/30 bg-negative-bg px-3 py-2 text-sm text-negative">Some trading data could not be refreshed: {error}</div>}
      <Card>
        <CardContent className="p-5">
          {isLoading ? (
            <div className="h-64 animate-pulse rounded-md bg-ink/[0.03]" />
          ) : (
            <Tabs defaultValue="orders">
              <TabsList>
                <TabsTrigger value="orders">Orders ({orders.length})</TabsTrigger>
                <TabsTrigger value="trades">Trade History ({trades.length})</TabsTrigger>
              </TabsList>
              <TabsContent value="orders">
                <OrdersTable orders={orders} onCancel={handleCancel} isCancelling={isCancelling} />
              </TabsContent>
              <TabsContent value="trades">
                <TradesTable trades={trades} />
              </TabsContent>
            </Tabs>
          )}
        </CardContent>
      </Card>
    </div>
  );
}
