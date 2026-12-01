# Current simulator architecture

The simulator executes the proposal's R/I/J instruction subset in a single-cycle
functional model. Each successful `step()` completes one instruction. The trace
labels describe work within that instruction, not pipeline stages or host timing.

## Components and ownership

| Component | Responsibility | Team owner |
|---|---|---|
| `assembler`, `parser` | Two-pass assembly, labels, input validation, encoding | Timothy |
| `instruction`, `decoder` | Typed R/I/J fields and machine-word decoding | Timothy |
| `registers`, `alu` | Register storage, zero protection, arithmetic and logic | Tony |
| `memory` | Little-endian data bytes, word accesses, validation | Haddon |
| `program_counter`, `control` | Address storage, signal selection, branch/jump decisions | Zunain |
| `cpu`, `main` | Execution, integration, trace, and CLI | Zunain with the team |

Headers are in `include/mips/`; implementations are in `src/`. CPU owns an
InstructionDecoder, ControlUnit, ProgramCounter, and Memory. The existing public
RegisterFile and InstructionMemory APIs remain available to tests. Instruction
format classes retain the shared interface originally declared on main.

```mermaid
flowchart LR
    Source[Assembly text] --> Assembler[Two-pass assembler]
    Assembler --> Words[Instruction words]
    Words --> Fetch[Instruction memory / PC]
    Fetch --> Decode[R/I/J decoder]
    Decode --> Control[Control signals / next address]
    Control --> Execute[CPU: registers / ALU / data memory]
    Execute --> Commit[Writeback and PC update]
    Commit --> Fetch
```

## Execution contract

- Text begins at `0x00400000` by default. C++ callers can assemble and load at a
  different aligned text base; both calls must use the same base.
- Data memory is a separate, zero-initialized 65,536-byte region starting at 0.
  Instruction and data addresses refer to separate storage. Stores cannot rewrite code.
- Registers start at zero. The CLI initializes `$t1=10` and `$t2=20` for the legacy
  demos; assembly programs can overwrite them. A fresh CPU is a fresh machine.
- Loading a program replaces instruction memory and sets PC to its base; it
  preserves registers and data memory, matching the original feature-branch API.
- `add`, `sub`, and `addi` check signed overflow. Effective memory addresses use
  modular 32-bit addition. ANDI/ORI immediates are zero-extended; ADDI, load/store,
  and branch immediates are interpreted as signed 16-bit values.
- BEQ/BNE compare register bit patterns; a taken branch uses `PC+4+offset*4`.
- J/JAL use the upper four bits of PC+4 and the shifted 26-bit target field.
  There are no delay slots. JAL writes PC+4 to register 31. JR is not included.
- A control transfer may reach an instruction or the exact program end. An invalid
  target is rejected before changing PC or `$ra`; an untaken branch's unused target
  is not fetched or validated against program bounds.
- PC+4 overflow is rejected, as in the original feature branch. Word addresses
  must be aligned; data-memory accesses must fit all four bytes.
- Instruction errors leave the failing instruction's PC, registers, and memory
  unchanged. Earlier successful instructions stay committed. Loads into `$zero`
  still perform address checks; arithmetic into `$zero` still checks overflow.
- PC at the exact end means completion. `run()` defaults to a 1,000-instruction
  limit and accepts a custom limit through the C++ API, preventing infinite loops.

## How an instruction executes

CPU fetches one word, obtains a typed instruction from InstructionDecoder, asks
ControlUnit for signals and the next address, then reads source values. A branch
only compares operands; a jump selects its target and optional link value. Other
instructions use the ALU; loads/stores additionally access data memory. All
validation and result calculation precede register/PC changes. Memory validates
an entire store before writing its bytes.

ExecutionTrace has fields for R/I/J formats, control signals, branch decisions,
register destinations, and memory values. `formatTrace` prints only relevant
activities: a branch does not falsely report an ALU writeback, and JAL explicitly
shows register 31 as its destination.

## Build, run, and test

```sh
make
./demo --asm examples/control_flow.asm
./build/mips-simulator --asm examples/control_flow.asm
make test
```

The two executable paths run the same simulator. `make test` runs the register,
ALU, decoder/CPU, program, PC, control, assembler, mixed-execution, and memory tests.
See [SETUP](../SETUP.md) for input syntax and expected example results.

The long [implementation guide](implementation-guide.md) is an earlier proposed
contract. Where its planned defaults differ, this document describes the current
implementation. Reference comparison with MARS and the final report remain team
verification/deliverable tasks; tests passing is not a claim of complete MIPS support.
