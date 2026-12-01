#!/usr/bin/env bash
# Run one CLASP-revision experiment.
#   usage: configs/clasp/run_clasp.sh <config.xml> <trace_dir> <result_dir> [simulator_binary]
# The simulator reads ../Protocols_FSM relative to its working directory, so each run executes in a
# directory directly under the repository root (run_<result name>); outputs are then moved to <result_dir>.
set -euo pipefail
cfg=$(realpath "$1"); traces=$(realpath "$2"); result=$(realpath -m "$3")
root=$(cd "$(dirname "$0")/../.." && pwd)
bin=${4:-"$root/build/CMSpec_Simulator"}
name=$(basename "$result")
rundir="$root/run_$name"
mkdir -p "$rundir" "$result"
sed -e "s|@SYS_PATH@|$root|" -e "s|@LOG_PATH@|$rundir|" "$cfg" > "$rundir/cfg.xml"
( cd "$rundir" && "$bin" --CfgFile=cfg.xml --BMsPath="$traces" --LogFileGenEnable=0 > sim.log 2>&1 )
mv "$rundir"/* "$result"/
rmdir "$rundir"
grep -h "Simulation End" "$result/sim.log" || { echo "run did not finish: $result" >&2; exit 1; }
