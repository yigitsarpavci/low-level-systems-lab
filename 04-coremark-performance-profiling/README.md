# CoreMark Performance Profiling & Compiler Optimization Analysis

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Benchmark: EEMBC CoreMark](https://img.shields.io/badge/Benchmark-EEMBC%20CoreMark%20v1.0-red.svg)](https://www.eembc.org/coremark/)
[![Platform: Apple M2](https://img.shields.io/badge/Platform-Apple%20M2%20(ARM64)-orange.svg)](#system-architecture--hardware-topology)

An empirical benchmarking study and automated evaluation harness measuring **EEMBC CoreMark v1.0** throughput across 8 compiler optimization configurations (`-O0` to `-Ofast` and `-march=native`) on Apple Silicon, paired with a theoretical RISC-V ISA extension analysis for **CORE-V Wally**. Built as part of the **CMPE 344 (Computer Organization)** curriculum at **Boğaziçi University**.

---

## Table of Contents
- [Overview](#overview)
- [Objectives](#objectives)
- [System Architecture & Hardware Topology](#system-architecture--hardware-topology)
- [Benchmark Configurations & Methodology](#benchmark-configurations--methodology)
- [Empirical Performance Results](#empirical-performance-results)
  - [Throughput Comparison Table](#throughput-comparison-table)
  - [Graphical Performance Scaling](#graphical-performance-scaling)
- [Optimization Breakdown & Microarchitectural Insights](#optimization-breakdown--microarchitectural-insights)
- [CoreMark Workload Algorithms](#coremark-workload-algorithms)
- [Target RISC-V ISA Extensions Analysis](#target-risc-v-isa-extensions-analysis)
- [Known Limitations](#known-limitations)
- [Project Structure](#project-structure)
- [Prerequisites & Usage](#prerequisites--usage)
- [Full Technical Report](#full-technical-report)
- [License](#license)
- [Related Projects](#related-projects)

---

## Overview

Selecting a processor core and compiler configuration in embedded and general-purpose systems requires balancing computational throughput, dynamic power, and silicon area. Unlike legacy synthetic benchmarks (such as Dhrystone) that suffer from compiler over-optimization and standard library dependencies (`printf`, `malloc`), **CoreMark** isolates integer CPU pipeline performance through bounded, deterministic algorithms.

This module provides an automated Python benchmark runner across 8 compiler flag configurations on an Apple M2 host, recorded run-by-run JSON results, and an architectural analysis establishing hypotheses for subsequent evaluation on the **CORE-V Wally RISC-V processor**.

---

## Objectives

1. **Compiler Optimization Evaluation:** Measure CoreMark throughput (`Iterations/Sec`) across 8 compiler flag configurations (`Default`, `-O0`, `-O1`, `-O2`, `-O3`, `-Ofast`, `-march=native`, `-O3 -march=native`).
2. **Microarchitectural Normalization:** Compute **CoreMark/MHz** normalized to the Apple M2 Avalanche performance core peak clock (3492 MHz).
3. **Algorithmic Dissection:** Document CoreMark's four integer kernels (linked list processing, matrix arithmetic, Moore state machine, and CRC verification).
4. **RISC-V Architectural Extension Mapping:** Analyze instruction formats, hardware trade-offs, and expected performance impacts for **RV32I**, **RV32IM**, **RV32IMC**, **RV32GC**, and **RV64I** on CORE-V Wally.

---

## System Architecture & Hardware Topology

All host benchmark runs were executed directly on physical hardware without virtualization:

| Component | Hardware Specification |
| :--- | :--- |
| **System Model** | Apple MacBook Air (Model: `Mac14,2`, Apple Silicon) |
| **Processor** | Apple M2 (ARMv8.5-A 64-bit, 8-wide decode out-of-order execution) |
| **Core Topology** | 8 Cores (4× Performance *Avalanche* @ 3.49 GHz, 4× Efficiency *Blizzard* @ 2.42 GHz) |
| **L1 Cache** | 128 KiB L1-Instruction, 64 KiB L1-Data per P-core |
| **L2 Cache** | 16 MiB shared L2 (P-cluster), 4 MiB shared L2 (E-cluster) |
| **System Memory** | 16 GB unified LPDDR5 SDRAM (~100 GB/s bandwidth) |
| **Compiler / OS** | Apple Clang/LLVM 21.0.0 (`arm64`), macOS Darwin 25.6.0 |

---

## Benchmark Configurations & Methodology

The automated test harness ([`scripts/run_benchmarks.py`](scripts/run_benchmarks.py)) evaluates 8 configurations:
- Each configuration runs `make clean`, builds with `XCFLAGS` (omitted for `Default`, which uses CoreMark's base `-O2` in `PORT_CFLAGS`), and executes **5 independent runs** exceeding the EEMBC 10-second minimum duration.
- CoreMark auto-calibrated **110,000 iterations** for `-O0` and **400,000–600,000 iterations** for the optimized configurations, with CRC self-checking (`seedcrc: 0xe9f5` reported in `report/report.tex`).
- Mean throughput, standard deviation, min, max, per-run times, and iteration counts are written to `results/benchmark_results.json`.

---

## Empirical Performance Results

### Throughput Comparison Table

*Benchmark execution conducted on Apple M2 (Avalanche P-Core nominal peak: 3492 MHz):*

| Compiler Configuration | Flag / Parameter | Mean Throughput (iter/s) | Std. Dev. ($\sigma$) | Speedup vs -O0 | CoreMark/MHz |
| :--- | :--- | :---: | :---: | :---: | :---: |
| **`-O0`** | `XCFLAGS="-O0"` (Unoptimized Baseline) | **8,474.61** | 17.97 | $1.00\times$ | 2.43 |
| **`-O1`** | `XCFLAGS="-O1"` (Basic Optimization) | **34,183.66** | 379.98 | $4.03\times$ | 9.79 |
| **Default** | *Base* (`-O2` in `PORT_CFLAGS`) | **33,640.41** | 1,295.91 | $3.97\times$ | 9.63 |
| **`-O2`** | `XCFLAGS="-O2"` (Explicit) | **34,037.43** | 469.46 | $4.02\times$ | 9.75 |
| **`-march=native`** | `XCFLAGS="-march=native"` (Effective `-O2 -march=native`) | **34,655.81** | 157.83 | $4.09\times$ | 9.92 |
| **`-Ofast`** | `XCFLAGS="-Ofast"` | **34,957.08** | 310.58 | $4.12\times$ | 10.01 |
| **`-O3 -march=native`** | `XCFLAGS="-O3 -march=native"` | **35,169.57** | 595.23 | $4.15\times$ | 10.07 |
| **`-O3`** | `XCFLAGS="-O3"` (Peak Throughput) | **35,376.00** | 517.44 | **$4.17\times$** | **10.13** |

### Graphical Performance Scaling

<p align="center">
  <img src="assets/performance_scaling.png" alt="CoreMark Performance Scaling across Compiler Optimizations" width="100%">
</p>

| Configuration | Compiler Flags | Iterations / Sec | Normalized Output | Speedup vs -O0 |
| :--- | :--- | :---: | :--- | :---: |
| **`-O0`** | `XCFLAGS="-O0"` *(Baseline)* | 8,474.61 | `████▌` (24.0%) | 1.00× |
| **Default** | *Base* (`-O2` in `PORT_CFLAGS`) | 33,640.41 | `██████████████████` (95.1%) | 3.97× |
| **`-O2`** | `XCFLAGS="-O2"` | 34,037.43 | `██████████████████▎` (96.2%) | 4.02× |
| **`-O1`** | `XCFLAGS="-O1"` | 34,183.66 | `██████████████████▍` (96.6%) | 4.03× |
| **`-march=native`** | `XCFLAGS="-march=native"` | 34,655.81 | `██████████████████▋` (98.0%) | 4.09× |
| **`-Ofast`** | `XCFLAGS="-Ofast"` | 34,957.08 | `██████████████████▊` (98.8%) | 4.12× |
| **`-O3 -march=native`** | `XCFLAGS="-O3 -march=native"` | 35,169.57 | `██████████████████▉` (99.4%) | 4.15× |
| **`-O3`** | `XCFLAGS="-O3"` *(Peak Throughput)* | **35,376.00** | `████████████████████` (100.0%) | **4.17×** |

---

## Optimization Breakdown & Microarchitectural Insights

1. **Memory-Bound Penalty of `-O0`:** Disables register allocation; intermediate variables spill continuously to stack frames via `LDR`/`STR`, stalling on store-to-load forwarding queues and memory latency (2.43 CoreMark/MHz, $\sigma = 17.97$).
2. **$4.03\times$ Jump at `-O1`:** SSA construction, dead-code elimination, common subexpression elimination, and graph-coloring register allocation keep matrix accumulators and list pointers in ARM64 general-purpose registers (`X0`–`X30`), eliminating most stack traffic.
3. **`-O1` vs. `-O2` Plateau:** Because CoreMark's kernels are compact (and pointer chasing in linked lists cannot be vectorized), `-O2` (34,037.43 iter/s) performs comparably to `-O1` (34,183.66 iter/s). Default and explicit `-O2` compile to identical `-O2` flags; the gap in means (33,640.41 vs. 34,037.43) comes from one slower run (31,343.05 iter/s) due to OS/DVFS noise.
4. **Peak Throughput at `-O3`:** Loop unrolling and software pipelining in `core_matrix.c` amortize branch overhead and feed the M2's 8-wide out-of-order backend, reaching **10.13 CoreMark/MHz**. Because CoreMark is integer-only, `-Ofast` (`-ffast-math`) provides no gain over `-O3`.
5. **Host Tuning via `-march=native`:** Combined with base `-O2`, `-march=native` achieved 34,655.81 iter/s with the tightest standard deviation among optimized configurations ($\sigma = 157.83$).

---

## CoreMark Workload Algorithms

The benchmark consists of four self-contained integer workloads:

```
CoreMark Execution Suite
├── Linked List Traversal & Sorting (core_list_join.c)
│   └── Stresses pointer-chasing, data cache latency, and non-contiguous memory access.
├── Matrix Arithmetic & Decomposition (core_matrix.c)
│   └── Evaluates integer multiply-accumulate (MAC), loop overhead, and register reuse.
├── Deterministic Moore Finite State Machine (core_state.c)
│   └── Measures data-dependent branch prediction and state transition efficiency.
└── 16-bit Cyclic Redundancy Check (core_util.c)
    └── Validates run correctness (CRC verification) and prevents dead-code elimination.
```

<details>
<summary><b>Click to expand Upstream EEMBC CoreMark KCachegrind Reference Maps</b></summary>
<br>
<p align="center">
  <img src="coremark/docs/coremark_profile_o0_joined.png" alt="KCachegrind Call Tree Map and Instruction Fetch Analysis" width="90%">
  <br><br>
  <img src="coremark/docs/balance_O0_joined.png" alt="CoreMark Workload Balance Map" width="90%">
</p>
</details>

---

## Target RISC-V ISA Extensions Analysis

*Architectural analysis and projections for CORE-V Wally (theoretical comparison, not measured on hardware/simulator):*

| Extension | Key Instructions | Hardware / Silicon Trade-Off | Primary Architectural Impact |
| :--- | :--- | :--- | :--- |
| **RV32I** | 40 base integer instructions (47 with `Zicsr`/`Zifencei`) | Minimal gate count (~15k gates); no hardware multiplier | Software-emulated multiplication/division via multi-cycle shifts/adds (`__mulsi3`). |
| **RV32IM** | `MUL`, `MULH`, `DIV`, `REM` | Adds dedicated hardware multiplier and divider | Substantially reduces instruction count in matrix arithmetic (`core_matrix.c`). |
| **RV32IMC** | 16-bit Compressed Instructions | Adds 16-to-32-bit instruction expander in fetch stage | **25%–35% code size reduction**, improving instruction cache hit rates. |
| **RV32GC** | `IMAFD` + `Zicsr` + `Zifencei` + `C` | Larger silicon area (~100k+ gates), FPU pipeline | Supports Linux and double-precision FP; `A` enables multi-threaded CoreMark. |
| **RV64I** | 64-bit XLEN, 64-bit registers | Double datapath width, higher switching power | Direct access to >4 GB physical address spaces; 8-byte pointers increase L1D footprint in `core_list_join.c`. |

---

## Known Limitations

- Empirical CoreMark measurements come from a single Apple M2 laptop running macOS with DVFS and background OS scheduling; 5 runs per configuration capture relative compiler-flag trends rather than controlled lab hardware telemetry.
- The RISC-V ISA extension section is an analytical projection for CORE-V Wally rather than measured RISC-V runs.
- `scripts/run_benchmarks.py` runs sequentially and overwrites `results/benchmark_results.json` in place as each configuration completes.

---

## Project Structure

```
04-coremark-performance-profiling/
├── Makefile                       # Top-level orchestration (benchmark, build-report, clean)
├── LICENSE                        # MIT License
├── README.md                      # Documentation and benchmark summary
├── assets/
│   └── performance_scaling.png    # Throughput scaling chart
├── results/
│   └── benchmark_results.json     # Recorded empirical data across 8 configurations
├── scripts/
│   └── run_benchmarks.py          # Automated Python benchmark runner
├── report/
│   ├── report.pdf                 # Compiled 7-page technical report
│   └── report.tex                 # Full LaTeX source with TikZ/PGFPlots diagrams
└── coremark/                      # Vendored EEMBC CoreMark v1.0 benchmark suite
```

---

## Prerequisites & Usage

### 1. Prerequisites

- **Python 3.8+**
- **Clang / GCC** (with C99 support)
- **Make**
- **LaTeX** (*Optional*, for compiling `report/report.tex` via `pdflatex`)

### 2. Run the Benchmark Suite

Run all 8 configurations (5 runs each) automatically:

```bash
make benchmark
```

Or execute directly via Python:

```bash
python3 scripts/run_benchmarks.py
```

Results are printed to standard output and exported to `results/benchmark_results.json`.

### 3. Compile the LaTeX Report

```bash
make build-report
```

---

## Full Technical Report

The 7-page technical report with TikZ/PGFPlots charts, workload breakdowns, and RISC-V ISA extension projections is available at [report/report.pdf](report/report.pdf).

---

## License

This project is licensed under the **MIT License**. CoreMark source code in `coremark/` is subject to EEMBC licensing terms. See the [LICENSE](LICENSE) file for details.

---

## Related Projects

- **[01. Zero-Libc x86-64 CPU Scheduler](../01-x86-64-cpu-scheduler)**: Zero-libc CPU scheduling simulator in x86-64 GNU Assembly using direct Linux kernel syscalls.
- **[02. Bare-Metal RISC-V Navigator](../02-bare-metal-riscv-simulator)**: Bare-metal RISC-V assembly simulation for fuel-constrained westward navigation on Spike.
- **[03. Unix Command Interpreter](../03-unix-command-interpreter)**: Modular C11 command interpreter featuring a backtracking parser and state engine.
- **[05. RISC-V Pipeline & Hazard Analysis](../05-riscv-pipeline-hazard-analysis)**: Cycle-by-cycle CORE-V Wally (`rv32i`) 5-stage pipeline and hazard analysis using Verilator and GTKWave.
- **[06. RISC-V Cache & Memory Hierarchy Analysis](../06-riscv-cache-hierarchy-analysis)**: Harvard L1 `I$`/`D$` cache parameterization, write-back consistency, and unified L2 design on CORE-V Wally.
- **[07. Linux IPC Game Subsystem](../07-linux-ipc-game-subsystem)**: POSIX IPC input subsystem using non-blocking FIFOs, signals, `dlopen`/`dlsym`, and `fork`/`exec` workers.
- **[08. Pthread Bank Transaction Engine](../08-pthread-bank-transaction-engine)**: Multithreaded pthread transfer engine with lock-ordered per-account mutexes, checkpoint barriers and serial replay verification.

---

*Developed by Yiğit Sarp Avcı*
