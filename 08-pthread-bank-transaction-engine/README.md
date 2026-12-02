# Pthread Bank Transaction Engine & Deterministic Replay Verifier

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](../LICENSE)
[![Language: C11](https://img.shields.io/badge/Language-C11-orange.svg)](#architecture)
[![Platform: Linux / POSIX](https://img.shields.io/badge/Platform-Linux%20%2F%20POSIX-green.svg)](#build--run)

A concurrent **bank transfer engine** and **deterministic serial replay verifier** written in **C / POSIX Threads (`pthread`)** as part of the **CMPE 322 (Operating Systems)** curriculum at **Boğaziçi University**.

Multiple worker threads execute account-to-account transfers concurrently between synchronization checkpoints without negative balances or deadlocks, stamp every operation into a total-order timeline with a custom 320-to-256-bit transaction signature, settle deferred transfers at each checkpoint before applying hourly interest rates, and replay the resulting timeline single-threaded from initial balances to verify linearizable equivalence (`SEQ == PAR`).

---

## Table of Contents
- [Overview](#overview)
- [Architecture](#architecture)
  - [1. Lock-Ordered Per-Account Concurrency](#1-lock-ordered-per-account-concurrency)
  - [2. Causal Timestamping & Lock-Free Timeline Prefix](#2-causal-timestamping--lock-free-timeline-prefix)
  - [3. Checkpoint Barrier & O(K log K) Pending Settlement](#3-checkpoint-barrier--ok-log-k-pending-settlement)
  - [4. 320-to-256-Bit Transaction Signature](#4-320-to-256-bit-transaction-signature)
  - [5. Deterministic Serial Replay & Speedup](#5-deterministic-serial-replay--speedup)
- [Performance & Scaling](#performance--scaling)
- [Known Limitations](#known-limitations)
- [Project Structure](#project-structure)
- [Build & Run](#build--run)
- [Automated Tests](#automated-tests)
- [Related Projects](#related-projects)
- [License](#license)

---

## Overview

Given $N$ accounts, $T$ transfer requests partitioned into segments by `CHECKPOINT` barriers, and a fixed per-checkpoint interest addition $R$:

1. **Parallel Run (`parallel_application`):** $P$ POSIX threads concurrently execute transfers within the active segment. Transfers with insufficient funds are queued into `pending_queue` rather than retried mid-segment. At each checkpoint, all threads synchronize on a barrier, drain any newly executable pending transfers to a fixpoint, add $R$ to every account (except at the final `END` barrier, where still-unfunded transfers are marked aborted), and advance to the next segment.
2. **Serial Verification (`serial_application`):** Initial balances are restored, the parallel run's `timeline` is sorted by `timestamp`, and a single thread replays every recorded operation in exact timestamp order, asserting identical success/failure outcomes, 32-byte signatures, final balances, and aborted transaction IDs.

---

## Architecture

### 1. Lock-Ordered Per-Account Concurrency
- **False-Sharing Prevention:** Every account owns an independent mutex padded to a 64-byte cache line (`ysa_aligned_mutex_t`), preventing cache-line ping-pong when threads lock adjacent account indices.
- **Deadlock Freedom:** Each transfer acquires $\ell = \min(\text{src}, \text{dst})$ followed by $h = \max(\text{src}, \text{dst})$ (and only a single lock when $\text{src} = \text{dst}$). Strict total lock ordering breaks circular wait; `ysa_pending_lock` is a leaf lock that never acquires downstream locks.
- **Oversubscription-Aware Locking:** When $1 < P \le N_{\text{CPU}}$, lock acquisition spins up to 400 `pthread_mutex_trylock` iterations with architecture-specific `pause` / `yield` hints before blocking; when $P > N_{\text{CPU}}$, threads block immediately in the kernel so preempted lock holders are not starved.

### 2. Causal Timestamping & Lock-Free Timeline Prefix
- `time_tick` is atomically incremented *while both account locks are held*. Any two attempts touching a shared account serialize on that account's mutex, so their timestamps reflect exact causal application order, while transfers on disjoint accounts commute.
- Each `timeline_entry` (including its 32-byte signature) is assembled on the calling thread's stack, written once to `timeline[ts]`, and marked complete in `ysa_entry_done[ts]` (`SEQ_CST`); whichever thread closes a gap advances `timeline_used_count` lock-free via CAS over the longest contiguous completed prefix, avoiding any global timeline lock while ensuring `timeline[0 .. timeline_used_count - 1]` never contains half-built entries.

### 3. Checkpoint Barrier & O(K log K) Pending Settlement
- Workers claim contiguous batches from `ysa_next_index` ($\text{chunk} = \text{clamp}(\lfloor L_s / 8P \rfloor, 1, 128)$) up to `checkpoints[s]` and meet at a generation-counted mutex/condition-variable barrier (`ysa_barrier_t`).
- Instead of $O(K^2)$ repeated linear passes over long dependency chains of $K$ pending transfers, the barrier leader groups pending items by `src` sorted by `amount` ascending and propagates newly credited destination accounts through a worklist in $O(K \log K)$ time until no remaining entry in `pending_queue` can execute.

### 4. 320-to-256-Bit Transaction Signature
For every executed transfer, five big-endian 64-bit integers (`src`, `dst`, `amount`, `timestamp`, `ID`) are packed into bytes `39..0`, XORed with `signature_mask_input`, compressed from 320 bits to 256 bits by dropping every bit $i \equiv 3 \pmod 5$, and XORed with `signature_mask_output`.

### 5. Deterministic Serial Replay & Speedup
Wall-clock elapsed times $T_{\text{par}}$ and $T_{\text{seq}}$ are measured in `main()` via `CLOCK_MONOTONIC`, computing speedup $S = T_{\text{seq}} / T_{\text{par}}$ while printing parallel and serial balances and aborted IDs side by side.

---

## Performance & Scaling

Measured on Apple M-series ARM64 (`gcc -pthread`, $N = 4{,}096$ accounts, $T = 400{,}000$ transfers across 3 checkpoints):

| Threads ($P$) | $T_{\text{par}}$ (s) | $T_{\text{seq}}$ (s) | Speedup ($S$) | Notes |
|---:|---:|---:|---:|:---|
| 1 | 0.655 | 0.633 | `0.97x` | Thread spawn/join and per-account lock overhead vs. single-threaded replay |
| 2 | 0.351 | 0.633 | `1.80x` | Near-linear scaling from parallel 320-bit signature hashing across disjoint accounts |
| 4 | 0.186 | 0.636 | `3.42x` | Lock-free timeline prefix avoids global lock bottlenecks (`3.18x` under `-O2`) |
| 8 | 0.157 | 0.644 | `4.10x` | Peak throughput; contended hot-account runs ($N=8, T=100\text{k}$, 4T) drop to `0.85–1.08x` |

---

## Known Limitations

- Checkpoint pending settlement and rate application run single-threaded on the last thread arriving at the barrier; workloads where most transfers fail initially and execute only at checkpoints remain Amdahl-bounded by that serial phase.
- Every attempt advances the shared global `time_tick` counter and publishes into the shared `timeline` array, creating cache-coherency traffic at high core counts when per-transfer critical sections are very short.

---

## Project Structure

```text
08-pthread-bank-transaction-engine/
├── bank.h                      # Data model, masks, and evaluation hook declarations
├── bank_engine.c               # Parallel engine, checkpoint barrier, signature, and serial replay
├── sample_input.txt            # Walkthrough input with 3 accounts, 4 transfers, and 1 checkpoint
├── Makefile                    # Build, sample run, and automated test targets
├── report/
│   ├── technical_report.tex    # One-page technical report source
│   └── technical_report.pdf    # Compiled technical report
└── tests/
    └── test_bank.c             # Dependency-free C concurrency & replay test suite (278 checks)
```

---

## Build & Run

```bash
make                        # builds ./bank with -O2 -Wall -Wextra -pedantic -pthread
make run THREADS=4          # runs ./bank sample_input.txt 4
./bank <input_file> <threads>
```

---

## Automated Tests

```bash
make test
```

`tests/test_bank.c` is a dependency-free C test harness (**278 checks**) that embeds a concurrent `checker()` / `logger()` implementation and verifies:

| Area | What is verified |
| :--- | :--- |
| **Signature** | Null-pointer handling and bit-exact 32-byte agreement with an independent reference implementation |
| **Live concurrency** | Non-negative balances, valid `pending_queue` pointers, dense `timeline[0 .. timeline_used_count - 1]` prefix without holes, and in-bounds `logger()` pointers under multi-threaded execution |
| **Settlement & conservation** | Exact money conservation across transfers and checkpoint rates, dependency-chain fixpoint settlement, and no-early-stop on aborted transfers |
| **Replay equivalence** | `SEQ == PAR` across outcomes, 32-byte signatures, final balances, and aborted IDs over specification walkthroughs, boundary inputs ($T=0$, $N=1$ self-transfers, consecutive checkpoints), and randomized 8/16-thread stress runs |
| **CLI contract** | Exact 7-line `PAR_BALANCES` / `PAR_ABORTED` / `SEQ_BALANCES` / `SEQ_ABORTED` / `T_par` / `T_seq` / `S` formatting |

The same target runs automatically in GitHub Actions on every push.

---

## Related Projects

- **[01. Zero-Libc x86-64 CPU Scheduler](../01-x86-64-cpu-scheduler)**: Zero-libc CPU scheduling simulator in x86-64 GNU Assembly using direct Linux kernel syscalls.
- **[02. Bare-Metal RISC-V Navigator](../02-bare-metal-riscv-simulator)**: Bare-metal RISC-V assembly simulation for fuel-constrained westward navigation on Spike.
- **[03. Unix Command Interpreter](../03-unix-command-interpreter)**: Modular C11 command interpreter featuring a backtracking parser and state engine.
- **[04. CoreMark Performance Profiling](../04-coremark-performance-profiling)**: Empirical EEMBC CoreMark v1.0 compiler optimization profiling on Apple M2 with RISC-V ISA extension analysis.
- **[05. RISC-V Pipeline & Hazard Analysis](../05-riscv-pipeline-hazard-analysis)**: Cycle-by-cycle CORE-V Wally (`rv32i`) 5-stage pipeline and hazard analysis using Verilator and GTKWave.
- **[06. RISC-V Cache & Memory Hierarchy Analysis](../06-riscv-cache-hierarchy-analysis)**: Harvard L1 `I$`/`D$` cache parameterization, write-back consistency, and unified L2 design on CORE-V Wally.
- **[07. Linux IPC Game Subsystem](../07-linux-ipc-game-subsystem)**: POSIX IPC input subsystem using non-blocking FIFOs, signals, `dlopen`/`dlsym`, and `fork`/`exec` workers.

---

## License

This project is licensed under the [MIT License](../LICENSE).
