# gc-dspassembler

An assembler and disassembler for the audio DSP of the GameCube and Wii.

- The disassembler follows the program's code, so jump tables come out as data with labels, not as
  meaningless instructions.
- Its output assembles to exactly the same program. Words that assembly cannot express exactly are
  written as `cw`.
- The assembler takes the same source as Dolphin's DSPTool, and points at the exact spot of an error.

## Building

There are [releases](https://github.com/PrimeDecomp/gc-dspassembler/releases) for Linux, macOS and
Windows.

Needs CMake 3.25 and a C++23 compiler. [CLI11](https://github.com/CLIUtils/CLI11) is downloaded if it
is not installed.

```sh
cmake -B build
cmake --build build
ctest --test-dir build
```

The tests compare every instruction, and random programs, with running them in Dolphin's DSP
interpreter. `build/tests/DspFuzzer --help` lists more options.

## Using

`gc-dspassembler` holds all the tools. It runs the one that its file name asks for, or the one named
by its first argument, so these are the same:

```sh
gc-dspas ucode.ds -o ucode.bin
gc-dspassembler as ucode.ds -o ucode.bin
```

| Program     | Subcommand | Does                   |
| ----------- | ---------- | ---------------------- |
| `gc-dspas`  | `as`       | Assembles a program    |
| `gc-dspdis` | `dis`      | Disassembles a program |

Programs are raw big-endian words. `gc-dspdis -x` adds the address and words of every line. If a
program has code that nothing in it refers to, `-e ADDRESS` tells the disassembler where it starts.

The `DspAssembler` library can be used from CMake with `add_subdirectory`.

## Differences from DSPTool

- `clrl` can clear either accumulator; DSPTool always writes `$AC1.L`.
- `addpaxz` has its operands in the right bits; DSPTool swaps them.
- Operators have their usual precedence, and `a-b-c` is `(a-b)-c`.
- A register that the instruction cannot encode is an error, not a different register.
- `cw` takes a list of values.

## Credits

Apart from the interpreter that the tests use, no code was copied into this project, but it could not exist without the work of others:

- **Duddie** and **Tratax** reverse engineered the DSP. Duddie wrote the *GameCube DSP User's Manual*,
  the main reference for the instruction set.
- **Lioncache**, **BhaaL**, **Tilka**, **Pokechu22**, **xperia64** and **vpelletier** extended and
  corrected the manual, which is now
  [kept by Dolphin](https://github.com/dolphin-emu/dolphin/tree/master/docs/DSP).
- **Duddie**, **wntrmute** and **Hermes** are credited in the source of DSPTool's assembler, which
  defined the assembly syntax used here.
- **ector** is credited in Dolphin's source with finding some of the instructions.
- The [Dolphin Emulator Project](https://dolphin-emu.org) and its contributors maintain DSPTool and
  the emulation of the DSP. Both were used to learn how instructions behave, and DSPTool and
  Dolphin's DSP test programs to check this assembler's output. The tests include Dolphin's
  interpreter, in [its own folder](extern/dolphin-dsp).
- IBM's *PowerPC 750CL RISC Microprocessor User's Manual* (2007) is the source of the CPU timing in
  the comments.
- [CLI11](https://github.com/CLIUtils/CLI11), by Henry Schreiner and its contributors, reads the
  command line.
- [Metaforce](https://github.com/AxioDL/metaforce), by AxioDL, is where the code style and
  `.clang-format` come from.

## License

GPL-2.0-or-later, the same as Dolphin. See [LICENSE](LICENSE).
