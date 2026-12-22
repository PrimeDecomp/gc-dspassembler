// SPDX-License-Identifier: GPL-2.0-or-later

#include "DspAssembler/CDiagnostics.hpp"

#include <algorithm>
#include <format>
#include <string_view>

namespace dsp {

std::string Format(const SDiagnostic& d) {
  const char* severity = d.mSeverity == SDiagnostic::ESeverity::Error ? "error" : "warning";
  if (!d.mWhere.mFile) {
    return std::format("{}: {}\n", severity, d.mMessage);
  }

  const std::string_view text = d.mWhere.mFile->mText;
  const std::size_t offset = std::min< std::size_t >(d.mWhere.mOffset, text.size());
  const std::string_view before = text.substr(0, offset);
  const auto line = std::ranges::count(before, '\n') + 1;
  const std::size_t start = before.rfind('\n') + 1; // npos + 1 is 0
  std::string_view source = text.substr(start, text.find('\n', start) - start);
  if (source.ends_with('\r')) {
    source.remove_suffix(1);
  }

  std::string caret(source.substr(0, offset - start));
  std::ranges::replace_if(caret, [](char c) { return c != '\t'; }, ' ');
  return std::format("{}:{}:{}: {}: {}\n{}\n{}^\n", d.mWhere.mFile->mName, line, offset - start + 1,
                     severity, d.mMessage, source, caret);
}

} // namespace dsp
