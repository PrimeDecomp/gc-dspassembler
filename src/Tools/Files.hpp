// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DspAssembler/InstructionSet.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dsp::tools {

// Prints a message and ends the tool with exit code 1.
[[noreturn]] void Fail(std::string_view message);

// Programs are stored as big-endian words.
std::vector< u16 > ReadProgram(const std::string& path);
void WriteProgram(const std::string& path, std::span< const u16 > code);

// Writes to standard output if the path is empty.
void WriteText(const std::string& path, std::string_view text);

} // namespace dsp::tools
