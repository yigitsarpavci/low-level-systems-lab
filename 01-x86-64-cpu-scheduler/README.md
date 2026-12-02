# x86-64 CPU Scheduler (SchedSim)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Architecture: x86-64](https://img.shields.io/badge/Architecture-x86--64%20GNU%20Assembly-red.svg)](#how-it-works)
[![Platform: Linux Syscalls](https://img.shields.io/badge/Platform-Linux%20Kernel%20Syscalls-FCC624?logo=linux&logoColor=black)](#how-it-works)

A zero-libc CPU process scheduling simulator written in **x86-64 GNU Assembly** for Linux. It reads a single scheduling specification line from `stdin`, simulates the selected scheduling policy tick by tick, and writes the execution timeline to `stdout` via raw Linux system calls (`sys_read`, `sys_write`, `sys_exit`) with no C library (`libc`) dependency. Built as part of the **CMPE 230 (Systems Programming)** curriculum at **Boğaziçi University**.

---

## How It Works

- **Direct Linux Syscalls:** Uses `sys_read` (0), `sys_write` (1), and `sys_exit` (60) directly through the `syscall` instruction without linking `libc`.
- **Manual Parsing:** Parses algorithm tokens, single-letter process IDs, and multi-digit integer fields (burst, arrival, priority, quantum) directly from a 257-byte static `.bss` input buffer (`input_buf`), filtering out burst-0 processes and handling both LF and CRLF line endings.
- **Process Representation:** Stores process attributes for up to 10 processes across parallel 8-byte `.bss` arrays (`proc_id`, `proc_burst`, `proc_arrival`, `proc_remaining`, `proc_priority`) and accumulates the timeline in a 4096-byte `.bss` output buffer (`output_buf`).
- **Automated Verification:** Validated against reference input/output traces with a Python grading harness (`test/grader.py` and `test/checker.py`), which also runs in GitHub Actions.

---

## Supported Scheduling Algorithms

| Algorithm | Code | Preemption | Tie-Breaking & Dispatch Policy |
| :--- | :--- | :--- | :--- |
| **First-Come, First-Served** | `FCFS` | Non-Preemptive | Arrival time (stable insertion sort preserves input order on ties); emits idle (`X`) during arrival gaps |
| **Shortest Job First** | `SJF` | Non-Preemptive | Shortest total burst time (all arrive at time 0; stable insertion sort preserves input order on ties) |
| **Shortest Remaining Time First** | `SRTF` | Preemptive | Shortest remaining burst time on every tick; ties break by input order |
| **Priority First** | `PF` | Preemptive | Lowest numerical priority value (highest urgency), then shortest remaining time, then input order |
| **Round Robin** | `RR` | Preemptive (Quantum) | FIFO circular ready queue (up to 10 entries, all arrive at time 0) with configurable quantum; early completion pads remaining quantum cycles with idle (`X`) |

---

## Design Decisions

- **Parallel 8-Byte `.bss` Arrays:** Uniform quadword slots allow a single scaled indexed addressing mode (`base + index * 8`) across all attributes, trading extra `.bss` space for simpler assembly.
- **Stable Insertion Sort for `FCFS`/`SJF`:** Because $n \le 10$, $O(n^2)$ insertion sort on a stack-allocated `order[10]` array is fast, trivially stable, and compact in assembly.
- **Deferred Refactorings:** Potential instruction-size, dispatch, and bounds-checking improvements are documented in [OPTIMIZATIONS.md](OPTIMIZATIONS.md).

---

## Known Limitations

- Targets Linux x86-64 raw syscalls only; it does not assemble or run natively on macOS or non-x86-64 hosts.
- Fixed static capacities: at most 10 processes, a 256-byte input limit, and a 4096-byte `output_buf` without runtime bounds checking.
- Assumes well-formed single-line input matching the course specification.

---

## Project Structure

```text
01-x86-64-cpu-scheduler/
├── Makefile                   # GNU as/ld build and automated test targets
├── LICENSE                    # MIT License
├── README.md                  # Architecture and usage documentation
├── OPTIMIZATIONS.md           # Low-level assembly optimization analysis
├── diagram.jpg                # Hand-drawn memory layout (.bss parallel arrays) and RR circular queue diagram
├── report.pdf                 # Compiled technical design report
├── report.tex                 # Full LaTeX report source
├── src/
│   └── schedsim.s             # x86-64 GNU Assembly implementation
├── test/
│   ├── checker.py             # Output trace comparator
│   └── grader.py              # Automated test suite runner
└── test-cases/                # Reference input/output scheduling traces
```

---

## Build and Run

```bash
# Clone the systems lab repository
git clone https://github.com/yigitsarpavci/low-level-systems-lab.git
cd low-level-systems-lab/01-x86-64-cpu-scheduler

# Assemble and link (Linux x86-64)
make
./schedsim < test-cases/input_00.txt > output.txt
```

---

## Testing

Run the full automated grading suite:

```bash
make testgrade
```

Or generate outputs and invoke the Python grader directly:

```bash
make testcases
python3 test/grader.py ./schedsim test-cases
```

---

## License

This project is licensed under the **MIT License**. See the [LICENSE](LICENSE) file for details.

---

## Related Projects

- **[02. Bare-Metal RISC-V Navigator](../02-bare-metal-riscv-simulator)**: Bare-metal RISC-V assembly simulation for fuel-constrained westward navigation on Spike.
- **[03. Unix Command Interpreter](../03-unix-command-interpreter)**: Modular C11 command interpreter featuring a backtracking parser and state engine.
- **[04. CoreMark Performance Profiling](../04-coremark-performance-profiling)**: Empirical EEMBC CoreMark v1.0 compiler optimization profiling on Apple M2 with RISC-V ISA extension analysis.
- **[05. RISC-V Pipeline & Hazard Analysis](../05-riscv-pipeline-hazard-analysis)**: Cycle-by-cycle CORE-V Wally (`rv32i`) 5-stage pipeline and hazard analysis using Verilator and GTKWave.
- **[06. RISC-V Cache & Memory Hierarchy Analysis](../06-riscv-cache-hierarchy-analysis)**: Harvard L1 `I$`/`D$` cache parameterization, write-back consistency, and unified L2 design on CORE-V Wally.
- **[07. Linux IPC Game Subsystem](../07-linux-ipc-game-subsystem)**: POSIX IPC input subsystem using non-blocking FIFOs, signals, `dlopen`/`dlsym`, and `fork`/`exec` workers.
- **[08. Pthread Bank Transaction Engine](../08-pthread-bank-transaction-engine)**: Multithreaded pthread transfer engine with lock-ordered per-account mutexes, checkpoint barriers and serial replay verification.

---

*Developed by Yiğit Sarp Avcı*
