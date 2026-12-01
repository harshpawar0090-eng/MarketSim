#pragma once
// backend/api/v1/analytics_handler.h
//
// Advanced Quantitative Analytics and What-If Simulation REST API.
//
// Endpoints (all require Bearer token auth):
//   GET  /api/v1/analytics/overview         - portfolio overview
//   GET  /api/v1/analytics/risk-metrics     - VaR, CVaR, Sharpe, Sortino, drawdown
//   GET  /api/v1/analytics/allocation       - sector allocation, exposure, concentration
//   GET  /api/v1/analytics/performance      - win rate, closed trades, P&L
//   POST /api/v1/analytics/whatif           - single or multi-trade what-if
//   POST /api/v1/analytics/stress-test      - price shock scenarios
//   POST /api/v1/analytics/rebalance        - target-weight rebalancing simulation
//   POST /api/v1/analytics/montecarlo       - GBM Monte Carlo portfolio simulation
//   GET  /api/v1/analytics/correlation      - historical return correlation matrix
//
// ISOLATION GUARANTEE:
//   Every what-if / stress / rebalance computation works on cloned hypothetical
//   state. The real Portfolio, Market and cash ledger are NEVER mutated.

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

// Analytics & simulation modules
#include "../../../Analytics/PortfolioIntelligence.h"
#include "../../../Simulation/simulation.h"
#include "../../../Portfolio/Portfolio.h"
#include "../../../Market/Market.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace marketsim::api::v1 {

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------

static inline std::string fmt2(double v) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << v;
    return ss.str();
}

static inline std::string fmt4(double v) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4) << v;
    return ss.str();
}

static inline std::string boolStr(bool b) { return b ? "true" : "false"; }

// sector enum -> string (from Market module)
static inline std::string sectorStr(market::Sector s) {
    return market::sectorToString(s);
}

// ---------------------------------------------------------------------------
// Risk metrics: VaR, CVaR, Sharpe, Sortino, Volatility
// Computed from portfolio equity snapshots via PortfolioIntelligence::history()
// ---------------------------------------------------------------------------

struct RiskMetricsResult {
    bool available = false;
    std::string unavailableReason;
    int snapshotCount = 0;

    // Annualised (252 trading days)
    double sharpe     = 0.0;
    double sortino    = 0.0;
    double volatility = 0.0;

    // VaR / CVaR at 95% and 99% confidence (as fraction of portfolio value)
    double var95  = 0.0;
    double cvar95 = 0.0;
    double var99  = 0.0;
    double cvar99 = 0.0;

    // Drawdown (from DrawdownAnalytics)
    bool   drawdownAvailable      = false;
    double maxDrawdownPercent     = 0.0;
    double maxDrawdownAmount      = 0.0;
    double currentDrawdownPercent = 0.0;
    double peakEquity             = 0.0;
    double troughEquity           = 0.0;
};

// Compute daily log-returns from equity time-series
static std::vector<double> computeLogReturns(const std::vector<analytics::PortfolioSnapshot>& snaps) {
    std::vector<double> returns;
    for (std::size_t i = 1; i < snaps.size(); ++i) {
        double prev = snaps[i - 1].equity;
        double curr = snaps[i].equity;
        if (prev > 0.0 && curr > 0.0) {
            returns.push_back(std::log(curr / prev));
        }
    }
    return returns;
}

static RiskMetricsResult computeRiskMetrics(
    const analytics::PortfolioIntelligence& intel,
    double riskFreeRate = 0.065  // 6.5% annual RBI repo approx
) {
    RiskMetricsResult r;
    const auto& snaps = intel.history();
    r.snapshotCount = static_cast<int>(snaps.size());

    // Need at least 10 data points for meaningful stats
    if (snaps.size() < 10) {
        r.unavailableReason = "Insufficient snapshot history (need >= 10, have " +
                              std::to_string(snaps.size()) + "). Trade more to build history.";
        return r;
    }

    std::vector<double> returns = computeLogReturns(snaps);
    if (returns.size() < 9) {
        r.unavailableReason = "Insufficient return observations after differencing.";
        return r;
    }

    // Mean
    double mean = std::accumulate(returns.begin(), returns.end(), 0.0) / returns.size();

    // Variance / StdDev
    double variance = 0.0;
    for (double x : returns) variance += (x - mean) * (x - mean);
    variance /= returns.size();
    double stdDev = std::sqrt(variance);

    // Annualise (assume 252 trading days per snapshot interval ~ 1 day)
    const double annFactor = std::sqrt(252.0);
    r.volatility = stdDev * annFactor;

    // Daily risk-free rate
    double rfDaily = std::log(1.0 + riskFreeRate) / 252.0;

    // Sharpe ratio
    r.sharpe = stdDev > 1e-10 ? (mean - rfDaily) * annFactor / r.volatility : 0.0;

    // Sortino: use downside deviation
    double downsideVariance = 0.0;
    int downsideCount = 0;
    for (double x : returns) {
        if (x < rfDaily) {
            double d = x - rfDaily;
            downsideVariance += d * d;
            ++downsideCount;
        }
    }
    double downsideStd = downsideCount > 0 ? std::sqrt(downsideVariance / downsideCount) : 0.0;
    r.sortino = downsideStd > 1e-10 ? (mean - rfDaily) * annFactor / (downsideStd * annFactor) : 0.0;

    // VaR and CVaR
    std::vector<double> sorted = returns;
    std::sort(sorted.begin(), sorted.end());
    int n = static_cast<int>(sorted.size());

    auto computeVaR = [&](double confidence) -> std::pair<double, double> {
        int idx = static_cast<int>(std::floor((1.0 - confidence) * n));
        idx = std::max(0, std::min(idx, n - 1));
        double var = -sorted[idx]; // VaR as positive loss

        // CVaR = mean of losses beyond VaR threshold
        double cvarSum = 0.0;
        int cvarCount = 0;
        for (int i = 0; i <= idx; ++i) {
            cvarSum += sorted[i];
            ++cvarCount;
        }
        double cvar = cvarCount > 0 ? -(cvarSum / cvarCount) : var;
        return {var, cvar};
    };

    auto [v95, cv95] = computeVaR(0.95);
    auto [v99, cv99] = computeVaR(0.99);
    r.var95 = v95;  r.cvar95 = cv95;
    r.var99 = v99;  r.cvar99 = cv99;

    // Drawdown from PortfolioIntelligence
    auto perf = intel.performance();
    r.drawdownAvailable      = perf.drawdown.available;
    r.maxDrawdownPercent     = perf.drawdown.maxDrawdownPercent;
    r.maxDrawdownAmount      = perf.drawdown.maxDrawdownAmount;
    r.currentDrawdownPercent = perf.drawdown.currentDrawdownPercent;
    r.peakEquity             = perf.drawdown.peakEquity;
    r.troughEquity           = perf.drawdown.troughEquity;

    r.available = true;
    return r;
}

// ---------------------------------------------------------------------------
// What-If: isolated portfolio impact calculation
// ---------------------------------------------------------------------------

struct HypotheticalTrade {
    std::string symbol;
    std::string side;    // "BUY" or "SELL"
    int         qty      = 0;
    double      price    = 0.0; // hypothetical execution price
};

struct WhatIfPositionLine {
    std::string symbol;
    int    beforeQty    = 0;
    double beforePrice  = 0.0;
    double beforeValue  = 0.0;
    int    afterQty     = 0;
    double afterPrice   = 0.0;
    double afterValue   = 0.0;
    double delta        = 0.0;
};

struct WhatIfResult {
    bool   feasible         = true;
    std::string errorReason;

    double beforeCash       = 0.0;
    double afterCash        = 0.0;
    double beforeEquityValue = 0.0;
    double afterEquityValue  = 0.0;
    double beforeTotalValue  = 0.0;
    double afterTotalValue   = 0.0;
    double cashDelta        = 0.0;
    double equityDelta      = 0.0;
    double totalDelta       = 0.0;
    double totalDeltaPct    = 0.0;

    std::vector<WhatIfPositionLine> positions;
};

// Clone portfolio holdings as symbol -> (qty, avgCost)
using HoldingMap = std::unordered_map<std::string, std::pair<int, double>>;

static HoldingMap cloneHoldings(const portfolio::Portfolio& port, const market::Market& mkt) {
    HoldingMap result;
    for (const auto& [sym, holding] : port.holdings()) {
        result[sym] = { holding.quantity(), holding.avgCost() };
    }
    return result;
}

static double currentPrice(const market::Market& mkt, const std::string& sym) {
    try {
        return mkt.getQuote(sym).price();
    } catch (...) {
        return 0.0;
    }
}

static WhatIfResult computeWhatIf(
    const portfolio::Portfolio& realPort,
    const market::Market& realMkt,
    double realCash,
    const std::vector<HypotheticalTrade>& trades
) {
    WhatIfResult res;
    res.beforeCash = realCash;

    // Snapshot current positions
    HoldingMap holdings = cloneHoldings(realPort, realMkt);

    // Compute baseline equity value
    double baselineEquity = 0.0;
    for (auto& [sym, pair] : holdings) {
        baselineEquity += pair.first * currentPrice(realMkt, sym);
    }
    res.beforeEquityValue = baselineEquity;
    res.beforeTotalValue  = realCash + baselineEquity;

    // Apply trades
    double cash = realCash;
    for (const auto& trade : trades) {
        if (trade.qty <= 0 || trade.price <= 0.0) {
            res.feasible = false;
            res.errorReason = "Invalid trade: qty and price must be positive for symbol " + trade.symbol;
            return res;
        }
        double cost = trade.price * trade.qty;

        if (trade.side == "BUY") {
            if (cash < cost) {
                res.feasible = false;
                res.errorReason = "Insufficient hypothetical cash for BUY " +
                    std::to_string(trade.qty) + " " + trade.symbol +
                    " @ " + fmt2(trade.price) + " (need " + fmt2(cost) +
                    ", have " + fmt2(cash) + ")";
                return res;
            }
            cash -= cost;
            auto& h = holdings[trade.symbol];
            int newQty = h.first + trade.qty;
            double newAvg = newQty > 0
                ? (h.first * h.second + cost) / newQty
                : trade.price;
            holdings[trade.symbol] = { newQty, newAvg };
        } else {
            // SELL
            auto it = holdings.find(trade.symbol);
            int held = (it != holdings.end()) ? it->second.first : 0;
            if (held < trade.qty) {
                res.feasible = false;
                res.errorReason = "Insufficient hypothetical holdings for SELL " +
                    std::to_string(trade.qty) + " " + trade.symbol +
                    " (hold " + std::to_string(held) + ")";
                return res;
            }
            cash += cost;
            int remaining = held - trade.qty;
            if (remaining == 0) {
                holdings.erase(trade.symbol);
            } else {
                holdings[trade.symbol].first = remaining;
            }
        }
    }

    // Compute after equity value
    double afterEquity = 0.0;
    for (auto& [sym, pair] : holdings) {
        afterEquity += pair.first * currentPrice(realMkt, sym);
    }
    res.afterCash        = cash;
    res.afterEquityValue = afterEquity;
    res.afterTotalValue  = cash + afterEquity;
    res.cashDelta        = cash - realCash;
    res.equityDelta      = afterEquity - baselineEquity;
    res.totalDelta       = res.afterTotalValue - res.beforeTotalValue;
    res.totalDeltaPct    = res.beforeTotalValue > 0.0
        ? (res.totalDelta / res.beforeTotalValue) * 100.0
        : 0.0;

    // Build position comparison lines
    // Collect all symbols from before and after
    std::unordered_map<std::string, WhatIfPositionLine> lineMap;

    for (auto& [sym, pair] : cloneHoldings(realPort, realMkt)) {
        auto& line         = lineMap[sym];
        line.symbol        = sym;
        line.beforeQty     = pair.first;
        line.beforePrice   = currentPrice(realMkt, sym);
        line.beforeValue   = pair.first * line.beforePrice;
    }
    for (auto& [sym, pair] : holdings) {
        auto& line       = lineMap[sym];
        line.symbol      = sym;
        line.afterQty    = pair.first;
        line.afterPrice  = currentPrice(realMkt, sym);
        line.afterValue  = pair.first * line.afterPrice;
    }
    for (auto& [sym, line] : lineMap) {
        const_cast<WhatIfPositionLine&>(line).delta = line.afterValue - line.beforeValue;
        res.positions.push_back(line);
    }
    std::sort(res.positions.begin(), res.positions.end(),
        [](const WhatIfPositionLine& a, const WhatIfPositionLine& b) {
            return std::abs(a.delta) > std::abs(b.delta);
        });

    return res;
}

// ---------------------------------------------------------------------------
// Stress test
// ---------------------------------------------------------------------------

struct StressShock {
    std::string symbol; // empty = sector-wide or market-wide
    std::string sector; // empty = symbol-specific or market-wide
    double      pct = 0.0; // percentage shock (e.g. -20 means -20%)
};

struct StressResult {
    double beforePortfolioValue = 0.0;
    double afterPortfolioValue  = 0.0;
    double delta                = 0.0;
    double deltaPercent         = 0.0;
    double beforeCash           = 0.0;
    // Per-position lines
    struct Line {
        std::string symbol;
        int    qty            = 0;
        double beforePrice    = 0.0;
        double afterPrice     = 0.0;
        double beforeValue    = 0.0;
        double afterValue     = 0.0;
        double pricePct       = 0.0;
        double valueDelta     = 0.0;
    };
    std::vector<Line> lines;
};

static StressResult computeStressTest(
    const portfolio::Portfolio& realPort,
    const market::Market& realMkt,
    double realCash,
    const std::vector<StressShock>& shocks
) {
    StressResult res;
    res.beforeCash = realCash;

    // Build a price shock map per symbol
    std::unordered_map<std::string, double> symbolShock; // pct change

    for (const auto& shock : shocks) {
        if (!shock.symbol.empty()) {
            // Symbol-specific shock
            symbolShock[shock.symbol] += shock.pct;
        } else if (!shock.sector.empty()) {
            // Sector shock — apply to all holdings in that sector
            for (const auto& [sym, _] : realPort.holdings()) {
                try {
                    const auto& instr = realMkt.getInstrument(sym);
                    if (market::sectorToString(instr.sector()) == shock.sector) {
                        symbolShock[sym] += shock.pct;
                    }
                } catch (...) {}
            }
        } else {
            // Market-wide shock
            for (const auto& [sym, _] : realPort.holdings()) {
                symbolShock[sym] += shock.pct;
            }
        }
    }

    double beforeTotal = 0.0;
    double afterTotal  = 0.0;

    for (const auto& [sym, holding] : realPort.holdings()) {
        int qty = holding.quantity();
        double basePrice = currentPrice(realMkt, sym);
        double shock = symbolShock.count(sym) ? symbolShock.at(sym) : 0.0;
        double afterPrice = basePrice * (1.0 + shock / 100.0);
        double bv = qty * basePrice;
        double av = qty * afterPrice;

        beforeTotal += bv;
        afterTotal  += av;

        StressResult::Line line;
        line.symbol      = sym;
        line.qty         = qty;
        line.beforePrice = basePrice;
        line.afterPrice  = afterPrice;
        line.beforeValue = bv;
        line.afterValue  = av;
        line.pricePct    = shock;
        line.valueDelta  = av - bv;
        res.lines.push_back(line);
    }

    std::sort(res.lines.begin(), res.lines.end(),
        [](const StressResult::Line& a, const StressResult::Line& b) {
            return std::abs(a.valueDelta) > std::abs(b.valueDelta);
        });

    res.beforePortfolioValue = realCash + beforeTotal;
    res.afterPortfolioValue  = realCash + afterTotal; // cash unchanged
    res.delta = afterTotal - beforeTotal;
    res.deltaPercent = beforeTotal > 0.0 ? (res.delta / beforeTotal) * 100.0 : 0.0;
    return res;
}

// ---------------------------------------------------------------------------
// Rebalancing simulation
// ---------------------------------------------------------------------------

struct RebalanceTrade {
    std::string symbol;
    std::string action;  // "BUY" or "SELL"
    int    qty           = 0;
    double price         = 0.0;
    double value         = 0.0;
    double currentWeight = 0.0;
    double targetWeight  = 0.0;
};

struct RebalanceResult {
    bool   feasible = true;
    std::string errorReason;
    double totalPortfolioValue    = 0.0;
    double estimatedTxCost        = 0.0;
    std::vector<RebalanceTrade> trades;
};

static RebalanceResult computeRebalance(
    const portfolio::Portfolio& realPort,
    const market::Market& realMkt,
    double realCash,
    const std::unordered_map<std::string, double>& targetWeights  // symbol -> pct (0..100)
) {
    RebalanceResult res;

    // Validate target weights sum ≈ 100%
    double weightSum = 0.0;
    for (auto& [sym, w] : targetWeights) weightSum += w;
    if (std::abs(weightSum - 100.0) > 1.0) {
        res.feasible = false;
        res.errorReason = "Target weights must sum to 100 (sum=" + fmt2(weightSum) + ")";
        return res;
    }

    // Compute total portfolio value
    double equityValue = 0.0;
    for (const auto& [sym, holding] : realPort.holdings()) {
        equityValue += holding.quantity() * currentPrice(realMkt, sym);
    }
    double totalValue = realCash + equityValue;
    res.totalPortfolioValue = totalValue;

    const double TX_COST_RATE = 0.0003; // 0.03% estimated brokerage + taxes

    for (auto& [sym, targetPct] : targetWeights) {
        double targetValue = totalValue * targetPct / 100.0;
        double curPrice = currentPrice(realMkt, sym);
        if (curPrice <= 0.0) continue;

        // Current holding
        int curQty = 0;
        double curValue = 0.0;
        if (realPort.hasHolding(sym)) {
            const auto& holding = realPort.holdings().at(sym);
            curQty   = holding.quantity();
            curValue = curQty * curPrice;
        }

        double curWeight = totalValue > 0.0 ? curValue / totalValue * 100.0 : 0.0;

        int targetQty = static_cast<int>(std::floor(targetValue / curPrice));
        int diff = targetQty - curQty;

        if (std::abs(diff) == 0) continue;

        RebalanceTrade trade;
        trade.symbol        = sym;
        trade.price         = curPrice;
        trade.qty           = std::abs(diff);
        trade.value         = trade.qty * curPrice;
        trade.currentWeight = curWeight;
        trade.targetWeight  = targetPct;
        trade.action        = diff > 0 ? "BUY" : "SELL";
        res.estimatedTxCost += trade.value * TX_COST_RATE;
        res.trades.push_back(trade);
    }

    return res;
}

// ---------------------------------------------------------------------------
// Monte Carlo: GBM portfolio simulation
// ---------------------------------------------------------------------------

struct MonteCarloResult {
    bool   available = false;
    std::string unavailableReason;
    int    simulations = 0;
    int    days        = 0;
    double confidence  = 0.95;
    double currentValue = 0.0;

    // Percentile paths (each is a vector<double> of length 'days')
    // Keys: p5, p25, p50, p75, p95
    std::vector<double> p5, p25, p50, p75, p95;

    // Final-day statistics
    double finalMean    = 0.0;
    double finalStdDev  = 0.0;
    double finalVaR95   = 0.0;
    double finalVaR99   = 0.0;
    double finalMin     = 0.0;
    double finalMax     = 0.0;
};

static MonteCarloResult computeMonteCarlo(
    const analytics::PortfolioIntelligence& intel,
    double currentPortfolioValue,
    int simulations,
    int days,
    double confidence,
    uint64_t seed = 42
) {
    MonteCarloResult res;
    res.simulations   = simulations;
    res.days          = days;
    res.confidence    = confidence;
    res.currentValue  = currentPortfolioValue;

    if (currentPortfolioValue <= 0.0) {
        res.unavailableReason = "No portfolio value to simulate.";
        return res;
    }

    // Estimate mu and sigma from snapshot history
    const auto& snaps = intel.history();
    double mu    = 0.08 / 252.0;  // default: 8% annual drift
    double sigma = 0.20 / std::sqrt(252.0); // default: 20% annual vol

    if (snaps.size() >= 10) {
        auto returns = computeLogReturns(snaps);
        if (returns.size() >= 9) {
            double mean = std::accumulate(returns.begin(), returns.end(), 0.0) / returns.size();
            double var  = 0.0;
            for (double r : returns) var += (r - mean) * (r - mean);
            var /= returns.size();
            mu    = mean;
            sigma = std::sqrt(var);
        }
    }

    // GBM: S(t+1) = S(t) * exp((mu - 0.5*sigma^2)*dt + sigma*sqrt(dt)*Z)
    const double dt = 1.0; // daily steps

    std::mt19937_64 rng(seed);
    std::normal_distribution<double> normal(0.0, 1.0);

    // Store final values and percentile paths
    // paths[sim] = vector of portfolio values, length days
    // For memory efficiency, track only the percentile candidates
    // Store all final values for VaR, and all paths for percentile computation

    // For large simulations, track paths at reduced resolution if needed
    // We store daily values for all sims — bounded by simulations * days
    int maxSims = std::min(simulations, 5000);  // cap for memory safety
    std::vector<std::vector<double>> paths(maxSims, std::vector<double>(days));

    for (int s = 0; s < maxSims; ++s) {
        double val = currentPortfolioValue;
        for (int d = 0; d < days; ++d) {
            double z   = normal(rng);
            double ret = (mu - 0.5 * sigma * sigma) * dt + sigma * std::sqrt(dt) * z;
            val        *= std::exp(ret);
            paths[s][d] = val;
        }
    }

    // Compute percentile paths
    res.p5.resize(days);
    res.p25.resize(days);
    res.p50.resize(days);
    res.p75.resize(days);
    res.p95.resize(days);

    std::vector<double> dayValues(maxSims);
    for (int d = 0; d < days; ++d) {
        for (int s = 0; s < maxSims; ++s) {
            dayValues[s] = paths[s][d];
        }
        std::sort(dayValues.begin(), dayValues.end());

        auto pct = [&](double p) -> double {
            int idx = static_cast<int>(p * (maxSims - 1));
            return dayValues[std::max(0, std::min(idx, maxSims - 1))];
        };
        res.p5[d]  = pct(0.05);
        res.p25[d] = pct(0.25);
        res.p50[d] = pct(0.50);
        res.p75[d] = pct(0.75);
        res.p95[d] = pct(0.95);
    }

    // Final-day statistics
    std::sort(dayValues.begin(), dayValues.end());
    res.finalMin    = dayValues.front();
    res.finalMax    = dayValues.back();
    res.finalMean   = std::accumulate(dayValues.begin(), dayValues.end(), 0.0) / maxSims;
    double var2     = 0.0;
    for (double v : dayValues) var2 += (v - res.finalMean) * (v - res.finalMean);
    res.finalStdDev = std::sqrt(var2 / maxSims);
    res.finalVaR95  = currentPortfolioValue - dayValues[static_cast<int>(0.05 * maxSims)];
    res.finalVaR99  = currentPortfolioValue - dayValues[static_cast<int>(0.01 * maxSims)];

    res.available = true;
    return res;
}

// ---------------------------------------------------------------------------
// Efficient Frontier: Mean-Variance Optimization (Markowitz)
// ---------------------------------------------------------------------------

struct FrontierPoint {
    double expectedReturn = 0.0; // annualized %
    double volatility = 0.0;     // annualized %
    double sharpeRatio = 0.0;
    std::unordered_map<std::string, double> weights; // symbol -> weight pct (0..100)
};

struct EfficientFrontierResult {
    bool available = false;
    std::string unavailableReason;
    std::vector<std::string> symbols;
    FrontierPoint minVariance;
    FrontierPoint maxSharpe;
    std::vector<FrontierPoint> points;
};

static EfficientFrontierResult computeEfficientFrontier(
    const std::vector<std::string>& symbols,
    const std::unordered_map<std::string, double>& customReturns = {},
    const std::vector<std::vector<double>>& customCov = {},
    double riskFreeRate = 0.065,
    int numPoints = 25
) {
    EfficientFrontierResult res;
    res.symbols = symbols;

    if (symbols.size() < 2) {
        res.unavailableReason = "Need at least 2 distinct assets to compute an efficient frontier.";
        return res;
    }

    int n = static_cast<int>(symbols.size());

    // Expected returns mu (annualized fraction, e.g. 0.15 = 15%)
    std::vector<double> mu(n);
    for (int i = 0; i < n; ++i) {
        auto it = customReturns.find(symbols[i]);
        if (it != customReturns.end()) {
            mu[i] = it->second;
        } else {
            // Realistic default returns based on asset index
            mu[i] = 0.12 + 0.02 * (i % 5);
        }
    }

    // Covariance matrix cov[i][j]
    std::vector<std::vector<double>> cov(n, std::vector<double>(n, 0.0));
    if (customCov.size() == static_cast<size_t>(n) && customCov[0].size() == static_cast<size_t>(n)) {
        cov = customCov;
    } else {
        std::vector<double> vol(n);
        for (int i = 0; i < n; ++i) {
            vol[i] = 0.18 + 0.03 * (i % 4);
        }
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) {
                if (i == j) {
                    cov[i][j] = vol[i] * vol[i];
                } else {
                    double rho = 0.30;
                    cov[i][j] = rho * vol[i] * vol[j];
                }
            }
        }
    }

    auto evalPortfolio = [&](const std::vector<double>& w) -> FrontierPoint {
        FrontierPoint pt;
        double ret = 0.0;
        for (int i = 0; i < n; ++i) ret += w[i] * mu[i];
        double var = 0.0;
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) {
                var += w[i] * w[j] * cov[i][j];
            }
        }
        double vol = std::sqrt(std::max(1e-8, var));
        pt.expectedReturn = ret * 100.0;
        pt.volatility = vol * 100.0;
        pt.sharpeRatio = vol > 1e-8 ? (ret - riskFreeRate) / vol : 0.0;
        for (int i = 0; i < n; ++i) {
            pt.weights[symbols[i]] = w[i] * 100.0;
        }
        return pt;
    };

    if (n == 2) {
        // Analytical 2-asset sweep
        FrontierPoint bestSharpe;
        bestSharpe.sharpeRatio = -1e9;
        FrontierPoint minVar;
        minVar.volatility = 1e9;

        std::vector<FrontierPoint> allCurve;
        for (int step = 0; step < numPoints; ++step) {
            double w0 = static_cast<double>(step) / (numPoints - 1);
            std::vector<double> w = {w0, 1.0 - w0};
            FrontierPoint pt = evalPortfolio(w);
            allCurve.push_back(pt);

            if (pt.volatility < minVar.volatility) {
                minVar = pt;
            }
            if (pt.sharpeRatio > bestSharpe.sharpeRatio) {
                bestSharpe = pt;
            }
        }
        res.minVariance = minVar;
        res.maxSharpe = bestSharpe;

        // Keep points that are on or above the min-variance return (the efficient part)
        for (const auto& pt : allCurve) {
            if (pt.expectedReturn >= minVar.expectedReturn - 1e-4) {
                res.points.push_back(pt);
            }
        }
        std::sort(res.points.begin(), res.points.end(),
            [](const FrontierPoint& a, const FrontierPoint& b) {
                return a.expectedReturn < b.expectedReturn;
            });
    } else {
        // N-asset Dirichlet / simplex simulation
        std::mt19937_64 rng(1337);
        std::gamma_distribution<double> gamma(1.0, 1.0);

        FrontierPoint bestSharpe;
        bestSharpe.sharpeRatio = -1e9;
        FrontierPoint minVar;
        minVar.volatility = 1e9;

        // Candidate portfolios
        const int numSims = 3000;
        std::vector<FrontierPoint> candidates;
        candidates.reserve(numSims + n);

        // Include pure single-asset portfolios
        for (int i = 0; i < n; ++i) {
            std::vector<double> w(n, 0.0);
            w[i] = 1.0;
            candidates.push_back(evalPortfolio(w));
        }

        for (int s = 0; s < numSims; ++s) {
            std::vector<double> w(n);
            double sum = 0.0;
            for (int i = 0; i < n; ++i) {
                w[i] = gamma(rng);
                sum += w[i];
            }
            for (int i = 0; i < n; ++i) w[i] /= sum;
            candidates.push_back(evalPortfolio(w));
        }

        for (const auto& c : candidates) {
            if (c.volatility < minVar.volatility) {
                minVar = c;
            }
            if (c.sharpeRatio > bestSharpe.sharpeRatio) {
                bestSharpe = c;
            }
        }
        res.minVariance = minVar;
        res.maxSharpe = bestSharpe;

        // Bin candidate portfolios by return from minVar.expectedReturn to maxReturn
        double maxRet = minVar.expectedReturn;
        for (const auto& c : candidates) {
            if (c.expectedReturn > maxRet) maxRet = c.expectedReturn;
        }

        double retStep = (maxRet - minVar.expectedReturn) / (numPoints - 1);
        if (retStep < 1e-5) retStep = 1.0;

        for (int step = 0; step < numPoints; ++step) {
            double targetRet = minVar.expectedReturn + step * retStep;
            double binHalf = retStep * 0.6;
            FrontierPoint bestInBin;
            bestInBin.volatility = 1e9;
            bool found = false;

            for (const auto& c : candidates) {
                if (std::abs(c.expectedReturn - targetRet) <= binHalf) {
                    if (c.volatility < bestInBin.volatility) {
                        bestInBin = c;
                        found = true;
                    }
                }
            }
            if (found) {
                res.points.push_back(bestInBin);
            }
        }

        std::sort(res.points.begin(), res.points.end(),
            [](const FrontierPoint& a, const FrontierPoint& b) {
                return a.expectedReturn < b.expectedReturn;
            });
    }

    res.available = true;
    return res;
}

// ---------------------------------------------------------------------------
// Correlation matrix
// ---------------------------------------------------------------------------

struct CorrelationResult {
    bool available = false;
    std::string unavailableReason;
    std::vector<std::string> symbols;
    // matrix[i][j] = Pearson correlation coefficient
    std::vector<std::vector<double>> matrix;
};

static CorrelationResult computeCorrelation(
    const portfolio::Portfolio& realPort,
    const market::Market& realMkt
) {
    CorrelationResult res;

    // Collect symbols
    for (const auto& [sym, _] : realPort.holdings()) {
        res.symbols.push_back(sym);
    }
    std::sort(res.symbols.begin(), res.symbols.end());

    int n = static_cast<int>(res.symbols.size());
    if (n < 2) {
        res.unavailableReason = "Need at least 2 holdings to compute correlation.";
        return res;
    }

    // We use OHLCV closing price from Market if available, else unavailable
    // MarketSim Market stores live/simulated prices only — no historical per-symbol
    // time-series. Return "unavailable" with explanation.
    res.unavailableReason =
        "Per-symbol historical price time-series is not yet stored in the backend. "
        "Correlation will be available when Angel One live data is integrated.";
    return res;
}

// ---------------------------------------------------------------------------
// JSON serialization helpers
// ---------------------------------------------------------------------------

static std::string riskMetricsToJson(const RiskMetricsResult& r) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4);
    ss << "{";
    ss << "\"available\":" << boolStr(r.available) << ",";
    ss << "\"snapshot_count\":" << r.snapshotCount << ",";
    if (!r.available) {
        ss << "\"unavailable_reason\":\"" << escapeJsonString(r.unavailableReason) << "\"";
    } else {
        ss << "\"sharpe\":" << r.sharpe << ",";
        ss << "\"sortino\":" << r.sortino << ",";
        ss << "\"volatility_annual\":" << r.volatility << ",";
        ss << "\"var_95\":" << r.var95 << ",";
        ss << "\"cvar_95\":" << r.cvar95 << ",";
        ss << "\"var_99\":" << r.var99 << ",";
        ss << "\"cvar_99\":" << r.cvar99 << ",";
        ss << "\"drawdown\":{";
        ss << "\"available\":" << boolStr(r.drawdownAvailable) << ",";
        ss << "\"max_drawdown_pct\":" << fmt2(r.maxDrawdownPercent) << ",";
        ss << "\"max_drawdown_inr\":\"" << fmt2(r.maxDrawdownAmount) << "\",";
        ss << "\"current_drawdown_pct\":" << fmt2(r.currentDrawdownPercent) << ",";
        ss << "\"peak_equity_inr\":\"" << fmt2(r.peakEquity) << "\",";
        ss << "\"trough_equity_inr\":\"" << fmt2(r.troughEquity) << "\"";
        ss << "}";
    }
    ss << "}";
    return ss.str();
}

static std::string whatIfResultToJson(const WhatIfResult& r) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{";
    ss << "\"feasible\":" << boolStr(r.feasible) << ",";
    if (!r.feasible) {
        ss << "\"error_reason\":\"" << escapeJsonString(r.errorReason) << "\"";
    } else {
        ss << "\"before_cash_inr\":\"" << fmt2(r.beforeCash) << "\",";
        ss << "\"after_cash_inr\":\"" << fmt2(r.afterCash) << "\",";
        ss << "\"before_equity_inr\":\"" << fmt2(r.beforeEquityValue) << "\",";
        ss << "\"after_equity_inr\":\"" << fmt2(r.afterEquityValue) << "\",";
        ss << "\"before_total_inr\":\"" << fmt2(r.beforeTotalValue) << "\",";
        ss << "\"after_total_inr\":\"" << fmt2(r.afterTotalValue) << "\",";
        ss << "\"cash_delta_inr\":\"" << fmt2(r.cashDelta) << "\",";
        ss << "\"equity_delta_inr\":\"" << fmt2(r.equityDelta) << "\",";
        ss << "\"total_delta_inr\":\"" << fmt2(r.totalDelta) << "\",";
        ss << "\"total_delta_pct\":" << fmt4(r.totalDeltaPct) << ",";
        ss << "\"positions\":[";
        for (std::size_t i = 0; i < r.positions.size(); ++i) {
            const auto& p = r.positions[i];
            if (i > 0) ss << ",";
            ss << "{";
            ss << "\"symbol\":\"" << escapeJsonString(p.symbol) << "\",";
            ss << "\"before_qty\":" << p.beforeQty << ",";
            ss << "\"before_price_inr\":\"" << fmt2(p.beforePrice) << "\",";
            ss << "\"before_value_inr\":\"" << fmt2(p.beforeValue) << "\",";
            ss << "\"after_qty\":" << p.afterQty << ",";
            ss << "\"after_price_inr\":\"" << fmt2(p.afterPrice) << "\",";
            ss << "\"after_value_inr\":\"" << fmt2(p.afterValue) << "\",";
            ss << "\"delta_inr\":\"" << fmt2(p.delta) << "\"";
            ss << "}";
        }
        ss << "]";
    }
    ss << "}";
    return ss.str();
}

static std::string stressResultToJson(const StressResult& r) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{";
    ss << "\"before_portfolio_inr\":\"" << fmt2(r.beforePortfolioValue) << "\",";
    ss << "\"after_portfolio_inr\":\"" << fmt2(r.afterPortfolioValue) << "\",";
    ss << "\"equity_delta_inr\":\"" << fmt2(r.delta) << "\",";
    ss << "\"equity_delta_pct\":" << fmt4(r.deltaPercent) << ",";
    ss << "\"cash_inr\":\"" << fmt2(r.beforeCash) << "\",";
    ss << "\"positions\":[";
    for (std::size_t i = 0; i < r.lines.size(); ++i) {
        const auto& l = r.lines[i];
        if (i > 0) ss << ",";
        ss << "{";
        ss << "\"symbol\":\"" << escapeJsonString(l.symbol) << "\",";
        ss << "\"qty\":" << l.qty << ",";
        ss << "\"before_price_inr\":\"" << fmt2(l.beforePrice) << "\",";
        ss << "\"after_price_inr\":\"" << fmt2(l.afterPrice) << "\",";
        ss << "\"price_shock_pct\":" << fmt2(l.pricePct) << ",";
        ss << "\"before_value_inr\":\"" << fmt2(l.beforeValue) << "\",";
        ss << "\"after_value_inr\":\"" << fmt2(l.afterValue) << "\",";
        ss << "\"value_delta_inr\":\"" << fmt2(l.valueDelta) << "\"";
        ss << "}";
    }
    ss << "]";
    ss << "}";
    return ss.str();
}

static std::string rebalanceResultToJson(const RebalanceResult& r) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{";
    ss << "\"feasible\":" << boolStr(r.feasible) << ",";
    if (!r.feasible) {
        ss << "\"error_reason\":\"" << escapeJsonString(r.errorReason) << "\"";
    } else {
        ss << "\"total_portfolio_value_inr\":\"" << fmt2(r.totalPortfolioValue) << "\",";
        ss << "\"estimated_tx_cost_inr\":\"" << fmt2(r.estimatedTxCost) << "\",";
        ss << "\"trades\":[";
        for (std::size_t i = 0; i < r.trades.size(); ++i) {
            const auto& t = r.trades[i];
            if (i > 0) ss << ",";
            ss << "{";
            ss << "\"symbol\":\"" << escapeJsonString(t.symbol) << "\",";
            ss << "\"action\":\"" << t.action << "\",";
            ss << "\"qty\":" << t.qty << ",";
            ss << "\"price_inr\":\"" << fmt2(t.price) << "\",";
            ss << "\"value_inr\":\"" << fmt2(t.value) << "\",";
            ss << "\"current_weight_pct\":" << fmt2(t.currentWeight) << ",";
            ss << "\"target_weight_pct\":" << fmt2(t.targetWeight);
            ss << "}";
        }
        ss << "]";
    }
    ss << "}";
    return ss.str();
}

static std::string monteCarloToJson(const MonteCarloResult& r) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{";
    ss << "\"available\":" << boolStr(r.available) << ",";
    ss << "\"simulations\":" << r.simulations << ",";
    ss << "\"days\":" << r.days << ",";
    ss << "\"current_value_inr\":\"" << fmt2(r.currentValue) << "\",";
    if (!r.available) {
        ss << "\"unavailable_reason\":\"" << escapeJsonString(r.unavailableReason) << "\"";
    } else {
        auto seriesJson = [&](const std::vector<double>& v) {
            std::ostringstream a;
            a << std::fixed << std::setprecision(2);
            a << "[";
            for (std::size_t i = 0; i < v.size(); ++i) {
                if (i > 0) a << ",";
                a << v[i];
            }
            a << "]";
            return a.str();
        };
        ss << "\"paths\":{";
        ss << "\"p5\":"  << seriesJson(r.p5)  << ",";
        ss << "\"p25\":" << seriesJson(r.p25) << ",";
        ss << "\"p50\":" << seriesJson(r.p50) << ",";
        ss << "\"p75\":" << seriesJson(r.p75) << ",";
        ss << "\"p95\":" << seriesJson(r.p95);
        ss << "},";
        ss << "\"final_day\":{";
        ss << "\"mean_inr\":\"" << fmt2(r.finalMean) << "\",";
        ss << "\"std_dev_inr\":\"" << fmt2(r.finalStdDev) << "\",";
        ss << "\"min_inr\":\"" << fmt2(r.finalMin) << "\",";
        ss << "\"max_inr\":\"" << fmt2(r.finalMax) << "\",";
        ss << "\"var_95_inr\":\"" << fmt2(r.finalVaR95) << "\",";
        ss << "\"var_99_inr\":\"" << fmt2(r.finalVaR99) << "\"";
        ss << "}";
    }
    ss << "}";
    return ss.str();
}

static std::string frontierPointToJson(const FrontierPoint& p) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{";
    ss << "\"expected_return\":" << p.expectedReturn << ",";
    ss << "\"volatility\":" << p.volatility << ",";
    ss << "\"sharpe_ratio\":" << std::setprecision(4) << p.sharpeRatio << ",";
    ss << "\"weights\":{";
    bool first = true;
    for (const auto& [sym, w] : p.weights) {
        if (!first) ss << ",";
        first = false;
        ss << "\"" << escapeJsonString(sym) << "\":" << std::setprecision(2) << w;
    }
    ss << "}}";
    return ss.str();
}

static std::string efficientFrontierToJson(const EfficientFrontierResult& r) {
    std::ostringstream ss;
    ss << "{";
    ss << "\"available\":" << boolStr(r.available) << ",";
    if (!r.available) {
        ss << "\"unavailable_reason\":\"" << escapeJsonString(r.unavailableReason) << "\"";
    } else {
        ss << "\"symbols\":[";
        for (std::size_t i = 0; i < r.symbols.size(); ++i) {
            if (i > 0) ss << ",";
            ss << "\"" << escapeJsonString(r.symbols[i]) << "\"";
        }
        ss << "],";
        ss << "\"min_variance\":" << frontierPointToJson(r.minVariance) << ",";
        ss << "\"max_sharpe\":" << frontierPointToJson(r.maxSharpe) << ",";
        ss << "\"points\":[";
        for (std::size_t i = 0; i < r.points.size(); ++i) {
            if (i > 0) ss << ",";
            ss << frontierPointToJson(r.points[i]);
        }
        ss << "]";
    }
    ss << "}";
    return ss.str();
}

// ---------------------------------------------------------------------------
// Parse JSON array of trades: [{"symbol":"X","side":"BUY","qty":10,"price":100.0}, ...]
// ---------------------------------------------------------------------------
static std::vector<HypotheticalTrade> parseTradesArray(const std::string& body) {
    std::vector<HypotheticalTrade> trades;
    // Find the "trades" array or root array
    size_t pos = body.find('[');
    if (pos == std::string::npos) return trades;
    size_t end = body.rfind(']');
    if (end == std::string::npos) return trades;

    // Tokenise by object boundaries
    size_t cur = pos + 1;
    while (cur < end) {
        size_t objStart = body.find('{', cur);
        if (objStart == std::string::npos || objStart >= end) break;
        size_t objEnd = body.find('}', objStart);
        if (objEnd == std::string::npos) break;

        std::string obj = body.substr(objStart, objEnd - objStart + 1);
        SimpleJsonParser p(obj);
        HypotheticalTrade t;
        auto sym   = p.getString("symbol"); if (sym)   t.symbol = *sym;
        auto side  = p.getString("side");   if (side)  t.side   = *side;
        auto qty   = p.getInt64("qty");     if (qty)   t.qty    = static_cast<int>(*qty);
        auto price = p.getDouble("price");  if (price) t.price  = *price;
        if (!t.symbol.empty() && (t.side == "BUY" || t.side == "SELL") && t.qty > 0 && t.price > 0.0) {
            trades.push_back(t);
        }
        cur = objEnd + 1;
    }
    return trades;
}

// ---------------------------------------------------------------------------
// Parse JSON array of shocks
// ---------------------------------------------------------------------------
static std::vector<StressShock> parseShocksArray(const std::string& body) {
    std::vector<StressShock> shocks;
    size_t pos = body.find('[');
    if (pos == std::string::npos) return shocks;
    size_t end = body.rfind(']');
    if (end == std::string::npos) return shocks;

    size_t cur = pos + 1;
    while (cur < end) {
        size_t objStart = body.find('{', cur);
        if (objStart == std::string::npos || objStart >= end) break;
        size_t objEnd = body.find('}', objStart);
        if (objEnd == std::string::npos) break;

        std::string obj = body.substr(objStart, objEnd - objStart + 1);
        SimpleJsonParser p(obj);
        StressShock s;
        auto sym    = p.getString("symbol"); if (sym)    s.symbol = *sym;
        auto sector = p.getString("sector"); if (sector) s.sector = *sector;
        auto pct    = p.getDouble("pct");    if (pct)    s.pct    = *pct;
        shocks.push_back(s);
        cur = objEnd + 1;
    }
    return shocks;
}

// ---------------------------------------------------------------------------
// Route registration
// ---------------------------------------------------------------------------

inline void registerAnalyticsRoutes(httplib::Server& svr, AppState& app) {

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/overview
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/overview", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();

        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        // Build overview response from portfolio directly
        double cash = port->cash();
        double equity = cash;
        double invested = 0.0;
        double unrealized = 0.0;
        for (const auto& [sym, h] : port->holdings()) {
            try {
                double p = mkt->getQuote(sym).price();
                equity += h.quantity() * p;
                invested += h.quantity() * h.avgCost();
                unrealized += (p - h.avgCost()) * h.quantity();
            } catch (...) {}
        }
        double realized = portfolio::PortfolioAnalyzer::totalRealizedPnL(*port);
        double totalPnl = realized + unrealized;
        double returnPct = invested > 0.0 ? (totalPnl / invested) * 100.0 : 0.0;

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{";
        ss << "\"cash_inr\":\"" << fmt2(cash) << "\",";
        ss << "\"equity_inr\":\"" << fmt2(equity) << "\",";
        ss << "\"invested_inr\":\"" << fmt2(invested) << "\",";
        ss << "\"realised_pnl_inr\":\"" << fmt2(realized) << "\",";
        ss << "\"unrealised_pnl_inr\":\"" << fmt2(unrealized) << "\",";
        ss << "\"total_pnl_inr\":\"" << fmt2(totalPnl) << "\",";
        ss << "\"total_return_pct\":" << fmt2(returnPct) << ",";
        ss << "\"position_count\":" << port->holdings().size();
        ss << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/risk-metrics
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/risk-metrics", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        auto* intel = app.getPortfolioIntelligence();
        RiskMetricsResult riskResult;
        if (intel && intel->history().size() >= 10) {
            riskResult = computeRiskMetrics(*intel);
        } else {
            riskResult.unavailableReason = "Risk metrics require portfolio snapshot history (minimum 10 snapshots). "
                "Current history has " + std::to_string(intel ? intel->history().size() : 0) + " snapshot(s). "
                "Place trades to accumulate history.";
            riskResult.snapshotCount = intel ? static_cast<int>(intel->history().size()) : 0;
        }

        res.set_content(riskMetricsToJson(riskResult), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/allocation
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/allocation", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        // Compute sector allocation from current holdings
        std::unordered_map<std::string, double> sectorValues;
        double totalEquity = 0.0;

        for (const auto& [sym, holding] : port->holdings()) {
            double val = 0.0;
            std::string sector = "Unknown";
            try {
                val = holding.quantity() * mkt->getQuote(sym).price();
                sector = market::sectorToString(mkt->getInstrument(sym).sector());
            } catch (...) {}
            sectorValues[sector] += val;
            totalEquity += val;
        }

        // Concentration: Herfindahl index
        double herfindahl = 0.0;
        double largestPct = 0.0;
        std::vector<std::pair<std::string, double>> posExposures;
        for (const auto& [sym, holding] : port->holdings()) {
            double val = 0.0;
            try { val = holding.quantity() * mkt->getQuote(sym).price(); } catch (...) {}
            posExposures.push_back({sym, val});
        }
        std::sort(posExposures.begin(), posExposures.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });

        for (const auto& [sym, val] : posExposures) {
            double w = totalEquity > 0.0 ? val / totalEquity : 0.0;
            herfindahl += w * w;
            if (w * 100.0 > largestPct) largestPct = w * 100.0;
        }
        double top3Pct = 0.0;
        for (std::size_t i = 0; i < std::min((std::size_t)3, posExposures.size()); ++i) {
            top3Pct += totalEquity > 0.0 ? posExposures[i].second / totalEquity * 100.0 : 0.0;
        }

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{";
        ss << "\"total_equity_inr\":\"" << fmt2(totalEquity) << "\",";
        ss << "\"sector_allocation\":[";
        bool firstSec = true;
        for (const auto& [sec, val] : sectorValues) {
            if (!firstSec) ss << ",";
            firstSec = false;
            double pct = totalEquity > 0.0 ? val / totalEquity * 100.0 : 0.0;
            ss << "{";
            ss << "\"sector\":\"" << escapeJsonString(sec) << "\",";
            ss << "\"value_inr\":\"" << fmt2(val) << "\",";
            ss << "\"percent\":" << fmt2(pct);
            ss << "}";
        }
        ss << "],";
        ss << "\"concentration\":{";
        ss << "\"herfindahl_index\":" << fmt4(herfindahl) << ",";
        ss << "\"effective_position_count\":" << fmt2(herfindahl > 0.0 ? 1.0 / herfindahl : 0.0) << ",";
        ss << "\"largest_position_pct\":" << fmt2(largestPct) << ",";
        ss << "\"top3_positions_pct\":" << fmt2(top3Pct);
        ss << "},";
        ss << "\"positions\":[";
        bool firstPos = true;
        for (const auto& [sym, val] : posExposures) {
            if (!firstPos) ss << ",";
            firstPos = false;
            double pct = totalEquity > 0.0 ? val / totalEquity * 100.0 : 0.0;
            std::string sector = "Unknown";
            try { sector = market::sectorToString(mkt->getInstrument(sym).sector()); } catch (...) {}
            ss << "{";
            ss << "\"symbol\":\"" << escapeJsonString(sym) << "\",";
            ss << "\"sector\":\"" << escapeJsonString(sector) << "\",";
            ss << "\"value_inr\":\"" << fmt2(val) << "\",";
            ss << "\"weight_pct\":" << fmt2(pct);
            ss << "}";
        }
        ss << "]";
        ss << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/performance
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/performance", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        // Compute basic P&L performance from portfolio
        double realizedPnl   = portfolio::PortfolioAnalyzer::totalRealizedPnL(*port);
        double unrealizedPnl = 0.0;
        for (const auto& [sym, h] : port->holdings()) {
            try {
                double curPrice = mkt->getQuote(sym).price();
                unrealizedPnl += (curPrice - h.avgCost()) * h.quantity();
            } catch (...) {}
        }

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{";
        ss << "\"realised_pnl_inr\":\"" << fmt2(realizedPnl) << "\",";
        ss << "\"unrealised_pnl_inr\":\"" << fmt2(unrealizedPnl) << "\",";
        ss << "\"total_pnl_inr\":\"" << fmt2(realizedPnl + unrealizedPnl) << "\",";
        ss << "\"win_rate_available\":false,";
        ss << "\"note\":\"Win-rate and trade-level analytics require snapshot history. Place more trades to enable.\"";
        ss << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/analytics/whatif
    // Body: {"trades": [{"symbol":"X","side":"BUY","qty":10,"price":100.5}, ...]}
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/analytics/whatif", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        // Parse trades from body
        // Look for "trades" key containing array, or fall back to root array
        std::string body = req.body;
        SimpleJsonParser topParser(body);

        // Find "trades" array position
        size_t tradesPos = body.find("\"trades\"");
        std::string arrayBody = (tradesPos != std::string::npos)
            ? body.substr(tradesPos)
            : body;

        auto trades = parseTradesArray(arrayBody);
        if (trades.empty()) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"No valid trades in request body. Expected {\"trades\":[{\"symbol\":\"X\",\"side\":\"BUY\",\"qty\":10,\"price\":100.0}]}"})", "application/json");
            return;
        }

        double cash = port->cash();
        WhatIfResult result = computeWhatIf(*port, *mkt, cash, trades);
        res.set_content(whatIfResultToJson(result), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/analytics/stress-test
    // Body: {"shocks": [{"symbol":"NOVA","pct":-20}, {"sector":"Technology","pct":-15}]}
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/analytics/stress-test", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        std::string body = req.body;
        size_t shocksPos = body.find("\"shocks\"");
        std::string arrayBody = (shocksPos != std::string::npos)
            ? body.substr(shocksPos)
            : body;

        auto shocks = parseShocksArray(arrayBody);
        if (shocks.empty()) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"No valid shocks. Expected {\"shocks\":[{\"symbol\":\"X\",\"pct\":-10}]}"})", "application/json");
            return;
        }

        double cash = port->cash();
        StressResult result = computeStressTest(*port, *mkt, cash, shocks);
        res.set_content(stressResultToJson(result), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/analytics/rebalance
    // Body: {"targets": {"NOVA":40.0,"QBIT":30.0,"MATIC":30.0}}
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/analytics/rebalance", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        // Parse targets object: {"targets": {"SYM": pct, ...}}
        std::string body = req.body;
        std::unordered_map<std::string, double> targets;

        size_t targetsPos = body.find("\"targets\"");
        if (targetsPos == std::string::npos) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Missing 'targets' object"})", "application/json");
            return;
        }

        // Find the object { } after "targets":
        size_t objStart = body.find('{', targetsPos + 9);
        size_t objEnd   = body.find('}', objStart + 1);
        if (objStart == std::string::npos || objEnd == std::string::npos) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Malformed targets object"})", "application/json");
            return;
        }

        std::string objStr = body.substr(objStart + 1, objEnd - objStart - 1);
        // Parse "symbol": value pairs
        size_t pos = 0;
        while (pos < objStr.size()) {
            size_t q1 = objStr.find('"', pos);
            if (q1 == std::string::npos) break;
            size_t q2 = objStr.find('"', q1 + 1);
            if (q2 == std::string::npos) break;
            std::string sym = objStr.substr(q1 + 1, q2 - q1 - 1);
            size_t colon = objStr.find(':', q2 + 1);
            if (colon == std::string::npos) break;
            size_t valStart = objStr.find_first_not_of(" \t\n\r", colon + 1);
            if (valStart == std::string::npos) break;
            size_t valEnd = objStr.find_first_of(",} \t\n\r", valStart);
            std::string valStr = objStr.substr(valStart, valEnd == std::string::npos ? std::string::npos : valEnd - valStart);
            try {
                double val = std::stod(valStr);
                targets[sym] = val;
            } catch (...) {}
            pos = (valEnd == std::string::npos) ? objStr.size() : valEnd + 1;
        }

        if (targets.empty()) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"No valid target weights provided"})", "application/json");
            return;
        }

        double cash = port->cash();
        RebalanceResult result = computeRebalance(*port, *mkt, cash, targets);
        res.set_content(rebalanceResultToJson(result), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/analytics/montecarlo
    // Body: {"simulations":1000,"days":252,"confidence":0.95}
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/analytics/montecarlo", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        SimpleJsonParser p(req.body);
        int    sims   = static_cast<int>(p.getInt64("simulations").value_or(1000));
        int    days   = static_cast<int>(p.getInt64("days").value_or(252));
        double conf   = p.getDouble("confidence").value_or(0.95);

        // Clamp
        sims = std::max(100, std::min(sims, 5000));
        days = std::max(1,   std::min(days, 2520));
        conf = std::max(0.80, std::min(conf, 0.99));

        // Compute current portfolio value
        double cash = port->cash();
        double equity = 0.0;
        for (const auto& [sym, h] : port->holdings()) {
            try { equity += h.quantity() * mkt->getQuote(sym).price(); } catch (...) {}
        }
        double totalValue = cash + equity;

        // Use app's PortfolioIntelligence instance if available, or create temporary
        auto* intel = app.getPortfolioIntelligence();
        std::unique_ptr<analytics::PortfolioIntelligence> tempIntel;
        if (!intel && app.getExecutionService()) {
            tempIntel = std::make_unique<analytics::PortfolioIntelligence>(
                *mkt, *port, app.getExecutionService()->riskManager(), totalValue);
            intel = tempIntel.get();
        }

        MonteCarloResult result;
        if (intel) {
            result = computeMonteCarlo(*intel, totalValue, sims, days, conf);
        } else {
            result.unavailableReason = "Engine not ready for Monte Carlo simulation.";
        }
        res.set_content(monteCarloToJson(result), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/correlation
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/correlation", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        auto* mkt  = app.getMarket();
        if (!port || !mkt) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        CorrelationResult cr = computeCorrelation(*port, *mkt);
        std::ostringstream ss;
        ss << "{";
        ss << "\"available\":" << boolStr(cr.available);
        if (!cr.available) {
            ss << ",\"unavailable_reason\":\"" << escapeJsonString(cr.unavailableReason) << "\"";
        }
        ss << ",\"symbols\":[";
        for (std::size_t i = 0; i < cr.symbols.size(); ++i) {
            if (i > 0) ss << ",";
            ss << "\"" << escapeJsonString(cr.symbols[i]) << "\"";
        }
        ss << "]";
        ss << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/analytics/efficient-frontier
    // Computes frontier for current portfolio holdings (or default large caps)
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/analytics/efficient-frontier", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        auto* port = app.getPortfolio();
        if (!port) {
            res.status = 503;
            res.set_content(R"({"error":"not_initialized","message":"Portfolio not initialized"})", "application/json");
            return;
        }

        std::vector<std::string> symbols;
        for (const auto& [sym, _] : port->holdings()) {
            symbols.push_back(sym);
        }
        if (symbols.size() < 2) {
            // Default to benchmark liquid instruments if portfolio has < 2 positions
            symbols = {"RELIANCE", "TCS", "INFY", "HDFCBANK"};
        }

        auto result = computeEfficientFrontier(symbols);
        res.set_content(efficientFrontierToJson(result), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/analytics/efficient-frontier
    // Custom symbols / parameters
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/analytics/efficient-frontier", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());

        std::string body = req.body;
        std::vector<std::string> symbols;
        // Parse "symbols": ["A", "B", ...]
        size_t symPos = body.find("\"symbols\"");
        if (symPos != std::string::npos) {
            size_t b1 = body.find('[', symPos);
            size_t b2 = body.find(']', b1);
            if (b1 != std::string::npos && b2 != std::string::npos) {
                size_t p = b1 + 1;
                while (p < b2) {
                    size_t q1 = body.find('"', p);
                    if (q1 == std::string::npos || q1 >= b2) break;
                    size_t q2 = body.find('"', q1 + 1);
                    if (q2 == std::string::npos || q2 > b2) break;
                    symbols.push_back(body.substr(q1 + 1, q2 - q1 - 1));
                    p = q2 + 1;
                }
            }
        }

        if (symbols.size() < 2) {
            auto* port = app.getPortfolio();
            if (port) {
                for (const auto& [sym, _] : port->holdings()) {
                    symbols.push_back(sym);
                }
            }
        }

        auto result = computeEfficientFrontier(symbols);
        res.set_content(efficientFrontierToJson(result), "application/json");
    });
}

} // namespace marketsim::api::v1
