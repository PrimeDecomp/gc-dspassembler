// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

#include "DspAssembler/CLexer.hpp"
#include "DspAssembler/SyntaxTree.hpp"

namespace dsp {

// Recursive descent parser. The grammar, one statement a line:
//
//   line        = [ label ":" ] [ statement ] newline
//   statement   = "equ" expression | "org" expression | "warnpc" expression
//               | "segment" string | "include" string | "incdir" string
//               | "cw" expression { "," expression }
//               | name [ "'" name ] [ operands ] [ ":" operands ]
//   operands    = operand { "," operand }
//   operand     = "$" expression | "@" "$" expression | "#" expression | "@" expression
//               | expression
//   expression  = and { "|" and }
//   and         = sum { "&" sum }
//   sum         = product { ( "+" | "-" ) product }
//   product     = unary { ( "*" | "/" | "%" ) unary }
//   unary       = { "-" | "#" } ( number | name | "(" expression ")" )
//
// A "#" inside an expression has no effect; existing sources write "label+#base".
class CParser {
public:
  CParser(const SSourceFile& file, CDiagnostics& diagnostics)
  : mLexer(file, diagnostics), mDiagnostics(diagnostics) {
    Advance();
    Advance();
  }

  // A line with an error is reported and left out.
  std::vector< ast::SStatement > Parse();

private:
  struct SSyntaxError {};

  void Advance();
  bool Accept(ETokenKind kind);
  SToken Expect(ETokenKind kind);
  [[noreturn]] void Fail(const SToken& at, std::string message);
  bool AtLineEnd() const {
    return mToken.mKind == ETokenKind::Newline || mToken.mKind == ETokenKind::End;
  }

  ast::SName ParseName();
  ast::SStatement ParseLine();
  void ParseBody(ast::SStatement& statement);
  std::vector< ast::SOperand > ParseOperands();
  ast::SOperand ParseOperand();
  ast::SExpression ParseExpression();
  ast::SExpression ParseBinary(int level);
  ast::SExpression ParseUnary();

  CLexer mLexer;
  CDiagnostics& mDiagnostics;
  SToken mToken;
  SToken mNext;
};

} // namespace dsp
