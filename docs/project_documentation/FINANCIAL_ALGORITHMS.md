# MarketSim — Financial Algorithms and Mathematical Concepts

Every algorithm documented below is implemented in the current C++ codebase. Assumptions and simplifications are stated explicitly.

---

## 1. Order Matching (Price-Time Priority)
- **Concept**: Incoming orders match against the best resting price on the opposite side of the book; ties at the same price are broken by earliest arrival time (FIFO). Trades always execute at the **resting** order's price.
- **Implementation**: `execution/matchingengine.cpp`, `execution/orderbook.cpp`, `execution/executionservice.cpp`.
- **Liquidity Ladder**: `ExecutionService` seeds a 5-level symmetric ladder around reference price $P_{\text{ref}}$ (`halfSpreadFraction = 0.0005`, `stepFraction = 0.0005`, `quantityPerLevel = 500`):
  - Ask level $k \in \{0..4\}$: $P_{\text{ask}, k} = P_{\text{ref}} \times (1 + 0.0005 + 0.0005k)$
  - Bid level $k \in \{0..4\}$: $P_{\text{bid}, k} = P_{\text{ref}} \times (1 - 0.0005 - 0.0005k)$
- **Self-Trade Prevention**: If the best resting order belongs to the same participant, the resting order is cancelled and matching continues.

---

## 2. Portfolio Valuation & Average Acquisition Cost
- **Concept**: Tracks capital deployed, current liquidation value, and weighted-average entry price across multiple buys.
- **Equations**:
  - **Weighted Average Cost** (on BUY of $q_{\text{new}}$ shares at price $P_{\text{new}}$ added to existing $q_{\text{old}}$ at $C_{\text{avg,old}}$):
    $$C_{\text{avg,new}} = \frac{q_{\text{old}} C_{\text{avg,old}} + q_{\text{new}} P_{\text{new}}}{q_{\text{old}} + q_{\text{new}}}$$
  - **Invested Cost**: $\text{Invested} = \sum_{i} q_i \cdot C_{\text{avg},i}$
  - **Market Value**: $\text{MV} = \sum_{i} q_i \cdot \text{LTP}_i$
  - **Total Portfolio Equity**: $\text{Equity} = \text{Cash}_{\text{available}} + \text{Cash}_{\text{reserved}} + \text{MV}$
- **Example (Verified in `TESTS/http_api_tests.cpp` Test 29)**:
  - Buy `10` TCS at `₹2,458.83` $\Rightarrow \text{Invested} = 10 \times 2458.83 = ₹24,588.30$.
  - At LTP `₹2,455.40` $\Rightarrow \text{MV} = 10 \times 2455.40 = ₹24,554.00$.
- **Source Files**: `portfolio/portfolio.cpp`, `backend/api/v1/portfolio_handler.h`.

---

## 3. Realized and Unrealized P&L
- **Concept**:
  - **Unrealized P&L** (open positions): $\text{PnL}_{\text{unreal}} = \text{MV} - \text{Invested}$
  - **Realized P&L** (closing $q_{\text{sell}}$ shares of a long at $P_{\text{sell}}$):
    $$\text{PnL}_{\text{real}} = q_{\text{sell}} \cdot (P_{\text{sell}} - C_{\text{avg}})$$
    (For short covering: $q_{\text{cover}} \cdot (C_{\text{entry}} - P_{\text{cover}})$.)
- **Example**: `10` TCS @ `₹2,458.83` with LTP `₹2,455.40` $\Rightarrow \text{PnL}_{\text{unreal}} = 24,554.00 - 24,588.30 = -₹34.30$.
- **Source Files**: `portfolio/portfolio.cpp` (`applyBuyFill`, `applySellFill`), `backend/api/v1/portfolio_handler.h`.

---

## 4. Log-Returns & Annualized Volatility
- **Concept**: Measures variability of portfolio equity across snapshots (`PortfolioIntelligence::history()`). Requires $\ge 10$ snapshots ($\ge 9$ log returns).
- **Equations**:
  - Daily log return: $r_t = \ln\left(\frac{E_t}{E_{t-1}}\right)$
  - Sample/population standard deviation: $\sigma_{\text{daily}} = \sqrt{\frac{1}{N}\sum_{t=1}^{N}(r_t - \bar{r})^2}$
  - Annualized volatility (252 trading days): $\sigma_{\text{ann}} = \sigma_{\text{daily}} \sqrt{252}$
- **Source File**: `backend/api/v1/analytics_handler.h` (`computeLogReturns`, `computeRiskMetrics`).

---

## 5. Sharpe Ratio & Sortino Ratio
- **Concept**: Risk-adjusted excess return over the risk-free rate ($R_f = 6.5\%$ annual, approximating RBI repo rate).
- **Equations** ($r_{f,\text{daily}} = \frac{\ln(1 + 0.065)}{252}$):
  - **Sharpe Ratio**:
    $$\text{Sharpe} = \frac{(\bar{r} - r_{f,\text{daily}})\sqrt{252}}{\sigma_{\text{ann}}}$$
  - **Sortino Ratio** (penalizes only downside returns $r_t < r_{f,\text{daily}}$):
    $$\sigma_{\text{down}} = \sqrt{\frac{1}{N_{\text{down}}}\sum_{r_t < r_{f,\text{daily}}}(r_t - r_{f,\text{daily}})^2}, \quad \text{Sortino} = \frac{(\bar{r} - r_{f,\text{daily}})\sqrt{252}}{\sigma_{\text{down}}\sqrt{252}}$$
- **Source File**: `backend/api/v1/analytics_handler.h` (`computeRiskMetrics`).

---

## 6. Value at Risk (VaR) & Conditional Value at Risk (CVaR)
- **Concept**: Historical simulation tail-loss estimates at confidence levels $\alpha \in \{0.95, 0.99\}$.
- **Equations**:
  - Sort returns ascending: $r_{(0)} \le r_{(1)} \le \dots \le r_{(N-1)}$.
  - Index $k = \lfloor (1 - \alpha) N \rfloor$.
  - **Historical VaR**: $\text{VaR}_\alpha = -r_{(k)}$ (reported as a positive loss fraction).
  - **Historical CVaR (Expected Shortfall)**: $\text{CVaR}_\alpha = -\frac{1}{k+1}\sum_{i=0}^{k} r_{(i)}$ (average loss in the worst $(1-\alpha)$ tail).
- **Source File**: `backend/api/v1/analytics_handler.h` (`computeRiskMetrics`).

---

## 7. Maximum Drawdown
- **Concept**: Largest peak-to-trough percentage and INR decline across equity snapshots.
- **Equations**:
  - Running peak $P_t = \max_{\tau \le t} E_\tau$.
  - Drawdown at $t$: $D_t = P_t - E_t$, $D_{t,\%} = \frac{P_t - E_t}{P_t} \times 100$.
  - $\text{MaxDrawdown} = \max_t D_t$.
- **Source Files**: `analytics/PortfolioIntelligence.cpp`, `backend/api/v1/analytics_handler.h`.

---

## 8. Portfolio Concentration (HHI)
- **Concept**: Herfindahl-Hirschman Index measures how concentrated a portfolio is across positions.
- **Equations** (for position gross weights $w_i = \frac{|\text{MV}_i|}{\sum_j |\text{MV}_j|}$):
  - $\text{HHI} = \sum_{i=1}^{N} w_i^2 \in \left[\frac{1}{N}, 1\right]$
  - **Effective Position Count**: $N_{\text{eff}} = \frac{1}{\text{HHI}}$
- **Example**: A single holding has $\text{HHI} = 1.0, N_{\text{eff}} = 1.0$. Two equal 50%/50% holdings give $\text{HHI} = 0.5, N_{\text{eff}} = 2.0$.
- **Source Files**: `analytics/PortfolioIntelligence.cpp`, `backend/api/v1/analytics_handler.h`.

---

## 9. Markowitz Mean-Variance Optimization & Efficient Frontier
- **Concept**: Finds portfolio weights $\mathbf{w}$ ($\sum w_i = 1, w_i \ge 0$) minimizing variance for a given return, identifying Minimum Variance and Maximum Sharpe portfolios.
- **Equations**:
  - Expected return: $R_p = \sum_i w_i \mu_i$
  - Portfolio variance & volatility: $\sigma_p^2 = \sum_i \sum_j w_i w_j \Sigma_{ij}$, $\sigma_p = \sqrt{\sigma_p^2}$
  - Sharpe: $S_p = \frac{R_p - R_f}{\sigma_p}$ ($R_f = 6.5\%$)
- **Implementation**: `computeEfficientFrontier()` in `backend/api/v1/analytics_handler.h`:
  - **$n = 2$ assets**: Exact sweep $w_0 \in [0, 1]$ across `numPoints` steps.
  - **$n \ge 3$ assets**: Generates `3,000` Dirichlet/simplex portfolios using `std::gamma_distribution<double>(1.0, 1.0)` (seeded `1337`) plus pure single-asset corners, then bins by target return to trace the lower-volatility envelope.
  - **Important Assumption**: When custom returns/covariance are not passed, heuristic defaults ($\mu_i = 0.12 + 0.02(i \bmod 5)$, $\sigma_i = 0.18 + 0.03(i \bmod 4)$, $\rho = 0.30$) are used because per-symbol historical time-series are not stored in the live backend.

---

## 10. Geometric Brownian Motion (Monte Carlo Simulation)
- **Concept**: Simulates future portfolio paths assuming log-normal returns.
- **Equation** (daily step $\Delta t = 1$, $Z \sim \mathcal{N}(0, 1)$):
  $$S_{t+1} = S_t \cdot \exp\left(\left(\mu - \frac{1}{2}\sigma^2\right)\Delta t + \sigma\sqrt{\Delta t}\,Z\right)$$
- **Implementation**: `computeMonteCarlo()` in `backend/api/v1/analytics_handler.h` uses `std::mt19937_64` (default seed `42`, capped at `5,000` paths). Estimates $\mu, \sigma$ from `PortfolioIntelligence::history()` if $\ge 10$ snapshots exist; otherwise defaults to $8\%$ annual drift ($\mu = 0.08/252$) and $20\%$ annual volatility ($\sigma = 0.20/\sqrt{252}$). Computes `p5, p25, p50, p75, p95` daily percentiles and terminal `VaR 95% / 99%`.

---

## 11. Stress Testing, What-If & Portfolio Rebalancing
- **What-If (`computeWhatIf`)**: Clones holdings and cash, applies hypothetical BUY/SELL trades, checks cash feasibility, and computes before/after cash, equity, and position deltas.
- **Stress Testing (`computeStressTest`)**: Applies symbol-specific or sector-wide shock $s_i\%$ so $P_i' = \max(0.01, P_i(1 + s_i / 100))$ on cloned positions.
- **Rebalancing (`computeRebalance`)**: Given target weights $w_i^*$, computes target value $V_i^* = w_i^* \cdot V_{\text{total}}$, discrete share delta $\Delta q_i = \text{round}\left(\frac{V_i^* - V_i}{P_i}\right)$, and estimated transaction cost $\sum |\Delta q_i| P_i \times 0.0003$ (`0.03%`).
- **Source Files**: `backend/api/v1/analytics_handler.h`, `simulation/simulation.cpp`.

---

## 12. Backtesting Performance Calculations
- **Concept**: Replays historical OHLCV bars step-by-step through `MarketReplay -> Strategy -> Broker -> RiskManager -> ExecutionService -> MatchingEngine`.
- **Metrics (`backtest::BacktestResult`)**:
  - `totalReturnPercent` = $\frac{E_{\text{end}} - E_{\text{start}}}{E_{\text{start}}} \times 100$
  - `benchmarkReturnPercent` = buy-and-hold return on `config.benchmarkSymbol`
  - `winRate` = $\frac{\text{winningTrades}}{\text{winningTrades} + \text{losingTrades}} \times 100$ (closing/covering trades only)
  - `maxDrawdownPercent` = peak-to-trough equity curve decline
  - `totalTransactionCosts` = cumulative `commissionPerOrder` across filled intents; market orders also apply `slippageBps`.
- **Source Files**: `backtest/backtestengine.cpp`, `backtest/strategy.cpp`, `historical/marketreplay.cpp`. *(Note: Wired to Qt 6 GUI and `phase4tests`; not yet exposed via REST in `backend/server_main.cpp`.)*
