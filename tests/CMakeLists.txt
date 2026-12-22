# SPDX-License-Identifier: GPL-2.0-or-later
add_executable(DspAssemblerTests DspAssemblerTests.cpp)
target_link_libraries(DspAssemblerTests PRIVATE DspAssembler)
set_warnings(DspAssemblerTests)
add_test(NAME DspAssemblerTests COMMAND DspAssemblerTests)
