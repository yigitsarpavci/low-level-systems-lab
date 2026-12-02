# Unix Command Interpreter (Spireslayer)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Language: C11](https://img.shields.io/badge/Language-C11-00599C?logo=c&logoColor=white)](#tech-stack)
[![Platform: Linux / POSIX](https://img.shields.io/badge/Platform-Linux%20%2F%20POSIX-FCC624?logo=linux&logoColor=black)](#build-and-run)

A modular C11 command-line interpreter for a text-based *Slay the Spire*-inspired game state simulation, featuring a custom tokenizer, backtracking grammar parser, and dynamic entity state engine. Developed for the **CMPE 230 (Systems Programming)** curriculum at **Boğaziçi University**.

---

## Tech Stack

- **Language:** C11 (`-std=c11 -Wall -Wextra -pedantic`)
- **Build System:** GNU Make
- **Verification:** Python automated grading harness (`test/grader.py` and `test/checker.py`)
- **CI:** GitHub Actions

---

## How It Works

- **Read-Parse-Respond Loop (`main.c`):** Prompts with `» `, strips LF/CRLF line endings, terminates on exact `Exit` or EOF, and prints `INVALID` when no grammar rule matches.
- **Tokenization & Backtracking Parser (`parser.c`):** Splits input on ASCII spaces while recording each token's original start pointer and length (`orig_start`, `orig_len`) to enforce exact single-space rules inside multi-word names, rejects 40 reserved keywords in entity names, and backtracks across multi-branch grammar rules (such as optional gold bounties).
- **Entity & State Engine (`state.c`, `spireslayer.h`):** Tracks HP/max HP (starting at 80/80), gold, floor, room type, deck cards (base/upgraded counts and exhaust tags), unique relics, a 3-slot potion belt, and an enemy effectiveness codex.
- **Automated Verification:** Validated against 7 input/output reference test cases (`test-cases/input01.txt`–`input07.txt`).

---

## Design Decisions

- **Clustered Deck Representation (`DeckEntry`):** Stores unique card names once with `base_count`, `upgraded_count`, and an `exhausts` flag rather than duplicating entries per copy.
- **Dynamic Arrays with Doubling Growth:** Uses `realloc`-backed dynamic arrays for cards, relics, exhaust tags, and codex entries for $O(1)$ indexing and simple alphabetical sorting on query commands without mutating insertion order.
- **Strict Separation of Syntax and Semantics:** `parser.c` validates syntax and integer ranges (`[1, 2147483647]` via `strtoll` with no leading zeros) before dispatching to handlers in `state.c`.

---

## Known Limitations

- Input lines are bounded to `MAX_LINE_LENGTH` (1024 characters) and the potion belt is fixed at 3 slots (`POTION_BELT_SIZE = 3`) per the course specification.
- State is kept in memory for a single interactive or piped session; there is no save/load persistence.

---

## Project Structure

```text
03-unix-command-interpreter/
├── main.c              # Entry point and main command loop
├── parser.c / parser.h # Tokenizer and backtracking grammar parser
├── state.c / state.h   # Entity and state transition engine
├── spireslayer.h       # Shared data structures and prototypes
├── Makefile            # Build configuration
├── LICENSE             # MIT License
├── report.pdf          # Technical design and grammar specification report
├── test-cases/         # Reference input/output test pairs (01–07)
└── test/               # Automated grading scripts (checker.py, grader.py)
```

---

## Build and Run

### Prerequisites
- GCC or Clang (with C11 support)
- GNU Make
- Python 3.8+ (for running the test suite)

### Compile & Execute
```bash
git clone https://github.com/yigitsarpavci/low-level-systems-lab.git
cd low-level-systems-lab/03-unix-command-interpreter
make
./spireslayer < test-cases/input01.txt
```

---

## Testing

Run the automated grader against all 7 test cases:

```bash
make grade
```

Or invoke the Python grader directly:

```bash
python3 test/grader.py ./spireslayer test-cases
```

---

## License

This project is licensed under the **MIT License**. See the [LICENSE](LICENSE) file for details.

---

## Related Projects

- **[01. Zero-Libc x86-64 CPU Scheduler](../01-x86-64-cpu-scheduler)**: Zero-libc CPU scheduling simulator in x86-64 GNU Assembly using direct Linux kernel syscalls.
- **[02. Bare-Metal RISC-V Navigator](../02-bare-metal-riscv-simulator)**: Bare-metal RISC-V assembly simulation for fuel-constrained westward navigation on Spike.
- **[04. CoreMark Performance Profiling](../04-coremark-performance-profiling)**: Empirical EEMBC CoreMark v1.0 compiler optimization profiling on Apple M2 with RISC-V ISA extension analysis.
- **[05. RISC-V Pipeline & Hazard Analysis](../05-riscv-pipeline-hazard-analysis)**: Cycle-by-cycle CORE-V Wally (`rv32i`) 5-stage pipeline and hazard analysis using Verilator and GTKWave.
- **[06. RISC-V Cache & Memory Hierarchy Analysis](../06-riscv-cache-hierarchy-analysis)**: Harvard L1 `I$`/`D$` cache parameterization, write-back consistency, and unified L2 design on CORE-V Wally.
- **[07. Linux IPC Game Subsystem](../07-linux-ipc-game-subsystem)**: POSIX IPC input subsystem using non-blocking FIFOs, signals, `dlopen`/`dlsym`, and `fork`/`exec` workers.
- **[08. Pthread Bank Transaction Engine](../08-pthread-bank-transaction-engine)**: Multithreaded pthread transfer engine with lock-ordered per-account mutexes, checkpoint barriers and serial replay verification.

---

*Developed by Yiğit Sarp Avcı*
