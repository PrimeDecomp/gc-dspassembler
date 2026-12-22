// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/Assembler.hpp"
#include "DspAssembler/CodeFlow.hpp"
#include "DspAssembler/Disassembler.hpp"

#include <print>
#include <string_view>

namespace {

int sFailures = 0;

void Check(bool condition, std::string_view what) {
  if (!condition) {
    std::println("FAILED: {}", what);
    ++sFailures;
  }
}

std::vector< dsp::u16 > MustAssemble(std::string_view source) {
  const dsp::SAssembly assembly = dsp::Assemble("test", std::string(source));
  for (const dsp::SDiagnostic& diagnostic : assembly.mDiagnostics) {
    std::print("{}", dsp::Format(diagnostic));
  }

  Check(assembly.mOk, source);
  return assembly.mCode;
}

void CheckError(std::string_view source, std::string_view message) {
  const dsp::SAssembly assembly = dsp::Assemble("test", std::string(source));
  Check(!assembly.mOk, source);
  Check(!assembly.mDiagnostics.empty() && assembly.mDiagnostics[0].mMessage.contains(message),
        message);
}

// Operands must not use bits that identify the instruction, and no entry may hide a later one.
void TestTables() {
  for (const auto* ops : {&dsp::Ops(), &dsp::ParallelOps()}) {
    for (const dsp::SOpcode& op : *ops) {
      for (const dsp::SOperand& operand : op.mOperands) {
        if (operand.mField) {
          const auto bits = static_cast< dsp::u16 >(((1 << operand.mWidth) - 1) << operand.mShift);
          Check((op.mMask & bits) == 0, op.mName);
        }
      }

      Check(dsp::Find(*ops, op.mName) == &op, op.mName);
      Check(dsp::Find(*ops, op.mOpcode) != nullptr, op.mName);
    }
  }
}

// Whatever a word is, its disassembly must assemble to the same word.
void TestEveryWord() {
  for (int word = 0; word < 0x10000; ++word) {
    for (const bool useLabels : {true, false}) {
      const std::vector< dsp::u16 > code{static_cast< dsp::u16 >(word), 0x1234, 0x0021};
      const std::string text = dsp::Disassemble(code, {.mUseLabels = useLabels, .mEntries = {}});
      const dsp::SAssembly assembly = dsp::Assemble("word", text);
      if (assembly.mCode != code) {
        Check(false, text);
        return;
      }
    }
  }
}

constexpr std::string_view kJumpTable = R"(
start:
  lri   $AC1.M, #commands
  add   $ACC0, $ACC1
  mrr   $AR3, $AC0.M
  ilrr  $AC0.M, @$AR3
  mrr   $AR3, $AC0.M
  jmpr  $AR3
  halt
commands:
  cw first, second, third
second:
  clr   $ACC1
first:
  jmp   start
third:
  lri   $AR0, #0x0100   ; reached only through the table
  halt
)";

void TestJumpTable() {
  const std::vector< dsp::u16 > code = MustAssemble(kJumpTable);
  const dsp::SCodeFlow flow = dsp::TraceCodeFlow(code);
  Check(flow.mTables.size() == 1, "one table is found");
  if (!flow.mTables.empty()) {
    Check(flow.mTables[0].mStart == 8 && flow.mTables[0].mEnd == 11, "the table's bounds");
  }

  const std::string text = dsp::Disassemble(code);
  Check(text.contains("#table_0008"), "the table's address is a label");
  Check(text.contains("cw         sub_000c"), "the table's entries are labels");
  Check(MustAssemble(text) == code, "a program with a table survives a round trip");
}

void TestSyntax() {
  using Words = std::vector< dsp::u16 >;
  Check(MustAssemble("a: equ 0x10\nb: equ a*2+1\n cw b, -1, 0b101, 0'11, 010") ==
            Words{0x21, 0xffff, 5, 3, 10},
        "numbers and expressions");
  Check(MustAssemble("cw 10-2-3, (1|6)&3, 7%4") == Words{5, 3, 3}, "precedence");
  Check(MustAssemble("CLR'L $acc1 : $ac0.m, @$ar0 // x\n/* clr\n */ nop") == Words{0x8970, 0},
        "case and comments");
  Check(MustAssemble("org 2\nx: jmp x") == Words{0, 0, 0x029f, 2}, "org");
  Check(MustAssemble("si @DMBH, #0x8071\nlrs $AC0.M, @CMBL") == Words{0x16fc, 0x8071, 0x26ff},
        "hardware names");
  Check(MustAssemble("clrl $AC0.L\nclrl $AC1.L") == Words{0xfc00, 0xfd00}, "clrl");

  Check(dsp::Assemble("test", "lsrnr $ACC0, $AC1.M").mDiagnostics.empty(), "the implied operand");
  Check(!dsp::Assemble("test", "lsrnr $ACC0, $AC0.M").mDiagnostics.empty(), "a wrong one");

  CheckError("jmp nowhere", "NOWHERE is not defined");
  CheckError("x: equ y\ny: equ x\ncw x", "depends on itself");
  CheckError("x: nop\nx: nop", "already defined");
  CheckError("bogus $AR0", "unknown instruction");
  CheckError("clr", "takes 1 operand");
  CheckError("addis $AC0.M, #0x100", "out of range");
  CheckError("lri $AR0, 5", "must be an immediate");
  CheckError("xorr'ldax $AC0.M, $AX0.H : $AX0, @$AR0", "needs 8 bits");
  CheckError("nx'ld : $AX0.L, $AX1.L, @$AR3", "runs these operands as NX'LDAX");
  CheckError("org 1\nnop\norg 1\nnop", "already in use");
}

// The instructions that were measured on a Wii.
void TestCycles() {
  const auto cycles = [](std::string_view name) { return dsp::Find(dsp::Ops(), name)->mCycles; };
  for (const std::string_view name : {"NOP", "MULX", "MULXAC", "LRR", "SRR", "LRS", "LOOPI"}) {
    Check(cycles(name) == 1, name);
  }

  Check(cycles("LRI") == 2, "LRI");
  Check(cycles("JMP") == 2, "JMP");
  Check(cycles("ILRR") == 3, "ILRR");
  Check(cycles("CALL") + cycles("RET") == 4, "CALL and RET");
}

} // namespace

int main() {
  TestTables();
  TestEveryWord();
  TestJumpTable();
  TestSyntax();
  TestCycles();
  std::println("{}", sFailures ? "failed" : "passed");
  return sFailures ? 1 : 0;
}
