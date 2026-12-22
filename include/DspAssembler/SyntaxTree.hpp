// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "DspAssembler/CDiagnostics.hpp"
#include "DspAssembler/InstructionSet.hpp"

namespace dsp::ast {

// Names are stored in upper case: the language does not distinguish case.
struct SName {
  std::string mText;
  SLocation mWhere;
};

struct SExpression {
  enum class EKind {
    Number,
    Symbol,
    Negate,
    Add,
    Subtract,
    Multiply,
    Divide,
    Modulo,
    And,
    Or
  } mKind;
  SLocation mWhere;
  int mValue = 0;                    // Number
  std::string mSymbol;               // Symbol
  std::vector< SExpression > mTerms; // the rest: one or two
};

struct SOperand {
  dsp::EOperandKind mKind; // Register, Indirect, Immediate, Address or Value
  SExpression mValue;
};

struct SInstruction {
  SName mName;
  std::vector< SOperand > mOperands;
  std::optional< SName > mParallel;
  std::vector< SOperand > mParallelOperands;
};

struct SWords { // cw
  std::vector< SExpression > mValues;
};
struct SEquate { // name: equ value
  SExpression mValue;
};
struct SOrigin { // org
  SExpression mAddress;
};
struct SWarnAddress { // warnpc
  SExpression mLimit;
};
struct SSegment {
  SName mName;
};
struct SInclude {
  std::string mPath;
};
struct SIncludeDirectory {
  std::string mPath;
};

struct SStatement {
  SLocation mWhere;
  std::optional< SName > mLabel;
  std::variant< std::monostate, SInstruction, SWords, SEquate, SOrigin, SWarnAddress, SSegment,
                SInclude, SIncludeDirectory >
      mBody;
};

} // namespace dsp::ast
