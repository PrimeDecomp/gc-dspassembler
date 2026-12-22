// SPDX-License-Identifier: GPL-2.0-or-later
//
// Source files, positions in them, and messages about them.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dsp {

struct SSourceFile {
  std::string mName;
  std::string mText;
};

struct SLocation {
  const SSourceFile* mFile = nullptr;
  std::uint32_t mOffset = 0;
};

struct SDiagnostic {
  enum class ESeverity { Warning, Error } mSeverity;
  SLocation mWhere;
  std::string mMessage;
};

class CDiagnostics {
public:
  void Error(SLocation where, std::string message) {
    mList.push_back({SDiagnostic::ESeverity::Error, where, std::move(message)});
    ++mErrors;
  }

  void Warning(SLocation where, std::string message) {
    mList.push_back({SDiagnostic::ESeverity::Warning, where, std::move(message)});
  }

  bool HasErrors() const { return mErrors != 0; }
  const std::vector< SDiagnostic >& List() const { return mList; }

private:
  std::vector< SDiagnostic > mList;
  int mErrors = 0;
};

// "file:line:column: error: message", then the source line with a caret below the column.
std::string Format(const SDiagnostic& diagnostic);

} // namespace dsp
