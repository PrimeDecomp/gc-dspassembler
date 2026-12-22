// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DspAssembler/InstructionSet.hpp"

#include <map>
#include <span>
#include <vector>

namespace dsp {

// Constants in instruction memory that the program reads with ilrr, usually code addresses.
struct STable {
  std::size_t mStart;
  std::size_t mEnd;
};

struct SCodeFlow {
  std::vector< bool > mInstructions;                     // an instruction that can run starts here
  std::vector< bool > mCode;                             // part of an instruction that can run
  std::vector< STable > mTables;                         // in order, without overlaps
  std::map< std::size_t, std::size_t > mTableReferences; // instruction -> the table it addresses

  std::map< std::size_t, std::size_t > mReturnReferences; // instruction -> where the ROM returns

  bool IsInTable(std::size_t address) const;
};

// Follows the program from its reset and interrupt vectors and from `entries`, through jumps, calls
// and the tables it jumps through. If it has interrupt vectors, the code after them is followed
// too: that is where the CPU usually starts it. Routines in the ROM that are jumped to return to
// $AR0.
SCodeFlow TraceCodeFlow(std::span< const u16 > code, std::span< const std::size_t > entries = {});

} // namespace dsp
