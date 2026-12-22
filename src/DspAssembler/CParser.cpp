// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/CParser.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace dsp {
namespace {

using Expr = ast::SExpression::EKind;

struct SBinaryOperator {
  ETokenKind mToken;
  int mLevel; // higher binds tighter
  Expr mKind;
};
constexpr SBinaryOperator kBinaryOperators[] = {
    {ETokenKind::Pipe, 0, Expr::Or},        {ETokenKind::Ampersand, 1, Expr::And},
    {ETokenKind::Plus, 2, Expr::Add},       {ETokenKind::Minus, 2, Expr::Subtract},
    {ETokenKind::Star, 3, Expr::Multiply},  {ETokenKind::Slash, 3, Expr::Divide},
    {ETokenKind::Percent, 3, Expr::Modulo},
};
constexpr int kUnaryLevel = 4;

} // namespace

void CParser::Advance() { mToken = std::exchange(mNext, mLexer.Next()); }

bool CParser::Accept(ETokenKind kind) {
  if (mToken.mKind != kind) {
    return false;
  }

  Advance();
  return true;
}

SToken CParser::Expect(ETokenKind kind) {
  const SToken token = mToken;
  if (!Accept(kind)) {
    Fail(token, std::format("expected {}, found {}", Describe(kind), Describe(token.mKind)));
  }

  return token;
}

void CParser::Fail(const SToken& at, std::string message) {
  mDiagnostics.Error(at.mWhere, std::move(message));
  throw SSyntaxError{};
}

std::vector< ast::SStatement > CParser::Parse() {
  std::vector< ast::SStatement > statements;
  while (mToken.mKind != ETokenKind::End) {
    try {
      ast::SStatement statement = ParseLine();
      if (statement.mLabel || !std::holds_alternative< std::monostate >(statement.mBody)) {
        statements.push_back(std::move(statement));
      }
    } catch (const SSyntaxError&) {
      while (!AtLineEnd()) {
        Advance();
      }
    }

    Accept(ETokenKind::Newline);
  }

  return statements;
}

ast::SName CParser::ParseName() {
  const SToken token = Expect(ETokenKind::Identifier);
  std::string text(token.mText);
  std::ranges::transform(text, text.begin(),
                         [](char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; });
  return {std::move(text), token.mWhere};
}

ast::SStatement CParser::ParseLine() {
  ast::SStatement statement{.mWhere = mToken.mWhere, .mLabel = {}, .mBody = {}};
  if (mToken.mKind == ETokenKind::Identifier && mNext.mKind == ETokenKind::Colon) {
    statement.mLabel = ParseName();
    Advance();
  }

  if (!AtLineEnd()) {
    statement.mWhere = mToken.mWhere;
    ParseBody(statement);
  }

  if (!AtLineEnd()) {
    Fail(mToken, std::format("unexpected {}", Describe(mToken.mKind)));
  }

  return statement;
}

void CParser::ParseBody(ast::SStatement& statement) {
  ast::SName name = ParseName();
  if (name.mText == "EQU") {
    if (!statement.mLabel) {
      Fail(mToken, "equ needs a name: 'name: equ value'");
    }

    statement.mBody = ast::SEquate{ParseExpression()};
  } else if (name.mText == "ORG") {
    statement.mBody = ast::SOrigin{ParseExpression()};
  } else if (name.mText == "WARNPC") {
    statement.mBody = ast::SWarnAddress{ParseExpression()};
  } else if (name.mText == "SEGMENT") {
    const SToken segment = Expect(ETokenKind::String);
    statement.mBody = ast::SSegment{{std::string(segment.mText), segment.mWhere}};
  } else if (name.mText == "INCLUDE") {
    statement.mBody = ast::SInclude{std::string(Expect(ETokenKind::String).mText)};
  } else if (name.mText == "INCDIR") {
    statement.mBody = ast::SIncludeDirectory{std::string(Expect(ETokenKind::String).mText)};
  } else if (name.mText == "CW") {
    ast::SWords words;
    do {
      words.mValues.push_back(ParseExpression());
    } while (Accept(ETokenKind::Comma));
    statement.mBody = std::move(words);
  } else {
    ast::SInstruction instruction{std::move(name), {}, {}, {}};
    if (Accept(ETokenKind::Tick)) {
      instruction.mParallel = ParseName();
    }

    if (!AtLineEnd() && mToken.mKind != ETokenKind::Colon) {
      instruction.mOperands = ParseOperands();
    }

    if (Accept(ETokenKind::Colon)) {
      instruction.mParallelOperands = ParseOperands();
    }

    statement.mBody = std::move(instruction);
  }
}

std::vector< ast::SOperand > CParser::ParseOperands() {
  std::vector< ast::SOperand > operands;
  do {
    operands.push_back(ParseOperand());
  } while (Accept(ETokenKind::Comma));
  return operands;
}

ast::SOperand CParser::ParseOperand() {
  EOperandKind kind = EOperandKind::Value;
  if (Accept(ETokenKind::Dollar)) {
    kind = EOperandKind::Register;
  } else if (Accept(ETokenKind::Hash)) {
    kind = EOperandKind::Immediate;
  } else if (Accept(ETokenKind::At)) {
    kind = Accept(ETokenKind::Dollar) ? EOperandKind::Indirect : EOperandKind::Address;
  }

  return {kind, ParseExpression()};
}

ast::SExpression CParser::ParseExpression() { return ParseBinary(0); }

ast::SExpression CParser::ParseBinary(int level) {
  if (level == kUnaryLevel) {
    return ParseUnary();
  }

  ast::SExpression left = ParseBinary(level + 1);
  while (true) {
    const auto op = std::ranges::find_if(kBinaryOperators, [&](const SBinaryOperator& o) {
      return o.mLevel == level && o.mToken == mToken.mKind;
    });

    if (op == std::end(kBinaryOperators)) {
      return left;
    }

    const SLocation where = mToken.mWhere;
    Advance();
    ast::SExpression whole{.mKind = op->mKind, .mWhere = where, .mSymbol = {}, .mTerms = {}};
    whole.mTerms.push_back(std::move(left));
    whole.mTerms.push_back(ParseBinary(level + 1));
    left = std::move(whole);
  }
}

ast::SExpression CParser::ParseUnary() {
  const SToken token = mToken;
  if (Accept(ETokenKind::Hash)) {
    return ParseUnary();
  }

  if (Accept(ETokenKind::Minus)) {
    ast::SExpression negate{
        .mKind = Expr::Negate, .mWhere = token.mWhere, .mSymbol = {}, .mTerms = {}};
    negate.mTerms.push_back(ParseUnary());
    return negate;
  }

  if (Accept(ETokenKind::LeftParen)) {
    ast::SExpression inner = ParseExpression();
    Expect(ETokenKind::RightParen);
    return inner;
  }

  if (Accept(ETokenKind::Number)) {
    return {.mKind = Expr::Number,
            .mWhere = token.mWhere,
            .mValue = token.mValue,
            .mSymbol = {},
            .mTerms = {}};
  }

  if (token.mKind == ETokenKind::Identifier) {
    return {
        .mKind = Expr::Symbol, .mWhere = token.mWhere, .mSymbol = ParseName().mText, .mTerms = {}};
  }

  Fail(token, std::format("expected a value, found {}", Describe(token.mKind)));
}

} // namespace dsp
