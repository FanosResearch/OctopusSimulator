#!/bin/bash
# Shorten a benchmark trace directory for the CLASP campaign: every core's trace is cut to at most the length of the
# longest trace among the other cores (cores 1..N-1). Used for SPLASH radiosity, whose core 0 runs a long serial
# phase alone (72M accesses vs ~3M for each other core) after the parallel section.
# usage: shorten_trace.sh <src trace dir> <dst trace dir> [ncores=4]
set -e
src=$(realpath "$1"); dst=$(realpath -m "$2"); n=${3:-4}
mkdir -p "$dst"
len=0
for ((c = 1; c < n; c++)); do
	l=$(wc -l < "$src/trace_C$c.trc.shared"); (( l > len )) && len=$l
done
for ((c = 0; c < n; c++)); do
	head -n "$len" "$src/trace_C$c.trc.shared" > "$dst/trace_C$c.trc.shared"
done
echo "cut to $len accesses per core: $dst"
