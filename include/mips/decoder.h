#pragma once
#include <cstdint>
#include <memory>
#include "mips/instruction.h"

// Decoder boundary: Timothy can replace this function while keeping the
// DecodedRType data contract and the downstream executor unchanged.
struct DecodedRType {
    uint32_t raw;
    unsigned opcode, rs, rt, rd, shamt, funct;
};

// This milestone intentionally accepts only the supported R-type subset.
// Invalid/unsupported encodings throw std::invalid_argument.
DecodedRType decodeRType(uint32_t instruction);

// Helper for tests and demonstration; not a general-purpose assembler.
uint32_t encodeRType(unsigned rs, unsigned rt, unsigned rd,
                     unsigned shamt, unsigned funct);

// Named fields for execution traces across all three instruction formats.
struct DecodedInstruction {
    uint32_t raw{};
    unsigned opcode{}, rs{}, rt{}, rd{}, shamt{}, funct{};
    std::uint16_t immediate{};
    std::uint32_t target{};
    mips::InstructionFormat format{mips::InstructionFormat::RType};
};

namespace mips {

// Assigned to: Timothy Sparks; shared R/I/J interface used by CPU control flow.
class InstructionDecoder {
public:
    std::unique_ptr<Instruction> decode(std::uint32_t word) const;
};

} // namespace mips
