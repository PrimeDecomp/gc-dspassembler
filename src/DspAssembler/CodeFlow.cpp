// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/CodeFlow.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace dsp {
namespace {

constexpr std::size_t kVectorCount = 8; // two words each
constexpr std::size_t kDefaultEntry = 0x10;
constexpr u16 kRomStart = 0x8000;

// What is known about the registers that take part in reading a table:
//
//   lri   $AC1.M, #table    or    addi  $AC0.M, #table
//   add   $ACC0, $ACC1
//   mrr   $AR3, $AC0.M            mrr   $AR3, $AC0.M
//   ilrr  $AC0.M, @$AR3           ilrr  $AC0.M, @$AR3
//   mrr   $AR3, $AC0.M
//   jmpr  $AR3
struct SRegisterValue {
  struct STableAddress {
    std::size_t mAddress;
    std::size_t mSetBy;
  };

  std::optional< STableAddress > mTable; // may hold this address plus an index
  std::optional< std::size_t > mEntryOf; // was read from the table at this address
};

class CTracer {
  struct SFoundTable {
    std::size_t mNext; // the first address that has not been looked at
    bool mIsJumpTable = false;
    bool mIsDone = false;
  };

  std::span< const u16 > mWords;
  SCodeFlow mFlow;
  std::map< std::size_t, SFoundTable > mFound;
  std::vector< std::size_t > mPending;

public:
  explicit CTracer(std::span< const u16 > code) : mWords(code) {
    mFlow.mInstructions.resize(code.size());
    mFlow.mCode.resize(code.size());
  }

  SCodeFlow Run(std::span< const std::size_t > entries) {
    Trace(0);
    for (const std::size_t entry : entries) {
      Trace(entry);
    }

    GrowTables();

    // The rest is a guess, so it must not get in the way of what is certain.
    bool hasVectors = false;
    for (std::size_t i = 1; i < kVectorCount; ++i) {
      hasVectors |= TraceVector(i * 2);
    }

    if (hasVectors && CanBeCode(kDefaultEntry)) {
      Trace(kDefaultEntry);
    }

    GrowTables();
    Finish();
    return std::move(mFlow);
  }

private:
  // False if the address is in the middle of an instruction.
  bool IsAligned(std::size_t address) const {
    return address < mWords.size() && (mFlow.mInstructions[address] || !mFlow.mCode[address]);
  }

  bool CanBeCode(std::size_t address) const {
    return IsAligned(address) && std::ranges::none_of(mFound, [=](const auto& entry) {
             return address >= entry.first && address < entry.second.mNext;
           });
  }

  // A program without interrupt handlers can have anything in place of the vectors.
  bool TraceVector(std::size_t address) {
    if (!CanBeCode(address)) {
      return false;
    }

    const SInstruction in = Decode(mWords, address);
    if (!in.mOp || (in.mOp->mName != "JMP" && in.mOp->mName != "RTI")) {
      return false;
    }

    Trace(address);
    return true;
  }

  void Trace(std::size_t entry) {
    mPending.push_back(entry);
    while (!mPending.empty()) {
      const std::size_t address = mPending.back();
      mPending.pop_back();
      TracePath(address);
    }
  }

  void TracePath(std::size_t pc) {
    std::array< SRegisterValue, kR_Count > registers{};
    while (pc < mWords.size() && !mFlow.mCode[pc]) {
      const SInstruction in = Decode(mWords, pc);
      if (!in.mOp || (in.Size() == 2 && mFlow.mCode[pc + 1])) {
        return;
      }

      mFlow.mInstructions[pc] = true;
      std::fill_n(mFlow.mCode.begin() + static_cast< std::ptrdiff_t >(pc), in.Size(), true);

      for (std::size_t i = 0; i < in.mOp->mOperands.size(); ++i) {
        // A loop names its last instruction, which it also reaches by running into it.
        if (in.mOp->mOperands[i].mKind == EOperandKind::Target && !IsLoop(*in.mOp)) {
          const auto target = static_cast< std::size_t >(in.Value(i));
          mPending.push_back(target);
          if (const auto& back = registers[kR_AR0].mTable; target >= kRomStart && back &&
                                                           in.mOp->mName.starts_with("J") &&
                                                           back->mAddress < mWords.size()) {
            mPending.push_back(back->mAddress);
            mFlow.mReturnReferences[back->mSetBy] = back->mAddress;
          }
        }
      }

      Follow(in, pc, registers);
      if (EndsPath(*in.mOp)) {
        return;
      }

      if (in.mOp->mName.starts_with("CALL")) {
        registers = {};
      }

      pc += in.Size();
    }
  }

  static bool IsLoop(const SOpcode& op) { return op.mName == "BLOOP" || op.mName == "BLOOPI"; }
  static bool EndsPath(const SOpcode& op) {
    return op.mName == "JMP" || op.mName == "JMPR" || op.mName == "RET" || op.mName == "RTI" ||
           op.mName == "HALT";
  }

  // The full accumulator and its middle part hold the same address here.
  static int Canonical(int reg) {
    return reg == kR_ACC0 || reg == kR_ACC1 ? reg - kR_ACC0 + kR_AC0M : reg;
  }

  // Address registers that only step to another entry keep their table.
  static void Forget(const SInstruction& in, std::array< SRegisterValue, kR_Count >& registers) {
    const auto written = WrittenRegisters(in);
    const std::string& name = in.mOp->mName;
    const bool isLoad = name.starts_with("LR") || name == "MRR";
    for (std::size_t reg = 0; reg < written.size(); ++reg) {
      const bool isStep = reg < kR_IX0 && !(isLoad && in.Value(0) == static_cast< int >(reg));
      if (written[reg] && !isStep) {
        registers[reg] = {};
      }
    }
  }

  void Follow(const SInstruction& in, std::size_t pc,
              std::array< SRegisterValue, kR_Count >& registers) {
    const auto before = registers;
    Forget(in, registers);
    const std::string& name = in.mOp->mName;
    const auto reg = [&](std::size_t i) -> SRegisterValue& {
      return registers[static_cast< std::size_t >(Canonical(in.Value(i)))];
    };

    const auto old = [&](std::size_t i) -> const SRegisterValue& {
      return before[static_cast< std::size_t >(Canonical(in.Value(i)))];
    };

    if (name == "LRI") {
      reg(0) = {.mTable = SRegisterValue::STableAddress{in.mWords[1], pc}, .mEntryOf = {}};
    } else if (name == "ADDI") {
      // An index is added to a table's address, or a table's address to an index.
      reg(0) = {.mTable = SRegisterValue::STableAddress{in.mWords[1], pc}, .mEntryOf = {}};
    } else if (name == "ADD") {
      const auto left = old(0).mTable;
      const auto right = old(1).mTable;
      reg(0) = {.mTable = left ? left : right, .mEntryOf = {}};
    } else if (name == "MRR") {
      reg(0) = old(1);
    } else if (name.starts_with("ILRR")) {
      const auto table = old(1).mTable;
      reg(0) = {};
      if (table && table->mAddress < mWords.size() && !mFlow.mCode[table->mAddress]) {
        mFound.try_emplace(table->mAddress, table->mAddress);
        mFlow.mTableReferences[table->mSetBy] = table->mAddress;
        reg(0).mEntryOf = table->mAddress;
      }
    } else if (name.starts_with("JMPR") || name.starts_with("JR") || name.starts_with("CALLR")) {
      if (const auto table = old(0).mEntryOf) {
        mFound.at(*table).mIsJumpTable = true;
      }
    }
  }

  void GrowTables() {
    while (GrowTable()) {
    }
  }

  // Looks at one more word of a table, and follows it if it is a code address. Tables that the
  // program jumps through come first: following them shows where the code after a table starts.
  bool GrowTable() {
    const auto next = std::ranges::max_element(mFound, {}, [](const auto& entry) {
      return entry.second.mIsDone ? 0 : entry.second.mIsJumpTable ? 2 : 1;
    });

    if (next == mFound.end() || next->second.mIsDone) {
      return false;
    }

    SFoundTable& table = next->second;
    const std::size_t address = table.mNext;
    const bool isOtherTable = address != next->first && mFound.contains(address);
    if (address >= mWords.size() || mFlow.mCode[address] || isOtherTable) {
      table.mIsDone = true;
      return true;
    }

    const std::size_t target = mWords[address];
    if (target < mWords.size()) {
      if (!IsAligned(target) || !Decode(mWords, target).mOp) {
        table.mIsDone = true;
        return true;
      }

      ++table.mNext;
      Trace(target);
    } else if (table.mIsJumpTable && target < kRomStart) {
      table.mIsDone = true;
    } else {
      ++table.mNext;
    }

    return true;
  }

  // What turned out to be code is not part of a table.
  void Finish() {
    for (const auto& [start, table] : mFound) {
      std::size_t end = start;
      while (end < table.mNext && !mFlow.mCode[end]) {
        ++end;
      }

      if (end > start) {
        mFlow.mTables.push_back({start, end});
      }
    }

    std::erase_if(mFlow.mTableReferences, [&](const auto& reference) {
      return !std::ranges::contains(mFlow.mTables, reference.second, &STable::mStart);
    });
  }
};

} // namespace

bool SCodeFlow::IsInTable(std::size_t address) const {
  return std::ranges::any_of(mTables, [=](const STable& table) {
    return address >= table.mStart && address < table.mEnd;
  });
}

SCodeFlow TraceCodeFlow(std::span< const u16 > code, std::span< const std::size_t > entries) {
  return CTracer(code).Run(entries);
}

} // namespace dsp
