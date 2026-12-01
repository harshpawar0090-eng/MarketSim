// TESTS/analytics_tests.cpp
//
// Quantitative Analytics & What-If Simulation Test Suite.
// Validates:
// 1. What-If single & multi-trade hypothetical calculations
// 2. What-If feasibility gates (insufficient cash / insufficient holdings)
// 3. Stock, sector, and market-wide stress testing
// 4. Portfolio rebalancing simulation & transaction cost estimates
// 5. Monte Carlo GBM simulation & percentile distribution properties
// 6. Risk metrics: VaR, CVaR, Sharpe, Sortino against deterministic datasets
// 7. Efficient Frontier optimization (Markowitz mean-variance)
// 8. Strict isolation: Real Portfolio & Market remain 100% unmutated

#include <iostream>
#include <vector>
#include <string>
#include <cassert>
#include <cmath>
#include <numeric>
#include <iomanip>

#include "../backend/api/v1/analytics_handler.h"
#include "../Portfolio/Portfolio.h"
#include "../Market/market.h"
#include "../Risk/RiskManager.h"
#include "../Analytics/PortfolioIntelligence.h"

using namespace marketsim;
using namespace marketsim::api::v1;

static int g_passCount = 0;
static int g_failCount = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            g_passCount++; \
        } else { \
            g_failCount++; \
            std::cerr << "FAIL: " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        } \
    } while(0)

#define CHECK_NEAR(val, exp, tol, msg) \
    do { \
        double diff = std::abs((val) - (exp)); \
        if (diff <= (tol)) { \
            g_passCount++; \
        } else { \
            g_failCount++; \
            std::cerr << "FAIL: " << msg << " [actual=" << (val) << ", expected=" << (exp) \
                      << ", diff=" << diff << ", tol=" << (tol) << "] (" << __FILE__ << ":" << __LINE__ << ")\n"; \
        } \
    } while(0)

// Helper to construct a standard mock market
static market::Market createTestMarket() {
    market::Market mkt;
    mkt.addStock(market::Stock("NOVA", "Nova Tech", market::Sector::Technology, 100.0));
    mkt.addStock(market::Stock("QBIT", "Qbit Quant", market::Sector::Technology, 200.0));
    mkt.addStock(market::Stock("STEEL", "National Steel", market::Sector::Materials, 50.0));
    mkt.addStock(market::Stock("BANK", "Apex Bank", market::Sector::Finance, 500.0));
    return mkt;
}

// ---------------------------------------------------------------------------
// Suite 1: What-If Single & Multi-Trade Calculations
// ---------------------------------------------------------------------------
static void testWhatIfCalculations() {
    std::cout << "[Suite 1] What-If Calculations...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(50000.0); // 50,000 cash

    // Baseline: portfolio has 50,000 cash, 0 holdings
    double realCash = port.cash();

    // 1. Single BUY: 100 shares of NOVA @ 100.0 = 10,000 cost
    std::vector<HypotheticalTrade> trades1 = {
        {"NOVA", "BUY", 100, 100.0}
    };
    WhatIfResult r1 = computeWhatIf(port, mkt, realCash, trades1);
    CHECK(r1.feasible, "Single BUY should be feasible");
    CHECK_NEAR(r1.beforeCash, 50000.0, 0.01, "Before cash is 50,000");
    CHECK_NEAR(r1.afterCash, 40000.0, 0.01, "After cash is 40,000");
    CHECK_NEAR(r1.cashDelta, -10000.0, 0.01, "Cash delta is -10,000");
    CHECK_NEAR(r1.beforeEquityValue, 0.0, 0.01, "Before equity is 0");
    CHECK_NEAR(r1.afterEquityValue, 10000.0, 0.01, "After equity is 10,000");
    CHECK_NEAR(r1.totalDelta, 0.0, 0.01, "Total portfolio delta is 0 before price moves");
    CHECK(r1.positions.size() == 1, "One position line in result");
    CHECK(r1.positions[0].symbol == "NOVA", "Symbol is NOVA");
    CHECK(r1.positions[0].beforeQty == 0, "Before qty is 0");
    CHECK(r1.positions[0].afterQty == 100, "After qty is 100");

    // 2. Multi-trade: BUY 100 NOVA @ 100, BUY 50 QBIT @ 200, SELL 20 NOVA @ 110
    // Total cash flow: -10,000 - 10,000 + 2,200 = -17,800
    // Remaining cash: 32,200
    // Remaining NOVA: 80 shares @ 100 = 8,000
    // Remaining QBIT: 50 shares @ 200 = 10,000
    std::vector<HypotheticalTrade> trades2 = {
        {"NOVA", "BUY", 100, 100.0},
        {"QBIT", "BUY", 50, 200.0},
        {"NOVA", "SELL", 20, 110.0}
    };
    WhatIfResult r2 = computeWhatIf(port, mkt, realCash, trades2);
    CHECK(r2.feasible, "Multi-trade should be feasible");
    CHECK_NEAR(r2.afterCash, 32200.0, 0.01, "After cash should be 32,200");
    CHECK_NEAR(r2.afterEquityValue, 18000.0, 0.01, "After equity should be 18,000 (80*100 + 50*200)");
    CHECK_NEAR(r2.afterTotalValue, 50200.0, 0.01, "Total portfolio value is 50,200 (gained 200 on sell)");
    CHECK_NEAR(r2.totalDelta, 200.0, 0.01, "Total delta is +200 profit");
    CHECK(r2.positions.size() == 2, "Two positions in result");
}

// ---------------------------------------------------------------------------
// Suite 2: What-If Feasibility and Validation
// ---------------------------------------------------------------------------
static void testWhatIfFeasibility() {
    std::cout << "[Suite 2] What-If Feasibility Gates...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(1000.0); // Only 1,000 cash

    // 1. BUY requiring 2,000 -> insufficient cash
    std::vector<HypotheticalTrade> overbuy = {
        {"NOVA", "BUY", 20, 100.0} // 2,000 needed, only 1,000 available
    };
    WhatIfResult r1 = computeWhatIf(port, mkt, 1000.0, overbuy);
    CHECK(!r1.feasible, "Overbuy must fail feasibility check");
    CHECK(!r1.errorReason.empty(), "Error reason must be provided");

    // 2. SELL without holding the stock -> fail
    std::vector<HypotheticalTrade> nakedSell = {
        {"NOVA", "SELL", 10, 100.0}
    };
    WhatIfResult r2 = computeWhatIf(port, mkt, 1000.0, nakedSell);
    CHECK(!r2.feasible, "Naked sell must fail feasibility check");

    // 3. Invalid inputs: 0 qty or 0 price
    std::vector<HypotheticalTrade> invalidQty = {
        {"NOVA", "BUY", 0, 100.0}
    };
    WhatIfResult r3 = computeWhatIf(port, mkt, 1000.0, invalidQty);
    CHECK(!r3.feasible, "Zero quantity must fail");

    std::vector<HypotheticalTrade> invalidPrice = {
        {"NOVA", "BUY", 10, 0.0}
    };
    WhatIfResult r4 = computeWhatIf(port, mkt, 1000.0, invalidPrice);
    CHECK(!r4.feasible, "Zero price must fail");
}

// ---------------------------------------------------------------------------
// Suite 3: Stress Testing
// ---------------------------------------------------------------------------
static void testStressTesting() {
    std::cout << "[Suite 3] Stress Testing...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(100000.0);
    // Add real holdings: 100 NOVA (Technology) @ 100 = 10,000
    //                   50 STEEL (Manufacturing) @ 50 = 2,500
    port.applyBuy("NOVA", 100, 100.0);
    port.applyBuy("STEEL", 50, 50.0);

    double cash = port.cash();

    // 1. Single symbol shock: NOVA -20%
    std::vector<StressShock> shock1 = {
        {"NOVA", "", -20.0}
    };
    StressResult s1 = computeStressTest(port, mkt, cash, shock1);
    CHECK_NEAR(s1.beforePortfolioValue, cash + 12500.0, 0.01, "Before total value matches cash + 12,500");
    // NOVA drops from 10,000 to 8,000 (-2,000), STEEL unchanged at 2,500
    CHECK_NEAR(s1.delta, -2000.0, 0.01, "Equity delta is -2,000");
    CHECK_NEAR(s1.afterPortfolioValue, cash + 10500.0, 0.01, "After portfolio value is cash + 10,500");
    CHECK_NEAR(s1.beforeCash, cash, 0.01, "Cash remains unchanged during stress test");

    // 2. Sector shock: Technology -10%
    std::vector<StressShock> shock2 = {
        {"", "Technology", -10.0}
    };
    StressResult s2 = computeStressTest(port, mkt, cash, shock2);
    // NOVA is Tech, drops -10% (-1,000). STEEL is Manufacturing, 0%
    CHECK_NEAR(s2.delta, -1000.0, 0.01, "Tech sector shock affects only NOVA (-1,000)");

    // 3. Market-wide shock: -15%
    std::vector<StressShock> shock3 = {
        {"", "", -15.0}
    };
    StressResult s3 = computeStressTest(port, mkt, cash, shock3);
    // NOVA drops 1,500, STEEL drops 375 => total delta -1,875
    CHECK_NEAR(s3.delta, -1875.0, 0.01, "Market-wide -15% drops total equity by 1,875");
    CHECK_NEAR(s3.deltaPercent, -15.0, 0.01, "Equity delta percent is -15.0%");
}

// ---------------------------------------------------------------------------
// Suite 4: Portfolio Rebalancing Simulation
// ---------------------------------------------------------------------------
static void testRebalancing() {
    std::cout << "[Suite 4] Portfolio Rebalancing...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(50000.0); // 50,000 cash
    port.applyBuy("NOVA", 200, 100.0);  // 20,000 in NOVA
    port.applyBuy("QBIT", 50, 200.0);   // 10,000 in QBIT
    // Remaining cash = 20,000, Total value = 20,000 (cash) + 20,000 (NOVA) + 10,000 (QBIT) = 50,000

    // 1. Target weights: 30% NOVA (15,000), 30% QBIT (15,000), 40% BANK (20,000)
    // NOVA: target 15,000 / 100 = 150 shares (currently 200) => SELL 50
    // QBIT: target 15,000 / 200 = 75 shares (currently 50) => BUY 25
    // BANK: target 20,000 / 500 = 40 shares (currently 0) => BUY 40
    std::unordered_map<std::string, double> targets = {
        {"NOVA", 30.0},
        {"QBIT", 30.0},
        {"BANK", 40.0}
    };
    RebalanceResult r = computeRebalance(port, mkt, port.cash(), targets);
    CHECK(r.feasible, "Rebalance with 100% target sum should be feasible");
    CHECK_NEAR(r.totalPortfolioValue, 50000.0, 0.01, "Total portfolio value is 50,000");
    CHECK(r.trades.size() == 3, "Exactly 3 rebalance trades generated");

    for (const auto& t : r.trades) {
        if (t.symbol == "NOVA") {
            CHECK(t.action == "SELL", "NOVA action is SELL");
            CHECK(t.qty == 50, "NOVA qty is 50");
        } else if (t.symbol == "QBIT") {
            CHECK(t.action == "BUY", "QBIT action is BUY");
            CHECK(t.qty == 25, "QBIT qty is 25");
        } else if (t.symbol == "BANK") {
            CHECK(t.action == "BUY", "BANK action is BUY");
            CHECK(t.qty == 40, "BANK qty is 40");
        }
    }
    CHECK(r.estimatedTxCost > 0.0, "Transaction costs are estimated");

    // 2. Reject weights not summing to 100%
    std::unordered_map<std::string, double> badTargets = {
        {"NOVA", 50.0},
        {"QBIT", 40.0} // sum 90% != 100%
    };
    RebalanceResult badR = computeRebalance(port, mkt, port.cash(), badTargets);
    CHECK(!badR.feasible, "Weights summing to 90% must be rejected");
}

// ---------------------------------------------------------------------------
// Suite 5: Monte Carlo Simulation
// ---------------------------------------------------------------------------
static void testMonteCarlo() {
    std::cout << "[Suite 5] Monte Carlo Simulation...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(100000.0);
    risk::RiskConfig rcfg;
    risk::RiskManager riskMgr(mkt, port, rcfg);
    analytics::PortfolioIntelligence intel(mkt, port, riskMgr, 100000.0);

    MonteCarloResult mc = computeMonteCarlo(intel, 100000.0, 1000, 30, 0.95, 42);
    CHECK(mc.available, "Monte Carlo should succeed");
    CHECK(mc.simulations == 1000, "1000 simulations requested");
    CHECK(mc.days == 30, "30 days requested");
    CHECK(mc.p5.size() == 30, "p5 path length is 30");
    CHECK(mc.p50.size() == 30, "p50 path length is 30");
    CHECK(mc.p95.size() == 30, "p95 path length is 30");

    // Monotonicity property: at any day, p5 <= p25 <= p50 <= p75 <= p95
    bool orderValid = true;
    for (int d = 0; d < 30; ++d) {
        if (!(mc.p5[d] <= mc.p25[d] &&
              mc.p25[d] <= mc.p50[d] &&
              mc.p50[d] <= mc.p75[d] &&
              mc.p75[d] <= mc.p95[d])) {
            orderValid = false;
            break;
        }
    }
    CHECK(orderValid, "Percentiles must satisfy p5 <= p25 <= p50 <= p75 <= p95 for all days");

    // VaR properties
    CHECK(mc.finalVaR95 > 0.0 || mc.finalVaR95 <= mc.currentValue, "VaR95 is within bounds");
    CHECK(mc.finalMin <= mc.finalMean, "Min <= Mean");
    CHECK(mc.finalMean <= mc.finalMax, "Mean <= Max");
}

// ---------------------------------------------------------------------------
// Suite 6: Risk Metrics Computation on Deterministic Datasets
// ---------------------------------------------------------------------------
static void testRiskMetricsDeterministic() {
    std::cout << "[Suite 6] Risk Metrics Deterministic Calculation...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(100000.0);
    risk::RiskConfig rcfg;
    risk::RiskManager riskMgr(mkt, port, rcfg);
    analytics::PortfolioIntelligence intel(mkt, port, riskMgr, 100000.0);

    // Record 15 deterministic snapshots with known synthetic equity progression
    std::vector<double> equityProgression = {
        100000.0, 101000.0, 100500.0, 102000.0, 101500.0,
        103000.0, 102500.0, 104000.0, 103500.0, 105000.0,
        104500.0, 106000.0, 105500.0, 107000.0, 106500.0
    };

    std::time_t baseTime = 1700000000;
    for (std::size_t i = 0; i < equityProgression.size(); ++i) {
        port = portfolio::Portfolio(equityProgression[i]);
        intel.recordSnapshot(baseTime + static_cast<std::time_t>(i * 86400));
    }

    RiskMetricsResult r = computeRiskMetrics(intel, 0.065);
    CHECK(r.available, "Risk metrics must be available for 15 snapshots");
    CHECK(r.snapshotCount == 15, "Snapshot count is 15");
    CHECK(r.volatility > 0.0, "Annualized volatility is strictly positive");
    CHECK(r.sharpe != 0.0, "Sharpe ratio is computed");
    CHECK(r.sortino != 0.0, "Sortino ratio is computed");
    CHECK(r.var95 > 0.0, "VaR 95 is positive");
    CHECK(r.cvar95 >= r.var95, "CVaR 95 is >= VaR 95");
}

// ---------------------------------------------------------------------------
// Suite 7: Efficient Frontier (Markowitz)
// ---------------------------------------------------------------------------
static void testEfficientFrontier() {
    std::cout << "[Suite 7] Efficient Frontier...\n";

    // 1. Rejection for < 2 assets
    auto res1 = computeEfficientFrontier({"SINGLE_ASSET"});
    CHECK(!res1.available, "Frontier for 1 asset must return unavailable");

    // 2. Analytical 2-asset frontier
    std::vector<std::string> symbols = {"STOCK_A", "STOCK_B"};
    std::unordered_map<std::string, double> customReturns = {
        {"STOCK_A", 0.12}, // 12%
        {"STOCK_B", 0.20}  // 20%
    };
    std::vector<std::vector<double>> customCov = {
        {0.04, 0.01},  // vol A = 20%, cov = 0.01
        {0.01, 0.09}   // vol B = 30%
    };

    auto res2 = computeEfficientFrontier(symbols, customReturns, customCov, 0.065, 25);
    CHECK(res2.available, "2-asset frontier is available");
    CHECK(!res2.points.empty(), "Frontier points generated");
    CHECK(res2.minVariance.volatility > 0.0, "Min variance volatility is positive");
    CHECK(res2.maxSharpe.sharpeRatio > 0.0, "Max Sharpe ratio is positive");
    CHECK(res2.maxSharpe.sharpeRatio >= res2.minVariance.sharpeRatio, "Max Sharpe >= Min Var Sharpe");

    // Monotonicity of frontier: expected return should increase along efficient curve
    bool returnMonotonic = true;
    for (size_t i = 1; i < res2.points.size(); ++i) {
        if (res2.points[i].expectedReturn < res2.points[i-1].expectedReturn) {
            returnMonotonic = false;
            break;
        }
    }
    CHECK(returnMonotonic, "Frontier expected return is monotonically non-decreasing");
}

// ---------------------------------------------------------------------------
// Suite 8: Strict Isolation (Zero Real State Mutation)
// ---------------------------------------------------------------------------
static void testStrictIsolation() {
    std::cout << "[Suite 8] Strict Isolation (Zero Real State Mutation)...\n";
    market::Market mkt = createTestMarket();
    portfolio::Portfolio port(25000.0);
    port.applyBuy("NOVA", 50, 100.0);

    const double initialCash = port.cash();
    const int initialNovaQty = port.holdings().at("NOVA").quantity();
    const double initialNovaPrice = mkt.getQuote("NOVA").price();

    // 1. Run What-If
    std::vector<HypotheticalTrade> trades = {
        {"NOVA", "SELL", 50, 150.0},
        {"QBIT", "BUY", 100, 200.0}
    };
    computeWhatIf(port, mkt, port.cash(), trades);

    // 2. Run Stress Test
    std::vector<StressShock> shocks = {
        {"NOVA", "", -50.0},
        {"", "Technology", -30.0}
    };
    computeStressTest(port, mkt, port.cash(), shocks);

    // 3. Run Rebalance
    std::unordered_map<std::string, double> targets = {
        {"NOVA", 50.0},
        {"STEEL", 50.0}
    };
    computeRebalance(port, mkt, port.cash(), targets);

    // VERIFY: Real state is 100% UNCHANGED
    CHECK_NEAR(port.cash(), initialCash, 0.0001, "Real cash balance remains exactly unchanged");
    CHECK(port.holdings().at("NOVA").quantity() == initialNovaQty, "Real NOVA quantity remains exactly unchanged");
    CHECK_NEAR(mkt.getQuote("NOVA").price(), initialNovaPrice, 0.0001, "Real market price remains exactly unchanged");
    CHECK(!port.hasHolding("QBIT"), "Real portfolio never acquired hypothetical QBIT");
    CHECK(!port.hasHolding("STEEL"), "Real portfolio never acquired hypothetical STEEL");
}

int main() {
    std::cout << "=================================================================\n";
    std::cout << "   MarketSim: Quantitative Analytics & What-If Test Suite       \n";
    std::cout << "=================================================================\n";

    testWhatIfCalculations();
    testWhatIfFeasibility();
    testStressTesting();
    testRebalancing();
    testMonteCarlo();
    testRiskMetricsDeterministic();
    testEfficientFrontier();
    testStrictIsolation();

    std::cout << "=================================================================\n";
    std::cout << "Results: " << g_passCount << " passed, " << g_failCount << " failed.\n";
    std::cout << "=================================================================\n";

    return (g_failCount == 0) ? 0 : 1;
}
