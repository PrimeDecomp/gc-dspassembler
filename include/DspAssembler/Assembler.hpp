// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "DspAssembler/CDiagnostics.hpp"
#include "DspAssembler/InstructionSet.hpp"

namespace dsp {

struct SAssembly {
  std::vector< u16 > mCode;
  std::vector< SDiagnostic > mDiagnostics;
  std::vector< std::unique_ptr< SSourceFile > > mFiles; // the diagnostics point into these
  bool mOk = false;
};

SAssembly Assemble(std::string name, std::string text);
SAssembly AssembleFile(const std::filesystem::path& path);

} // namespace dsp
