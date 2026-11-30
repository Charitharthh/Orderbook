# Simulation analysis

All experiments: 10,000 steps per run; noise traders arrive Poisson (rate 3/step), place limit orders
around a random-walk true price (or market orders 15% of the time); informed traders see the true price
10 steps ahead and send 5-unit market orders. The market maker quotes mid ± half-spread, skewed by
0.04 ticks per unit of inventory, with a ±100 position limit. Every setting is run on the same
20 seeds (common random numbers); error bars are ±2 standard errors.
Notebook: `analysis/analysis.ipynb`. Plots: `results/plots/`.

## Summary of findings

- The maker profits from spread capture, and PnL peaks at a half-spread of about 2.5–3 ticks.
  Break-even is about 1.5 ticks; tighter than that, it loses heavily.
- Informed traders cost the maker 2–3 ticks per unit traded against them (adverse selection), but at
  normal spreads their price discovery improves the maker's other trades by more, so PnL rises with them.
- Whether informed trading helps or hurts depends on the spread: all curves cross near 1.25 ticks.
  Tighter, the maker is at the front of the book and adverse selection dominates.
- The optimal spread does not widen with informed trading, unlike Glosten–Milgrom, because the maker
  usually quotes behind noise traders and only ~17–20% of informed flow reaches it.

## One run (informed 0.3, half-spread 2.0, seed 42)

![One run](results/plots/one_run.png)

- PnL rises steadily from spread capture, with occasional drops. The largest (around step 8,700)
  happened while the maker held ~+43 units as the price fell: sellers kept hitting its bid, so it
  accumulated inventory exactly when holding it was worst.
- Inventory stays within about ±45 units; the skew alone keeps it near zero, so the ±100 limit never binds.
- The book's mid lags the true price. Information flows true price → traders' orders → book → mid,
  and older resting orders slow it down. That lag is what informed traders exploit.

## Experiment A: more informed traders (half-spread 2.0)

![Experiment A](results/plots/exp_a_informed.png)

| Informed prob | Mean PnL | SE  |
|---------------|----------|-----|
| 0.0           | 3,046    | 192 |
| 0.1           | 3,613    | 227 |
| 0.2           | 3,720    | 192 |
| 0.3           | 3,988    | 215 |
| 0.45          | 4,747    | 210 |
| 0.6           | 5,534    | 247 |

- PnL rises with informed trading: +2,490 from 0.0 to 0.6, about 8 standard errors.
  Neighbouring levels are not individually distinguishable.
- Markout decomposition: each +0.1 of informed probability costs ~1,500 on trades against informed
  traders (adverse selection) but adds ~1,900 on the maker's other trades, because informed orders pull
  the mid towards the future price and the maker's quotes become more accurate.

## Experiment B: spread width (informed 0.0 and 0.3)

![Experiment B](results/plots/exp_b_spread.png)

| Half-spread | Mean PnL, informed 0.0 | Mean PnL, informed 0.3 |
|-------------|------------------------|------------------------|
| 0.5         | −17,290                | −21,635                |
| 1.0         | −6,561                 | −7,956                 |
| 1.5         | −204                   | 105                    |
| 2.0         | 3,046                  | 3,988                  |
| 3.0         | 4,171                  | 5,479                  |
| 4.0         | 3,252                  | 4,105                  |
| 5.0         | 2,174                  | 2,718                  |

- PnL peaks at a half-spread of about 3 ticks: margin per trade × volume. Tighter quotes trade far more
  but lose on each trade; wider quotes earn more per trade but rarely trade. Break-even is about 1.5 ticks.
- The curves cross near 1.5. With tight spreads the maker sits at the front of the book, absorbs informed
  flow, and adverse selection dominates (informed traders make it worse). With wider spreads it sits behind
  noise traders, avoids most informed flow, and benefits from their price discovery (they make it better).

## Experiment C: spread width at five informed levels (finer grid)

![Experiment C](results/plots/exp_c_spread_by_informed.png)

| Informed prob | Best half-spread | Best mean PnL | SE at best | Mean PnL at half-spread 0.5 |
|---------------|------------------|---------------|------------|------------------------------|
| 0.0           | 2.5              | 4,223         | 180        | −17,290                      |
| 0.15          | 3.0              | 4,780         | 110        | −19,382                      |
| 0.3           | 3.0              | 5,479         | 150        | −21,635                      |
| 0.45          | 3.0              | 6,142         | 200        | −23,778                      |
| 0.6           | 2.5              | 7,044         | 255        | −25,433                      |

- The optimal half-spread is 2.5–3 ticks at every informed level. The best point flips between 2.5 and 3.0,
  but the top of each curve is flat to within its standard error, so the optimum does not measurably shift.
- At the tightest spread (0.5), more informed trading is steadily worse (about −2,000 per +0.15).
- All curves cross near a half-spread of 1.25 (the finer grid places it slightly below Experiment B's
  estimate of 1.5): below it, informed trading hurts the maker; above it, it helps. The crossover is the same
  at every level, so it is set by market structure, not by the amount of informed trading.
- Contrast with theory: Glosten–Milgrom predicts that more informed trading widens the optimal spread. It does
  not here because, at the optimum, the maker quotes behind noise traders and only ~17–20% of informed flow
  reaches it (see the Day 6 measurement). A model where the maker sets the best prices should show the widening.

## Model limitations

- Noise traders place orders around the true price, so they are slightly informed; this is why even
  informed 0.0 loses money at very tight spreads.
- Noise traders often quote inside the maker's spread; in real markets professional makers usually set the
  best prices and bear more adverse selection.
- No latency, fees, or queue competition between multiple market makers.