# Orderbook

A limit order book and matching engine in C++20, optimized and benchmarked, with a market simulation
that studies how a market maker's profit depends on its spread and on informed traders.

- **Engine:** price-time priority matching, limit and market orders, O(1) cancel by order ID.
  27 unit tests, clean under AddressSanitizer and UndefinedBehaviorSanitizer.
- **Performance:** 2.1x throughput and 57% lower median latency than the first version, from three
  measured optimizations (about 6M operations/sec, median ~110 ns per operation).
- **Simulation:** a market maker trading against noise and informed traders. Its profit peaks at a
  half-spread of 2.5–3 ticks, and informed trading hurts it below ~1.25 ticks but helps it above.

## Quick start

Requires Linux (or WSL), g++ 13+, CMake 3.20+ and Ninja. Python 3 with numpy, pandas and matplotlib
for the analysis notebook.

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release

./build-release/orderbook              # demo: a few orders, trades and a cancel
ctest --test-dir build-release         # 27 unit tests
./build-release/bench                  # benchmark: 1M operations, throughput and latency
./build-release/sim 0.3 2.0 42         # simulation: informed prob, half-spread, seed
```

## Matching engine

| Feature | How |
|---|---|
| Price levels | Flat array indexed by `price - minPrice`, one slot per tick |
| Best bid / ask | Tracked as indices; on emptying, scan to the next non-empty level |
| Orders at a price | Intrusive doubly linked FIFO (time priority) |
| Order storage | Object pool in one pre-reserved vector, with a free list; no allocation per order |
| Cancel | `unordered_map` from order ID to pool slot, reserved up front: O(1) |
| Market orders | Same matching loop as limit orders; any remainder is discarded, never rested |

Prices are integer ticks (never floating point). Limit prices outside the book's range are rejected.

## Performance

Benchmark: 1,000,000 operations (60% limit, 35% cancel, 5% market), fixed seed, Release build.
Each change was measured by running the old and new builds alternately on the same machine,
and every version produced the identical 149,661 trades.

| Version | Throughput | p50 | p99 | p99.9 | Max |
|---|---|---|---|---|---|
| Baseline: `std::map` + `std::list` | 2.81 M ops/s | 265 ns | 1,440 ns | 7,268 ns | 21.6 ms |
| Final: flat array + object pool + reserved index | 5.97 M ops/s | 113 ns | 1,081 ns | 4,316 ns | 1.1 ms |

| Change | Effect | What it showed |
|---|---|---|
| Reserve the order index up front | Throughput +65%, max 20 ms → 1 ms | A recurring 20 ms spike was hash-table rehashing |
| Flat price array instead of `std::map` | Median −29% | Finding a level became one subtraction |
| Object pool with intrusive list | Throughput +39%, much more consistent runs | Per-order `malloc`/`free` was a major cost |

Profiled with `perf`. Full numbers, method and the predictions that turned out wrong: [RESULTS.md](RESULTS.md).

## Market simulation

Each step, a hidden true price moves one tick (random walk). Noise traders arrive (Poisson) and place
orders around it; informed traders see the price 10 steps ahead and trade towards it. The market maker
sees only the book: it quotes the mid ± a half-spread, shifts both quotes against its inventory, and
stops adding past ±100 units.

![PnL vs spread](results/plots/exp_c_spread_by_informed.png)

- **Optimal spread:** profit peaks at a half-spread of about 2.5–3 ticks, balancing margin per trade
  against volume. Break-even is about 1.5 ticks.
- **Adverse selection:** trades against informed traders cost the maker 2–3 ticks per unit. Below a
  half-spread of ~1.25, the maker is at the front of the book and these losses dominate.
- **Price discovery:** at normal spreads, informed orders pull the mid towards the future price, so the
  maker's other trades improve by more than it loses, measured with a markout decomposition.
- **Contrast with theory:** Glosten–Milgrom predicts the optimal spread should widen with informed
  trading. It doesn't here, because the maker usually quotes behind noise traders and only ~17–20% of
  informed flow reaches it.

Every setting is averaged over 20 seeds with standard errors. Full write-up, plots and model
limitations: [ANALYSIS.md](ANALYSIS.md). Notebook: [analysis/analysis.ipynb](analysis/analysis.ipynb).

## Project layout

```
include/orderbook/   order.h, order_book.h      engine interface
src/                 order_book.cpp, main.cpp   engine and demo
tests/               test_basic.cpp, test_order_book.cpp
bench/               bench_main.cpp             throughput and latency benchmark
sim/                 sim_main.cpp               market simulation
analysis/            analysis.ipynb             experiments and plots
results/plots/       figures used in the docs
```

## Possible next steps

- A bitmap of non-empty price levels to find the next best price in one instruction.
- A flat open-addressing hash map for the order index, to reduce cache misses.
- A model where the market maker sets the best prices, to test the Glosten–Milgrom prediction directly.