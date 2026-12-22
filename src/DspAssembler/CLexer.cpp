// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/CLexer.hpp"

#include <charconv>
#include <format>

namespace dsp {
namespace {

// The <cctype> functions depend on the locale.
constexpr bool IsDigit(char c) { return c >= '0' && c <= '9'; }
constexpr bool IsIdentifierStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
constexpr bool IsIdentifier(char c) { return IsIdentifierStart(c) || IsDigit(c) || c == '.'; }

} // namespace

std::string_view Describe(ETokenKind kind) {
  switch (kind) {
  case ETokenKind::Identifier:
    return "a name";
  case ETokenKind::Number:
    return "a number";
  case ETokenKind::String:
    return "a string";
  case ETokenKind::Hash:
    return "'#'";
  case ETokenKind::At:
    return "'@'";
  case ETokenKind::Dollar:
    return "'$'";
  case ETokenKind::Comma:
    return "','";
  case ETokenKind::Colon:
    return "':'";
  case ETokenKind::Tick:
    return "'''";
  case ETokenKind::LeftParen:
    return "'('";
  case ETokenKind::RightParen:
    return "')'";
  case ETokenKind::Plus:
    return "'+'";
  case ETokenKind::Minus:
    return "'-'";
  case ETokenKind::Star:
    return "'*'";
  case ETokenKind::Slash:
    return "'/'";
  case ETokenKind::Percent:
    return "'%'";
  case ETokenKind::Ampersand:
    return "'&'";
  case ETokenKind::Pipe:
    return "'|'";
  case ETokenKind::Newline:
    return "the end of the line";
  case ETokenKind::End:
    return "the end of the file";
  }

  return "";
}

SToken CLexer::Make(ETokenKind kind, std::size_t start, int value) const {
  return {kind,
          mText.substr(start, mPos - start),
          value,
          {&mFile, static_cast< std::uint32_t >(start)}};
}

void CLexer::SkipBlanks() {
  while (mPos < mText.size()) {
    const char c = Peek();
    if (c == ' ' || c == '\t' || c == '\r') {
      ++mPos;
    } else if (c == ';' || (c == '/' && Peek(1) == '/')) {
      mPos = std::min(mText.find('\n', mPos), mText.size());
    } else if (c == '/' && Peek(1) == '*') {
      const std::size_t start = mPos;
      const std::size_t end = mText.find("*/", mPos + 2);
      mPos = end == mText.npos ? mText.size() : end + 2;
      if (end == mText.npos) {
        mDiagnostics.Error({&mFile, static_cast< std::uint32_t >(start)}, "comment is not closed");
      }
    } else {
      return;
    }
  }
}

SToken CLexer::Number() {
  const std::size_t start = mPos;
  int base = 10;
  if (Peek() == '0' && (Peek(1) == 'x' || Peek(1) == 'X')) {
    base = 16;
  } else if (Peek() == '0' && (Peek(1) == 'b' || Peek(1) == 'B' || Peek(1) == '\'')) {
    base = 2;
  }

  if (base != 10) {
    mPos += 2;
  }

  const std::size_t digits = mPos;
  while (IsIdentifier(Peek())) {
    ++mPos;
  }

  int value = 0;
  const char* const end = mText.data() + mPos;
  const auto [stop, error] = std::from_chars(mText.data() + digits, end, value, base);
  const SToken token = Make(ETokenKind::Number, start, value);
  if (error == std::errc::result_out_of_range) {
    mDiagnostics.Error(token.mWhere, std::format("number {} is too large", token.mText));
  } else if (stop != end || error != std::errc{}) {
    mDiagnostics.Error(token.mWhere, std::format("'{}' is not a valid number", token.mText));
  }

  return token;
}

SToken CLexer::String() {
  const std::size_t start = ++mPos;
  while (mPos < mText.size() && Peek() != '"' && Peek() != '\n') {
    ++mPos;
  }

  SToken token = Make(ETokenKind::String, start);
  if (Peek() == '"') {
    ++mPos;
  } else {
    mDiagnostics.Error(token.mWhere, "string is not closed");
  }

  return token;
}

SToken CLexer::Next() {
  while (true) {
    SkipBlanks();
    const std::size_t start = mPos;
    if (mPos >= mText.size()) {
      return Make(ETokenKind::End, start);
    }

    const char c = Peek();
    if (IsDigit(c)) {
      return Number();
    }

    if (c == '"') {
      return String();
    }

    ++mPos;
    if (IsIdentifierStart(c)) {
      while (IsIdentifier(Peek())) {
        ++mPos;
      }

      return Make(ETokenKind::Identifier, start);
    }

    switch (c) {
    case '\n':
      return Make(ETokenKind::Newline, start);
    case '#':
      return Make(ETokenKind::Hash, start);
    case '@':
      return Make(ETokenKind::At, start);
    case '$':
      return Make(ETokenKind::Dollar, start);
    case ',':
      return Make(ETokenKind::Comma, start);
    case ':':
      return Make(ETokenKind::Colon, start);
    case '\'':
      return Make(ETokenKind::Tick, start);
    case '(':
      return Make(ETokenKind::LeftParen, start);
    case ')':
      return Make(ETokenKind::RightParen, start);
    case '+':
      return Make(ETokenKind::Plus, start);
    case '-':
      return Make(ETokenKind::Minus, start);
    case '*':
      return Make(ETokenKind::Star, start);
    case '/':
      return Make(ETokenKind::Slash, start);
    case '%':
      return Make(ETokenKind::Percent, start);
    case '&':
      return Make(ETokenKind::Ampersand, start);
    case '|':
      return Make(ETokenKind::Pipe, start);
    default:
      mDiagnostics.Error(
          {&mFile, static_cast< std::uint32_t >(start)},
          std::format("unexpected character 0x{:02x}", static_cast< unsigned char >(c)));
    }
  }
}

} // namespace dsp
