# Low-Level Systems & Computer Architecture Lab

[![CI](https://github.com/yigitsarpavci/low-level-systems-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/yigitsarpavci/low-level-systems-lab/actions/workflows/ci.yml)
[![Security: CodeQL](https://img.shields.io/badge/security-CodeQL%20%7C%20Dependabot-success?logo=github)](https://github.com/yigitsarpavci/low-level-systems-lab/security)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

Eight systems and architecture projects in one repository: a CPU scheduler in x86-64 assembly that talks to Linux through raw syscalls (no libc), bare-metal RISC-V pathfinding on the Spike simulator, a C11 shell, CoreMark compiler-flag profiling on Apple Silicon (ARM64) with a RISC-V ISA extension analysis, a 5-stage RISC-V pipeline hazard study in Verilator, an RTL study of the CORE-V Wally L1 caches with an L2 design proposal, a POSIX IPC game subsystem built on FIFOs, signals, and `dlopen` hot-swapping, and a multithreaded `pthread` bank transaction engine with checkpoint barriers and deterministic serial replay verification. The modules began as Boğaziçi University coursework. CI assembles and grades the scheduler and the shell against reference outputs and runs the IPC subsystem's 443 checks and the bank engine's 278 checks (721 C test checks total); the RISC-V, Verilator, and CoreMark studies need their simulators or host toolchain and are reproduced locally.

---

## Quick Start

```bash
make -C 08-pthread-bank-transaction-engine test # Pthread bank engine + replay tests (278 checks)
make -C 07-linux-ipc-game-subsystem test        # POSIX IPC tests (needs gcc + libncurses-dev)
cd 03-unix-command-interpreter && make && make grade   # C11 shell + reference grader
```

---

## Lab Modules Overview

| Module | Architecture / Language | Execution Target | Core Concepts |
|---|---|---|---|
| **[01. Zero-Libc x86-64 CPU Scheduler](./01-x86-64-cpu-scheduler)** | x86-64 GNU Assembly | Linux Kernel (Direct Syscalls) | FCFS, SJF, SRTF, Priority First, Round Robin |
| **[02. Bare-Metal RISC-V Navigator](./02-bare-metal-riscv-simulator)** | RISC-V Assembly (RV32I + M) | Spike ISA Simulator (Bare-Metal) | Custom Linker Script (`.ld`), Calling Conventions, Greedy Routing |
| **[03. Unix Command Interpreter](./03-unix-command-interpreter)** | C11, POSIX | Linux / Unix | Recursive Descent Parser, Grammar Backtracking, State Execution |
| **[04. CoreMark Performance Profiling](./04-coremark-performance-profiling)** | C, Python, Clang/LLVM | Apple Silicon (M2 ARM64) | Compiler Flags (`-O0` to `-Ofast`), CoreMark/MHz, RISC-V ISA Extension Analysis |
| **[05. RISC-V Pipeline & Hazard Analysis](./05-riscv-pipeline-hazard-analysis)** | RISC-V Assembly (RV32I), SystemVerilog | Verilator & GTKWave | 5-Stage Pipeline, Data Forwarding, Load-Use Stalls, Jump Flushing |
| **[06. RISC-V Cache & Memory Hierarchy Analysis](./06-riscv-cache-hierarchy-analysis)** | RISC-V (RV32GC), SystemVerilog RTL | CORE-V Wally | Harvard L1 `I$`/`D$`, Write-Back vs. Write-Through, Unified PIPT L2 Design |
| **[07. Linux IPC Game Subsystem](./07-linux-ipc-game-subsystem)** | C11, POSIX, Bash | Linux / POSIX.1-2008 | Non-Blocking FIFOs, POSIX Signals, `dlopen`/`dlsym` Hot-Swapping, Circular Ring Buffer, `fork`/`exec` |
| **[08. Pthread Bank Transaction Engine](./08-pthread-bank-transaction-engine)** | C11, POSIX Threads | Linux / macOS (`pthread`) | Lock-Ordered Per-Account Mutexes, Checkpoint Barriers, $O(K \log K)$ Pending Settlement, Replay Verification |

---

## Detailed Lab Specifications

### 1. Zero-Libc x86-64 CPU Scheduler (`01-x86-64-cpu-scheduler`)
- **Design:** Eliminates standard C runtime (`libc`) dependencies and talks directly to the Linux kernel through the `syscall` instruction.
- **Syscall Surface:** `sys_read` (0), `sys_write` (1), `sys_exit` (60).
- **Scheduling Engines:**
  - First-Come First-Served (FCFS)
  - Shortest Job First (SJF) & Shortest Remaining Time First (SRTF)
  - Preemptive Priority First (PF)
  - Quantum-driven Round Robin (RR)
- **Internals:** Manual ASCII-to-integer conversion, static `.bss` parallel arrays for up to 10 processes, register preservation across scheduling loops, and verification via an automated Python grading harness.

### 2. Bare-Metal RISC-V Navigator (`02-bare-metal-riscv-simulator`)
- **Design:** Bare-metal RISC-V flight pathfinding with no operating system, BIOS, or standard libraries.
- **Memory Architecture:** Custom linker script (`linker.ld`) mapping:
  - `.text` / `.rodata` ROM at `0x80000000` (64 KB)
  - `.data` / `.bss` / `.stack` RAM at `0x80010000` (64 KB), including `tohost`/`fromhost` HTIF symbols for Spike
- **Algorithm:** Greedy westward graph routing under fuel and airport-depot constraints, using RISC-V calling conventions and terminating via `ecall`. (Note: the assembly uses `mul` from the `M` extension, built with `-march=rv32im`.)

### 3. Unix Command Interpreter (`03-unix-command-interpreter`)
- **Design:** A C11 command interpreter with modular separation between tokenizer, backtracking parser, state management, and REPL loop.
- **Grammar & Parsing:** Custom parser handling command sequences, token position tracking for whitespace rules, and grammar backtracking for ambiguous syntax constructs.
- **Verification:** Compiled with `-std=c11 -Wall -Wextra -pedantic` and validated against 7 reference test cases with a Python grading harness.

### 4. CoreMark Performance Profiling (`04-coremark-performance-profiling`)
- **Design:** Empirical evaluation of EEMBC CoreMark v1.0 throughput across 8 compiler flag configurations on Apple Silicon, paired with a theoretical RISC-V ISA extension analysis for CORE-V Wally.
- **Measured Host:** Apple Silicon (M2 ARM64, Apple Clang/LLVM 21.0.0), automated via `scripts/run_benchmarks.py` (5 runs per configuration).
- **Optimization Analysis:** Evaluates flags from `-O0` to `-Ofast` and `-march=native`, tracking Iterations/sec, standard deviation, speedup, and CoreMark/MHz.
- **RISC-V ISA Extension Analysis:** Architectural comparison of RV32I, RV32IM, RV32IMC, RV32GC, and RV64I trade-offs and performance hypotheses for CORE-V Wally.

### 5. RISC-V Pipeline & Hazard Analysis (`05-riscv-pipeline-hazard-analysis`)
- **Design:** Cycle-by-cycle waveform analysis of a 5-stage pipelined RISC-V (`rv32i`) processor (Fetch, Decode, Execute, Memory, Writeback) on **CORE-V Wally** using **Verilator** and **GTKWave**.
- **Control Hazards:** Traces speculative sequential fetching (`PCF + 4`) and two-cycle pipeline flushing (`FlushD`/`FlushE`) of wrong-path instructions when an unconditional jump resolves in Execute.
- **Data Forwarding:** Verifies zero-stall read-after-write (RAW) hazard resolution by forwarding `lw` results from Writeback directly to ALU inputs in Execute (`W -> E`).
- **Load-Use Stalls:** Custom bare-metal RV32I assembly testbench (`lw` immediately followed by a dependent `add`) demonstrating a single-cycle front-end stall (`StallF = 1`) and `E`-stage bubble insertion before forwarding the loaded word.

### 6. RISC-V Cache & Memory Hierarchy Analysis (`06-riscv-cache-hierarchy-analysis`)
- **Design:** Architectural and RTL evaluation of the Harvard L1 Instruction (`I$`) and Data (`D$`) caches and multi-level memory hierarchy design on **CORE-V Wally (`rv32gc`)**.
- **Set-Associative Organization:** Evaluates 4-way set-associative L1 `I$` and `D$` configurations ($16\text{ KB}$ capacity per cache, 64 sets/way, 512-bit / 64-byte cache lines, 16-beat AHB burst fills).
- **Write-Back Consistency:** Analyzes per-line dirty bit tracking, write-allocate store-miss merging, and eviction write-backs versus write-through policies.
- **Unified L2 Design (not implemented):** Details the RTL design choices for introducing a unified, Physically Indexed Physically Tagged (PIPT) L2 cache across Wally's `IFU`, `LSU`, `EBU`, and `Uncore` subsystems.

### 7. Linux IPC Game Subsystem (`07-linux-ipc-game-subsystem`)
- **Design:** Decouples a 60 FPS `ncurses` space-shooter engine from its input controllers using POSIX primitives: no threads, no shared memory, and no link-time coupling to the FIFO library.
- **Non-Blocking FIFO Dispatch:** Commands arrive over an `O_RDWR | O_NONBLOCK` named pipe (preventing EOF when a writer disconnects) and are drained into a bounded 64-entry circular ring buffer once per poll cycle.
- **Signals & Processes:** `sigaction` handlers convert `SIGUSR1`/`SIGTERM` into pause/quit ops; `shield` and `gather` workers are spawned with `fork()` + `execl()` and reaped with `waitpid(-1, NULL, WNOHANG)`.
- **Runtime Hot-Swapping:** The FIFO layer lives in `libfifo_management.so`, loaded with `dlopen(RTLD_NOW)` and bound through `dlsym`, so it can be replaced without relinking the engine.
- **Verification:** A dependency-free C test suite (`make test`, 443 checks) covers the ring buffer, signal delivery, FIFO decoding, the dynamic loader, and `dispatch()`; it runs in GitHub Actions.
- **Origin:** Built on the CMPE 322 (Operating Systems) game skeleton; the student implementation lives in `2D_SPACE_SHOOTER/implementation/`. It started as a standalone repository and was merged into this lab.

### 8. Pthread Bank Transaction Engine (`08-pthread-bank-transaction-engine`)
- **Design:** Concurrent account-to-account money transfer engine in C / `pthread` paired with a single-threaded timestamp-ordered replay verifier (`SEQ == PAR`).
- **Deadlock-Free Per-Account Locking:** Cache-line-aligned per-account mutexes (`64 B`) acquired in ascending account index order ($\min(\text{src},\text{dst})$ then $\max(\text{src},\text{dst})$), with bounded `trylock` spinning when $P \le N_{\text{CPU}}$ and immediate blocking when oversubscribed.
- **Checkpoints & Settlement:** Workers claim dynamic chunks up to each checkpoint and synchronize on a generation-counted mutex/condition-variable barrier; pending transfers are settled to a fixpoint in $O(K \log K)$ time via a per-account sorted worklist before applying the checkpoint interest rate.
- **Signatures & Verification:** Every executed transfer packs a big-endian 40-byte block compressed to a 256-bit signature ($i \bmod 5 = 3$ bit drop + input/output XOR masks). `make test` runs 278 automated checks in GitHub Actions with live concurrent invariant hooks.

---

## Scope & Limitations

- The x86-64 scheduler targets Linux syscalls and does not run on macOS; the RISC-V modules need Spike, Verilator, or the CORE-V Wally toolchain.
- CoreMark numbers come from one Apple M2 laptop; the RISC-V extension comparison is a theoretical projection rather than simulated runs.
- The pipeline and cache studies analyze an existing open-source core (CORE-V Wally) rather than a processor designed here.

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

# 8. Build and test the Pthread Bank Transaction Engine
cd ../08-pthread-bank-transaction-engine
make test    # concurrency & replay tests (278 checks)
make run     # sample checkpointed transfer run
```

---

## License

This repository is licensed under the **MIT License**. See the [LICENSE](LICENSE) file for details.

---

## Author

**Yiğit Sarp Avcı**  
Computer Engineering Student @ Boğaziçi University  
[GitHub Profile](https://github.com/yigitsarpavci) · [LinkedIn](https://www.linkedin.com/in/yigitsarpavci)
