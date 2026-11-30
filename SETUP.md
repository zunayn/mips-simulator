# Build and run the MIPS simulator

Requirements: GNU Make and a C++17 compiler (`g++` or `clang++`). Run commands from
the repository root, not `src/`. Headers are found with `-Iinclude` by the Makefile.

```sh
make
make test
./demo --asm examples/control_flow.asm
```

The executable is also available as `build/mips-simulator`. Other input modes:

```sh
./demo                                      # built-in five-instruction R-type demo
./demo --file examples/program.hex           # hexadecimal machine words
./demo --asm examples/r_type_demo.asm        # original R-type assembly example
./demo --word 0x012A4020                      # one hexadecimal instruction
```

The control-flow example executes 18 instructions, computes 3+2+1, stores/loads
6, and exercises taken/untaken BNE, taken BEQ, J, and JAL. Expected final state:
`$t0=0`, `$t1=6`, `$s0=6`, `$s1=0`, `$s2=65535`, `$s3=255`,
`$ra=0x00400028`, memory word 0=6, PC=`0x0040003c`.
The CLI prints an instruction trace, a register dump, and nonzero data words.

## Supported instructions

- R-type: `add addu sub subu and or xor nor slt sltu sll srl sra`, plus `nop`.
- I-type: `addi andi ori lw sw beq bne`.
- J-type: `j jal`.

## Assembly syntax

- One instruction per line, comma-separated operands, blank lines and `#` comments.
- Register aliases (`$t0`, `$s0`, `$zero`, etc.) or numeric registers `$0`–`$31`.
- Mnemonics and register names are case-insensitive. Labels are case-sensitive,
  start with a letter or underscore, and otherwise contain letters/digits/underscores.
- Labels may precede instructions, be on their own line, or mark the program end.
  Both forward and backward references are supported.
- `.text` and `.globl label` are accepted. `.globl` validates the symbol but does
  not change the entry point; execution begins at the first emitted instruction.
- Constants accept decimal and `0x` hexadecimal, with an optional sign. ADDI and
  memory offsets must have values -32768 through 32767; ANDI/ORI accept 0–65535.
  Write `-1`, not positive `0xffff`, for a signed -1 immediate.
- Shift amounts are decimal 0–31. Memory operands use `offset(base)`, for example
  `lw $s0, -4($t1)`; the offset is measured in bytes.
- Branches accept a label or a signed numeric instruction offset relative to PC+4.
  Jumps accept a label or an aligned numeric byte address in the PC+4 jump region.
- Invalid operands, unknown/duplicate labels, unsupported instructions/directives,
  and out-of-range fields produce source-line diagnostics rather than truncation.

No `.data`, `.word`, pseudo-instructions such as `li`, `jr`, syscalls, branch delay
slots, or pipeline simulation are implemented. `examples/alu_demo.asm` remains a
MARS reference because it ends with `li` and `syscall`; use the simulator examples
above for local execution. Our zero-based data region differs from default MARS
addresses, so reference comparisons must align address maps and initial state.

## Troubleshooting

`g++ main.cpp` omits both the include search path and other source files. Use
`make`, or from the root use `g++ -std=c++17 -Iinclude src/*.cpp -o demo`.
The original main-only scaffold produced no output; the merged main now builds
and runs the actual simulator. See [architecture](docs/architecture.md) for behavior
and [tests](tests/README.md) for coverage.
