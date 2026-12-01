#pragma once

#include <cstdint>
#include <istream>
#include <string>
#include <vector>
#include "mips/instruction_memory.h"

namespace mips {

// Two-pass assembler for the supported R/I/J subset, labels, .text and .globl.
// Branch numeric operands are signed word offsets; jump numbers are byte addresses.
std::vector<std::uint32_t> assemble(std::istream& source,
                                  std::uint32_t textBase = InstructionMemory::kTextBase);
std::vector<std::uint32_t> assembleFile(const std::string& path,
                                      std::uint32_t textBase = InstructionMemory::kTextBase);

} // namespace mips
