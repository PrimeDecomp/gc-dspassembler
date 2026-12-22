// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/InstructionSet.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <format>
#include <ranges>
#include <utility>

namespace dsp {
namespace {

// Operand classes. The letter names the operand's bits in the pattern.
constexpr SOperand reg(char f) { return {EOperandKind::Register, f, 0}; }
constexpr SOperand ar(char f) { return {EOperandKind::Register, f, kR_AR0}; }
constexpr SOperand ix(char f) { return {EOperandKind::Register, f, kR_IX0}; }
constexpr SOperand at(char f) { return {EOperandKind::Indirect, f, kR_AR0}; }
constexpr SOperand acc(char f) { return {EOperandKind::Register, f, kR_ACC0}; }
constexpr SOperand ach(char f) { return {EOperandKind::Register, f, kR_AC0H}; }
constexpr SOperand acl(char f) { return {EOperandKind::Register, f, kR_AC0L}; }
constexpr SOperand acm(char f) { return {EOperandKind::Register, f, kR_AC0M}; }
constexpr SOperand aclm(char f) { return {EOperandKind::Register, f, kR_AC0L}; } // $acN.l or $acN.m
constexpr SOperand ax(char f) { return {EOperandKind::Register, f, kR_AX0}; }
constexpr SOperand axl(char f) { return {EOperandKind::Register, f, kR_AX0L}; }
constexpr SOperand axh(char f) { return {EOperandKind::Register, f, kR_AX0H}; }
constexpr SOperand axany(char f) {
  return {EOperandKind::Register, f, kR_AX0L};
} // any part of either $ax
constexpr SOperand ax0lh(char f) {
  return {EOperandKind::Register, f, kR_AX0L, 2};
} // $ax0.l or $ax0.h
constexpr SOperand ax1lh(char f) {
  return {EOperandKind::Register, f, kR_AX1L, 2};
} // $ax1.l or $ax1.h
constexpr SOperand otheracc(char f) { return {EOperandKind::Other, f, kR_ACC0}; }
constexpr SOperand otheracm(char f) { return {EOperandKind::Other, f, kR_AC0M}; }
constexpr SOperand imm(char f) { return {EOperandKind::Immediate, f}; }
constexpr SOperand count(char f) { return {EOperandKind::Shift, f}; }
constexpr SOperand mem(char f) { return {EOperandKind::Address, f}; }
constexpr SOperand val(char f) { return {EOperandKind::Value, f}; }
constexpr SOperand imm16{EOperandKind::Immediate};
constexpr SOperand mem16{EOperandKind::Address};
constexpr SOperand target{EOperandKind::Target};

// Patterns have one character per bit, high bit first: 0 and 1 identify the instruction, letters
// are operands, x is the parallel operation and - is ignored by the hardware.
SOpcode Make(std::string name, std::string_view pattern, std::vector< SOperand > operands = {}) {
  SOpcode op{.mName = std::move(name), .mOperands = std::move(operands)};
  unsigned bit = 0;
  for (const char c : pattern | std::views::reverse) {
    if (c == ' ') {
      continue;
    }

    const u16 flag = static_cast< u16 >(1u << bit++);
    if (c == '0' || c == '1') {
      op.mMask |= flag;
    }

    if (c == '1') {
      op.mOpcode |= flag;
    }

    if (c == 'x') {
      op.mExtMask |= flag;
    }
  }

  for (SOperand& o : op.mOperands) {
    if (!o.mField) {
      op.mSize = 2;
      continue;
    }

    u16 bits = 0;
    bit = 0;
    for (const char c : pattern | std::views::reverse) {
      if (c == ' ') {
        continue;
      }

      if (c == o.mField) {
        bits |= static_cast< u16 >(1u << bit);
      }

      ++bit;
    }

    assert(bits != 0);
    o.mShift = static_cast< u8 >(std::countr_zero(bits));
    o.mWidth = static_cast< u8 >(std::popcount(bits));
  }

  return op;
}

std::vector< SOpcode > BuildOps() {
  std::vector< SOpcode > ops{
      Make("NOP", "0000 0000 0000 00--"),
      Make("DAR", "0000 0000 0000 01dd", {ar('d')}),
      Make("IAR", "0000 0000 0000 10dd", {ar('d')}),
      Make("SUBARN", "0000 0000 0000 11dd", {ar('d')}),
      Make("ADDARN", "0000 0000 0001 ssdd", {ar('d'), ix('s')}),
      Make("HALT", "0000 0000 0010 0001"),

      Make("LOOP", "0000 0000 010r rrrr", {reg('r')}),
      Make("BLOOP", "0000 0000 011r rrrr", {reg('r'), target}),
      Make("LOOPI", "0001 0000 iiii iiii", {imm('i')}),
      Make("BLOOPI", "0001 0001 iiii iiii", {imm('i'), target}),

      Make("LRI", "0000 0000 100d dddd", {reg('d'), imm16}),
      Make("LR", "0000 0000 110d dddd", {reg('d'), mem16}),
      Make("SR", "0000 0000 111s ssss", {mem16, reg('s')}),
      Make("SI", "0001 0110 mmmm mmmm", {mem('m'), imm16}),
      Make("MRR", "0001 11dd ddds ssss", {reg('d'), reg('s')}),

      Make("ADDI", "0000 001d 0000 0000", {acm('d'), imm16}),
      Make("XORI", "0000 001d 0010 0000", {acm('d'), imm16}),
      Make("ANDI", "0000 001d 0100 0000", {acm('d'), imm16}),
      Make("ORI", "0000 001d 0110 0000", {acm('d'), imm16}),
      Make("CMPI", "0000 001d 1000 0000", {acm('d'), imm16}),
      Make("ANDF", "0000 001d 1010 0000", {acm('d'), imm16}),
      Make("ANDCF", "0000 001d 1100 0000", {acm('d'), imm16}),
      Make("ADDIS", "0000 010d iiii iiii", {acm('d'), imm('i')}),
      Make("CMPIS", "0000 011d iiii iiii", {acm('d'), imm('i')}),
      Make("LRIS", "0000 1ddd iiii iiii", {axany('d'), imm('i')}),

      Make("ILRR", "0000 001d 0001 00ss", {acm('d'), at('s')}),
      Make("ILRRD", "0000 001d 0001 01ss", {acm('d'), at('s')}),
      Make("ILRRI", "0000 001d 0001 10ss", {acm('d'), at('s')}),
      Make("ILRRN", "0000 001d 0001 11ss", {acm('d'), at('s')}),

      Make("SBCLR", "0001 0010 ---- -iii", {imm('i')}),
      Make("SBSET", "0001 0011 ---- -iii", {imm('i')}),

      Make("LSL", "0001 010r 00ii iiii", {acc('r'), count('i')}),
      Make("LSR", "0001 010r 01ii iiii", {acc('r'), count('i')}),
      Make("ASL", "0001 010r 10ii iiii", {acc('r'), count('i')}),
      Make("ASR", "0001 010r 11ii iiii", {acc('r'), count('i')}),
      Make("LSRN", "0000 0010 1100 1010"),
      Make("ASRN", "0000 0010 1100 1011"),

      Make("LRR", "0001 1000 0ssd dddd", {reg('d'), at('s')}),
      Make("LRRD", "0001 1000 1ssd dddd", {reg('d'), at('s')}),
      Make("LRRI", "0001 1001 0ssd dddd", {reg('d'), at('s')}),
      Make("LRRN", "0001 1001 1ssd dddd", {reg('d'), at('s')}),
      Make("SRR", "0001 1010 0dds ssss", {at('d'), reg('s')}),
      Make("SRRD", "0001 1010 1dds ssss", {at('d'), reg('s')}),
      Make("SRRI", "0001 1011 0dds ssss", {at('d'), reg('s')}),
      Make("SRRN", "0001 1011 1dds ssss", {at('d'), reg('s')}),

      Make("LRS", "0010 0ddd mmmm mmmm", {axany('d'), mem('m')}),
      Make("SRSH", "0010 100s mmmm mmmm", {mem('m'), ach('s')}),
      Make("SRS", "0010 11ss mmmm mmmm", {mem('m'), aclm('s')}),

      Make("XORR", "0011 00sd 0xxx xxxx", {acm('d'), axh('s')}),
      Make("ANDR", "0011 01sd 0xxx xxxx", {acm('d'), axh('s')}),
      Make("ORR", "0011 10sd 0xxx xxxx", {acm('d'), axh('s')}),
      Make("ANDC", "0011 110d 0xxx xxxx", {acm('d'), otheracm('d')}),
      Make("ORC", "0011 111d 0xxx xxxx", {acm('d'), otheracm('d')}),
      Make("XORC", "0011 000d 1xxx xxxx", {acm('d'), otheracm('d')}),
      Make("NOT", "0011 001d 1xxx xxxx", {acm('d')}),
      Make("LSRNRX", "0011 01sd 1xxx xxxx", {acc('d'), axh('s')}),
      Make("ASRNRX", "0011 10sd 1xxx xxxx", {acc('d'), axh('s')}),
      Make("LSRNR", "0011 110d 1xxx xxxx", {acc('d'), otheracm('d')}),
      Make("ASRNR", "0011 111d 1xxx xxxx", {acc('d'), otheracm('d')}),

      Make("ADDR", "0100 0ssd xxxx xxxx", {acc('d'), axany('s')}),
      Make("ADDAX", "0100 10sd xxxx xxxx", {acc('d'), ax('s')}),
      Make("ADD", "0100 110d xxxx xxxx", {acc('d'), otheracc('d')}),
      Make("ADDP", "0100 111d xxxx xxxx", {acc('d')}),
      Make("SUBR", "0101 0ssd xxxx xxxx", {acc('d'), axany('s')}),
      Make("SUBAX", "0101 10sd xxxx xxxx", {acc('d'), ax('s')}),
      Make("SUB", "0101 110d xxxx xxxx", {acc('d'), otheracc('d')}),
      Make("SUBP", "0101 111d xxxx xxxx", {acc('d')}),
      Make("MOVR", "0110 0ssd xxxx xxxx", {acc('d'), axany('s')}),
      Make("MOVAX", "0110 10sd xxxx xxxx", {acc('d'), ax('s')}),
      Make("MOV", "0110 110d xxxx xxxx", {acc('d'), otheracc('d')}),
      Make("MOVP", "0110 111d xxxx xxxx", {acc('d')}),
      Make("ADDAXL", "0111 00sd xxxx xxxx", {acc('d'), axl('s')}),
      Make("INCM", "0111 010d xxxx xxxx", {acm('d')}),
      Make("INC", "0111 011d xxxx xxxx", {acc('d')}),
      Make("DECM", "0111 100d xxxx xxxx", {acm('d')}),
      Make("DEC", "0111 101d xxxx xxxx", {acc('d')}),
      Make("NEG", "0111 110d xxxx xxxx", {acc('d')}),
      Make("MOVNP", "0111 111d xxxx xxxx", {acc('d')}),

      Make("NX", "1000 -000 xxxx xxxx"),
      Make("CLR", "1000 r001 xxxx xxxx", {acc('r')}),
      Make("CMP", "1000 0010 xxxx xxxx"),
      Make("MULAXH", "1000 0011 xxxx xxxx"),
      Make("CLRP", "1000 0100 xxxx xxxx"),
      Make("TSTPROD", "1000 0101 xxxx xxxx"),
      Make("TSTAXH", "1000 011r xxxx xxxx", {axh('r')}),
      Make("M2", "1000 1010 xxxx xxxx"),
      Make("M0", "1000 1011 xxxx xxxx"),
      Make("CLR15", "1000 1100 xxxx xxxx"),
      Make("SET15", "1000 1101 xxxx xxxx"),
      Make("SET16", "1000 1110 xxxx xxxx"),
      Make("SET40", "1000 1111 xxxx xxxx"),

      Make("MUL", "1001 s000 xxxx xxxx", {axl('s'), axh('s')}),
      Make("ASR16", "1001 r001 xxxx xxxx", {acc('r')}),
      Make("MULMVZ", "1001 s01r xxxx xxxx", {axl('s'), axh('s'), acc('r')}),
      Make("MULAC", "1001 s10r xxxx xxxx", {axl('s'), axh('s'), acc('r')}),
      Make("MULMV", "1001 s11r xxxx xxxx", {axl('s'), axh('s'), acc('r')}),

      Make("MULX", "101s t000 xxxx xxxx", {ax0lh('s'), ax1lh('t')}),
      Make("ABS", "1010 r001 xxxx xxxx", {acc('r')}),
      Make("TST", "1011 r001 xxxx xxxx", {acc('r')}),
      Make("MULXMVZ", "101s t01r xxxx xxxx", {ax0lh('s'), ax1lh('t'), acc('r')}),
      Make("MULXAC", "101s t10r xxxx xxxx", {ax0lh('s'), ax1lh('t'), acc('r')}),
      Make("MULXMV", "101s t11r xxxx xxxx", {ax0lh('s'), ax1lh('t'), acc('r')}),

      Make("MULC", "110s t000 xxxx xxxx", {acm('s'), axh('t')}),
      Make("CMPAXH", "110r s001 xxxx xxxx", {acc('s'), axh('r')}),
      Make("MULCMVZ", "110s t01r xxxx xxxx", {acm('s'), axh('t'), acc('r')}),
      Make("MULCAC", "110s t10r xxxx xxxx", {acm('s'), axh('t'), acc('r')}),
      Make("MULCMV", "110s t11r xxxx xxxx", {acm('s'), axh('t'), acc('r')}),

      Make("MADDX", "1110 00st xxxx xxxx", {ax0lh('s'), ax1lh('t')}),
      Make("MSUBX", "1110 01st xxxx xxxx", {ax0lh('s'), ax1lh('t')}),
      Make("MADDC", "1110 10st xxxx xxxx", {acm('s'), ax1lh('t')}),
      Make("MSUBC", "1110 11st xxxx xxxx", {acm('s'), ax1lh('t')}),

      Make("LSL16", "1111 000r xxxx xxxx", {acc('r')}),
      Make("MADD", "1111 001s xxxx xxxx", {axl('s'), axh('s')}),
      Make("LSR16", "1111 010r xxxx xxxx", {acc('r')}),
      Make("MSUB", "1111 011s xxxx xxxx", {axl('s'), axh('s')}),
      Make("ADDPAXZ", "1111 10sd xxxx xxxx", {acc('d'), ax('s')}),
      Make("CLRL", "1111 110r xxxx xxxx", {acl('r')}),
      Make("MOVPZ", "1111 111d xxxx xxxx", {acc('d')}),
  };

  // Every conditional instruction keeps its condition in the low four bits.
  constexpr std::array< const char*, 16 > kConditions{
      "GE", "L", "G", "LE", "NZ", "Z", "NC", "C", "X8", "X9", "XA", "XB", "LNZ", "LZ", "O", ""};
  struct SConditionalFamily {
    const char* mName;
    const char* mLongName; // used by the X conditions and the unconditional form
    const char* mPattern;
    std::vector< SOperand > mOperands;
  };

  const SConditionalFamily families[] = {
      {"IF", "IF", "0000 0010 0111 ", {}},
      {"J", "JMP", "0000 0010 1001 ", {target}},
      {"CALL", "CALL", "0000 0010 1011 ", {target}},
      {"RET", "RET", "0000 0010 1101 ", {}},
      {"RTI", "RTI", "0000 0010 1111 ", {}},
      {"JR", "JMPR", "0001 0111 rrr0 ", {ar('r')}},
      {"CALLR", "CALLR", "0001 0111 rrr1 ", {ar('r')}},
  };

  for (const SConditionalFamily& f : families) {
    for (std::size_t i = 0; i < kConditions.size(); ++i) {
      const auto& condition = kConditions[i];
      const bool isLong = condition[0] == 'X' || condition[0] == 0;
      ops.push_back(Make(std::string(isLong ? f.mLongName : f.mName) + condition,
                         f.mPattern + std::format("{:04b}", i), f.mOperands));
    }
  }

  for (SOpcode& op : ops) {
    const bool isReturn = op.mName.starts_with("RET") || op.mName.starts_with("RTI");
    op.mCycles = op.mName.starts_with("ILRR") ? 3 : isReturn ? 2 : op.mSize;
  }

  return ops;
}

std::vector< SOpcode > BuildParallelOps() {
  return {
      Make("XXX", "0000 00vv", {val('v')}), // does nothing; the bits are kept
      Make("DR", "0000 01rr", {ar('r')}),
      Make("IR", "0000 10rr", {ar('r')}),
      Make("NR", "0000 11rr", {ar('r')}),
      Make("MV", "0001 ddss", {axany('d'), aclm('s')}),
      Make("S", "001s s0dd", {at('d'), aclm('s')}),
      Make("SN", "001s s1dd", {at('d'), aclm('s')}),
      Make("L", "01dd d0ss", {axany('d'), at('s')}),
      Make("LN", "01dd d1ss", {axany('d'), at('s')}),

      Make("LS", "10dd 000s", {axany('d'), acm('s')}),
      Make("SL", "10dd 001s", {acm('s'), axany('d')}),
      Make("LSN", "10dd 010s", {axany('d'), acm('s')}),
      Make("SLN", "10dd 011s", {acm('s'), axany('d')}),
      Make("LSM", "10dd 100s", {axany('d'), acm('s')}),
      Make("SLM", "10dd 101s", {acm('s'), axany('d')}),
      Make("LSNM", "10dd 110s", {axany('d'), acm('s')}),
      Make("SLNM", "10dd 111s", {acm('s'), axany('d')}),

      // These take the encodings that would make LD read twice through $ar3, so they come first.
      Make("LDAX", "11sr 0011", {ax('r'), at('s')}),
      Make("LDAXN", "11sr 0111", {ax('r'), at('s')}),
      Make("LDAXM", "11sr 1011", {ax('r'), at('s')}),
      Make("LDAXNM", "11sr 1111", {ax('r'), at('s')}),
      Make("LD", "11dr 00ss", {ax0lh('d'), ax1lh('r'), at('s')}),
      Make("LDN", "11dr 01ss", {ax0lh('d'), ax1lh('r'), at('s')}),
      Make("LDM", "11dr 10ss", {ax0lh('d'), ax1lh('r'), at('s')}),
      Make("LDNM", "11dr 11ss", {ax0lh('d'), ax1lh('r'), at('s')}),
  };
}

constexpr std::array< const char*, kR_Count > kRegisters{
    "AR0",   "AR1",   "AR2",    "AR3",     "IX0",    "IX1",     "IX2",   "IX3",   "WR0",
    "WR1",   "WR2",   "WR3",    "ST0",     "ST1",    "ST2",     "ST3",   "AC0.H", "AC1.H",
    "CR",    "SR",    "PROD.L", "PROD.M1", "PROD.H", "PROD.M2", "AX0.L", "AX1.L", "AX0.H",
    "AX1.H", "AC0.L", "AC1.L",  "AC0.M",   "AC1.M",  "ACC0",    "ACC1",  "AX0",   "AX1",
};

constexpr std::pair< int, const char* > kHardware[] = {
    // DMA
    {0xffc9, "DSCR"},
    {0xffcb, "DSBL"},
    {0xffcd, "DSPA"},
    {0xffce, "DSMAH"},
    {0xffcf, "DSMAL"},
    // Accelerator
    {0xffd1, "FORMAT"},
    {0xffd3, "ACDRAW"},
    {0xffd4, "ACSAH"},
    {0xffd5, "ACSAL"},
    {0xffd6, "ACEAH"},
    {0xffd7, "ACEAL"},
    {0xffd8, "ACCAH"},
    {0xffd9, "ACCAL"},
    {0xffda, "PRED_SCALE"},
    {0xffdb, "YN1"},
    {0xffdc, "YN2"},
    {0xffdd, "ACDSAMP"},
    {0xffde, "GAIN"},
    {0xffdf, "ACIN"},
    {0xffef, "AMDM"},
    // Interrupt and mailboxes
    {0xfffb, "DIRQ"},
    {0xfffc, "DMBH"},
    {0xfffd, "DMBL"},
    {0xfffe, "CMBH"},
    {0xffff, "CMBL"},
};
constexpr int kCoefficients = 0xffa0; // COEF_A1_0, COEF_A2_0, COEF_A1_1, ... COEF_A2_7

} // namespace

int SOperand::Decode(std::array< u16, 2 > words) const {
  if (!mField) {
    return words[1];
  }

  const int bits = (words[0] >> mShift) & ((1 << mWidth) - 1);
  switch (mKind) {
  case EOperandKind::Register:
  case EOperandKind::Indirect:
    return mBase + bits * mStep;
  case EOperandKind::Other:
    return mBase + (bits ^ 1);
  case EOperandKind::Shift:
    return bits < 0x20 ? bits : bits - 0x40;
  case EOperandKind::Address: // short addresses are sign extended, to reach the hardware registers
    return bits < 0x80 ? bits : bits | 0xff00;
  default:
    return bits;
  }
}

std::optional< u16 > SOperand::Encode(int value) const {
  if (mKind == EOperandKind::Other) {
    return u16{0};
  }

  const int limit = 1 << mWidth;
  if (IsRegister()) {
    value -= mBase;
    if (value % mStep) {
      return std::nullopt;
    }

    value /= mStep;
  } else if (mKind == EOperandKind::Shift) {
    if (value >= limit / 2 || value < -limit / 2) {
      return std::nullopt;
    }

    value &= limit - 1;
  } else if (mKind == EOperandKind::Address && mField) {
    if (value >= 0xff80 && value <= 0xffff) {
      value -= 0x10000;
    }

    if (value >= limit / 2 || value < -limit / 2) {
      return std::nullopt;
    }

    value &= limit - 1;
  } else if (value < 0 && mWidth >= 8 && value >= -limit / 2) {
    value += limit;
  }

  if (value < 0 || value >= limit) {
    return std::nullopt;
  }

  return static_cast< u16 >(value << mShift);
}

const std::vector< SOpcode >& Ops() {
  static const std::vector< SOpcode > ops = BuildOps();
  return ops;
}
const std::vector< SOpcode >& ParallelOps() {
  static const std::vector< SOpcode > ops = BuildParallelOps();
  return ops;
}

const SOpcode* Find(const std::vector< SOpcode >& ops, u16 word) {
  const auto it =
      std::ranges::find_if(ops, [=](const SOpcode& o) { return (word & o.mMask) == o.mOpcode; });
  return it == ops.end() ? nullptr : &*it;
}
const SOpcode* Find(const std::vector< SOpcode >& ops, std::string_view name) {
  const auto it = std::ranges::find(ops, name, &SOpcode::mName);
  return it == ops.end() ? nullptr : &*it;
}

std::string_view RegisterName(int reg) { return kRegisters.at(static_cast< std::size_t >(reg)); }

std::optional< int > FindRegister(std::string_view name) {
  const auto it = std::ranges::find(kRegisters, name);
  if (it == kRegisters.end()) {
    return std::nullopt;
  }

  return static_cast< int >(it - kRegisters.begin());
}

std::optional< std::string > HardwareName(int address) {
  if (address >= kCoefficients && address < kCoefficients + 16) {
    return std::format("COEF_A{}_{}", (address & 1) + 1, (address - kCoefficients) / 2);
  }

  for (const auto& [known, name] : kHardware) {
    if (known == address) {
      return name;
    }
  }

  return std::nullopt;
}

std::optional< int > FindHardware(std::string_view name) {
  for (int address = kCoefficients; address < 0x10000; ++address) {
    if (const auto known = HardwareName(address); known && *known == name) {
      return address;
    }
  }

  return std::nullopt;
}

std::optional< std::array< u16, 2 > > Encode(const SOpcode& op, std::span< const int > values,
                                             const SOpcode* parallel,
                                             std::span< const int > parallelValues) {
  std::array< u16, 2 > words{op.mOpcode, 0};
  const auto merge = [&](const SOpcode& part, std::span< const int > partValues) {
    for (const auto& [operand, value] : std::views::zip(part.mOperands, partValues)) {
      const auto bits = operand.Encode(value);
      if (!bits) {
        return false;
      }

      words[operand.mField ? 0 : 1] |= *bits;
    }

    return true;
  };

  if (!merge(op, values)) {
    return std::nullopt;
  }

  if (parallel) {
    words[0] |= parallel->mOpcode;
    if ((parallel->mOpcode & ~op.mExtMask) || !merge(*parallel, parallelValues)) {
      return std::nullopt;
    }
  }

  return words;
}

SInstruction Decode(std::span< const u16 > code, std::size_t pc) {
  SInstruction in{.mWords = {code[pc]}};
  const SOpcode* op = Find(Ops(), code[pc]);
  if (!op || pc + op->mSize > code.size()) {
    return in;
  }

  in.mOp = op;
  if (op->mSize == 2) {
    in.mWords[1] = code[pc + 1];
  }

  if (const u16 bits = code[pc] & op->mExtMask) {
    in.mParallel = Find(ParallelOps(), bits);
  }

  return in;
}

std::bitset< kR_ACC0 > WrittenRegisters(const SInstruction& in) {
  std::bitset< kR_ACC0 > written;
  if (!in.mOp) {
    return written;
  }

  const auto write = [&](int reg) {
    if (reg == kR_AX0 || reg == kR_AX0 + 1) {
      written.set(static_cast< std::size_t >(kR_AX0L + reg - kR_AX0));
      written.set(static_cast< std::size_t >(kR_AX0H + reg - kR_AX0));
    } else if (reg >= kR_ACC0 || reg == kR_AC0M || reg == kR_AC1M) {
      // Writing the middle part can sign extend it to the whole accumulator.
      const int accumulator = reg & 1;
      written.set(static_cast< std::size_t >(kR_AC0H + accumulator));
      written.set(static_cast< std::size_t >(kR_AC0L + accumulator));
      written.set(static_cast< std::size_t >(kR_AC0M + accumulator));
    } else {
      written.set(static_cast< std::size_t >(reg));
    }
  };

  const auto isStack = [](int reg) { return reg >= kR_ST0 && reg < kR_AC0H; };

  const std::string_view name = in.mOp->mName;
  const auto& operands = in.mOp->mOperands;
  const bool isMultiply = name.starts_with("MUL");
  const bool onlyReads = name.starts_with("CMP") || name.starts_with("TST") || name == "ANDF" ||
                         name == "ANDCF" || name.starts_with("LOOP") || name.starts_with("BLOOP") ||
                         name.starts_with("J") || name.starts_with("CALL");
  for (std::size_t i = 0; i < operands.size(); ++i) {
    const int value = in.Value(i);
    if (operands[i].mKind == EOperandKind::Register) {
      // Multiplications that also move the last product name its destination last.
      if (isMultiply
              ? i == 2
              : i == 0 && !onlyReads && !name.starts_with("MADD") && !name.starts_with("MSUB")) {
        write(value);
      } else if (isStack(value)) {
        write(value); // reading a stack pops it
      }
    } else if (operands[i].mKind == EOperandKind::Indirect &&
               (name.ends_with("RD") || name.ends_with("RI") || name.ends_with("RN"))) {
      write(value);
    }
  }

  if (name == "CLRL") {
    write(in.Value(0) - kR_AC0L + kR_ACC0); // it rounds the accumulator
  }

  if (name == "LSRN" || name == "ASRN") {
    write(kR_ACC0);
  }

  if (isMultiply || name.starts_with("MADD") || name.starts_with("MSUB") || name == "CLRP") {
    for (int reg = kR_PRODL; reg < kR_AX0L; ++reg) {
      write(reg);
    }
  }

  if (name.starts_with("CALL") || name.starts_with("RET") || name.starts_with("RTI") ||
      name.starts_with("LOOP") || name.starts_with("BLOOP")) {
    write(kR_ST0);
  }

  if (name.starts_with("RTI")) {
    write(kR_ST0 + 1);
    write(kR_SR);
  }

  if (name.starts_with("LOOP") || name.starts_with("BLOOP")) {
    write(kR_ST0 + 2);
    write(kR_ST0 + 3);
  }

  if (in.mParallel) {
    const std::string_view parallel = in.mParallel->mName;
    const bool isLoadAndStore = parallel.starts_with("LS") || parallel.starts_with("SL");
    for (std::size_t i = 0; i < in.mParallel->mOperands.size(); ++i) {
      const SOperand& operand = in.mParallel->mOperands[i];
      const bool isSource = operand.mKind == EOperandKind::Register &&
                            (parallel == "S" || parallel == "SN" || (parallel == "MV" && i == 1) ||
                             (isLoadAndStore && operand.mBase == kR_AC0M));
      if (operand.mKind != EOperandKind::Value && !isSource) {
        write(in.ParallelValue(i));
      }
    }

    if (isLoadAndStore) { // through $AR0 and $AR3
      write(kR_AR0);
      write(kR_AR0 + 3);
    } else if (parallel.starts_with("LD")) {
      write(kR_AR0 + 3);
    }
  }

  return written;
}

} // namespace dsp
