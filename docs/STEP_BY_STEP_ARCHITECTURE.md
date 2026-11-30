# Single-Cycle MIPS Simulator — Step-by-Step Architecture Guide

> Historical milestone/design guide. The merged R/I/J simulator now implements more
> than this snapshot. See [current architecture](architecture.md) and
> [setup instructions](../SETUP.md) for supported behavior and commands.

**Course:** CS 3339 Computer Architecture

**Project:** 32-bit MIPS single-cycle processor simulator (R-type subset)

**Milestone:** Separate program counter and control unit

**Status:** R-type CPU execution uses control signals. Branch/jump address selection is component-tested; CPU execution of I/J instructions remains to be integrated.

For Zunain's next learning step, see the [control-unit walkthrough](control-unit-walkthrough.md).

## 0. First, what “single-cycle” means

A classic single-cycle processor completes one instruction's combinational work (fetch/decode/read/ALU/select next PC) between two clock edges, and changes state at the clock edge. The console trace divides that same *one instruction cycle* into explanatory labels. **Do not interpret FETCH, DECODE, READ, EXECUTE and WRITE-BACK as five different clock cycles or a five-stage pipeline.**

This C++ code is a *functional* model, not a gate-level circuit or cycle-accurate timing model: method calls run in sequence while representing the conceptual signal flow. The CPU currently models only sequential R-type instructions and stops at the end of the loaded program by simulator convention.

## 1. High-level component connections

```mermaid
flowchart TD
    PC[PC: current address] --> IM[InstructionMemory.fetch]
    IM --> D[decodeRType: opcode, rs, rt, rd, shamt, funct]
    D --> CTRL[ControlUnit: select ALU operation and control signals]
    D --> RF[RegisterFile.read: rs, rt]
    RF --> A[aluEvaluate: operands + selected operation]
    CTRL --> A
    A --> WB[RegisterFile.write: rd, ALU result]
    CTRL --> WB
    PC --> NEXT[ControlUnit.nextAddress: PC + 4 for R-type]
    WB --> TRACE[ExecutionTrace and console trace]
    NEXT --> TRACE
    NEXT --> PC
```

*Note:* This depicts data/control dependencies. For the simulated single-cycle edge, register write-back and PC update logically happen together. A full datapath still needs immediate/memory routing, data memory, and CPU integration of branch/jump paths.

## 2. Step-by-step walkthrough: `add $t0, $t1, $t2`

Inputs: `$t1` = 10, `$t2` = 20; machine word `0x012A4020`; starting PC `0x00400000`.

### Step 1 — Program load: instruction memory

- Code: `include/mips/instruction_memory.h`, `src/instruction_memory.cpp`.
- Load `0x012A4020` at text address `0x00400000` (next word at `0x00400004`).
- `loadProgram(...)` copies words into a vector; `loadProgramFile(...)` reads one hex word per line, optionally with a `#` comment.
- Interface: `InstructionMemory::fetch(pc) -> uint32_t`.
- Reject unaligned and out-of-bounds fetches.

### Step 2 — Fetch: program counter → instruction word

- Code: `SingleCycleCPU::step()` in `src/cpu.cpp`.
- PC = `0x00400000`; fetch returns `0x012A4020`.
- The PC points to a byte address; each instruction is 4 bytes.
- In CPU execution, PC follows **PC + 4 only**. The control unit separately supports and tests branch/jump address calculations.

### Step 3 — Decode: instruction bits → fields

- Code: `decodeRType(...)` in `src/decoder.cpp`; contract in `include/mips/decoder.h`.
- R-type bit layout: `[31:26] opcode | [25:21] rs | [20:16] rt | [15:11] rd | [10:6] shamt | [5:0] funct`.
- For `0x012A4020`: `opcode=0`, `rs=9`, `rt=10`, `rd=8`, `shamt=0`, `funct=0x20`.
- `opcode == 0` indicates the R-type format; `funct=0x20` selects ADD.
- The decoder rejects unsupported `funct` values and malformed fixed-shift fields.
- **Team handoff:** Timothy may replace this decoder implementation but should preserve the `DecodedRType` fields and validation contract.

### Step 4 — Read: registers → ALU operands

- Code: `RegisterFile::read(...)` in `src/registers.cpp`.
- Read register 9 (`$t1`) = 10 and register 10 (`$t2`) = 20.
- Register indices are 0–31, stored as 32-bit values (`uint32_t`).
- `$zero` (register 0) always reads 0 and ignores writes.

### Step 5 — Control + Execute: function code → ALU

- Code: `ControlUnit::decode(...)` in `src/control.cpp`, using `aluOpFromFunct(...)`; execution uses `aluEvaluate(...)` in `src/alu.cpp`.
- CPU adapts the existing decoded R fields to `mips::RTypeInstruction`, the interface from `main`.
- `funct=0x20` chooses `ALUOp::ADD`, enables register writeback, and selects `rd` as the destination. Memory and branch/jump signals remain false.
- The `CONTROL` trace row displays the routing decisions. Control's register-write enable remains true for an R-type operation targeting `$zero`; the register file still discards that write.
- Execute signed 32-bit addition: 10 + 20 = 30; Zero flag = false.
- For signed ADD/SUB, overflow raises an exception *before* changing PC or registers.
- Other operations include modular ADDU/SUBU, AND/OR/XOR/NOR, signed/unsigned SLT, and SLL/SRL/SRA.
- Fixed shifts use the `rt` register value and the five-bit `shamt` field.

### Step 6 — Write-back: ALU result → destination register

- Code: `SingleCycleCPU::stepRType(...)` and `RegisterFile::write(...)`.
- Write 30 to `rd=8`, i.e. `$t0` = 30. `$t1`, `$t2` remain 10 and 20.
- No write occurs for `rd=0`; that includes `nop` (`0x00000000`).
- In this model, destination is always `rd` for supported R-type operations; load/store and immediate paths are not implemented.

### Step 7 — Next PC and trace

- Code: `src/program_counter.cpp` and `src/cpu.cpp`, including `formatTrace(...)`.
- `mips::ProgramCounter` owns the address in a private member. Its header and four-method interface match the structure on `main`.
- CPU owns a private `programCounter_` component. Read its address through `cpu.pc()`; the previous public `cpu.pc` integer has been removed.
- PC changes from `0x00400000` to `0x00400004` (one instruction completed).
- `ControlUnit::nextAddress` calculates and validates the next address using a local ProgramCounter. CPU installs the result only after decoding and ALU work succeed, so a failed instruction preserves PC and registers.
- `ExecutionTrace` includes PC before/after, decoded fields, operand values, ALU operation/result, Zero flag and register-write indicator.
- The printed trace names conceptual activities of the *same single cycle*.

The component's `reset()` sets its address to zero; `value()` reads it;
`set(address)` accepts a four-byte-aligned address; and `advance()` adds four,
rejecting overflow rather than wrapping. The component does not decide where a
program starts or which addresses contain instructions. CPU sets the initial
address to `InstructionMemory::kTextBase` (`0x00400000`) and selects the supplied
base when loading a program. Instruction memory validates fetch bounds.

This keeps address storage separate from execution policy. Branch/jump control
already calculates targets in component tests; CPU integration of those paths
is the next step. The program counter itself does not compare registers or decode
instructions. Zunain owns these components and their integration.

### Step 8 — Repeat until program end

- Code: `SingleCycleCPU::run(maxInstructions)`.
- While `cpu.pc() != cpu.instructions.endAddress()`, `step()` fetches and executes the next word.
- At the exact address immediately after the last word, `halted()` returns true and `run()` stops. **This is a simulator stopping rule, not a MIPS halt instruction.**
- If an instruction is unsupported, fetch is invalid, or signed ADD/SUB overflows, execution throws; the failing instruction leaves PC and registers unchanged. Prior completed instructions are not rolled back.
- A maximum-instruction guard prevents unbounded runs. With sequential-only execution, each successful instruction uses one simulated clock cycle.

## 3. Concrete five-instruction example

| Simulated cycle | PC (before) | Assembly | Key register effect |
|---|---|---|---|
| 1 | 0x00400000 | `add $t0, $t1, $t2` | `$t0 = 30` |
| 2 | 0x00400004 | `sub $t3, $t0, $t1` | `$t3 = 20` |
| 3 | 0x00400008 | `and $t4, $t0, $t3` | `$t4 = 20` |
| 4 | 0x0040000C | `sll $t5, $t3, 2` | `$t5 = 80` |
| 5 | 0x00400010 | `nop` | no register change |

After five instructions, PC = `0x00400014`, and the emulator stops because it has reached the end of the loaded program. In a single-cycle model, instruction 2 can immediately use the result of instruction 1 in the next cycle; there are no pipeline forwarding/stall issues.

## 4. Source map and interfaces

| Component | Header / implementation | Input | Output | Owner / integration note |
|---|---|---|---|---|
| Instruction memory | `include/mips/instruction_memory.h` / `src/instruction_memory.cpp` | PC byte address | 32-bit instruction | Integration scaffold; agree with team memory owner |
| Program counter | `include/mips/program_counter.h` / `src/program_counter.cpp` | Reset, aligned address, or advance | Current instruction byte address | Zunain Nazir |
| Control unit | `include/mips/control.h` / `src/control.cpp` | Typed instruction, current PC, register values | Control signals and next address | Zunain Nazir |
| Instruction formats | `include/mips/instruction.h` / `src/instruction.cpp` | Fields supplied by decoder or test | R/I/J format and typed fields | Shared interface from Timothy's main-branch scaffold |
| Instruction decoder | `include/mips/decoder.h` / `src/decoder.cpp` | 32-bit word | `DecodedRType` | Timothy-owned implementation can replace reference decoder |
| Register file | `include/mips/registers.h` / `src/registers.cpp` | rs/rt index; rd/value on write | 32-bit operand values | Your module |
| ALU control | `aluOpFromFunct` in `src/alu.cpp` | `funct` | `ALUOp` | Agree on control interface with Timothy |
| ALU | `include/mips/alu.h` / `src/alu.cpp` | operand A, B, ALUOp, shamt | value + Zero | Your module |
| CPU integration | `include/mips/cpu.h` / `src/cpu.cpp` | memory and PC | trace; registers+PC updated | Shared glue code |
| CLI | `src/main.cpp` | default/hex file/single word | console trace | Demo harness |
| Tests | `tests/*.cpp` | known instructions, errors | pass/fail | Regression verification |

### Key public C++ calls

```cpp
SingleCycleCPU cpu;
cpu.registers.write(9, 10);
cpu.registers.write(10, 20);
cpu.loadProgram({0x012A4020u, 0x00000000u});
auto trace1 = cpu.step(); // fetch + decode + ALU + write-back + PC advance
auto rest = cpu.run();     // execute remaining program
```

`cpu.stepRType(word)` remains available for isolated integration tests, but `step()` is the normal program-memory path.

## 5. What we test, and what we do *not* claim

Test suites: `test_core` = 30 checks; `test_integration` = 32; `test_program` = 34; `test_program_counter` = 12; `test_control` = 50; `test_assembler` = 7; **165 total**. Coverage includes sequential dependencies, memory boundaries, alignment, hex loading, R-type assembly, error state preservation, program completion, instruction limits, control signals, and independently tested branch/jump destinations.

**Not implemented in CPU execution:** I-type/J-type instructions such as addi/andi/ori, lw/sw, beq/bne, and j/jal; syscall; branch delay slots; HI/LO; multiply/divide; interrupts; or hardware propagation timing. The text assembler currently handles only the supported R-type operations and `nop`; labels and directives are not supported. There is **no pipeline**. The control unit can produce signals for the proposal's I/J subset and calculate branch/jump targets, but that does not mean CPU can execute those instructions yet. The next control-flow milestone is to connect I/J decoding, next-PC selection, and link writeback to CPU.

## 6. Why this is a single-cycle datapath, even though the code is sequential

Hardware: register outputs and combinational logic settle within one long clock cycle. At the clock edge, the destination register and PC update. Software: function calls model the same dependencies in order for readability. **One call to `step()` = one modeled single-cycle instruction**, regardless of how many functions it invokes. Timing in nanoseconds or MIPS pipeline stages is not simulated.

## 7. Recommended presentation explanation

> “Our simulator stores MIPS machine words in instruction memory. The PC selects one word. Timothy's decoder extracts the R-type fields; the register file supplies operands; our ALU control maps the function field to an operation; and the ALU computes the result. The result is written to the destination register, while the PC advances by four. All of this represents one instruction cycle. We repeat for each word and print a trace so you can see the datapath's logical activity.”

## 8. Integration checklist for the team

1. Agree on whether the decoder returns `DecodedRType` or a broader `DecodedInstruction` supporting I/J formats.
2. Keep register indices 0–31 and word values 32-bit (`uint32_t`).
3. Distinguish signed ADD/SUB overflow exceptions from wraparound ADDU/SUBU.
4. Give ALU control a documented enum/signals contract. Unsupported function codes must not silently turn into ADD.
5. Agree on a text base (`0x00400000`) and instruction-memory addressing in bytes.
6. Assign ownership of main control, memory and branch selection so nobody duplicates modules.
7. Run `make test` before merging; merge source files, **not** `demo`/`test_*` binaries.
8. Keep all traces and screenshots grounded in actual simulator runs.
