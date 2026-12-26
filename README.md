# FellaPC

All-in-keyboard, 6502-based PC with built-in BASIC interpreter.

Features:

- BASIC interpreter,
- 6502/65C02/W65C02S CPU @1.8432 MHz,
- 32 KiB of ROM, 24 KiB of static RAM,
- 640x480@60Hz VGA adapter with character generator (80x60 black and white text mode only),
- 6522 VIA for onboard control, I2C EEPROM and user port,
- 32 KiB of EEPROM for storing BASIC programs,
- 2 UARTs (USB-C and RS-232),
- 68 or 63 key mechanical keyboard,
- edge connector expansion port,
- powered via USB-C port.

<table>
  <tr>
    <td width="36%"><img src="img/computer1.jpg" alt="FellaPC, front view"></td>
    <td width="25%"><img src="img/computer2.jpg" alt="FellaPC, rear view with the connectors"></td>
    <td width="39%"><img src="img/internals.jpg" alt="Main board of an earlier revision"></td>
  </tr>
</table>

## Repository

| Directory                    | Contents                                                     |
|------------------------------|--------------------------------------------------------------|
| [kicad](kicad)               | main board project and production files ([schematic](schematic.pdf)) |
| [keyboard2](https://github.com/agkaminski/keyboard2) | keyboards, 68 and 63 keys (submodule) |
| [firmware](firmware)         | ROM contents: drivers and the BASIC interpreter              |
| [vga](vga)                   | VGA timing CPLD and font ROM                                 |
| [expansion/cart](expansion/cart) | ROM cartridge for the expansion port                     |
| [expansion/emulator](expansion/emulator) | ROM emulator, for firmware development           |
| [mechanical](mechanical)     | 3D printed case                                              |
| [sim](sim)                   | simulator of the whole computer                              |

Some parts are git submodules, so clone with:

```
git clone --recurse-submodules https://github.com/agkaminski/FellaPC.git
```

See also the [memory map](memmap.md).

## Simulator

FellaPC can be tried without the hardware. The simulator runs an unmodified ROM image and
simulates the whole computer: CPU, memory, VGA, keyboard, EEPROM and serial ports. It also
has a simple debugger. It works on Linux and macOS.

```
cmake -S sim -B sim/build
cmake --build sim/build -j
sim/build/fellasim --eeprom eeprom.bin firmware/firmware.bin
```

Required packages, options and keys are described in the [simulator README](sim/README.md).

## Firmware

Building requires the [cc65](https://cc65.github.io/) toolchain and the submodules:

```
make -C firmware
```

The result, `firmware/firmware.bin`, is a 32 KiB image ready to be programmed into
a 27C256 EPROM (or compatible) or to be run in the simulator. The keyboard layout is
selected by `KEYBOARD_SIZE` in `firmware/keyboard.c`: 63 (default) or 68.

`firmware.bin` from the v1.0 release is for the older revisions A and B. It doesn't work on
rev C and later, nor in the simulator, because the memory map has changed.

## BASIC

FellaPC provides a subset of the BASIC language (partially inspired by C64 BASIC).

### Program editing

A simple line editor is provided, code is entered line by line. To insert a new line or
overwrite an existing one, type in the line number followed by the code. To delete a line,
type in its number alone. Keywords and variable names are not case-sensitive.

Example:

```
10 FOR I = 0 TO 10
20 PRINT I
30 NEXT I
```

Let's say we want to change line number 20 to print a square of I instead. To do this,
simply type in a new version of this line:

```
20 PRINT I*I
```

The program will be updated:

```
LIST

10 FOR I = 0 TO 10
20 PRINT I*I
30 NEXT I

Ready
```

A running program can be stopped with the Esc key.

### Commands

The following commands are supported:

#### PRINT

Print out to the screen.

Syntax examples:

```
PRINT "String"
PRINT "String", variable
PRINT "String"; variable
PRINT variable
PRINT var1, var2
```

`,` moves to the next tab stop, `;` prints a single space.

#### INPUT

Prompt the user for input, real numbers only.

Syntax examples:

```
INPUT var
INPUT "Prompt", var
```

#### FOR, TO, STEP, NEXT

Used for loops. Loops can be interlaced and nested without a limit (apart from the computer
memory capacity). `STEP` is optional, 1 by default.

Syntax example:

```
10 FOR I=0 TO 10 STEP 2
20 PRINT I
30 NEXT I
```

The above loop will output:

```
0
2
4
6
8
```

Note that, unlike in most BASIC dialects, the loop ends when the variable reaches the limit,
so the limit itself is not included. The body is always executed at least once. Counting
down (negative `STEP`) is not supported, such a loop ends after the first pass.

#### GOTO

Jump to the given line. The target has to be a number, not an expression.

Syntax example:

```
10 GOTO 30
20 PRINT "foo"
30 PRINT "bar"
```

The above code will output only `bar`, as `foo` has been skipped by `GOTO`.

#### GOSUB, RETURN

Similar to GOTO, but allows returning from the destination of the jump via `RETURN`.
The return address (line after `GOSUB`) is placed on the return stack. There is no limit
on the stack depth (apart from the computer memory capacity).

Syntax example:

```
10 GOSUB 200
20 PRINT "bar"
30 END
200 PRINT "foo"
210 RETURN
```

The above code will output:

```
foo
bar
```

#### IF, THEN, ELSE

Conditional jump. `THEN` and `ELSE` have to be followed by a line number, not by a command.
`ELSE` is optional, without it the execution continues from the next line.

Syntax example:

```
10 var = 5
20 IF var > 10 THEN 100 ELSE 200
100 PRINT "foo"
110 END
200 PRINT "bar"
```

The above code will output only `bar`, as `var` is not greater than 10.

#### CLEAR

Clear the screen and return the cursor to the home position.

#### END

End program execution, return to the interactive mode.

#### RUN

Starts execution of the program. Variables keep their values from before. Can be used in the interactive mode only.

#### NEW

Removes the program and all variables from the memory. Can be used in the interactive mode only.

#### LIST

Displays the program. Can be used in the interactive mode only.

#### SAVE

Stores the program in the non-volatile memory (EEPROM), replacing the previous one. Can be used in the interactive mode only.

#### LOAD

Loads the program from the non-volatile memory. Lines already entered are kept, unless the
loaded program has the same line numbers, so use `NEW` first to start clean. Can be used in the interactive mode only.

#### ABS()

Returns the absolute value.

Syntax example:

```
10 PRINT ABS(-5)
20 PRINT ABS(5)
```

This program will output:

```
5
5
```

#### FRE

Pseudo-variable. Returns available BASIC memory in bytes.

#### INT()

Rounds the number down to an integer, so `INT(-3.5)` is -4.

Syntax example:

```
PRINT INT(3.1412)
```

Will output `3`.

#### RND

Pseudo-variable. Returns a random real number, from 0 (included) to 1 (excluded).

#### PEEK(), POKE()

Functions that allow direct reading and modification of the computer memory.

Syntax examples:

```
PRINT PEEK(20000)
```

Displays the value of the memory at the address 20000.

```
POKE(20000, 42)
```

Stores 42 at the address 20000. Addresses are decimal, see the [memory map](memmap.md).

#### Operators

The following operators are supported:

```
( ) * + , - / ; < = > <= >= AND NOT OR
```

There is no `<>` operator, use `NOT a = b` instead. Comparisons and logical operators return
1 (true) or 0 (false).

#### Variables

Variables are declared on the first use:

```
a = 5
var = 42
```

All variables are real numbers. Reading a variable that has not been set is an error.

### Errors

Errors are reported as a number, preceded by the line number if a program was running:

| Error | Meaning                                                    |
|-------|------------------------------------------------------------|
| 1     | unknown variable                                           |
| 2     | out of memory                                              |
| 7     | syntax error, sometimes also out of memory                 |
| 15    | line number out of range                                   |

## Limitations

The following hardware features are not handled by the firmware:

- both UARTs,
- 6522 VIA (apart from I2C and VGA font selection),
- interrupts (only NMI/VBLANK is handled).

These features can still be used by the `PEEK` and `POKE` keywords of BASIC, except for
interrupts.

### Revisions A and B

The limitations of the firmware come from the limited size of the ROM and poor performance of
the cc65 C compiler. 16 KiB of program memory was thought to be just enough to fit a full BASIC
interpreter. Alas, cc65 hardly optimizes for the code size at all, and the 6502 is infamous for
not playing nice with the C language. The ROM space was running out at the end of the
development, so some features were removed or abandoned and some functions were rewritten in
assembly (which provides huge savings). It was decided against writing the BASIC interpreter
itself in assembly, in the hope of reusing it in future projects. Writing the whole firmware in
assembly would also prolong the project and make it more difficult to maintain.

Visual glitches are expected on the VGA output when the VRAM is being modified. The CPU is too
slow and the DRAM refresh takes too long to perform any operation during VBLANK.

## PCB

The current revision of the main board is D. Both the main board and the keyboard are 2-layer
designs. Production files are in [kicad/production](kicad/production).

Main board revision D, rendered from the production gerbers:

<img src="img/top.png" alt="Main board, top side">

<img src="img/bottom.png" alt="Main board, bottom side">

### Changes in revision D

Revision D is software compatible with rev C. The differences are:

- USB-C: correct CC resistors (5.1 kΩ), so the computer can also be powered with a C-to-C cable,
- USB UART: CTS is tied low, on rev C it was left floating and could block the transmitter,
- RS-232: works with a 3-wire cable (CTS has a pull-up), separate capacitors for both MAX232
  charge pump outputs,
- VGA: row address and scroll registers are changed only by writes, no bus conflict between
  the CPU and the video memory, slightly higher video signal level,
- keyboard: writing to its address no longer causes a bus conflict,
- read strobe is no longer gated with the clock, which gives an NMOS 6502 enough data hold time
  when reading the memory,
- simplified ROM address decoder (one chip less), A15 and R/W have pull-ups,
- 74HCT parts where a TTL-level output drives the logic; the font ROM should be a CMOS part
  (27C64),
- more reliable power-on reset; the reset button is gone, the J7 header remains,
- smaller bulk capacitance on the USB power input,
- different footprint of the user port connector (DB25).

## Case

The case is provided as [STL files](mechanical) designed for FDM 3D printing. The version for
the 68-key keyboard has three parts:

- keyboard (`keyboard.stl`),
- main body (`body.stl`),
- bottom panel (`bottom.stl`).

The smaller version, for the 63-key keyboard, has two: `mini-Body.stl` and `mini-Bottom.stl`.

All parts are too big to be printed in one piece on most 3D printers, so cutting
the model during slicing and gluing them back together after printing might be needed.
Threaded inserts have to be embedded in the plastic.

Hardware needed for the 68-key version:

- threaded inserts:
  - M3 4x5 mm, 9 pieces,
  - M3 4x4 mm, 4 pieces,
- bolts:
  - M3x4 or M3x5 for the keyboard and the main board, 8 pieces,
  - M3x25 for the main body, 5 pieces.

## License

FellaPC is released under [CC0 1.0](LICENSE), except for the parts that have their own license
files, such as the [simulator](sim/LICENSE) (MIT) and the submodules.
