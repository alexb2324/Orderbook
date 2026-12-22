# Order book benchmarks

[Project overview](../README.md) · [Raw measurements](reference/raw/) · [Runner](run.sh) · [Figure generator](figures.py)

This experiment changes the container that holds **aggregated price levels**. Both builds use the same parser, stock directory, Abseil order-ID table and trade tape. A single thread processes the entire input, including messages that only advance the exchange clock.

## Throughput

The median run took **24.691 s** with the sorted vector and **36.641 s** with the map. The vector processed **48.4% more messages per second** on this input. The slowest vector run still finished 11.475 seconds ahead of the fastest map run.

| Book | Run 1 (s) | Run 2 (s) | Run 3 (s) | Median M msg/s | Median MB/s | Mean ns/msg¹ | Peak RSS² |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Vector | [24.691](reference/raw/vector-1.txt) | [24.937](reference/raw/vector-2.txt) | [24.454](reference/raw/vector-3.txt) | 14.92 | 455.5 | 67.0 | 11.31 GiB |
| Map | [36.641](reference/raw/map-1.txt) | [36.412](reference/raw/map-2.txt) | [36.999](reference/raw/map-3.txt) | 10.05 | 306.9 | 99.5 | 11.27 GiB |

¹ Elapsed time per message in the median run. ² Highest resident set size among the three throughput runs.

Each run consumed **368,366,634 messages** and ended with **zero live orders** and **9,592,913 recorded trades**. The trade count includes all stored records, even if later marked broken.

The [vector](../src/orderbook/VectorOrderbook.h) scans from the best price and can append a new best level. A level deeper in the book can require a linear scan and moving elements. The [map](../src/orderbook/MapOrderbook.h) gives logarithmic lookup and allocates nodes as levels appear. The experiment compares those implementations as shipped, including their allocation strategies. It does not isolate the cost of a single operation.

### Measurement boundary

[BenchmarkRunner](BenchmarkRunner.h) maps the input with `MAP_POPULATE` before starting the timer. Elapsed time includes engine construction, capacity reservations, reading length prefixes, validation, decoding, book updates and trade recording. It ends after the last frame, before result printing and object destruction. Page faults can still occur.

Each run starts a new process. The two variants alternate on the same logical CPU. All three runs count toward the median. There was no cache flush, dedicated warm-up pass or CPU isolation. Throughput is the number of input messages divided by elapsed seconds. MB uses decimal units. The reported ns/message is an amortised average including setup.

Peak resident set size comes from GNU time for the whole process. It includes resident pages of the 10.47 GiB file mapping. It is a poor proxy for the size of the order book alone. Both variants reserve space for 10 million orders and 10 million trades. The vector also reserves 1,000 levels per side when a stock is registered.

## Dispatch latency

Each variant processed the same 368,366,634 messages once with `--latency`. All values below are nanoseconds.

| Book | p50 | p90 | p99 | p99.9 | p99.99 | Maximum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Vector | 120 | 149 | 388 | 617 | 3,962 | 166,174 |
| Map | 129 | 249 | 449 | 1,074 | 4,236 | 176,783 |

Add messages (`A` and `F`) and deletes (`D`) accounted for **87.7%** of the session. For regular adds (`A`), the p99 difference was only 21 ns. For executions (`E`), it was 728 ns. The vector had a lower p99 for all six order events shown below.

The trade-off appears during stock registration. Directory messages (`R`) had a p99 of **5,546 ns for the vector versus 40 ns for the map**. The vector reserves capacity for both sides at registration, while the map allocates as new levels arrive. There were only 8,714 directory messages, so the overall percentiles hide this startup cost.

![Comparison of p99 dispatch latency by ITCH event for the vector and map books](reference/events.svg)

Instrumentation increased elapsed time to 50.948 s for the vector and 64.793 s for the map. The throughput run can overlap work across messages, while fenced reads introduce overhead and restrict that overlap. This helps explain why the instrumented median latency can exceed the amortised time per message.

The [timing path](BenchmarkUtil.h) brackets `BookEngine::onMessage` with fenced x86 timestamp-counter reads. It converts ticks to nanoseconds using five 20 ms calibration intervals against `steady_clock`. This includes message validation, dispatch and any resulting state change. It excludes frame extraction, histogram insertion, socket delivery and rendering. The timestamp reads themselves have overhead, and the thread can be preempted.

The [histogram](LatencyHistogram.h) stores counts in buckets with seven bits of subdivision. Percentiles use the lower edge of the selected bucket and are approximate. The maximum tracks the largest observed tick delta directly. A single long pause can dominate it. Use the [vector](reference/raw/vector-latency.txt) and [map](reference/raw/map-latency.txt) logs for per-type sample counts and tails. Rare event types have too few observations for stable extreme percentiles.

## CPU counters

One additional run per build used Linux `perf stat` in user mode. The vector used fewer instructions per message and recorded fewer cache and branch misses. These results are consistent with an advantage from contiguous storage and short scans near the best price. They cannot establish how much each factor contributed.

| Metric | [Vector counters](reference/raw/vector-perf.csv) | [Map counters](reference/raw/map-perf.csv) |
| --- | ---: | ---: |
| Cycles per message | 327.37 | 486.75 |
| Instructions per message | 329.93 | 369.97 |
| Instructions per cycle | 1.01 | 0.76 |
| Branch misses / branches | 4.43% | 5.32% |
| Cache misses per message | 5.83 | 9.36 |

The counters cover the entire process in user space, including setup and teardown. Divide event totals by 368,366,634 for per-message metrics. Hardware events ran about 83% of the time, so `perf` scaled the multiplexed counts. Generic cache events have CPU-specific meanings. Compare them on the same hardware. The [vector](reference/raw/vector-perf.txt) and [map](reference/raw/map-perf.txt) profiler runs are excluded from the throughput medians.

## Reference environment

| Component | Configuration |
| --- | --- |
| Source | [16a2cba](https://github.com/alexb2324/TradingSystem/commit/16a2cba724262e8c8c2fae903fe72e3c20d234a7) · Abseil `22760ff` |
| CPU | AMD Ryzen 7 7800X3D, 8 cores / 16 threads, 96 MiB L3 |
| Scheduling | Logical CPU 1, performance governor, boost enabled |
| Memory | 29.95 GiB visible to Linux |
| OS | Ubuntu 26.04.1 LTS, Linux 7.0.0-48-generic, x86-64 |
| Toolchain | GCC 15.2.0, CMake 4.2.3, Release `-O3 -DNDEBUG -std=gnu++23` |
| Input | [Nasdaq TotalView-ITCH](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/) · `01302019.NASDAQ_ITCH50` · 11,245,883,092 bytes |

These measurements describe one historical session on one machine. Message mix, book depth, CPU frequency, memory pressure and competing work can change the result. Matching aggregate counts are a useful regression check. They do not establish agreement at every intermediate price level.

## Reproduce the comparison

Follow the [build prerequisites](../README.md#build-and-test) and [download instructions](../README.md#full-day-dataset). Run the following in Bash from the repository root. Use a fresh build directory for each variant if you previously changed compilers or build flags.

```bash
for kind in vector map; do
  cmake -S . -B "build-$kind" -DCMAKE_BUILD_TYPE=Release -DORDERBOOK_TYPE="${kind^^}"
  cmake --build "build-$kind" -j4
  ctest --test-dir "build-$kind" --output-on-failure
done
```

The runner requires GNU `/usr/bin/time`. Choose an allowed CPU with `taskset -pc $$`. Use a new output directory for each experiment. The default performs six throughput and two instrumented runs. Set `PERF=1` before the command to include two additional Linux `perf stat` runs if your system allows user-space counters.

```bash
# Create a fresh parent so regenerated figures stay separate from the reference.
results=$(mktemp -d)
benchmarks/run.sh res/01302019.NASDAQ_ITCH50 1 "$results/raw"
python3 benchmarks/figures.py "$results/raw"
echo "$results"
```

The Python 3.9+ figure generator uses only the standard library. To regenerate the checked-in figures from the archived logs, run `python3 benchmarks/figures.py benchmarks/reference/raw`. The figures expect the full session's order and execution message types.

For a single run, choose one binary and use the same CPU for both commands.

```bash
./build-vector/OrderbookEngine BENCHMARK res/01302019.NASDAQ_ITCH50 1
./build-vector/OrderbookEngine BENCHMARK res/01302019.NASDAQ_ITCH50 1 --latency
```

Keep the uninstrumented throughput and instrumented latency results separate. The latency run reads the counter twice per message and updates histograms, which increases total runtime.
