#include "mips/assembler.h"

#include "mips/decoder.h"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace mips {
namespace {

struct RTypeOperation {
    unsigned function;
    bool shift;
};

const std::unordered_map<std::string, RTypeOperation> kOperations = {
    {"add",  {0x20, false}}, {"addu", {0x21, false}},
    {"sub",  {0x22, false}}, {"subu", {0x23, false}},
    {"and",  {0x24, false}}, {"or",   {0x25, false}},
    {"xor",  {0x26, false}}, {"nor",  {0x27, false}},
    {"slt",  {0x2a, false}}, {"sltu", {0x2b, false}},
    {"sll",  {0x00, true}},  {"srl",  {0x02, true}},
    {"sra",  {0x03, true}}
};

const std::unordered_map<std::string, unsigned> kRegisterAliases = {
    {"zero", 0}, {"at", 1},
    {"v0", 2}, {"v1", 3},
    {"a0", 4}, {"a1", 5}, {"a2", 6}, {"a3", 7},
    {"t0", 8}, {"t1", 9}, {"t2", 10}, {"t3", 11},
    {"t4", 12}, {"t5", 13}, {"t6", 14}, {"t7", 15},
    {"s0", 16}, {"s1", 17}, {"s2", 18}, {"s3", 19},
    {"s4", 20}, {"s5", 21}, {"s6", 22}, {"s7", 23},
    {"t8", 24}, {"t9", 25}, {"k0", 26}, {"k1", 27},
    {"gp", 28}, {"sp", 29}, {"fp", 30}, {"s8", 30}, {"ra", 31}
};

std::string trim(const std::string& value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string lowercase(std::string value) {
    for (char& ch : value)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return value;
}

[[noreturn]] void invalidLine(unsigned lineNumber, const std::string& reason) {
    throw std::invalid_argument("Assembly line " + std::to_string(lineNumber)
                                + ": " + reason);
}

std::vector<std::string> splitOperands(const std::string& text, unsigned lineNumber) {
    std::vector<std::string> operands;
    if (text.empty()) return operands;

    std::size_t start = 0;
    while (true) {
        const auto comma = text.find(',', start);
        const auto operand = trim(text.substr(start, comma - start));
        if (operand.empty()) invalidLine(lineNumber, "empty operand");
        operands.push_back(operand);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return operands;
}

unsigned parseRegister(const std::string& operand, unsigned lineNumber) {
    if (operand.size() < 2 || operand[0] != '$')
        invalidLine(lineNumber, "expected a register such as $t0 or $8");

    const std::string name = lowercase(operand.substr(1));
    const auto alias = kRegisterAliases.find(name);
    if (alias != kRegisterAliases.end()) return alias->second;

    if (name.empty()) invalidLine(lineNumber, "missing register name");
    unsigned index = 0;
    for (char digit : name) {
        if (digit < '0' || digit > '9' || index > 3)
            invalidLine(lineNumber, "unknown or out-of-range register '" + operand + "'");
        index = index * 10 + static_cast<unsigned>(digit - '0');
        if (index > 31)
            invalidLine(lineNumber, "unknown or out-of-range register '" + operand + "'");
    }
    return index;
}

unsigned parseShiftAmount(const std::string& operand, unsigned lineNumber) {
    unsigned amount = 0;
    if (operand.empty())
        invalidLine(lineNumber, "shift amount must be a decimal value from 0 to 31");
    for (char digit : operand) {
        if (digit < '0' || digit > '9' || amount > 3)
            invalidLine(lineNumber, "shift amount must be a decimal value from 0 to 31");
        amount = amount * 10 + static_cast<unsigned>(digit - '0');
        if (amount > 31)
            invalidLine(lineNumber, "shift amount must be a decimal value from 0 to 31");
    }
    return amount;
}

bool validLabel(const std::string& name) {
    if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name[0])) || name[0] == '_'))
        return false;
    for (unsigned char ch : name)
        if (!(std::isalnum(ch) || ch == '_')) return false;
    return true;
}

std::int64_t number(const std::string& token, unsigned line) {
    if (token.empty()) invalidLine(line, "expected an integer");
    std::size_t digits = token[0] == '-' || token[0] == '+' ? 1 : 0;
    const bool hex = token.substr(digits, 2) == "0x" || token.substr(digits, 2) == "0X";
    if (hex) digits += 2;
    if (digits == token.size()) invalidLine(line, "invalid integer '" + token + "'");
    for (std::size_t n = digits; n < token.size(); ++n) {
        const auto ch = static_cast<unsigned char>(token[n]);
        if (!(hex ? std::isxdigit(ch) : std::isdigit(ch)))
            invalidLine(line, "invalid integer '" + token + "'");
    }
    try {
        return std::stoll(token, nullptr, hex ? 16 : 10);
    } catch (const std::exception&) {
        invalidLine(line, "integer out of range '" + token + "'");
    }
}

std::int64_t boundedNumber(const std::string& token, std::int64_t low,
                           std::int64_t high, unsigned line) {
    const auto value = number(token, line);
    if (value < low || value > high) invalidLine(line, "operand out of range '" + token + "'");
    return value;
}

} // namespace

std::vector<std::uint32_t> assemble(std::istream& source, std::uint32_t textBase) {
    if (textBase % 4 != 0) throw std::invalid_argument("Assembly text base must be word aligned");
    struct SourceLine { std::string text; unsigned line; std::uint32_t address; };
    std::vector<SourceLine> pending;
    std::unordered_map<std::string, std::uint32_t> labels;
    std::vector<std::pair<std::string, unsigned>> globals;
    std::uint64_t address = textBase;
    std::string line;
    unsigned lineNumber = 0;

    // Pass one records addresses, including labels referenced before their definitions.
    while (std::getline(source, line)) {
        ++lineNumber;
        const auto comment = line.find('#');
        if (comment != std::string::npos) line.erase(comment);
        line = trim(line);
        while (line.find(':') != std::string::npos) {
            const auto colon = line.find(':');
            const auto label = trim(line.substr(0, colon));
            if (!validLabel(label)) invalidLine(lineNumber, "invalid label '" + label + "'");
            if (!labels.emplace(label, static_cast<std::uint32_t>(address)).second)
                invalidLine(lineNumber, "duplicate label '" + label + "'");
            line = trim(line.substr(colon + 1));
        }
        if (line.empty() || lowercase(line) == ".text") continue;
        const auto separator = line.find_first_of(" \t");
        const auto directive = lowercase(line.substr(0, separator));
        if (directive == ".globl") {
            const auto label = separator == std::string::npos ? "" : trim(line.substr(separator + 1));
            if (!validLabel(label)) invalidLine(lineNumber, ".globl requires one label");
            globals.emplace_back(label, lineNumber);
            continue;
        }
        if (line[0] == '.') invalidLine(lineNumber, "unsupported directive");
        if (address + 4 > UINT32_MAX) invalidLine(lineNumber, "program exceeds 32-bit address space");
        pending.push_back({line, lineNumber, static_cast<std::uint32_t>(address)});
        address += 4;
    }
    if (source.bad()) throw std::runtime_error("Error reading assembly source");
    for (const auto& global : globals)
        if (!labels.count(global.first)) invalidLine(global.second, "undefined global label '" + global.first + "'");

    std::vector<std::uint32_t> words;
    words.reserve(pending.size());
    for (const auto& entry : pending) {
        const auto separator = entry.text.find_first_of(" \t\r\n");
        const std::string mnemonic = lowercase(entry.text.substr(0, separator));
        const auto operandText = separator == std::string::npos ? std::string{} : trim(entry.text.substr(separator + 1));
        const auto operands = splitOperands(operandText, entry.line);
        const auto requireCount = [&](std::size_t count) {
            if (operands.size() != count)
                invalidLine(entry.line, mnemonic + " requires " + std::to_string(count) + " operands");
        };
        if (mnemonic == "nop") {
            requireCount(0);
            words.push_back(0);
            continue;
        }
        const auto operation = kOperations.find(mnemonic);
        if (operation != kOperations.end()) {
            requireCount(3);
            const unsigned rd = parseRegister(operands[0], entry.line);
            const unsigned rs = operation->second.shift ? 0 : parseRegister(operands[1], entry.line);
            const unsigned rt = parseRegister(operands[operation->second.shift ? 1 : 2], entry.line);
            const unsigned shift = operation->second.shift ? parseShiftAmount(operands[2], entry.line) : 0;
            words.push_back(encodeRType(rs, rt, rd, shift, operation->second.function));
            continue;
        }
        if (mnemonic == "j" || mnemonic == "jal") {
            requireCount(1);
            std::int64_t target;
            const auto label = labels.find(operands[0]);
            if (label != labels.end()) target = label->second;
            else if (validLabel(operands[0])) invalidLine(entry.line, "unknown label '" + operands[0] + "'");
            else target = boundedNumber(operands[0], 0, UINT32_MAX, entry.line);
            if (target % 4 != 0) invalidLine(entry.line, "jump target must be word aligned");
            if ((static_cast<std::uint32_t>(target) & 0xf0000000u) != ((entry.address + 4u) & 0xf0000000u))
                invalidLine(entry.line, "jump target is outside the PC + 4 region");
            const std::uint32_t opcode = mnemonic == "j" ? 2u : 3u;
            words.push_back((opcode << 26) | ((static_cast<std::uint32_t>(target) >> 2) & 0x03ffffffu));
            continue;
        }
        std::uint32_t opcode = 0;
        unsigned rs = 0, rt = 0;
        std::int64_t immediate = 0;
        if (mnemonic == "beq" || mnemonic == "bne") {
            requireCount(3);
            opcode = mnemonic == "beq" ? 4 : 5;
            rs = parseRegister(operands[0], entry.line);
            rt = parseRegister(operands[1], entry.line);
            const auto label = labels.find(operands[2]);
            if (label != labels.end())
                immediate = (static_cast<std::int64_t>(label->second) - (static_cast<std::int64_t>(entry.address) + 4)) / 4;
            else if (validLabel(operands[2])) invalidLine(entry.line, "unknown label '" + operands[2] + "'");
            else immediate = number(operands[2], entry.line);
            if (immediate < -32768 || immediate > 32767) invalidLine(entry.line, "branch offset exceeds signed 16-bit range");
        } else if (mnemonic == "addi" || mnemonic == "andi" || mnemonic == "ori") {
            requireCount(3);
            opcode = mnemonic == "addi" ? 8 : mnemonic == "andi" ? 12 : 13;
            rt = parseRegister(operands[0], entry.line);
            rs = parseRegister(operands[1], entry.line);
            immediate = boundedNumber(operands[2], opcode == 8 ? -32768 : 0, opcode == 8 ? 32767 : 65535, entry.line);
        } else if (mnemonic == "lw" || mnemonic == "sw") {
            requireCount(2);
            opcode = mnemonic == "lw" ? 0x23 : 0x2b;
            rt = parseRegister(operands[0], entry.line);
            const auto& memory = operands[1];
            const auto open = memory.find('(');
            const auto close = memory.find(')');
            if (open == std::string::npos || close != memory.size() - 1 || close <= open)
                invalidLine(entry.line, "expected offset(baseRegister)");
            immediate = boundedNumber(trim(memory.substr(0, open)), -32768, 32767, entry.line);
            rs = parseRegister(trim(memory.substr(open + 1, close - open - 1)), entry.line);
        } else {
            invalidLine(entry.line, "unsupported instruction '" + mnemonic + "'");
        }
        words.push_back((opcode << 26) | (static_cast<std::uint32_t>(rs) << 21)
                        | (static_cast<std::uint32_t>(rt) << 16)
                        | (static_cast<std::uint32_t>(immediate) & 0xffffu));
    }
    return words;
}

std::vector<std::uint32_t> assembleFile(const std::string& path, std::uint32_t textBase) {
    std::ifstream source(path);
    if (!source) throw std::runtime_error("Cannot open assembly file: " + path);
    return assemble(source, textBase);
}

} // namespace mips
