// SPDX-License-Identifier: GPL-2.0-or-later
//
// The programs that the driver can run.

#pragma once

#include <CLI/CLI.hpp>

#include <array>

namespace dsp::tools {

struct STool {
  const char* mName;       // as a subcommand
  const char* mExecutable; // as a file name
  const char* mDescription;
  // Adds the tool's arguments. The app's callback runs the tool and throws CLI::RuntimeError with
  // the exit code if it fails.
  void (*mSetUp)(CLI::App& app);
};

void SetUpAssembler(CLI::App& app);
void SetUpDisassembler(CLI::App& app);

inline constexpr std::array kTools{
    STool{"as", "gc-dspas", "Assemble a program", SetUpAssembler},
    STool{"dis", "gc-dspdis", "Disassemble a program", SetUpDisassembler},
};

} // namespace dsp::tools
