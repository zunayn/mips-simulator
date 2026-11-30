# Team integration status

The former `feature/single-cycle-datapath` and `parse_instructions` branches are
merged into main alongside Haddon's data-memory implementation. The shared headers
remain in `include/mips/` with `.h` extensions.

## Responsibilities

- Timothy: assembler/parser, instruction formats, and R/I/J decoding.
- Tony: registers, ALU, arithmetic/logical semantics and regression tests.
- Haddon: data memory, word access, address validation, and load/store behavior.
- Zunain: PC, control signals, branch/jump execution, link writeback, and CPU coordination.
- Everyone: integration checks, reference comparisons, documentation, report, and demo.

## Shared interfaces

`mips::InstructionDecoder::decode` returns an owning pointer to an R/I/J instruction.
`ControlUnit` consumes that interface to generate signals and next addresses.
`SingleCycleCPU` executes the selected paths and produces a format-aware trace.
`mips::assemble` supports an optional text base; use the same base when loading.
`InstructionParser::parse` delegates to the assembler at the default text base.

The original `decodeRType`, `encodeRType`, and `stepRType` functions remain available
for existing component tests. They intentionally keep their R-type-only contract.
The register/ALU APIs retain their working feature-branch names; do not reintroduce
incompatible placeholder classes from the old scaffold during future merges.

## Remaining team work

The proposed starting instruction set executes end to end. Remaining verification
and deliverables include documented MARS comparisons, any instructor-specific input
requirements, the final report, and rehearsing the demo. Optional ISA additions,
GUI visualization, or pipelining are separate scope decisions.

Before sharing a change, run `make test` and the control-flow assembly example.
Keep executable artifacts out of commits. See [architecture](architecture.md) and
[setup](../SETUP.md) for the current behavior; earlier milestone guides are historical.
