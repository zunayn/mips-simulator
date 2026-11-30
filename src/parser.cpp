// Assigned to: Timothy Sparks.
#include "mips/parser.h"
#include "mips/assembler.h"

namespace mips {

std::vector<std::uint32_t> InstructionParser::parse(std::istream& assembly) const {
    return assemble(assembly);
}

} // namespace mips
