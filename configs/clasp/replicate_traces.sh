#!/usr/bin/env bash
# Build an N-core trace set from a 4-core one (core sweep).
#   usage: configs/clasp/replicate_traces.sh <4-core trace dir> <out dir> <N>
# Core i replays the trace of core (i mod 4); its addresses get (i div 4) in bits 48+ (above the 47-bit
# trace addresses), so each group of 4 cores is an independent instance of the workload: data is shared
# within a group, never across groups, and private (e.g. stack) lines stay private. Groups still contend
# for the LLC and DRAM (the bank/row mapping uses the low address bits, so groups map onto the same banks).
set -euo pipefail
src=$(realpath "$1"); out=$(realpath -m "$2"); N=$3
mkdir -p "$out"
for ((i = 0; i < N; i++)); do
  s=$((i % 4)); g=$((i / 4))
  if ((g == 0)); then ln -sf "$src/trace_C$s.trc.shared" "$out/trace_C$i.trc.shared"; continue; fi
  awk -v g="$(printf '%x' $g)" -v c="$i" \
    '{a=$1; printf "%s%s %s %s %s\n", g, substr("000000000000" a, length(a)+1), c, $3, $4}' \
    "$src/trace_C$s.trc.shared" > "$out/trace_C$i.trc.shared" &
  (( (i % 16) == 15 )) && wait
done
wait
