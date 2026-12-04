# RISC-V 5-Stage Pipeline & Hazard Analysis (RV32I)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Architecture: RISC-V](https://img.shields.io/badge/Architecture-RISC--V%20RV32I-orange.svg)](#pipeline-architecture--memory-layout)
[![Simulator: Verilator & GTKWave](https://img.shields.io/badge/Simulator-Verilator%20%7C%20GTKWave-green.svg)](#waveform-analysis)

Cycle-by-cycle waveform analysis of a 5-stage pipelined **RISC-V (`rv32i`)** processor (**CORE-V Wally**) using **Verilator** and **GTKWave**. Developed as part of the **CMPE 344 (Computer Organization)** curriculum at **Boğaziçi University**.

---

## Table of Contents
- [Overview](#overview)
- [Key Objectives](#key-objectives)
- [Pipeline Architecture & Memory Layout](#pipeline-architecture--memory-layout)
- [Waveform Analysis](#waveform-analysis)
  - [Part I: Pipeline Stage Offset (`PCF` vs. `PCD`/`InstrD`)](#part-i-pipeline-stage-offset-pcf-vs-pcdinstrd)
  - [Part II: Control Hazard & Jump Flush (`j 80000020 <LOOP>`)](#part-ii-control-hazard--jump-flush-j-80000020-loop)
  - [Part III: Data Hazard & Forwarding (`W -> E` Bypass)](#part-iii-data-hazard--forwarding-w---e-bypass)
  - [Part IV: Load-Use Hazard & Pipeline Stall](#part-iv-load-use-hazard--pipeline-stall)
- [Forwarding & Hazard Logic Summary](#forwarding--hazard-logic-summary)
- [Project Structure](#project-structure)
- [Prerequisites & Usage](#prerequisites--usage)
- [Full Technical Report](#full-technical-report)
- [License](#license)
- [Related Projects](#related-projects)

---

## Overview

Pipelined RISC-V processors overlap instruction execution across five stages: **Fetch (`F`)**, **Decode (`D`)**, **Execute (`E`)**, **Memory (`M`)**, and **Writeback (`W`)**. While pipelining increases instruction throughput, it introduces **control hazards** on taken branches and **read-after-write (RAW) data hazards** between dependent instructions.

This module inspects the cycle-by-cycle behavior of the **CORE-V Wally** (`rv32i`) processor simulated with **Verilator** (`testbench.vcd`). Using bare-metal RISC-V assembly testbenches and **GTKWave** signal traces, it examines normal pipeline progression, static branch-not-taken flushing, `W -> E` data forwarding, and single-cycle load-use stalls.

---

## Key Objectives

1. **Pipeline Stage Tracking**: Trace instruction progression across `PCF`, `PCD`, `InstrD`, and `PCE` across consecutive clock cycles to observe inter-stage register latency.
2. **Control Hazard Resolution**: Analyze static predict-not-taken speculative fetching when an unconditional jump (`j 80000020 <LOOP>`) resolves in Execute and triggers a two-stage flush (`FlushD = 1`, `FlushE = 1`).
3. **Data Forwarding (`W -> E`)**: Verify zero-stall RAW hazard resolution (`ForwardAE = 2'b01`, `ForwardBE = 2'b01`) when a load and a dependent ALU instruction are separated by one instruction (`nop`).
4. **Load-Use Hazard & Pipeline Stall**: Write a bare-metal RV32I assembly testbench triggering a load-use hazard (`lw x7, 4(x5)` immediately followed by `add x9, x7, x7`), demonstrating front-end stalling (`StallF = 1`, `StallD = 1`) and `E`-stage bubble insertion (`FlushE = 1`).

---

## Pipeline Architecture & Memory Layout

The bare-metal testbenches are linked via `linker.ld` against the processor's physical memory map (`10 ps` clock period: rising edge at multiples of `10 ps`, falling edge `+5 ps` later):

| Region | Base Address | Section Types | Purpose |
| :--- | :--- | :--- | :--- |
| **ROM / Text** | `0x80000000` | `.text`, `.rodata` | Reset entry (`_start`), instruction stream, read-only data |
| **RAM / Data** | `0x80010000` | `.data`, `.bss`, `.stack` | Word-aligned test array `arr: .word 1111, 2222, 3333, 4444, 5555, 6666` (`0x00000457`, `0x000008AE`, ...), Host-Target Interface (`tohost`/`fromhost`), stack |

---

## Waveform Analysis

### Part I: Pipeline Stage Offset (`PCF` vs. `PCD`/`InstrD`)

In the disassembly of the lab-provided Fibonacci test program (`fibonacci.objdump`, not included in this repo), comparing Fetch (`PCF`) and Decode (`PCD`/`InstrD`) at `310–320 ps` (marker `314 ps`) shows instructions staggered by one cycle across inter-stage registers:

| Cycle Window | Fetch (`PCF`) | Decode (`PCD` / `InstrD`) | Execute (`PCE`) |
| :--- | :--- | :--- | :--- |
| **`300–310 ps`** | `0x80000020` (`beqz t1, DONE`, `0x02030063`) | `0x8000001c` / `0x01c2a023` (store) | `0x80000018` |
| **`310–320 ps` (`314 ps`)** | `0x80000024` (`add t4, t3, t2`, `0x007e0eb3`) | `0x80000020` / `0x02030063` (`beqz t1, DONE`) | `0x8000001c` |
| **`320–330 ps`** | `0x80000028` | `0x80000024` / `0x007e0eb3` (`add t4, t3, t2`) | `0x80000020` |

<p align="center">
  <img src="assets/part1_wave.png" alt="Part I: Pipeline stage offset (PCF vs. PCD/InstrD) at 314 ps" width="100%">
</p>

---

### Part II: Control Hazard & Jump Flush (`j 80000020 <LOOP>`)

CORE-V Wally fetches sequentially (`PCNextF = PCF + 4`) until a jump or branch resolves in Execute. When the unconditional jump `j 80000020 <LOOP>` (`0xfe5ff06f` at `PC = 0x8000003c`) reaches Execute, two wrong-path sequential instructions (`0x80000040` and `0x80000044`) have already entered `D` and `F`:

- **Execute (`390–400 ps`, marker at `394 ps`):** `PCE = 0x8000003c` resolves the jump target `0x80000020` while `PCD = 0x80000040` holds `InstrD = 0x0000006f` (`DONE`) and `PCF = 0x80000044`. The Hazard Unit asserts `FlushD = 1` and `FlushE = 1`.
- **Two-Stage Flush (`400–410 ps`):** On the `400 ps` rising edge, IF/ID is cleared (`PCD = 0x00000000`, `InstrD = 0x00000013` `nop`), the wrong-path `0x0000006f` advancing into Execute (`PCE = 0x80000040`) is simultaneously flushed into a `nop`, and `PCF` redirects to `0x80000020` (`LOOP`, `beqz t1, DONE`, `0x02030063`).

<p align="center">
  <img src="assets/part2_wave.png" alt="Part II: Control hazard resolution and pipeline flush for j LOOP at 394 ps" width="100%">
</p>

---

### Part III: Data Hazard & Forwarding (`W -> E` Bypass)

In the initial sequence (`lw x6, 0(x5)` -> `nop` -> `add x8, x6, x6`), the intervening `nop` separates the load (`0x80000014`) and dependent addition (`0x8000001C`) by one stage:

- At **`310–320 ps` (marker at `314 ps`)**, `lw x6, 0(x5)` reaches **Writeback (`PCW = 0x80000014`)** with `RegWriteW = 1`, `RdW = 0x06`, and `ResultW = 0x00000457` (`1111`), while `add x8, x6, x6` enters **Execute (`PCE = 0x8000001C`)** with `Rs1E = 0x06` and `Rs2E = 0x06`.
- Because `Rs1E == RdW` and `Rs2E == RdW`, the forwarding unit sets **`ForwardAE = 2'b01`** and **`ForwardBE = 2'b01`**, routing `ResultW = 0x00000457` directly into both ALU inputs (`IEUResultE = 0x000008AE = 2222`) with **zero stall cycles** (`StallF = 0`, `StallD = 0`, `FlushE = 0`).

<p align="center">
  <img src="assets/part3_wave.png" alt="Part III: Non-stalling RAW hazard resolved via W-to-E forwarding at 314 ps" width="100%">
</p>

---

### Part IV: Load-Use Hazard & Pipeline Stall

In `src/hazard_analysis.s`, placing `lw x7, 4(x5)` (`0x0042A383` at `0x80000020`) immediately before `add x9, x7, x7` (`0x007384B3` at `0x80000024`) creates a **load-use hazard**:

| Cycle Window | `lw x7, 4(x5)` (`0x80000020`) | `add x9, x7, x7` (`0x80000024`) | Hazard & Forwarding Control Signals |
| :--- | :--- | :--- | :--- |
| **`320–330 ps` (`324 ps`)** | **Execute (`E`)**: `ResultSrcE[0] = 1`, `RdE = 0x07` | **Decode (`D`)**: `Rs1D = 0x07`, `Rs2D = 0x07` | **`StallF = 1`, `StallD = 1`, `FlushE = 1`** (Front-end stalled, bubble inserted into `E`) |
| **`330–340 ps`** | **Memory (`M`)**: `ReadDataM` fetched from data memory | **Decode (`D`)** *(held for 2nd cycle)* | `RdE = Rs1E = Rs2E = 0x00` (bubble in `E`, `PCE = 0x80000024`), `StallF = 0`, `StallD = 0`, `FlushE = 0` |
| **`340–350 ps`** | **Writeback (`W`)**: `ResultW = 0x000008AE` (`2222`) | **Execute (`E`)**: `Rs1E = 0x07`, `Rs2E = 0x07` | **`ForwardAE = 2'b01`, `ForwardBE = 2'b01`** (`ResultW` forwarded -> `IEUResultE = 0x0000115C = 4444`) |

<p align="center">
  <img src="assets/part4_wave.png" alt="Part IV: Load-use hazard stall and FlushE bubble injection at 324 ps" width="100%">
</p>

---

## Forwarding & Hazard Logic Summary

| Mechanism | Trigger Condition in CORE-V Wally | Hardware Action | Penalty |
| :--- | :--- | :--- | :--- |
| **`M -> E` Bypass** | `(Rs1E/Rs2E == RdM) && (Rs1E/Rs2E != 0) && RegWriteM` | `ForwardAE / ForwardBE = 2'b10` (routes `IEUResultM`) | `0` cycles |
| **`W -> E` Bypass** | `(Rs1E/Rs2E == RdW) && (Rs1E/Rs2E != 0) && RegWriteW` *(no `M` match)* | `ForwardAE / ForwardBE = 2'b01` (routes `ResultW`) | `0` cycles |
| **Load-Use Interlock** | `ResultSrcE[0] == 1 && ((Rs1D == RdE) \|\| (Rs2D == RdE)) && (RdE != 0)` | `StallF = 1`, `StallD = 1`, `FlushE = 1`, followed by `W -> E` bypass | `1` cycle |
| **Taken Branch Flush** | `PCSrcE == 1` (`(BranchE && Flags) \|\| JumpE`) | `FlushD = 1`, `FlushE = 1`, redirects `PCF` to `PCTargetE` | `2` cycles |

---

## Project Structure

```text
05-riscv-pipeline-hazard-analysis/
├── Makefile                       # Build, disassembly, Verilator simulation & LaTeX automation
├── LICENSE                        # MIT License
├── README.md                      # Microarchitectural documentation and waveform analysis
├── linker.ld                      # Bare-metal RV32I linker script (0x80000000 .text, 0x80010000 .data)
├── config/
│   └── signals.gtkw               # GTKWave signal hierarchy configuration
├── src/
│   └── hazard_analysis.s          # Bare-metal RV32I RAW & load-use hazard verification testbench
├── assets/
│   ├── part1_wave.png             # Part I: Pipeline stage offset (PCF vs. PCD/InstrD at 314 ps)
│   ├── part2_wave.png             # Part II: Jump flush (j LOOP) & FlushD/FlushE (394 ps)
│   ├── part3_wave.png             # Part III: W-to-E RAW data forwarding (314 ps)
│   └── part4_wave.png             # Part IV: Load-use StallF/StallD & FlushE interlock (324 ps)
└── report/
    ├── report.pdf                 # Compiled 4-page technical verification report
    └── report.tex                 # Full LaTeX source
```

---

## Prerequisites & Usage

### 1. Prerequisites

- **Docker** with the `ghcr.io/bouncmpe/labs344:latest` image (includes `riscv64-unknown-elf-gcc`, CORE-V Wally RTL, Verilator, and GTKWave), *or* a local installation of the RISC-V GNU Toolchain and OpenHW Group CORE-V Wally.
- **LaTeX (`pdflatex`)** (*Optional*, for compiling `report/report.tex`).

### 2. Assemble, Link & Simulate via Docker

```bash
# Assemble RV32I ELF and generate disassembly
make docker-build

# Run Verilator RTL simulation on CORE-V Wally (generates testbench.vcd)
make docker-sim
```

### 3. Run Directly Inside the Lab Container

```bash
make all
make simulate
gtkwave /opt/openhwgroup/cvw/sim/verilator/testbench.vcd config/signals.gtkw
```

### 4. Compile the LaTeX Technical Report

```bash
make build-report
```

---

## Full Technical Report

The complete 4-page technical report detailing cycle-by-cycle signal transitions, memory disassemblies, forwarding multiplexers, and hazard interlocks is available at [report/report.pdf](report/report.pdf).

---

## License

This project is licensed under the **MIT License**. See the [LICENSE](LICENSE) file for details.

---

## Related Projects

- **[01. Zero-Libc x86-64 CPU Scheduler](../01-x86-64-cpu-scheduler)**: Zero-libc CPU scheduling simulator in x86-64 GNU Assembly using direct Linux kernel syscalls.
- **[02. Bare-Metal RISC-V Navigator](../02-bare-metal-riscv-simulator)**: Bare-metal RISC-V assembly simulation for fuel-constrained westward navigation on Spike.
- **[03. Unix Command Interpreter](../03-unix-command-interpreter)**: Modular C11 command interpreter featuring a backtracking parser and state engine.
- **[04. CoreMark Performance Profiling](../04-coremark-performance-profiling)**: Empirical EEMBC CoreMark v1.0 compiler optimization profiling on Apple M2 with RISC-V ISA extension analysis.
- **[06. RISC-V Cache & Memory Hierarchy Analysis](../06-riscv-cache-hierarchy-analysis)**: Harvard L1 `I$`/`D$` cache parameterization, write-back consistency, and unified L2 design on CORE-V Wally.
- **[07. Linux IPC Game Subsystem](../07-linux-ipc-game-subsystem)**: POSIX IPC input subsystem using non-blocking FIFOs, signals, `dlopen`/`dlsym`, and `fork`/`exec` workers.
- **[08. Pthread Bank Transaction Engine](../08-pthread-bank-transaction-engine)**: Multithreaded pthread transfer engine with lock-ordered per-account mutexes, checkpoint barriers and serial replay verification.

---

*Developed by Yiğit Sarp Avcı*
