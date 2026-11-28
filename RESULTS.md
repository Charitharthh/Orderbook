# Benchmark results

## Setup
- Machine: Intel Core 5 210H, WSL2 Ubuntu 24.04
- Compiler: g++ 13.3, Release build (-O3), C++20
- Workload: 1,000,000 operations, seed 42 — ~60% limit orders (prices mid ± 50 ticks,
  buys mostly below mid, sells mostly above, small overlap), ~35% cancels of random
  earlier IDs, ~5% market orders. Produces 149,661 trades.
- Command: `./build-release/bench`

## Baseline (Day 4): std::map price levels + std::list queues + unordered_map index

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
  OS noise. Hypothesis: `unordered_map` rehash of the order index. To test on optimization day.