# Simulator tests

Run `make test` from the repository root. It compiles and executes every current
suite, including the data-memory tests retained from main.

| Suite | Coverage |
|---|---|
| `test_core` | Registers, zero protection, ALU operations and signed overflow |
| `test_integration` | Legacy R-type CPU, control signals, and tracing |
| `test_program` | Fetch, instruction files, PC limits, error atomicity, and program lifecycle |
| `test_program_counter` | Reset, aligned updates, advancement, and overflow |
| `test_control` | Signal combinations and isolated branch/jump target calculations |
| `test_assembler` | Known machine encodings, labels, relocation, immediate ranges, bad input |
| `test_execution` | R/I/J decoding and complete loops, jumps, link writeback, immediates, memory, traces |
| `memory_test` | Data storage, boundaries, alignment, reset, display, and rejected writes |

The mixed-program fixture and `examples/control_flow.asm` independently specify
expected registers, memory, trace count, and final PC. Invalid-target tests verify
that `$ra` and PC are not changed; invalid-memory tests verify no partial writes.
The original assertion-based tests must be compiled without `-DNDEBUG`.

MARS cross-checks and the final report are still team tasks. Test success verifies
this supported subset and its documented simulator conventions, not a complete
implementation of every MIPS instruction or operating-system service.
