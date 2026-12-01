import * as React from "react";
import {
  createChart,
  ColorType,
  CrosshairMode,
  type IChartApi,
  type ISeriesApi,
  type UTCTimestamp,
} from "lightweight-charts";
import type { OhlcBar } from "@/types";
import { formatCurrency, formatNumber } from "@/lib/utils";

export type ChartMode = "candlestick" | "line";

export interface ChartIndicators {
  sma20: boolean;
  ema20: boolean;
  rsi14: boolean;
}

interface CandlestickChartProps {
  bars: OhlcBar[];
  height?: number;
  chartMode?: ChartMode;
  indicators?: ChartIndicators;
  intraday?: boolean;
}

function computeSma(bars: OhlcBar[], period = 20): Array<{ time: UTCTimestamp; value: number }> {
  const out: Array<{ time: UTCTimestamp; value: number }> = [];
  if (bars.length < period) return out;
  let sum = 0;
  for (let i = 0; i < bars.length; i++) {
    sum += bars[i].close;
    if (i >= period) sum -= bars[i - period].close;
    if (i >= period - 1) {
      out.push({ time: bars[i].time as UTCTimestamp, value: +(sum / period).toFixed(2) });
    }
  }
  return out;
}

function computeEma(bars: OhlcBar[], period = 20): Array<{ time: UTCTimestamp; value: number }> {
  const out: Array<{ time: UTCTimestamp; value: number }> = [];
  if (bars.length < period) return out;
  const k = 2 / (period + 1);
  let ema = 0;
  for (let i = 0; i < period; i++) ema += bars[i].close;
  ema /= period;
  out.push({ time: bars[period - 1].time as UTCTimestamp, value: +ema.toFixed(2) });
  for (let i = period; i < bars.length; i++) {
    ema = bars[i].close * k + ema * (1 - k);
    out.push({ time: bars[i].time as UTCTimestamp, value: +ema.toFixed(2) });
  }
  return out;
}

function computeRsi(bars: OhlcBar[], period = 14): Array<{ time: UTCTimestamp; value: number }> {
  const out: Array<{ time: UTCTimestamp; value: number }> = [];
  if (bars.length <= period) return out;

  let avgGain = 0;
  let avgLoss = 0;
  for (let i = 1; i <= period; i++) {
    const diff = bars[i].close - bars[i - 1].close;
    if (diff >= 0) avgGain += diff;
    else avgLoss += Math.abs(diff);
  }
  avgGain /= period;
  avgLoss /= period;

  const toRsi = (g: number, l: number) => (l === 0 ? 100 : +(100 - 100 / (1 + g / l)).toFixed(2));
  out.push({ time: bars[period].time as UTCTimestamp, value: toRsi(avgGain, avgLoss) });

  for (let i = period + 1; i < bars.length; i++) {
    const diff = bars[i].close - bars[i - 1].close;
    const gain = diff >= 0 ? diff : 0;
    const loss = diff < 0 ? Math.abs(diff) : 0;
    avgGain = (avgGain * (period - 1) + gain) / period;
    avgLoss = (avgLoss * (period - 1) + loss) / period;
    out.push({ time: bars[i].time as UTCTimestamp, value: toRsi(avgGain, avgLoss) });
  }
  return out;
}

export function CandlestickChart({
  bars,
  height = 400,
  chartMode = "candlestick",
  indicators = { sma20: false, ema20: false, rsi14: false },
  intraday = false,
}: CandlestickChartProps) {
  const containerRef = React.useRef<HTMLDivElement>(null);
  const chartRef = React.useRef<IChartApi | null>(null);
  const [hoveredBar, setHoveredBar] = React.useState<OhlcBar | null>(null);

  const sortedBars = React.useMemo(() => {
    const dedup = new Map<number, OhlcBar>();
    for (const b of bars) {
      if (Number.isFinite(b.time) && b.time > 0 && Number.isFinite(b.close)) {
        dedup.set(b.time, b);
      }
    }
    return [...dedup.values()].sort((a, b) => a.time - b.time);
  }, [bars]);

  const latestBar = sortedBars.length > 0 ? sortedBars[sortedBars.length - 1] : null;
  const activeBar = hoveredBar ?? latestBar;
  const rsiSeriesData = React.useMemo(
    () => (indicators.rsi14 ? computeRsi(sortedBars, 14) : []),
    [sortedBars, indicators.rsi14]
  );
  const latestRsi = rsiSeriesData.length > 0 ? rsiSeriesData[rsiSeriesData.length - 1].value : null;

  React.useEffect(() => {
    if (!containerRef.current || sortedBars.length === 0) return;

    const chart = createChart(containerRef.current, {
      height,
      layout: {
        background: { type: ColorType.Solid, color: "#FFFFFF" },
        textColor: "#6B6B85",
        fontFamily: "Inter, sans-serif",
        fontSize: 11,
      },
      grid: {
        vertLines: { color: "#EFEFF6" },
        horzLines: { color: "#EFEFF6" },
      },
      crosshair: { mode: CrosshairMode.Normal },
      handleScroll: { mouseWheel: true, pressedMouseMove: true, horzTouchDrag: true, vertTouchDrag: false },
      handleScale: { mouseWheel: true, pinch: true, axisPressedMouseMove: true },
      rightPriceScale: { borderColor: "#E4E6F0" },
      timeScale: { borderColor: "#E4E6F0", timeVisible: intraday, secondsVisible: false },
    });
    chartRef.current = chart;

    let mainSeries: ISeriesApi<"Candlestick"> | ISeriesApi<"Line">;
    if (chartMode === "line") {
      const lineSeries = chart.addLineSeries({
        color: "#373080",
        lineWidth: 2,
        priceLineVisible: true,
        lastValueVisible: true,
      });
      lineSeries.setData(sortedBars.map((b) => ({ time: b.time as UTCTimestamp, value: b.close })));
      mainSeries = lineSeries;
    } else {
      const candleSeries = chart.addCandlestickSeries({
        upColor: "#16864B",
        downColor: "#D64545",
        borderUpColor: "#16864B",
        borderDownColor: "#D64545",
        wickUpColor: "#16864B",
        wickDownColor: "#D64545",
        priceLineVisible: true,
        lastValueVisible: true,
      });
      candleSeries.setData(
        sortedBars.map((b) => ({
          time: b.time as UTCTimestamp,
          open: b.open,
          high: b.high,
          low: b.low,
          close: b.close,
        }))
      );
      mainSeries = candleSeries;
    }

    if (indicators.sma20) {
      const smaData = computeSma(sortedBars, 20);
      if (smaData.length > 0) {
        const smaSeries = chart.addLineSeries({
          color: "#D97706",
          lineWidth: 1,
          priceLineVisible: false,
          lastValueVisible: false,
          title: "SMA 20",
        });
        smaSeries.setData(smaData);
      }
    }

    if (indicators.ema20) {
      const emaData = computeEma(sortedBars, 20);
      if (emaData.length > 0) {
        const emaSeries = chart.addLineSeries({
          color: "#0284C7",
          lineWidth: 1,
          priceLineVisible: false,
          lastValueVisible: false,
          title: "EMA 20",
        });
        emaSeries.setData(emaData);
      }
    }

    if (indicators.rsi14 && rsiSeriesData.length > 0) {
      const rsiSeries = chart.addLineSeries({
        color: "#7C3AED",
        lineWidth: 1,
        priceScaleId: "rsi",
        priceLineVisible: false,
        lastValueVisible: true,
        title: "RSI 14",
      });
      rsiSeries.priceScale().applyOptions({
        scaleMargins: { top: 0.72, bottom: 0.16 },
      });
      rsiSeries.setData(rsiSeriesData);
    }

    const volumeSeries = chart.addHistogramSeries({
      priceFormat: { type: "volume" },
      priceScaleId: "volume",
      color: "#373080",
    });
    volumeSeries.priceScale().applyOptions({ scaleMargins: { top: 0.84, bottom: 0 } });
    volumeSeries.setData(
      sortedBars.map((b) => ({
        time: b.time as UTCTimestamp,
        value: b.volume,
        color: b.close >= b.open ? "rgba(22,134,75,0.35)" : "rgba(214,69,69,0.35)",
      }))
    );

    const barMap = new Map<number, OhlcBar>(sortedBars.map((b) => [b.time, b]));
    chart.subscribeCrosshairMove((param) => {
      if (!param.time || typeof param.time !== "number") {
        setHoveredBar(null);
        return;
      }
      const match = barMap.get(param.time);
      setHoveredBar(match ?? null);
    });

    void mainSeries;
    chart.timeScale().fitContent();

    const resizeObserver = new ResizeObserver((entries) => {
      const entry = entries[0];
      if (entry) chart.applyOptions({ width: entry.contentRect.width });
    });
    resizeObserver.observe(containerRef.current);

    return () => {
      resizeObserver.disconnect();
      chart.remove();
      chartRef.current = null;
    };
  }, [sortedBars, height, chartMode, indicators.sma20, indicators.ema20, indicators.rsi14, rsiSeriesData, intraday]);

  return (
    <div className="space-y-2">
      {activeBar && (
        <div className="flex flex-wrap items-center gap-x-4 gap-y-1 rounded border border-border/70 bg-background/60 px-3 py-1.5 text-xs tabular-nums">
          <span className="text-ink-faint">
            {new Date(activeBar.time * 1000).toLocaleString("en-IN", {
              dateStyle: "medium",
              ...(intraday ? { timeStyle: "short" } : {}),
            })}
          </span>
          <span><span className="text-ink-faint">O </span><span className="font-medium text-ink">{formatCurrency(activeBar.open)}</span></span>
          <span><span className="text-ink-faint">H </span><span className="font-medium text-positive">{formatCurrency(activeBar.high)}</span></span>
          <span><span className="text-ink-faint">L </span><span className="font-medium text-negative">{formatCurrency(activeBar.low)}</span></span>
          <span><span className="text-ink-faint">C </span><span className="font-semibold text-ink">{formatCurrency(activeBar.close)}</span></span>
          <span><span className="text-ink-faint">Vol </span><span className="font-medium text-ink">{formatNumber(activeBar.volume, 0)}</span></span>
          {indicators.rsi14 && latestRsi !== null && (
            <span className="text-violet-600 dark:text-violet-400 font-medium">RSI(14): {latestRsi.toFixed(1)}</span>
          )}
        </div>
      )}
      <div ref={containerRef} className="w-full" />
    </div>
  );
}
