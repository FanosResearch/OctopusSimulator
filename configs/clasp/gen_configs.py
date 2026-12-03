#!/usr/bin/env python3
"""Generate the simulator configurations for the CLASP (TECS) revision experiments.

Templates: tc_RROF_<N>.xml in the repository root. For every generated file:
  - LLC data-array latency t_BNK = 5 (paper, Table 3); L1 data-array latency unchanged (0);
  - memSystem selects the MCsim memory controller (folder src/MCsim/system/<memSystem>);
  - memArb selects the arbiter of the buses and LLC banks (RROF / RR / FRFCFS->FCFS);
  - NPendReq of the private caches and OutOfOrderStages = M (L1 MSHR entries);
  - busFIFOSize = max(50, N*M): the bus FIFOs can hold every outstanding request (the simulator exits on a full FIFO;
    with N=32, M=16 and 16 DRAM banks the LLC response FIFOs overflowed at 50);
  - sysPath / loggerPath are placeholders (@SYS_PATH@, @LOG_PATH@) filled in by run_clasp.sh.
"""
import os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))

SYSTEMS = {               # name: (memSystem, memArb)
    "CLASP":   ("RROF",       "RROF"),
    "RR":      ("AMC",        "RR"),      # MCsim has no "RR" system; AMC = round-robin requests, close page (Paolieri et al.)
    "FRFCFS":  ("FRFCFS",     "FRFCFS"),  # FCFS buses/LLC banks + FR-FCFS MC
    "FRcap":   ("FRFCFS_cap", "FRFCFS"),  # same as FRFCFS except the MC (reordering cap = 4)
}
T_BNK = 5

def make(n, m, system, proto):
    tpl = open(os.path.join(ROOT, f"tc_RROF_{n}.xml")).read()
    mem_system, mem_arb = SYSTEMS[system]
    s = tpl
    s = re.sub(r'memSystem\s*=\s*"[^"]*"', f'memSystem="{mem_system}"', s)
    s = re.sub(r'memArb\s*=\s*"[^"]*"', f'memArb= "{mem_arb}"', s)
    s = re.sub(r'CohProtocol="[^"]*"', f'CohProtocol="{proto}"', s)
    s = re.sub(r'sysPath\s*=\s*"[^"]*"', 'sysPath="@SYS_PATH@"', s)
    s = re.sub(r'loggerPath\s*=\s*"[^"]*"', 'loggerPath="@LOG_PATH@"', s)
    s = re.sub(r'OutOfOrderStages="[^"]*"', f'OutOfOrderStages="{m}"', s)
    s = re.sub(r'busFIFOSize="[^"]*"', f'busFIFOSize="{max(50, n * m)}"', s)
    # private caches: NPendReq = M; shared caches: data-array latency = T_BNK
    s = re.sub(r'(<privateCache\b.*?NPendReq=")\d+(")', lambda mo: f"{mo.group(1)}{m}{mo.group(2)}", s, flags=re.S)
    s = re.sub(r'(<sharedCache\b.*?dataAccessLatency=")\d+(")', lambda mo: f"{mo.group(1)}{T_BNK}{mo.group(2)}", s, flags=re.S)
    assert s.count('dataAccessLatency="%d"' % T_BNK) == s.count("<sharedCache "), "t_BNK not set on every LLC bank"
    assert s.count(f'NPendReq="{m}"') >= s.count("<privateCache "), "NPendReq not set on every L1"
    return s

def main():
    out = []
    def emit(n, m, system, proto):
        name = f"{system}_{proto}_N{n}_M{m}.xml"
        open(os.path.join(HERE, name), "w").write(make(n, m, system, proto))
        out.append(name)
    for system in SYSTEMS:
        for proto in ("MSI", "MESI"):
            emit(4, 16, system, proto)                 # main per-request figures (+ MESI figure)
        for n in (1, 4, 8, 16, 32):
            emit(n, 16, system, "MSI")                  # core-count sweep
        for m in (1, 4, 8, 16, 32):
            emit(4, m, system, "MSI")                   # MSHR sweep
    print(f"{len(set(out))} configurations written to {HERE}")

if __name__ == "__main__":
    main()
