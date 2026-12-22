// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/Disassembler.hpp"

#include "DspAssembler/CodeFlow.hpp"

#include <algorithm>
#include <format>
#include <iterator>
#include <map>

namespace dsp {
namespace {

constexpr int kMnemonicWidth = 10;
constexpr int kCommentColumn = 44;

std::string Lower(std::string text) {
  std::ranges::transform(text, text.begin(),
                         [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; });
  return text;
}

class CDisassembler {
  std::span< const u16 > mCode;
  const SDisassemblyOptions& mOptions;
  SCodeFlow mFlow;
  std::map< std::size_t, SInstruction > mLines; // without an opcode: a word of data
  std::map< std::size_t, std::string > mLabels;
  std::string mText;

public:
  CDisassembler(std::span< const u16 > code, const SDisassemblyOptions& options)
  : mCode(code), mOptions(options), mFlow(TraceCodeFlow(code, options.mEntries)) {}

  std::string Run() {
    SplitLines();
    if (mOptions.mUseLabels) {
      FindLabels();
    }

    for (const auto& [address, in] : mLines) {
      WriteLine(address, in);
    }

    return std::move(mText);
  }

private:
  void SplitLines() {
    for (std::size_t pc = 0; pc < mCode.size();) {
      SInstruction in = Decode(mCode, pc);
      // Code that is never reached must not swallow the start of a table or of code that is.
      const bool isCut = in.Size() == 2 && !mFlow.mInstructions[pc] &&
                         (mFlow.IsInTable(pc + 1) || mFlow.mInstructions[pc + 1]);
      if (mFlow.IsInTable(pc) || isCut || !IsExact(in)) {
        in = {nullptr, nullptr, {mCode[pc], 0}};
      }

      mLines.emplace(pc, in);
      pc += in.Size();
    }
  }

  // Some encodings have bits that the hardware ignores and assembly cannot express.
  static bool IsExact(const SInstruction& in) {
    if (!in.mOp) {
      return false;
    }

    std::vector< int > values;
    std::vector< int > parallelValues;
    for (std::size_t i = 0; i < in.mOp->mOperands.size(); ++i) {
      values.push_back(in.Value(i));
    }

    for (std::size_t i = 0; in.mParallel && i < in.mParallel->mOperands.size(); ++i) {
      parallelValues.push_back(in.ParallelValue(i));
    }

    return Encode(*in.mOp, values, in.mParallel, parallelValues) == in.mWords;
  }

  void FindLabels() {
    for (const STable& table : mFlow.mTables) {
      mLabels[table.mStart] = std::format("table_{:04x}", table.mStart);
    }

    for (const auto& [from, target] : mFlow.mReturnReferences) {
      AddLabel(static_cast< int >(target), false);
    }

    for (const auto& [address, in] : mLines) {
      if (in.mOp) {
        for (std::size_t i = 0; i < in.mOp->mOperands.size(); ++i) {
          if (in.mOp->mOperands[i].mKind == EOperandKind::Target) {
            AddLabel(in.Value(i), in.mOp->mName.starts_with("CALL"));
          }
        }
      } else if (mFlow.IsInTable(address) && mCode[address] < mCode.size() &&
                 mFlow.mInstructions[mCode[address]]) {
        AddLabel(mCode[address], true);
      }
    }
  }

  void AddLabel(int target, bool isFunction) {
    const auto address = static_cast< std::size_t >(target);
    if (!mLines.contains(address)) {
      return;
    }

    std::string& label = mLabels[address];
    if (label.empty() || (isFunction && label.starts_with("L_"))) {
      label = std::format("{}_{:04x}", isFunction ? "sub" : "L", address);
    }
  }

  std::string AddressText(int address) const {
    const auto label = mLabels.find(static_cast< std::size_t >(address));
    return label != mLabels.end() ? label->second : std::format("0x{:04x}", address);
  }

  std::string OperandText(const SOperand& operand, int value) const {
    const int digits = operand.mWidth > 8 ? 4 : 2;
    switch (operand.mKind) {
    case EOperandKind::Register:
    case EOperandKind::Other:
      return std::format("${}", RegisterName(value));
    case EOperandKind::Indirect:
      return std::format("@${}", RegisterName(value));
    case EOperandKind::Immediate:
      return std::format("#0x{:0{}x}", value, digits);
    case EOperandKind::Shift:
      return std::format("#{}", value);
    case EOperandKind::Address:
      return "@" + HardwareName(value).value_or(std::format("0x{:04x}", value));
    case EOperandKind::Target:
      return AddressText(value);
    case EOperandKind::Value:
      return std::format("0x{:0{}x}", value, digits);
    }

    return {};
  }

  std::string InstructionText(std::size_t address, const SInstruction& in) const {
    std::string name = in.mOp->mName;
    if (in.mParallel) {
      name += "'" + in.mParallel->mName;
    }

    std::string text = Lower(std::move(name));
    const auto append = [&](const char* separator, const std::string& operand) {
      text.resize(std::max< std::size_t >(text.size(), kMnemonicWidth), ' ');
      text += separator + operand;
    };

    const bool isReference =
        mFlow.mTableReferences.contains(address) || mFlow.mReturnReferences.contains(address);
    for (std::size_t i = 0; i < in.mOp->mOperands.size(); ++i) {
      const SOperand& operand = in.mOp->mOperands[i];
      const bool isTable = isReference && !operand.mField;
      append(i ? ", " : " ",
             isTable ? "#" + AddressText(in.Value(i)) : OperandText(operand, in.Value(i)));
    }

    for (std::size_t i = 0; in.mParallel && i < in.mParallel->mOperands.size(); ++i) {
      append(i ? ", " : " : ", OperandText(in.mParallel->mOperands[i], in.ParallelValue(i)));
    }

    return text;
  }

  std::string DataText(std::size_t address) const {
    const u16 word = mCode[address];
    const bool isTable = mFlow.IsInTable(address);
    std::string text = std::format("{:<{}} {}", "cw", kMnemonicWidth,
                                   isTable ? AddressText(word) : std::format("0x{:04x}", word));
    if (const SInstruction in = Decode(mCode, address); !isTable && in.mOp) {
      text += " ; " + InstructionText(address, in);
    }

    return text;
  }

  void WriteLine(std::size_t address, const SInstruction& in) {
    if (const auto label = mLabels.find(address); label != mLabels.end()) {
      std::format_to(std::back_inserter(mText), "{}{}:\n", mText.empty() ? "" : "\n",
                     label->second);
    }

    std::string line = "  " + (in.mOp ? InstructionText(address, in) : DataText(address));
    if (mOptions.mShowHex) {
      line = std::format("{:<{}} ; {:04x}: {:04x}", line, kCommentColumn, address, in.mWords[0]);
      if (in.Size() == 2) {
        std::format_to(std::back_inserter(line), " {:04x}", in.mWords[1]);
      }
    }

    mText += line + "\n";
  }
};

} // namespace

std::string Disassemble(std::span< const u16 > code, const SDisassemblyOptions& options) {
  return CDisassembler(code, options).Run();
}

} // namespace dsp
