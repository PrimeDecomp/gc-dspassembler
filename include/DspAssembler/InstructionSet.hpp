// SPDX-License-Identifier: GPL-2.0-or-later
//
// The instruction set of the GameCube and Wii audio DSP.

#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dsp {

using u8 = std::uint8_t;
using u16 = std::uint16_t;

// Register numbers as the hardware encodes them, then the combined registers.
enum ERegister : u8 {
  kR_AR0 = 0x00,
  kR_IX0 = 0x04,
  kR_ST0 = 0x0c,
  kR_AC0H = 0x10,
  kR_CR = 0x12,
  kR_SR = 0x13,
  kR_PRODL = 0x14,
  kR_AX0L = 0x18,
  kR_AX1L = 0x19,
  kR_AX0H = 0x1a,
  kR_AC0L = 0x1c,
  kR_AC0M = 0x1e,
  kR_AC1M = 0x1f,
  kR_ACC0 = 0x20,
  kR_ACC1 = 0x21,
  kR_AX0 = 0x22,
  kR_Count = 0x24,
};

enum class EOperandKind : u8 {
  Register,  // $reg
  Other,     // $reg, implied: the accumulator that the first operand does not name
  Indirect,  // @$reg
  Immediate, // #value
  Shift,     // #value, a signed 6-bit shift count
  Address,   // @address in data memory
  Target,    // address in instruction memory
  Value,     // plain value
};

struct SOperand {
  EOperandKind mKind;
  char mField = 0; // letter of its bits in the pattern; 0 if it is the second word
  u8 mBase = 0;    // the register that field value 0 stands for
  u8 mStep = 1;    // distance between registers
  u8 mShift = 0;   // position and width of the field, filled in from the pattern
  u8 mWidth = 16;

  bool IsRegister() const { return mKind <= EOperandKind::Indirect; }
  int Decode(std::array< u16, 2 > words) const;
  // The operand's bits in place, or nothing if the value cannot be encoded.
  std::optional< u16 > Encode(int value) const;
};

struct SOpcode {
  std::string mName;
  u16 mOpcode = 0;
  u16 mMask = 0;    // the bits that identify the instruction
  u16 mExtMask = 0; // the bits that hold a parallel operation, if it can have one
  u16 mSize = 1;    // in words
  std::vector< SOperand > mOperands;
  // TIMING: DSP cycles, measured on a Wii: one for every word, also with a parallel operation that
  // reads memory, 3 for ILRR and 4 for CALL and RET together. LOOPI costs one and then its body.
  // Not measured, so assumed: other instructions follow the same rule, taken branch or not, and
  // RET has two of the four.
  u16 mCycles = 1;
};

const std::vector< SOpcode >& Ops();
const std::vector< SOpcode >& ParallelOps();

const SOpcode* Find(const std::vector< SOpcode >& ops, u16 word);
const SOpcode* Find(const std::vector< SOpcode >& ops, std::string_view name);

std::string_view RegisterName(int reg);
std::optional< int > FindRegister(std::string_view name);
std::optional< std::string > HardwareName(int address);
std::optional< int > FindHardware(std::string_view name);

struct SInstruction {
  const SOpcode* mOp = nullptr; // null if the word is not a complete instruction
  const SOpcode* mParallel = nullptr;
  std::array< u16, 2 > mWords{};

  u16 Size() const { return mOp ? mOp->mSize : 1; }
  int Value(std::size_t i) const { return mOp->mOperands[i].Decode(mWords); }
  int ParallelValue(std::size_t i) const { return mParallel->mOperands[i].Decode(mWords); }
};

// The instruction as words, or nothing if an operand does not fit.
std::optional< std::array< u16, 2 > > Encode(const SOpcode& op, std::span< const int > values,
                                             const SOpcode* parallel = nullptr,
                                             std::span< const int > parallelValues = {});

SInstruction Decode(std::span< const u16 > code, std::size_t pc);

// Every register that the instruction can change, by itself or through its parallel operation. The
// combined registers appear as their parts. Not included: the flags in $SR, and the stacks that a
// loop pops when it ends.
std::bitset< kR_ACC0 > WrittenRegisters(const SInstruction& in);

} // namespace dsp
