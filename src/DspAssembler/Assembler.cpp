// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/Assembler.hpp"

#include <format>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <utility>

#include "DspAssembler/CParser.hpp"

namespace dsp {
namespace {

namespace fs = std::filesystem;

constexpr int kMemoryWords = 0x10000;
constexpr int kMaxIncludeDepth = 32;

struct SEvaluationError {
  SLocation mWhere;
  std::string mMessage;
};

std::optional< std::string > ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in || fs::is_directory(path)) {
    return std::nullopt;
  }

  return std::string(std::istreambuf_iterator< char >(in), {});
}

std::string_view Describe(const SOperand& operand) {
  switch (operand.mKind) {
  case EOperandKind::Register:
  case EOperandKind::Other:
    return "a register ($)";
  case EOperandKind::Indirect:
    return "an address register (@$)";
  case EOperandKind::Immediate:
  case EOperandKind::Shift:
    return "an immediate (#)";
  case EOperandKind::Address:
    return "a memory address (@)";
  case EOperandKind::Target:
    return "an instruction address";
  case EOperandKind::Value:
    return "a value";
  }

  return "";
}

// The syntax that an operand is written with.
EOperandKind Syntax(const SOperand& operand) {
  switch (operand.mKind) {
  case EOperandKind::Other:
    return EOperandKind::Register;
  case EOperandKind::Shift:
    return EOperandKind::Immediate;
  case EOperandKind::Target:
    return EOperandKind::Value;
  default:
    return operand.mKind;
  }
}

class CAssembler {
public:
  explicit CAssembler(SAssembly& result) : mResult(result) {}

  void Run(std::string name, std::string text) {
    Load(std::move(name), std::move(text), 0);
    Layout();
    if (!mDiagnostics.HasErrors()) {
      CheckSymbols();
    }

    if (!mDiagnostics.HasErrors()) {
      Emit();
    }

    mResult.mOk = !mDiagnostics.HasErrors();
    mResult.mDiagnostics = mDiagnostics.List();
    if (!mResult.mOk) {
      mResult.mCode.clear();
    }
  }

private:
  // A statement that takes up memory, and where it goes.
  struct SPlaced {
    const ast::SStatement* mStatement;
    int mAddress;
  };

  struct Symbol {
    std::optional< int > mValue;
    const ast::SExpression* mExpression = nullptr; // of an equ that is not evaluated yet
    SLocation mWhere;
    bool mEvaluating = false;
  };

  // Parses a file and the files it includes, in order.
  void Load(std::string name, std::string text, int depth) {
    const fs::path directory = fs::path(name).parent_path();
    const SSourceFile& file = *mResult.mFiles.emplace_back(
        std::make_unique< SSourceFile >(std::move(name), std::move(text)));
    for (ast::SStatement& statement : CParser(file, mDiagnostics).Parse()) {
      if (const auto* incdir = std::get_if< ast::SIncludeDirectory >(&statement.mBody)) {
        mIncludeDirectory = incdir->mPath;
      } else if (const auto* include = std::get_if< ast::SInclude >(&statement.mBody)) {
        if (depth == kMaxIncludeDepth) {
          mDiagnostics.Error(statement.mWhere, "includes are nested too deeply");
          return;
        }

        bool found = false;
        for (const fs::path& base : {directory, directory / mIncludeDirectory, mIncludeDirectory}) {
          const fs::path path = base / include->mPath;
          if (auto contents = ReadFile(path)) {
            Load(path.string(), std::move(*contents), depth + 1);
            found = true;
            break;
          }
        }

        if (!found) {
          mDiagnostics.Error(statement.mWhere, std::format("cannot read '{}'", include->mPath));
        }
      } else {
        mProgram.push_back(std::make_unique< ast::SStatement >(std::move(statement)));
      }
    }
  }

  void Layout() {
    int code = 0;
    int data = 0; // a segment for naming memory; nothing can be assembled into it
    bool inCode = true;
    for (const auto& statement : mProgram) {
      int& address = inCode ? code : data;
      const auto* equate = std::get_if< ast::SEquate >(&statement->mBody);
      if (statement->mLabel) {
        Define(*statement->mLabel, equate ? Symbol{{}, &equate->mValue, statement->mLabel->mWhere}
                                          : Symbol{address, nullptr, statement->mLabel->mWhere});
      }

      int size = 0;
      if (const auto* origin = std::get_if< ast::SOrigin >(&statement->mBody)) {
        const auto value = Evaluate(origin->mAddress);
        if (!value) {
          continue;
        }

        if (*value < 0 || *value > kMemoryWords) {
          mDiagnostics.Error(origin->mAddress.mWhere,
                             std::format("address {:#x} is outside memory", *value));
          continue;
        }

        address = *value;
      } else if (const auto* warn = std::get_if< ast::SWarnAddress >(&statement->mBody)) {
        if (const auto limit = Evaluate(warn->mLimit); limit && address > *limit) {
          mDiagnostics.Error(statement->mWhere,
                             std::format("the address is {:#06x}, past {:#06x}", address, *limit));
        }
      } else if (const auto* segment = std::get_if< ast::SSegment >(&statement->mBody)) {
        if (segment->mName.mText == "code" || segment->mName.mText == "CODE") {
          inCode = true;
        } else if (segment->mName.mText == "data" || segment->mName.mText == "DATA") {
          inCode = false;
        } else {
          mDiagnostics.Error(segment->mName.mWhere, "the segments are \"code\" and \"data\"");
        }
      } else if (const auto* words = std::get_if< ast::SWords >(&statement->mBody)) {
        size = static_cast< int >(words->mValues.size());
      } else if (const auto* instruction = std::get_if< ast::SInstruction >(&statement->mBody)) {
        const SOpcode* op = FindInstruction(instruction->mName);
        if (!op) {
          continue;
        }

        size = op->mSize;
      }

      if (size && !inCode) {
        mDiagnostics.Error(statement->mWhere, "the data segment cannot hold code or values");
        continue;
      }

      if (size) {
        mPlaced.push_back({statement.get(), address});
      }

      address += size;
      if (code > kMemoryWords) {
        mDiagnostics.Error(statement->mWhere, "the program does not fit in memory");
        return;
      }

      if (inCode) {
        mSize = std::max(mSize, code);
      }
    }
  }

  void Define(const ast::SName& name, Symbol symbol) {
    const auto [existing, added] = mSymbols.try_emplace(name.mText, symbol);
    if (!added) {
      mRepeated.emplace_back(name.mText, symbol);
    }
  }

  // Evaluates every symbol. One may be defined again with the same value: shared include files do.
  void CheckSymbols() {
    for (auto& [name, symbol] : mSymbols) {
      Evaluate(symbol, symbol.mWhere);
    }

    for (auto& [name, symbol] : mRepeated) {
      const auto value = Evaluate(symbol, symbol.mWhere);
      const auto first = Evaluate(mSymbols.at(name), symbol.mWhere);
      if (value && first && *value != *first) {
        mDiagnostics.Error(
            symbol.mWhere,
            std::format("{} is already defined as {:#06x}, not {:#06x}", name, *first, *value));
      }
    }
  }

  void Emit() {
    mResult.mCode.assign(static_cast< std::size_t >(mSize), 0);
    std::vector< bool > used(mResult.mCode.size());
    for (const auto& [statement, address] : mPlaced) {
      std::vector< u16 > words;
      if (const auto* values = std::get_if< ast::SWords >(&statement->mBody)) {
        words = Encode(*values);
      } else {
        words = Encode(std::get< ast::SInstruction >(statement->mBody));
      }

      for (std::size_t i = 0; i < words.size(); ++i) {
        const std::size_t at = static_cast< std::size_t >(address) + i;
        if (used[at]) {
          mDiagnostics.Error(statement->mWhere,
                             std::format("address {:#06x} is already in use", at));
          break;
        }

        used[at] = true;
        mResult.mCode[at] = words[i];
      }
    }
  }

  std::vector< u16 > Encode(const ast::SWords& values) {
    std::vector< u16 > words;
    for (const ast::SExpression& expression : values.mValues) {
      const auto value = Evaluate(expression);
      if (value && (*value < -0x8000 || *value > 0xffff)) {
        mDiagnostics.Error(expression.mWhere, std::format("{} does not fit in 16 bits", *value));
      }

      words.push_back(static_cast< u16 >(value.value_or(0)));
    }

    return words;
  }

  std::vector< u16 > Encode(const ast::SInstruction& instruction) {
    const SOpcode* op = FindInstruction(instruction.mName);
    const SOpcode* parallel = nullptr;
    if (instruction.mParallel) {
      if (!op->mExtMask) {
        mDiagnostics.Error(instruction.mParallel->mWhere,
                           std::format("{} cannot have a parallel operation", op->mName));
        return {};
      }

      parallel = Find(ParallelOps(), instruction.mParallel->mText);
      if (!parallel) {
        mDiagnostics.Error(
            instruction.mParallel->mWhere,
            std::format("unknown parallel operation {}", instruction.mParallel->mText));
        return {};
      }

      if (parallel->mOpcode & ~op->mExtMask) {
        mDiagnostics.Error(instruction.mParallel->mWhere,
                           std::format("{} cannot run in parallel with {}: it needs 8 bits, and {} "
                                       "has 7",
                                       parallel->mName, op->mName, op->mName));
        return {};
      }
    } else if (!instruction.mParallelOperands.empty()) {
      mDiagnostics.Error(instruction.mParallelOperands[0].mValue.mWhere,
                         "operands for a parallel operation, but there is none");
      return {};
    }

    const auto values = Values(*op, instruction.mOperands, instruction.mName.mWhere);
    const auto parallelValues =
        parallel ? Values(*parallel, instruction.mParallelOperands, instruction.mParallel->mWhere)
                 : std::vector< int >{};
    if (!values || !parallelValues) {
      return {};
    }

    const auto words = dsp::Encode(*op, *values, parallel, *parallelValues);
    if (!words) {
      mDiagnostics.Error(instruction.mName.mWhere, "the instruction cannot be encoded");
      return {};
    }

    const SInstruction decoded = Decode(*words, 0);
    if (decoded.mOp != op || decoded.mParallel != parallel) {
      mDiagnostics.Error(instruction.mName.mWhere,
                         std::format("the hardware runs these operands as {}'{}",
                                     decoded.mOp->mName, decoded.mParallel->mName));
      return {};
    }

    return {words->begin(), words->begin() + op->mSize};
  }

  // Evaluates the operands and checks that each fits.
  std::optional< std::vector< int > >
  Values(const SOpcode& op, const std::vector< ast::SOperand >& operands, SLocation where) {
    if (operands.size() != op.mOperands.size()) {
      mDiagnostics.Error(where,
                         std::format("{} takes {} operand{}, not {}", op.mName, op.mOperands.size(),
                                     op.mOperands.size() == 1 ? "" : "s", operands.size()));
      return std::nullopt;
    }

    std::vector< int > values;
    bool ok = true;
    for (std::size_t i = 0; i < operands.size(); ++i) {
      const SOperand& expected = op.mOperands[i];
      const ast::SOperand& given = operands[i];
      std::optional< int > value;
      if (given.mKind == EOperandKind::Register && expected.mKind == EOperandKind::Indirect) {
        mDiagnostics.Warning(given.mValue.mWhere, "an address register is written @$ here");
        value = Register(given.mValue, expected, values);
      } else if (given.mKind != Syntax(expected)) {
        mDiagnostics.Error(given.mValue.mWhere, std::format("operand {} of {} must be {}", i + 1,
                                                            op.mName, Describe(expected)));
      } else if (expected.IsRegister()) {
        value = Register(given.mValue, expected, values);
      } else if ((value = Evaluate(given.mValue)) && !expected.Encode(*value)) {
        mDiagnostics.Error(given.mValue.mWhere,
                           std::format("{} ({:#x}) is out of range for operand {} of {}", *value,
                                       *value, i + 1, op.mName));
        value.reset();
      }

      ok = ok && value;
      values.push_back(value.value_or(0));
    }

    return ok ? std::optional(values) : std::nullopt;
  }

  std::optional< int > Register(const ast::SExpression& expression, const SOperand& expected,
                                const std::vector< int >& earlier) {
    std::optional< int > given;
    if (expression.mKind == ast::SExpression::EKind::Symbol) {
      given = FindRegister(expression.mSymbol);
    }

    if (!given) {
      given = Evaluate(expression);
    }

    if (!given) {
      return std::nullopt;
    }

    if (*given < 0 || *given >= kR_Count) {
      mDiagnostics.Error(expression.mWhere, std::format("there is no register {}", *given));
      return std::nullopt;
    }

    // Naming another part of the right accumulator is common enough to accept.
    const auto isAccumulator = [](int reg) {
      return (reg >= kR_AC0L && reg <= kR_AC1M) || reg == kR_ACC0 || reg == kR_ACC1;
    };

    int reg = *given;
    if (isAccumulator(expected.mBase) && expected.mWidth == 1 && isAccumulator(reg)) {
      reg = expected.mBase + (reg & 1);
    }

    if (expected.mKind == EOperandKind::Other ? !earlier.empty() && (reg & 1) == (earlier[0] & 1)
                                              : !expected.Encode(reg)) {
      if (expected.mKind != EOperandKind::Other || !isAccumulator(reg)) {
        mDiagnostics.Error(expression.mWhere,
                           std::format("${} cannot be used here", RegisterName(*given)));
        return std::nullopt;
      }

      mDiagnostics.Warning(expression.mWhere, std::format("${} is ignored: the instruction always "
                                                          "uses the other accumulator",
                                                          RegisterName(*given)));
    } else if (reg != *given) {
      mDiagnostics.Warning(expression.mWhere, std::format("${} means ${} here",
                                                          RegisterName(*given), RegisterName(reg)));
    }

    return reg;
  }

  const SOpcode* FindInstruction(const ast::SName& name) {
    std::string_view text = name.mText;
    if (text == "S15" || text == "S16" || text == "S40") {
      static constexpr std::string_view kLong[] = {"SET15", "SET16", "SET40"};
      text = kLong[text == "S15" ? 0 : text == "S16" ? 1 : 2];
    }

    const SOpcode* op = Find(Ops(), text);
    if (!op) {
      mDiagnostics.Error(name.mWhere, std::format("unknown instruction {}", name.mText));
    }

    return op;
  }

  // Reports an error and returns nothing if the expression has no value.
  std::optional< int > Evaluate(const ast::SExpression& expression) {
    try {
      return Compute(expression);
    } catch (const SEvaluationError& error) {
      mDiagnostics.Error(error.mWhere, error.mMessage);
      return std::nullopt;
    }
  }

  std::optional< int > Evaluate(Symbol& symbol, SLocation where) {
    try {
      return Compute(symbol, where);
    } catch (const SEvaluationError& error) {
      mDiagnostics.Error(error.mWhere, error.mMessage);
      return std::nullopt;
    }
  }

  int Compute(Symbol& symbol, SLocation where) {
    if (!symbol.mValue) {
      if (symbol.mEvaluating) {
        throw SEvaluationError{where, "the value depends on itself"};
      }

      symbol.mEvaluating = true;
      symbol.mValue = Compute(*symbol.mExpression);
      symbol.mEvaluating = false;
    }

    return *symbol.mValue;
  }

  int Compute(const ast::SExpression& expression) {
    using enum ast::SExpression::EKind;
    if (expression.mKind == Number) {
      return expression.mValue;
    }

    if (expression.mKind == Symbol) {
      if (const auto it = mSymbols.find(expression.mSymbol); it != mSymbols.end()) {
        return Compute(it->second, expression.mWhere);
      }

      if (const auto address = FindHardware(expression.mSymbol)) {
        return *address;
      }

      throw SEvaluationError{expression.mWhere,
                             std::format("{} is not defined", expression.mSymbol)};
    }

    const long long left = Compute(expression.mTerms[0]);
    const long long right = expression.mTerms.size() > 1 ? Compute(expression.mTerms[1]) : 0;
    long long value = 0;
    switch (expression.mKind) {
    case Negate:
      value = -left;
      break;
    case Add:
      value = left + right;
      break;
    case Subtract:
      value = left - right;
      break;
    case Multiply:
      value = left * right;
      break;
    case Divide:
    case Modulo:
      if (right == 0) {
        throw SEvaluationError{expression.mWhere, "division by zero"};
      }

      value = expression.mKind == Divide ? left / right : left % right;
      break;
    case And:
      value = left & right;
      break;
    case Or:
      value = left | right;
      break;
    default:
      break;
    }

    if (!std::in_range< int >(value)) {
      throw SEvaluationError{expression.mWhere, "the value is too large"};
    }

    return static_cast< int >(value);
  }

  SAssembly& mResult;
  CDiagnostics mDiagnostics;
  fs::path mIncludeDirectory;
  std::vector< std::unique_ptr< ast::SStatement > > mProgram;
  std::vector< SPlaced > mPlaced;
  std::unordered_map< std::string, Symbol > mSymbols;
  std::vector< std::pair< std::string, Symbol > > mRepeated;
  int mSize = 0;
};

} // namespace

SAssembly Assemble(std::string name, std::string text) {
  SAssembly result;
  CAssembler(result).Run(std::move(name), std::move(text));
  return result;
}

SAssembly AssembleFile(const fs::path& path) {
  if (auto text = ReadFile(path)) {
    return Assemble(path.string(), std::move(*text));
  }

  SAssembly result;
  result.mDiagnostics.push_back(
      {SDiagnostic::ESeverity::Error, {}, std::format("cannot read '{}'", path.string())});
  return result;
}

} // namespace dsp
