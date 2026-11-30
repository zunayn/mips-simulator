#include "mips/assembler.h"
#include "mips/decoder.h"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

int main() {
    unsigned checks = 0;
    auto check = [&](bool passed, const std::string& label) {
        ++checks;
        if (!passed) throw std::runtime_error("FAILED: " + label);
    };
    auto rejects = [&](const std::string& text, const std::string& label) {
        std::istringstream source(text);
        bool failedWithLineNumber = false;
        try {
            mips::assemble(source);
        } catch (const std::invalid_argument& error) {
            failedWithLineNumber = std::string(error.what()).find("Assembly line 1:")
                                 != std::string::npos;
        }
        check(failedWithLineNumber, label);
    };

    std::istringstream source(
        "# comment\n"
        "add $t0, $t1, $t2 # aliases\n"
        "SLL $13, $11, 2\n"
        "subu $8, $9, $10\n"
        "nop\n");
    const auto words = mips::assemble(source);
    check(words == std::vector<std::uint32_t>{
        encodeRType(9, 10, 8, 0, 0x20),
        encodeRType(0, 11, 13, 2, 0x00),
        encodeRType(9, 10, 8, 0, 0x23),
        0u
    }, "assemble R-type instructions, aliases, shifts, comments, and nop");

    rejects("li $t0, 1\n", "reject unsupported pseudo-instruction");
    rejects("add $t0, $t1\n", "reject wrong operand count");
    rejects("add $t0 $t1, $t2\n", "require comma-separated operands");
    rejects("add $t0, $t1, $32\n", "reject invalid register");
    rejects("sll $t0, $t1, 32\n", "reject out-of-range shift amount");
    rejects("nop $zero\n", "reject operands to nop");

    std::istringstream mixed(
        ".text\n.globl start\nstart: addi $t0, $zero, -1\n"
        "andi $t1, $t0, 0xffff\nori $t2, $zero, 0x8000\n"
        "sw $t1, 4($zero)\nlw $s0, 4($zero)\n"
        "beq $s0, $t1, done\nbne $t0, $zero, start\nj done\njal start\ndone:\n");
    check(mips::assemble(mixed) == std::vector<std::uint32_t>{
        0x2008ffffu, 0x3109ffffu, 0x340a8000u, 0xac090004u, 0x8c100004u,
        0x12090003u, 0x1500fff9u, 0x08100009u, 0x0c100000u
    }, "known R/I/J encodings and forward/backward label addresses");
    std::istringstream relocated("j finish\nnop\nfinish: nop\n");
    check(mips::assemble(relocated, 0x1000u)[0] == 0x08000402u, "custom assembly text base");
    std::istringstream boundary("j next\nnext: nop\n");
    check(mips::assemble(boundary, 0x0ffffffcu)[0] == 0x08000000u,
          "jump encoding uses region of PC plus four");
    std::istringstream numbers("addi $t0,$zero,-0x8000\nbeq $0,$0,-1\nj 0x00400000\n");
    check(mips::assemble(numbers) == std::vector<std::uint32_t>{0x20088000u,0x1000ffffu,0x08100000u},
          "signed hexadecimal, numeric branch offset, and numeric jump address");
    for (const auto* invalid : {
            "addi $t0,$zero,32768", "addi $t0,$zero,-32769", "addi $t0,$zero,0xffff",
            "andi $t0,$zero,-1", "ori $t0,$zero,65536", "addi $t0,$zero,1junk",
            "sw $t0,32768($zero)", "lw $t0,0($zero)junk", "lw $t0,($zero)",
            "beq $0,$0,32768", "bne $0,$0,-32769", "j 3", "j 0x10000000",
            "beq $0,$0,missing", "j missing", "again: again: nop", "bad-label: nop",
            ".data", ".text 0x1000", ".globl missing", "addi $t0,$zero,+"}) {
        rejects(invalid, std::string("invalid input: ") + invalid);
    }
    std::istringstream crossRegion("here: nop\nj here\n");
    bool rejected = false;
    try { mips::assemble(crossRegion, 0x0ffffff8u); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "label jump cannot cross PC plus four region");
    std::string distant = "beq $0,$0,far\n";
    for (int n = 0; n < 32768; ++n) distant += "nop\n";
    distant += "far:\n";
    rejects(distant, "forward label outside signed branch range");
    std::istringstream tooLarge("nop\n");
    rejected = false;
    try { mips::assemble(tooLarge, 0xfffffffcu); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "program end must fit address space");

    std::cout << "All " << checks << " assembler checks passed.\n";
}
