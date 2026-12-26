# Qucs-Smith: Smith chart impedance matching for Qucs-S

An interactive Smith chart tool for designing matching networks with lumped
elements, transmission lines and stubs. Finished designs go into
[Qucs-S](https://github.com/ra3xdh/qucs_s) as a ready-to-simulate schematic.

This is an independent companion tool. It is not part of the official Qucs-S
release.

![Matched load with its frequency response](docs/smith-chart.png)

## Features

- Add series and shunt L and C, T-lines, open and short stubs, and `.s2p` blocks
- Auto Match: L-match, quarter-wave and stub solutions
- Frequency sweep with return loss, VSWR and bandwidth, computed by the Qucs-S
  engine (`qucsator_rf`) when it is found
- VSWR and Q circles
- Export to Qucs-S, save projects, write a Markdown report

## Use it with Qucs-S

1. Set `ZL`, `Z0` and `f0`, then build a network by hand or with **Auto Match**.
2. Open the **Export** tab and click **Copy Full Schematic**.
3. In Qucs-S, make a new schematic, press **Ctrl+V** and click to place it.
4. Save the schematic and press **Simulate**.

The pasted schematic has both ports, your network, the S-parameter simulation,
the dB equations and an S11/S21 plot. The load's reactance appears as a series
`LZL` or `CZL` in front of port 2.

![The pasted schematic simulated in Qucs-S 26.1.0](docs/simulated-in-qucs-s.png)

The export follows your Qucs-S installation:

- **Version:** Qucs-S only pastes a schematic stamped with its own version, so
  the tool asks the installed `qucs-s` for it.
- **Simulator:** with Ngspice the plot uses a `NutmegEq` block, with QucsatorRF
  an `Eqn` block. If you switch simulator in Qucs-S, copy the schematic again.

**Copy Network** copies only the matching elements, without ports or plot.

## Build

Needs Qt 6 (Core, Gui, Widgets), CMake and a C++17 compiler. On Windows with
[MSYS2](https://www.msys2.org), in the UCRT64 shell:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,qt6-base,cmake,ninja}
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/qucs-ssmith.exe
```

## Install next to Qucs-S (Windows)

Copy `build/qucs-ssmith.exe` into the Qucs-S `bin` folder, usually
`C:\Program Files\Qucs-S\bin` (needs administrator rights). It then uses the Qt
libraries and the engine that Qucs-S ships, and you can start it directly from
there. The official Qucs-S has no Tools menu entry for it.

The tool looks for `qucs-s` and `qucsator_rf` beside itself, then on `PATH`,
then in the default Windows install folder. Set `QUCS_S` or `QUCSATOR_RF` to the
full path of a program to use a different one.

## Building inside the Qucs-S source tree

Place this folder in the Qucs-S source tree as `qucs-smith` and add
`add_subdirectory( qucs-smith )` to the top-level `CMakeLists.txt`.

## Tested with

Windows 11 and Qucs-S 26.1.0: paste, simulation with Ngspice, the netlist and
`dB` equations with QucsatorRF, and the sweep through the bundled engine.
Linux and macOS have not been tested.

## Known limitations

- `.s2p` blocks are not included in the exported schematic.
- A reactive source impedance (`Zs* (jX)`) is not reliably applied by Auto
  Match, and the export uses only the real part of `Zs*` for port 1.
- Return loss and VSWR in the tool are referenced to `Z0`.

## License

GNU General Public License, version 2. See [COPYING](COPYING).
