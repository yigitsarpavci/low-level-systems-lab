# Low-Level Systems & Computer Architecture Lab

[![CI](https://github.com/yigitsarpavci/low-level-systems-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/yigitsarpavci/low-level-systems-lab/actions/workflows/ci.yml)
[![Security: CodeQL](https://img.shields.io/badge/security-CodeQL%20%7C%20Dependabot-success?logo=github)](https://github.com/yigitsarpavci/low-level-systems-lab/security)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Seven systems and architecture projects in one repository: a CPU scheduler in x86-64 assembly that talks to Linux through raw syscalls (no libc), bare-metal RV32I pathfinding on the Spike simulator, a C11 shell, CoreMark compiler-flag profiling on Apple Silicon (ARM64) and RISC-V, a 5-stage RISC-V pipeline hazard study in Verilator, an RTL study of the CORE-V Wally L1 caches with an L2 design proposal, and a POSIX IPC game subsystem built on FIFOs, signals and `dlopen` hot-swapping. The modules began as Boğaziçi University coursework. CI assembles and grades the scheduler and the shell against reference outputs and runs the IPC subsystem's 443 test checks; the RISC-V, Verilator and CoreMark studies need their simulators and are reproduced locally.

---

## Quick Start

```bash
make -C 07-linux-ipc-game-subsystem test        # POSIX IPC tests (needs gcc + libncurses-dev)
cd 03-unix-command-interpreter && make && make grade   # C11 shell + reference grader
```

---

## Lab Modules Overview

| Module | Architecture / Language | Execution Target | Core Concepts |
|---|---|---|---|
| **[01. Zero-Libc x86-64 CPU Scheduler](./01-x86-64-cpu-scheduler)** | x86-64 GNU Assembly | Linux Kernel (Direct Syscalls) | FCFS, SJF, SRTF, Priority First, Round Robin |
| **[02. Bare-Metal RISC-V Navigator](./02-bare-metal-riscv-simulator)** | RISC-V Assembly (RV32I) | Spike ISA Simulator (Bare-Metal) | Custom Linker Script (`.ld`), HTIF Driver, ABI Stack Framing |
| **[03. Unix Command Interpreter](./03-unix-command-interpreter)** | C11, POSIX Shell | Linux / Unix | Recursive Descent Parser, Grammar Backtracking, State Execution |
| **[04. CoreMark Performance Profiling](./04-coremark-performance-profiling)** | C11, Clang/LLVM, GCC | Apple Silicon (M2 ARM64) & RISC-V | Compiler Flags (`-O0` to `-Ofast`), ISA Extensions (M, C, GC), ILP |
| **[05. RISC-V Pipeline & Hazard Analysis](./05-riscv-pipeline-hazard-analysis)** | RISC-V Assembly (RV32I), SystemVerilog | Verilator & GTKWave | 5-Stage Pipeline, Data Forwarding, Load-Use Stalls, Branch Flushing |
| **[06. RISC-V Cache & Memory Hierarchy Analysis](./06-riscv-cache-hierarchy-analysis)** | RISC-V (RV32GC), SystemVerilog RTL | CORE-V Wally | Harvard L1 I\$/D\$, Write-Back vs. Write-Through, Unified PIPT L2 Design |
| **[07. Linux IPC Game Subsystem](./07-linux-ipc-game-subsystem)** | C11, POSIX, Bash | Linux / POSIX.1-2008 | Non-Blocking FIFOs, POSIX Signals, `dlopen`/`dlsym` Hot-Swapping, Lock-Free Ring Buffer, `fork`/`exec` |

---

## Detailed Lab Specifications

### 1. Zero-Libc x86-64 CPU Scheduler (`01-x86-64-cpu-scheduler`)
- **Philosophy:** Completely eliminates standard C runtime (`libc`) dependencies. Interacts directly with the Linux kernel through the `syscall` instruction.
- **Syscall Surface:** `sys_read` (0), `sys_write` (1), `sys_open` (2), `sys_exit` (60).
- **Scheduling Engines:**
  - First-Come First-Served (FCFS)
  - Shortest Job First (SJF) & Shortest Remaining Time First (SRTF)
  - Preemptive / Non-Preemptive Priority First (PF)
  - Quantum-driven Round Robin (RR)
- **Internals:** Manual ASCII-to-integer conversion, buffer-managed process control blocks (PCBs), register preservation across context loops, verified by an automated Python test harness.

### 2. Bare-Metal RISC-V Navigator (`02-bare-metal-riscv-simulator`)
- **Philosophy:** True bare-metal RV32I flight pathfinding execution with no operating system, BIOS, or standard libraries.
- **Memory Architecture:** Custom linker scripts (`.ld`) configuring precise address spaces:
  - `.text` ROM mapped to `0x80000000`
  - `.data` / `.bss` RAM mapped to `0x80010000`
- **Driver Layer:** Custom Host-Target Interface (HTIF) console driver communicating directly with the Spike ISA simulator (`tohost`/`fromhost`).
- **Algorithm:** Greedy graph routing under strict fuel constraints, manual ABI stack framing, and instruction-efficient arithmetic without hardware M-extension.

### 3. Unix Command Interpreter (`03-unix-command-interpreter`)
- **Philosophy:** A C11 command interpreter with a clean modular separation between tokenizer, recursive descent parser, state management, and execution.
- **Grammar & Parsing:** Custom parser handling command sequences, token lookaheads, and grammar backtracking for ambiguous syntax constructs.
- **Verification:** Strict `-std=c11 -Wall -Wextra -pedantic` compliance validated against an automated Python grading harness.

### 4. CoreMark Performance Profiling (`04-coremark-performance-profiling`)
- **Philosophy:** Rigorous empirical evaluation of EEMBC CoreMark v1.0 benchmark throughput across compiler optimization flags, instruction-level parallelism (ILP), and hardware execution architectures.
- **Architectures Profiled:** Apple Silicon (M2 ARM64, Clang/LLVM) vs. RISC-V (CORE-V Wally, GCC).
- **Optimization Analysis:** Evaluated compiler transformations from `-O0` to `-Ofast` (`-march=native`), tracking Iterations/sec, instruction count reduction, vectorization, and cache effects.
- **ISA Extension Benchmarking:** Comparative analysis of hardware vs. software multiply/divide and code density across RISC-V extensions (RV32I, RV32IM, RV32IMC, RV32GC, RV64I), automated via Python test harnesses.

### 5. RISC-V Pipeline & Hazard Analysis (`05-riscv-pipeline-hazard-analysis`)
- **Philosophy:** Cycle-by-cycle waveform analysis of a 5-stage pipelined RISC-V (`rv32i`) processor (Fetch, Decode, Execute, Memory, Writeback) using **Verilator** and **GTKWave**.
- **Control Hazards:** Traces static predict-not-taken branch evaluation in the Execute stage and two-cycle pipeline flushing of wrong-path instructions when a branch is taken.
- **Data Forwarding:** Verifies zero-stall read-after-write (RAW) hazard resolution by forwarding results from the Writeback stage directly back to the ALU inputs.
- **Load-Use Stalls:** Custom bare-metal RV32I assembly testbench (`lw` immediately followed by a dependent `add`) demonstrating a single-cycle pipeline stall and bubble insertion before forwarding the loaded word.

### 6. RISC-V Cache & Memory Hierarchy Analysis (`06-riscv-cache-hierarchy-analysis`)
- **Philosophy:** Architectural and RTL evaluation of the Harvard L1 Instruction (`I$`) and Data (`D$`) caches and multi-level memory hierarchy design on the **CORE-V Wally (`rv32gc`)** processor.
- **Set-Associative Organization:** Evaluates 4-way set-associative L1 `I$` and `D$` configurations ($16\text{ KB}$ capacity per cache, 64 sets/way, 512-bit / 64-byte cache lines, 16-beat AHB burst fills).
- **Write-Back Consistency:** Analyzes per-line dirty bit tracking, write-allocate store-miss merging, and eviction write-backs versus write-through policies.
- **Unified L2 Design (not implemented):** Details the RTL design choices for introducing a unified, Physically Indexed Physically Tagged (PIPT) L2 cache across Wally's `IFU`, `LSU`, `EBU`, and `Uncore` subsystems.

### 7. Linux IPC Game Subsystem (`07-linux-ipc-game-subsystem`)
- **Philosophy:** Decouples a 60 FPS `ncurses` space-shooter engine from its input controllers using only POSIX primitives: no threads, no shared memory, no link-time coupling.
- **Non-Blocking FIFO Dispatch:** Commands arrive over an `O_RDWR | O_NONBLOCK` named pipe (never signals EOF when a writer disconnects) and are drained into a bounded lock-free ring buffer once per frame.
- **Signals & Processes:** Reentrancy-safe `sigaction` handlers turn `SIGUSR1`/`SIGTERM` into pause/quit ops; shield and gather workers are spawned with `fork()` + `execl()` and reaped with `waitpid(-1, WNOHANG)`.
- **Runtime Hot-Swapping:** The FIFO layer lives in `libfifo_management.so`, loaded with `dlopen(RTLD_NOW)` and bound through `dlsym`, so the controller can be replaced without relinking the engine.
- **Verification:** A dependency-free C test suite (`make test`, 443 checks) covers the ring buffer, signal delivery, FIFO decoding, the dynamic loader and `dispatch()`; it runs in GitHub Actions.
- **Origin:** Built on the CMPE 322 (Operating Systems) game skeleton; the student implementation lives in `implementation/`. It started as a standalone repository and was merged into this lab.

---

## Scope & Limitations

- The x86-64 scheduler targets Linux syscalls and does not run on macOS; the RISC-V modules need Spike, Verilator or the CORE-V Wally toolchain.
- CoreMark numbers come from one Apple M2 laptop and one simulated RISC-V core; they show relative effects of compiler flags and extensions, not absolute hardware performance.
- The pipeline and cache studies analyse an existing open-source core (CORE-V Wally) rather than a processor designed here.

---

## Build & Run

```bash
# Clone the repository
git clone https://github.com/yigitsarpavci/low-level-systems-lab.git
cd low-level-systems-lab

# 1. Build and test x86-64 CPU Scheduler (Linux x86-64)
cd 01-x86-64-cpu-scheduler
make
make testgrade

# 2. Build and run RISC-V Navigator (Spike Simulator)
cd ../02-bare-metal-riscv-simulator
make
make run

# 3. Build and test Unix Command Interpreter
cd ../03-unix-command-interpreter
make
python3 test/grader.py ./spireslayer test-cases

# 4. Run CoreMark Profiling Benchmarks
cd ../04-coremark-performance-profiling
make benchmark

# 5. Assemble & Simulate RV32I Pipeline Hazards on CORE-V Wally (Verilator)
cd ../05-riscv-pipeline-hazard-analysis
make docker-build
make docker-sim

# 6. Build the Cache & Memory Hierarchy Technical Report
cd ../06-riscv-cache-hierarchy-analysis
make build-report

# 7. Build and test the Linux IPC Game Subsystem (needs gcc and libncurses-dev)
cd ../07-linux-ipc-game-subsystem
make test    # unit tests (443 checks)
make run     # play the autonomous demo
```

---

## License

This repository is licensed under the **MIT License**. See the [LICENSE](LICENSE) file for details.

---

## Author

**Yiğit Sarp Avcı**  
Computer Engineering Student @ Boğaziçi University  
[GitHub Profile](https://github.com/yigitsarpavci) · [LinkedIn](https://www.linkedin.com/in/yigitsarpavci)
