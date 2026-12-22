// SPDX-License-Identifier: GPL-2.0-or-later
//
// Runs the tool that the program's file name asks for (gc-dspas, gc-dspdis), or the one named by
// the first argument.

#include "Tools/Tools.hpp"

#include <algorithm>
#include <filesystem>

int main(int argc, char** argv) {
  CLI::App app;
  argv = app.ensure_utf8(argv);
  app.set_version_flag("--version", GC_DSPASSEMBLER_VERSION);

  const std::string executable = argc > 0 ? std::filesystem::path(argv[0]).stem().string() : "";
  const auto tool =
      std::ranges::find(dsp::tools::kTools, executable, &dsp::tools::STool::mExecutable);
  if (tool != dsp::tools::kTools.end()) {
    app.description(tool->mDescription);
    tool->mSetUp(app);
  } else {
    app.description("Tools for the GameCube and Wii audio DSP");
    app.require_subcommand(1);
    for (const dsp::tools::STool& each : dsp::tools::kTools) {
      each.mSetUp(*app.add_subcommand(each.mName, each.mDescription));
    }
  }

  CLI11_PARSE(app, argc, argv);
  return 0;
}
