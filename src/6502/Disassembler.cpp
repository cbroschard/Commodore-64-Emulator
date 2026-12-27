// Copyright (c) 2025 Christopher Broschard
// All rights reserved.
//
// This source code is provided for personal, educational, and
// non-commercial use only. Redistribution, modification, or use
// of this code in whole or in part for any other purpose is
// strictly prohibited without the prior written consent of the author.
#include "6502/Disassembler.h"

Disassembler::Disassembler() = default;

Disassembler::~Disassembler() = default;

std::string Disassembler::disassembleAt(uint16_t pc, CPUBus& bus)
{
    uint8_t opcode = bus.peek(pc);
    const InstructionInfo& info = OPCODES[opcode];

    std::ostringstream out;

    // Address
    out << hexWord(pc) << "  ";

    // Raw bytes
    for (int i = 0; i < info.length; i++) {
        out << hexByte(bus.peek(pc + i)) << " ";
    }
    for (int i = info.length; i < 3; i++) {
        out << "   "; // padding
    }

    // Mnemonic
    out << " " << info.mnemonic << " ";

    // Operand
    out << formatOperand(info, pc, bus);

    return out.str();
}

std::string Disassembler::disassembleRange(uint16_t start, uint16_t end, uint16_t& lastPC, CPUBus& bus)
{
    std::ostringstream out;
    uint16_t pc = start;

    while (pc <= end)
    {
        uint8_t opcode = bus.peek(pc);
        const InstructionInfo& info = OPCODES[opcode];

        // Disassemble current instruction
        out << disassembleAt(pc, bus) << "\n";

        // Advance PC by instruction length
        uint16_t nextPC = pc + info.length;

        // Detect address wraparound or invalid instruction length.
        if (nextPC <= pc)
            break;

        pc = nextPC;
    }

    lastPC = pc;
    return out.str();
}

std::string Disassembler::formatOperand(const InstructionInfo& info, uint16_t pc, CPUBus& bus)
{
    std::ostringstream out;

    switch (info.mode) {
        case AddressingMode::Immediate:
            out << "#$" << hexByte(bus.peek(pc + 1));
            break;
        case AddressingMode::ZeroPage:
            out << "$" << hexByte(bus.peek(pc + 1));
            break;
        case AddressingMode::ZeroPageX:
            out << "$" << hexByte(bus.peek(pc + 1)) << ",X";
            break;
        case AddressingMode::ZeroPageY:
            out << "$" << hexByte(bus.peek(pc + 1)) << ",Y";
            break;
        case AddressingMode::Absolute:
            out << "$" << hexWord(bus.peek(pc + 1) | (bus.peek(pc + 2) << 8));
            break;
        case AddressingMode::AbsoluteX:
            out << "$" << hexWord(bus.peek(pc + 1) | (bus.peek(pc + 2) << 8)) << ",X";
            break;
        case AddressingMode::AbsoluteY:
            out << "$" << hexWord(bus.peek(pc + 1) | (bus.peek(pc + 2) << 8)) << ",Y";
            break;
        case AddressingMode::Indirect:
            out << "($" << hexWord(bus.peek(pc + 1) | (bus.peek(pc + 2) << 8)) << ")";
            break;
        case AddressingMode::IndirectX:
            out << "($" << hexByte(bus.peek(pc + 1)) << ",X)";
            break;
        case AddressingMode::IndirectY:
            out << "($" << hexByte(bus.peek(pc + 1)) << "),Y";
            break;
        case AddressingMode::Relative: {
            int8_t offset = static_cast<int8_t>(bus.peek(pc + 1));
            uint16_t target = pc + 2 + offset;
            out << "$" << hexWord(target);
            break;
        }
        case AddressingMode::Accumulator:
            out << "A";
            break;
        case AddressingMode::Implied:
            // no operand
            break;
        default:
            out << "???";
            break;
    }

    return out.str();
}

std::string Disassembler::hexByte(uint8_t value)
{
    std::ostringstream ss;
    ss << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << (int)value;
    return ss.str();
}

std::string Disassembler::hexWord(uint16_t value)
{
    std::ostringstream ss;
    ss << std::hex << std::uppercase << std::setw(4) << std::setfill('0') << value;
    return ss.str();
}
