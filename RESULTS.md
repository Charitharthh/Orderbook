# Benchmark results

## Setup
- Machine: Intel Core 5 210H, WSL2 Ubuntu 24.04
- Compiler: g++ 13.3, Release build (-O3), C++20
- Workload: 1,000,000 operations, seed 42 — ~60% limit orders (prices mid ± 50 ticks,
  buys mostly below mid, sells mostly above, small overlap), ~35% cancels of random
  earlier IDs, ~5% market orders. Produces 149,661 trades.
- Command: `./build-release/bench`

## Baseline: std::map price levels + std::list queues + unordered_map index

Three runs:

| Run | Throughput (M ops/s) | p50 (ns) | p90 (ns) | p99 (ns) | p99.9 (ns) | max     |
|-----|----------------------|----------|----------|----------|------------|---------|
| 1   | 3.03                 | 223      | 822      | 1404     | 5770       | 22.8 ms |
| 2   | 3.46                 | 207      | 740      | 1215     | 6122       | 25.0 ms |
| 3   | 3.30                 | 193      | 706      | 1193     | 8753       | 20.3 ms |

Latency figures include ~20–30 ns of clock-read overhead per measurement.

### Observations
- Median is ~200 ns; the tail (p99.9) is ~30x slower.
- Max is consistently ~20–25 ms across runs, so it is likely deterministic rather than
  OS noise. Hypothesis: `unordered_map` rehash of the order index. Confirmed in Experiment 1.

## Experiment 1: reserve the order index up front

Change: `OrderBook(std::size_t expectedOrders)` constructor calls `index_.reserve(expectedOrders)`;
the benchmark constructs `OrderBook book(N)`.

Method: old and new binaries run alternately (old, new, old, new) on the same machine,
to control for CPU frequency and core-scheduling noise.

| Version  | Throughput (M ops/s) | p50 (ns) | p90 (ns) | p99 (ns) | p99.9 (ns) | max     |
|----------|----------------------|----------|----------|----------|------------|---------|
| Old      | 3.28                 | 222      | 763      | 1228     | 8507       | 21.2 ms |
| New      | 5.53                 | 124      | 528      | 969      | 4848       | 0.85 ms |
| Old      | 3.58                 | 186      | 695      | 1159     | 7908       | 19.1 ms |
| New      | 5.70                 | 137      | 524      | 996      | 4184       | 1.07 ms |

Result: ~65% higher throughput, ~35% lower median, ~45% lower p99.9, and the recurring
~20 ms max fell to ~1 ms. The prediction was that only the max would change; it was wrong.
Likely reasons: (1) the ~19 incremental rehashes together cost a large share of total runtime,
not just one spike; (2) a larger bucket table means fewer collisions on every index lookup/insert.
Trade-off: memory reserved up front in exchange for speed and predictable worst-case latency.

## Optimization 2: flat price array instead of std::map

Change: each side is a `std::vector<Level>` with one slot per tick in a fixed range
(`index = price - minPrice`). Best bid/ask are tracked as indices; when the best level
empties, the book scans outward to the next non-empty slot. Prices outside the range are
rejected (`std::invalid_argument`). Benchmark book range: 9900–10100.

Method: previous version (map + reserved index) vs new, alternated over four pairs.
Both produced the same 149,661 trades, so results are identical across implementations.

| Metric     | Old (avg of 4) | New (avg of 4) | Change | New won |
|------------|----------------|----------------|--------|---------|
| Throughput | 4.37 M ops/s   | 4.92 M ops/s   | +13%   | 3 of 4  |
| p50        | 184 ns         | 131 ns         | −29%   | 4 of 4  |
| p99        | 1275 ns        | 1161 ns        | −9%    | 3 of 4  |
| p99.9      | 5667 ns        | 5827 ns        | ~0%    | 2 of 4  |
| max        | ~1.0 ms        | ~1.0–2.5 ms    | ~0%    | —       |

Result: the typical operation is clearly faster (level lookup is now one subtraction instead
of a tree walk), with a moderate throughput gain. The tail is unchanged.
Note: absolute numbers were lower than earlier in the day for both versions (machine state),
which is why old and new are always compared alternately rather than against older runs.

## Optimization 3: object pool with an intrusive linked list

Change: `std::list<Order>` replaced by a hand-written doubly linked list whose nodes live in one
`std::vector<Node>` pool, reserved up front. `prev`/`next` are 32-bit indices into the pool
(indices stay valid if the vector grows; pointers would not). Freed slots go onto a free list
and are reused by the next order, so no heap allocation happens per order during trading.
The order index now maps an order ID straight to its pool slot.

Method: previous version (flat array) vs new, alternated over four pairs. Same 149,661 trades.
All 27 tests pass, including under AddressSanitizer and UndefinedBehaviorSanitizer.

| Metric     | Old (avg of 4) | New (avg of 4) | Change          | New won |
|------------|----------------|----------------|-----------------|---------|
| Throughput | 4.48 M ops/s   | 6.21 M ops/s   | +39%            | 4 of 4  |
| p50        | 162 ns         | 122 ns         | −25%            | 4 of 4  |
| p99        | 1286 ns        | 1254 ns        | ~−2%            | 2 of 4  |
| p99.9      | 5853 ns        | 4828 ns        | ~−18% (noisy)   | 3 of 4  |
| max        | 0.7–1.4 ms     | 0.2–3.8 ms     | no clear change | —       |

Result: the largest gain after Experiment 1. Throughput was also far more consistent
(6.1–6.4 M ops/s across all four runs vs 3.8–5.1 M for the old version): removing malloc/free
from the hot path removed a major source of run-to-run variation.
The prediction was that allocation drove the tail; p99 barely moved, so it was mostly wrong.
Remaining tail candidates: multi-level sweeps, occasional long best-price scans, cache misses
in the `unordered_map` index, and OS/WSL noise.

## Summary: morning baseline vs final optimized version (same machine, same session)

Method: commit `e159621` (morning baseline) built in a separate worktree and alternated
with the final build (reserved index + flat price array + object pool) over four pairs.
All runs produced the same 149,661 trades.

| Metric     | Baseline (avg of 4) | Final (avg of 4) | Change      | Final won |
|------------|---------------------|------------------|-------------|-----------|
| Throughput | 2.81 M ops/s        | 5.97 M ops/s     | 2.1x faster | 4 of 4    |
| p50        | 265 ns              | 113 ns           | −57%        | 4 of 4    |
| p90        | 874 ns              | 591 ns           | −32%        | 4 of 4    |
| p99        | 1440 ns             | 1081 ns          | −25%        | 4 of 4    |
| p99.9      | 7268 ns             | 4316 ns          | −41%        | 4 of 4    |
| max        | 21.6 ms             | 1.1 ms           | ~20x lower  | 4 of 4    |

The final version beat the baseline on every metric in every pair. An earlier comparison
taken while the machine was busier showed noisy tail figures; this calmer run shows the
tail improvement clearly.