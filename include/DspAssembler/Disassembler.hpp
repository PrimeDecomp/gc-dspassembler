// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DspAssembler/InstructionSet.hpp"

#include <span>
#include <string>
#include <vector>

namespace dsp {

struct SDisassemblyOptions {
  bool mShowHex = false; // add a comment with the address and words of every line
  bool mUseLabels = true;
  std::vector< std::size_t > mEntries; // more addresses where code starts
};

// The result assembles to exactly the same program. Tables, and words that no instruction stands
// for, are written as cw.
std::string Disassemble(std::span< const u16 > code, const SDisassemblyOptions& options = {});

} // namespace dsp
