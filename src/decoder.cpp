#include "mips/decoder.h"
#include "mips/alu.h"
#include <stdexcept>

DecodedRType decodeRType(uint32_t word) {
    DecodedRType d{word, (word >> 26) & 0x3fu, (word >> 21) & 0x1fu,
                   (word >> 16) & 0x1fu, (word >> 11) & 0x1fu,
                   (word >> 6) & 0x1fu, word & 0x3fu};
    if (d.opcode != 0) throw std::invalid_argument("Not a MIPS R-type instruction (opcode != 0)");
    const ALUOp op = aluOpFromFunct(d.funct); // validates supported funct
    const bool isShift = op == ALUOp::SLL || op == ALUOp::SRL || op == ALUOp::SRA;
    if (isShift && d.rs != 0)
        throw std::invalid_argument("Fixed shifts require rs=0");
    if (!isShift && d.shamt != 0)
        throw std::invalid_argument("Non-shift R-type instructions require shamt=0");
    return d;
}

uint32_t encodeRType(unsigned rs, unsigned rt, unsigned rd,
                     unsigned shamt, unsigned funct) {
    if (rs > 31 || rt > 31 || rd > 31 || shamt > 31 || funct > 63)
        throw std::out_of_range("R-type encoding field out of range");
    return (rs << 21) | (rt << 16) | (rd << 11) | (shamt << 6) | funct;
}

std::unique_ptr<mips::Instruction> mips::InstructionDecoder::decode(std::uint32_t word) const {
    const unsigned opcode = word >> 26;
    if (opcode == 0) {
        const auto fields = decodeRType(word);
        auto instruction = std::make_unique<RTypeInstruction>();
        instruction->rs = static_cast<std::uint8_t>(fields.rs);
        instruction->rt = static_cast<std::uint8_t>(fields.rt);
        instruction->rd = static_cast<std::uint8_t>(fields.rd);
        instruction->shiftAmount = static_cast<std::uint8_t>(fields.shamt);
        instruction->functionCode = static_cast<std::uint8_t>(fields.funct);
        return instruction;
    }
    if (opcode == 0x02 || opcode == 0x03) {
        auto instruction = std::make_unique<JTypeInstruction>();
        instruction->opcode = static_cast<std::uint8_t>(opcode);
        instruction->target = word & 0x03ffffffu;
        return instruction;
    }
    switch (opcode) {
        case 0x08: case 0x0c: case 0x0d: // addi, andi, ori
        case 0x23: case 0x2b:           // lw, sw
        case 0x04: case 0x05: {         // beq, bne
            auto instruction = std::make_unique<ITypeInstruction>();
            instruction->opcode = static_cast<std::uint8_t>(opcode);
            instruction->rs = static_cast<std::uint8_t>((word >> 21) & 31u);
            instruction->rt = static_cast<std::uint8_t>((word >> 16) & 31u);
            instruction->immediate = static_cast<std::uint16_t>(word & 0xffffu);
            return instruction;
        }
        default: throw std::invalid_argument("Unsupported MIPS opcode");
    }
}
