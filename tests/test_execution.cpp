// Assigned to: Zunain Nazir (control flow and component integration).
#include "mips/assembler.h"
#include "mips/cpu.h"
#include "mips/parser.h"

#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>

int main() {
    unsigned checks = 0;
    const auto check = [&](bool condition, const std::string& label) {
        ++checks;
        if (!condition) throw std::runtime_error("Failed: " + label);
    };
    const auto rejects = [&](const std::function<void()>& action, const std::string& label) {
        bool rejected = false;
        try { action(); } catch (const std::exception&) { rejected = true; }
        check(rejected, label);
    };
    const auto load = [](SingleCycleCPU& cpu, const std::string& source, uint32_t base = 0x00400000u) {
        std::istringstream input(source);
        cpu.loadProgram(mips::assemble(input, base), base);
    };
    SingleCycleCPU cpu;
    load(cpu,
         ".text\n.globl main\nmain: addi $t0,$zero,3\naddi $t1,$zero,0\n"
         "loop: add $t1,$t1,$t0\naddi $t0,$t0,-1\nbne $t0,$zero,loop\n"
         "sw $t1,0($zero)\nlw $s0,0($zero)\nbeq $s0,$t1,equal\n"
         "addi $s1,$zero,99\nequal: jal linked\naddi $s1,$zero,88\n"
         "linked: ori $s2,$zero,0xffff\nandi $s3,$s2,0xff\nj done\n"
         "addi $s1,$zero,77\ndone:\n");
    const auto traces = cpu.run();
    check(traces.size() == 18 && cpu.pc() == 0x0040003cu && cpu.halted(), "mixed program execution and end label");
    check(cpu.registers.read(8) == 0 && cpu.registers.read(9) == 6, "backward loop computes 3+2+1");
    check(cpu.dataMemory().loadWord(0) == 6 && cpu.registers.read(16) == 6, "store/load integration");
    check(cpu.registers.read(17) == 0, "taken branch and jumps skip instructions with no delay slot");
    check(cpu.registers.read(31) == 0x00400028u, "JAL saves PC plus four");
    check(cpu.registers.read(18) == 65535 && cpu.registers.read(19) == 255, "logical immediate zero extension");
    check(traces[4].branchTaken && traces[7].branchTaken && !traces[10].branchTaken, "loop branch outcomes");
    check(traces[13].branchTaken && !traces[13].regWrite, "BEQ selects target without writeback");
    check(traces[14].destinationRegister == 31 && traces[14].control.link, "link trace destination");
    check(formatTrace(traces[13]).find("COMPARE") != std::string::npos
          && formatTrace(traces[13]).find("EXECUTE     ALU") == std::string::npos,
          "branch trace describes comparison rather than arithmetic writeback");
    check(formatTrace(traces[14]).find("destination=$31") != std::string::npos
          && formatTrace(traces[17]).find("no register write") != std::string::npos, "jump traces distinguish J and JAL");
    check(formatTrace(traces[11]).find("MEMORY      store address=0x0 value=0x6") != std::string::npos,
          "memory trace includes effective address and value");

    SingleCycleCPU untaken;
    load(untaken,"addi $t0,$zero,1\nbeq $t0,$zero,done\nbne $t0,$t0,done\naddi $s0,$zero,9\ndone:\n");
    check(untaken.run().size() == 4 && untaken.registers.read(16) == 9, "untaken BEQ and BNE continue sequentially");
    load(untaken,"addi $t0,$zero,-1\naddi $zero,$t0,5\n");
    untaken.run();
    check(untaken.registers.read(8) == 0xffffffffu && untaken.registers.read(0) == 0, "signed immediate and zero-register writes");

    SingleCycleCPU memory;
    load(memory,"addi $t0,$zero,42\naddi $t1,$zero,4\nsw $t0,-4($t1)\nlw $s0,-4($t1)\n");
    memory.run();
    check(memory.registers.read(16) == 42, "negative memory offset");
    memory.registers.write(9,0xfffffffcu);
    load(memory,"sw $t0,4($t1)\nlw $s1,0($zero)\n");
    memory.run();
    check(memory.registers.read(17) == 42, "effective address addition wraps without signed overflow");
    load(memory,"sw $zero,2($zero)\n");
    rejects([&]{memory.step();}, "misaligned store");
    check(memory.pc() == 0x00400000u && memory.dataMemory().loadWord(0) == 42, "failed store leaves PC and memory intact");
    load(memory,"lw $zero,2($zero)\n");
    rejects([&]{memory.step();}, "load into zero still validates memory access");
    check(memory.pc() == 0x00400000u && memory.registers.read(0) == 0, "failed zero-register load preserves state");
    memory.registers.write(9,65536);
    load(memory,"lw $t0,0($t1)\n");
    rejects([&]{memory.step();}, "load beyond data memory");
    check(memory.registers.read(8) == 42 && memory.pc() == 0x00400000u, "failed load preserves destination and PC");
    memory.registers.write(9,65532);
    load(memory,"sw $t0,0($t1)\nlw $s0,0($t1)\n");
    memory.run();
    check(memory.dataMemory().loadWord(65532) == 42, "last data-memory word accessible");

    SingleCycleCPU invalid;
    invalid.registers.write(31,123);
    load(invalid,"jal 0\n");
    rejects([&]{invalid.step();}, "JAL target outside program");
    check(invalid.pc() == 0x00400000u && invalid.registers.read(31) == 123, "invalid jump cannot modify link register");
    load(invalid,"beq $zero,$zero,32767\n");
    rejects([&]{invalid.step();}, "taken branch outside program");
    check(invalid.pc() == 0x00400000u, "invalid branch preserves PC");
    invalid.registers.write(8,1);
    load(invalid,"beq $t0,$zero,32767\n");
    check(invalid.run().size() == 1 && invalid.halted(), "untaken branch does not validate unused target");
    load(invalid,"forever: j forever\n");
    rejects([&]{invalid.run(3);}, "loop respects execution limit");
    check(invalid.pc() == 0x00400000u, "loop stops at instruction limit without advancing spuriously");
    invalid.registers.write(8,0x7fffffffu);
    invalid.registers.write(9,77);
    load(invalid,"addi $t1,$t0,1\n");
    rejects([&]{invalid.step();}, "ADDI signed overflow");
    check(invalid.registers.read(9) == 77 && invalid.pc() == 0x00400000u, "ADDI overflow is atomic");
    load(invalid,"addi $zero,$t0,1\n");
    rejects([&]{invalid.step();}, "ADDI into zero still checks overflow");

    SingleCycleCPU relocated;
    load(relocated,"j target\naddi $t0,$zero,99\ntarget: jal end\nend:\n",0x1000u);
    check(relocated.run().size() == 2 && relocated.pc() == 0x100cu
          && relocated.registers.read(31) == 0x100cu && relocated.registers.read(8) == 0,
          "control flow uses custom text base and can jump to exact end");

    mips::InstructionDecoder decoder;
    const auto decoded = decoder.decode(0x2008ffffu);
    const auto* immediate = dynamic_cast<const mips::ITypeInstruction*>(decoded.get());
    check(immediate && immediate->rs == 0 && immediate->rt == 8 && immediate->immediate == 0xffffu,
          "decoder preserves raw immediate bits");
    const auto jump = decoder.decode(0x0c100003u);
    const auto* target = dynamic_cast<const mips::JTypeInstruction*>(jump.get());
    check(target && target->opcode == 3 && target->target == 0x00100003u, "decoder extracts J fields");
    rejects([&]{decoder.decode(0xffffffffu);}, "decoder rejects unsupported opcode");
    mips::InstructionParser parser;
    std::istringstream text("addi $t0,$zero,5\n");
    check(parser.parse(text) == std::vector<std::uint32_t>{0x20080005u}, "main parser interface delegates to assembler");
    std::cout << "All " << checks << " R/I/J execution checks passed.\n";
}
