#!/usr/bin/env bash
# Run one CLASP-revision experiment.
#   usage: configs/clasp/run_clasp.sh <config.xml> <trace_dir> <result_dir> [simulator_binary]
# The simulator reads ../Protocols_FSM relative to its working directory, so each run executes in a
# directory directly under the repository root (zzrun_<result name>); outputs are then moved to <result_dir>.
set -euo pipefail
cfg=$(realpath "$1"); traces=$(realpath "$2"); result=$(realpath -m "$3")
root=$(cd "$(dirname "$0")/../.." && pwd)
bin=${4:-"$root/build/CMSpec_Simulator"}
name=$(basename "$result")
rundir="$root/zzrun_$name"
mkdir -p "$rundir" "$result"
sed -e "s|@SYS_PATH@|$root|" -e "s|@LOG_PATH@|$rundir|" "$cfg" > "$rundir/cfg.xml"
rc=0
( cd "$rundir" && "$bin" --CfgFile=cfg.xml --BMsPath="$traces" --LogFileGenEnable=0 > sim.log 2>&1 ) || rc=$?
mv "$rundir"/* "$result"/          # keep the outputs even if the run failed
rmdir "$rundir"
# The simulator exits 0 on some internal errors (e.g. "FIFO is Full"): require one "Simulation End" per core.
ncores=$(grep -o 'nCores="[0-9]*"' "$result/cfg.xml" | head -1 | grep -o '[0-9]*')
ends=$(grep -c "Simulation End" "$result/sim.log" || true)
(( rc == 0 && ends < ${ncores:-1} )) && rc=1
echo "$rc" > "$result/exit_code"
(( rc == 0 )) || { echo "run did not finish (exit $rc, $ends/${ncores} cores ended): $result" >&2; exit 1; }
grep -h "Simulation End" "$result/sim.log"
