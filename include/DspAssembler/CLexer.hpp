// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string_view>

#include "DspAssembler/CDiagnostics.hpp"

namespace dsp {

enum class ETokenKind {
  Identifier, // letters, digits, '_' and '.'
  Number,
  String,
  Hash,
  At,
  Dollar,
  Comma,
  Colon,
  Tick,
  LeftParen,
  RightParen,
  Plus,
  Minus,
  Star,
  Slash,
  Percent,
  Ampersand,
  Pipe,
  Newline,
  End,
};

struct SToken {
  ETokenKind mKind = ETokenKind::End;
  std::string_view mText; // a string's text does not include the quotes
  int mValue = 0;         // of a number
  SLocation mWhere;
};

std::string_view Describe(ETokenKind kind);

// Splits a file into tokens, dropping blanks and comments (; or // to the end of the line, and
// /* */).
class CLexer {
public:
  CLexer(const SSourceFile& file, CDiagnostics& diagnostics)
  : mFile(file), mText(file.mText), mDiagnostics(diagnostics) {}

  SToken Next();

private:
  char Peek(std::size_t ahead = 0) const {
    return mPos + ahead < mText.size() ? mText[mPos + ahead] : '\0';
  }

  void SkipBlanks();
  SToken Number();
  SToken String();
  SToken Make(ETokenKind kind, std::size_t start, int value = 0) const;

  const SSourceFile& mFile;
  std::string_view mText;
  CDiagnostics& mDiagnostics;
  std::size_t mPos = 0;
};

} // namespace dsp
