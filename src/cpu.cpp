#include "mips/cpu.h"
#include <iomanip>
#include <sstream>
#include <stdexcept>

// Assigned to: Zunain Nazir (program-counter integration).
SingleCycleCPU::SingleCycleCPU() {
    programCounter_.set(InstructionMemory::kTextBase);
    dataMemory_.initialize(65536);
}

uint32_t SingleCycleCPU::pc() const {
    return programCounter_.value();
}

const mips::Memory& SingleCycleCPU::dataMemory() const {
    return dataMemory_;
}

const char* aluOpName(ALUOp op) {
    switch (op) {
        case ALUOp::ADD: return "ADD";
        case ALUOp::ADDU: return "ADDU";
        case ALUOp::SUB: return "SUB";
        case ALUOp::SUBU: return "SUBU";
        case ALUOp::AND: return "AND";
        case ALUOp::OR: return "OR";
        case ALUOp::XOR: return "XOR";
        case ALUOp::NOR: return "NOR";
        case ALUOp::SLT: return "SLT";
        case ALUOp::SLTU: return "SLTU";
        case ALUOp::SLL: return "SLL";
        case ALUOp::SRL: return "SRL";
        case ALUOp::SRA: return "SRA";
    }
    throw std::invalid_argument("Unknown ALU op");
}

std::string formatRType(const DecodedRType& d, ALUOp op) {
    std::ostringstream s;
    if (d.raw == 0) return "nop"; // sll $zero,$zero,0
    std::string name = aluOpName(op);
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    if (op == ALUOp::SLL || op == ALUOp::SRL || op == ALUOp::SRA)
        s << name << " $" << d.rd << ", $" << d.rt << ", " << d.shamt;
    else
        s << name << " $" << d.rd << ", $" << d.rs << ", $" << d.rt;
    return s.str();
}

namespace {
std::int32_t signedImmediate(std::uint16_t bits) {
    return bits < 0x8000u ? bits : static_cast<std::int32_t>(bits) - 65536;
}

DecodedInstruction traceFields(uint32_t word, const mips::Instruction& instruction) {
    DecodedInstruction d{};
    d.raw = word;
    d.opcode = instruction.opcode;
    d.format = instruction.format();
    if (d.format == mips::InstructionFormat::RType) {
        const auto& r = static_cast<const mips::RTypeInstruction&>(instruction);
        d.rs = r.rs; d.rt = r.rt; d.rd = r.rd;
        d.shamt = r.shiftAmount; d.funct = r.functionCode;
    } else if (d.format == mips::InstructionFormat::IType) {
        const auto& i = static_cast<const mips::ITypeInstruction&>(instruction);
        d.rs = i.rs; d.rt = i.rt; d.immediate = i.immediate;
    } else {
        d.target = static_cast<const mips::JTypeInstruction&>(instruction).target;
    }
    return d;
}

std::string formatInstruction(const DecodedInstruction& d, ALUOp operation, uint32_t pc) {
    if (d.format == mips::InstructionFormat::RType) {
        return formatRType({d.raw, d.opcode, d.rs, d.rt, d.rd, d.shamt, d.funct}, operation);
    }
    std::ostringstream out;
    if (d.format == mips::InstructionFormat::JType) {
        out << (d.opcode == 2 ? "j" : "jal") << " 0x" << std::hex
            << (((pc + 4u) & 0xf0000000u) | (d.target << 2));
    } else if (d.opcode == 4 || d.opcode == 5) {
        out << (d.opcode == 4 ? "beq" : "bne") << " $" << d.rs << ", $" << d.rt
            << ", " << signedImmediate(d.immediate);
    } else if (d.opcode == 0x23 || d.opcode == 0x2b) {
        out << (d.opcode == 0x23 ? "lw" : "sw") << " $" << d.rt << ", "
            << signedImmediate(d.immediate) << "($" << d.rs << ')';
    } else {
        out << (d.opcode == 8 ? "addi" : d.opcode == 12 ? "andi" : "ori")
            << " $" << d.rt << ", $" << d.rs << ", "
            << (d.opcode == 8 ? signedImmediate(d.immediate) : d.immediate);
    }
    return out.str();
}
} // namespace

// Assigned to: Zunain Nazir (R/I/J execution and control-flow integration).
ExecutionTrace SingleCycleCPU::execute(uint32_t word) {
    const auto instruction = decoder_.decode(word);
    ExecutionTrace trace{};
    trace.decoded = traceFields(word, *instruction);
    trace.control = control_.decode(*instruction);
    trace.operation = trace.control.aluOperation;
    trace.pcBefore = programCounter_.value();
    trace.pcAfter = control_.nextAddress(trace.pcBefore, *instruction, registers);
    const auto& d = trace.decoded;
    const auto& signals = trace.control;

    // A control transfer may reach the exact program end, but not arbitrary memory.
    // Validate before writing $ra or any other state.
    if ((signals.branch || signals.jump) && trace.pcAfter != instructions.endAddress()
        && !instructions.contains(trace.pcAfter)) {
        throw std::out_of_range("Control-flow target is outside the loaded program");
    }
    trace.assembly = formatInstruction(d, trace.operation, trace.pcBefore);

    if (signals.jump) {
        if (signals.link) {
            trace.destinationRegister = 31;
            trace.result = trace.pcBefore + 4u;
        }
    } else {
        trace.operandA = registers.read(d.rs);
        const uint32_t rtValue = registers.read(d.rt);
        trace.operandB = rtValue;
        if (signals.branch) {
            trace.zero = trace.operandA == rtValue;
            trace.branchTaken = d.opcode == 4 ? trace.zero : !trace.zero;
        } else {
            if (signals.aluSourceImmediate) {
                trace.operandB = d.opcode == 12 || d.opcode == 13
                    ? d.immediate : static_cast<uint32_t>(signedImmediate(d.immediate));
            }
            const auto result = aluEvaluate(trace.operation, trace.operandA, trace.operandB, d.shamt);
            trace.result = result.value;
            trace.zero = result.zero;
            trace.destinationRegister = signals.destinationIsRd ? d.rd : d.rt;
            if (signals.memoryRead || signals.memoryWrite) {
                trace.memoryAddress = result.value;
                trace.memoryValue = signals.memoryRead
                    ? dataMemory_.loadWord(trace.memoryAddress) : rtValue;
            }
            if (signals.memoryToRegister) trace.result = trace.memoryValue;
        }
    }

    // All other validation precedes a store; Memory validates all four bytes
    // before changing them. Validated register indices and next PC cannot fail here.
    if (signals.memoryWrite) dataMemory_.storeWord(trace.memoryAddress, trace.memoryValue);
    if (signals.registerWrite) registers.write(trace.destinationRegister, trace.result);
    trace.regWrite = signals.registerWrite && trace.destinationRegister != 0;
    programCounter_.set(trace.pcAfter);
    return trace;
}

ExecutionTrace SingleCycleCPU::stepRType(uint32_t word) {
    // Preserve the original direct-word API and its R-type-only validation.
    decodeRType(word);
    return execute(word);
}

std::string formatTrace(const ExecutionTrace& t) {
    std::ostringstream s;
    s << "FETCH       PC=0x" << std::hex << std::setw(8) << std::setfill('0') << t.pcBefore
      << " word=0x" << std::setw(8) << t.decoded.raw << std::dec << '\n'
      << "DECODE      " << t.assembly << "  opcode=" << t.decoded.opcode;
    if (t.decoded.format == mips::InstructionFormat::RType) {
        s << " rs=" << t.decoded.rs << " rt=" << t.decoded.rt
          << " rd=" << t.decoded.rd << " shamt=" << t.decoded.shamt
          << " funct=0x" << std::hex << t.decoded.funct << std::dec;
    } else if (t.decoded.format == mips::InstructionFormat::IType) {
        s << " rs=" << t.decoded.rs << " rt=" << t.decoded.rt
          << " immediate=0x" << std::hex << t.decoded.immediate << std::dec;
    } else {
        s << " targetField=0x" << std::hex << t.decoded.target << std::dec;
    }
    s << '\n' << "CONTROL     RegWrite=" << t.control.registerWrite
      << " RegDst=" << t.control.destinationIsRd << " ALUSrc=" << t.control.aluSourceImmediate
      << " MemRead=" << t.control.memoryRead << " MemWrite=" << t.control.memoryWrite
      << " MemToReg=" << t.control.memoryToRegister << " Branch=" << t.control.branch
      << " Jump=" << t.control.jump << " Link=" << t.control.link << '\n';
    if (t.control.branch) {
        s << "COMPARE     rs=" << t.operandA << " rt=" << t.operandB
          << " equal=" << t.zero << " taken=" << t.branchTaken << '\n';
    } else if (t.control.jump) {
        s << "JUMP        target=0x" << std::hex << t.pcAfter << std::dec << '\n';
    } else {
        s << "READ        rs=" << t.operandA << " ALU-right=" << t.operandB << '\n'
          << "EXECUTE     ALU=" << aluOpName(t.operation) << " result="
          << ((t.control.memoryRead || t.control.memoryWrite) ? t.memoryAddress : t.result)
          << " zero=" << t.zero << '\n';
    }
    if (t.control.memoryRead || t.control.memoryWrite) {
        s << "MEMORY      " << (t.control.memoryRead ? "load" : "store")
          << " address=0x" << std::hex << t.memoryAddress << " value=0x"
          << t.memoryValue << std::dec << '\n';
    }
    if (t.control.registerWrite) {
        s << "WRITE-BACK  " << (t.regWrite ? "regWrite=1" : "regWrite=0 ($zero protected)")
          << " destination=$" << t.destinationRegister << " value=" << t.result << '\n';
    } else {
        s << "WRITE-BACK  no register write\n";
    }
    s << "NEXT PC     0x" << std::hex << std::setw(8) << std::setfill('0') << t.pcAfter << '\n';
    return s.str();
}

void SingleCycleCPU::loadProgram(const std::vector<uint32_t>& words, uint32_t base) {
    instructions.load(words, base);
    programCounter_.set(base);
}

void SingleCycleCPU::loadProgramFile(const std::string& path, uint32_t base) {
    instructions.loadHexFile(path, base);
    programCounter_.set(base);
}

bool SingleCycleCPU::halted() const {
    return programCounter_.value() == instructions.endAddress();
}

ExecutionTrace SingleCycleCPU::step() {
    // Fetch fails without modifying registers or the PC.
    return execute(instructions.fetch(programCounter_.value()));
}

std::vector<ExecutionTrace> SingleCycleCPU::run(std::size_t maxInstructions) {
    std::vector<ExecutionTrace> traces;
    while (!halted()) {
        if (traces.size() == maxInstructions)
            throw std::runtime_error("Instruction limit reached before program end");
        traces.push_back(step());
    }
    return traces;
}
