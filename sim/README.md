# FellaPC simulator

Simulates the whole computer, cycle by cycle: NMOS 6502 at 1.8432 MHz, RAM, ROM, VGA
card with the 80x60 text mode, keyboard matrix, VIA, I2C EEPROM and both 6551 serial
ports. It knows nothing about the firmware, so it runs any ROM image.

## Build

Linux or macOS (serial ports use POSIX), CMake 3.16+ and a C11 compiler:

    cmake -S sim -B sim/build
    cmake --build sim/build -j

The CPU core, [simak65](https://github.com/agkaminski/simak65), is a git submodule. CMake
downloads it if it's missing, but never updates it later. After pulling a change of its
version run `git submodule update sim/third_party/simak65`.

SDL3 is taken from the system. If it's not there, SDL 3.4.22 is downloaded and built.
On Debian or Ubuntu this needs the headers of the window system first:

    sudo apt install build-essential cmake git libx11-dev libxext-dev libxrandr-dev \
        libxcursor-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev \
        libwayland-dev wayland-protocols libegl-dev

`-DFELLASIM_GUI=OFF` builds a version without the window, that doesn't need SDL.

## Usage

    sim/build/fellasim --eeprom eeprom.bin firmware.bin

The ROM is a 32 KiB binary image of 0x8000-0xFFFF. A smaller one is placed at the end
of the address space. Without `--eeprom` contents of the EEPROM are lost at exit.
`--help` lists all options.

| Key                     | Function                        |
|-------------------------|---------------------------------|
| Pause or Ctrl+Alt+P     | pause and open the debugger, resume |
| Ctrl+Alt+R              | reset                           |
| Menu or right Meta      | Fn                              |

Other keys go to the simulated keyboard, by their position on a US keyboard. Keys that
FellaPC doesn't have (F1-F12, `` ` ``) are pressed as a combination with Fn.
`--keyboard 68` selects the 68-key layout.

### Serial ports

`--usb` is UART 1 (0x7400) and `--rs232` is UART 2 (0x7800). Each can be connected to:

| Connection     | Meaning                                                   |
|----------------|-----------------------------------------------------------|
| `none`         | nothing (default)                                         |
| `stdio`        | the terminal the simulator was started from               |
| `tcp:PORT`     | TCP server on localhost, e.g. for `nc localhost PORT`     |
| `pty`          | new pseudo terminal, its name is printed at the start     |
| `/dev/ttyUSB0` | real serial port, set to the baud rate chosen by the ROM  |

### Debugger

Pausing stops the computer after the current instruction and opens a window with the
CPU registers, interrupt lines, the stack and a memory view. Looking at the memory has no
side effects on the I/O chips. Closing the window resumes the computer.

| Key                               | Function                                  |
|-----------------------------------|-------------------------------------------|
| 0-F, Enter                        | go to an address                          |
| arrows, PgUp/PgDn, Home/End, wheel | move                                     |
| Tab                               | CPU address space, video RAM, EEPROM      |
| P, K                              | go to PC, to the stack                    |
| S                                 | execute one instruction                   |

`--paused` starts with the debugger open, before the first instruction.

### Without the window

`--headless --seconds N` runs N seconds of the simulated time, `--speed 0` doesn't wait
for the real time. With `--type`, `--text` and `--screenshot` it can test the firmware:

    fellasim --headless --speed 0 --seconds 5 --type 'PRINT 2+2\n' --text firmware.bin

## CPU cores

| `-DFELLASIM_CPU=` | CPU        | Core                                                     |
|-------------------|------------|----------------------------------------------------------|
| `simak65`         | NMOS 6502  | [simak65](https://github.com/agkaminski/simak65), default |
| `qe6502`          | WDC 65C02  | [qe6502](https://github.com/nnqe/qe6502)                 |

CMake remembers the choice in the build directory. One configured when qe6502 was the
default still uses it, until the option is given or the directory is removed.

simak65 executes whole instructions, but with a bus access in every cycle, so other chips
still see the right timing. Undocumented instructions are NOPs.
After power-up the D flag is set on purpose, to expose programs without `CLD`.

qe6502 is an unmodified copy of commit 7af43ce. It has no WAI and STP, so
`src/cpu_qe6502.c` adds them.

### Adding another one

`src/cpu.h` is all that the simulator knows about the CPU. To use another core, write
`src/cpu_<name>.c` with the functions declared there, add the sources of the core to the
`cpu` library in `CMakeLists.txt` and configure with `-DFELLASIM_CPU=<name>`.

The core gets two functions, to read and to write the bus. Each call is one clock cycle.
A core that executes whole instructions at once fits too: `cpu_step()` returns the number
of cycles, and the missing ones are added after the instruction.

## Tests

    ctest --test-dir sim/build --output-on-failure

With `-DFELLASIM_DORMANN_DIR=<dir>` also the CPU tests of Klaus Dormann are run, see
`tests/CMakeLists.txt` for names of the images. Tests of the 65C02 instructions are run only with qe6502.

## Differences from the hardware

The simulated board is rev D. Earlier revisions differ in one thing: reading VRA or VSCRL
(0x6400, 0x6800) also changes them.

- Access to the video memory while the picture is drawn doesn't disturb the picture.
- Nothing on the bus reads as 0xFF, because of the pull-ups.
- Lines DCD, DSR and CTS of the serial ports are always active.
- Serial chips are plain 6551, without bugs of the W65C51N.
- RAM is cleared at the start, on the hardware its contents are random.

## License

The simulator, everything in this directory, is available under the [MIT license](LICENSE),
unlike the rest of the repository, which is CC0. CPU cores in `third_party` have
their own licenses: BSD (simak65) and MIT (qe6502). Keep the notices of the simulator and
of the core it was built with when distributing it, also as a binary.
