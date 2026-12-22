#!/usr/bin/env bash
# From the repository root, after building both Release variants.
set -euo pipefail
export LC_ALL=C
file=${1:?usage: benchmarks/run.sh FILE CORE OUTPUT_DIR}
cpu=${2:?missing logical CPU}
out=${3:?missing output directory}
mkdir "$out"
run() {
    local kind=$1 label=$2
    shift 2
    local bin="build-$kind/OrderbookEngine"
    echo "$kind $label"
    if [[ $label == perf ]]; then
        perf stat --no-big-num -x, -o "$out/$kind-perf.csv" \
            -e cycles:u,instructions:u,branches:u,branch-misses:u,cache-references:u,cache-misses:u \
            "$bin" BENCHMARK "$file" "$cpu" | tee "$out/$kind-perf.txt"
    else
        /usr/bin/time -f 'Peak RSS (KiB): %M' -o "$out/$kind-$label.rss" \
            "$bin" BENCHMARK "$file" "$cpu" "$@" > "$out/$kind-$label.txt"
        cat "$out/$kind-$label.rss" >> "$out/$kind-$label.txt"
        rm "$out/$kind-$label.rss"
        tail -4 "$out/$kind-$label.txt"
    fi
}
for i in 1 2 3; do
    run vector "$i"
    run map "$i"
done
for kind in vector map; do run "$kind" latency --latency; done
if [[ ${PERF:-0} == 1 ]]; then
    for kind in vector map; do run "$kind" perf; done
fi
