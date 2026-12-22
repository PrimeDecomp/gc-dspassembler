# SPDX-License-Identifier: GPL-2.0-or-later
add_executable(DspAssemblerTests DspAssemblerTests.cpp)
target_link_libraries(DspAssemblerTests PRIVATE DspAssembler)
set_warnings(DspAssemblerTests)
add_test(NAME DspAssemblerTests COMMAND DspAssemblerTests)

# Compares with Dolphin's DSP interpreter. Pass it --rom, --coef, --card and --gba to also run the
# programs of the Dolphin SDK, which are not included here.
add_executable(DspFuzzer CDspMachine.cpp DspFuzzer.cpp)
target_link_libraries(DspFuzzer PRIVATE DspAssembler DolphinDsp CLI11::CLI11)
set_warnings(DspFuzzer)
add_test(NAME DspFuzzer COMMAND DspFuzzer --rounds 4)
