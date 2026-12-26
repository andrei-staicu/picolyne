<p align="center"><img src="logo/logo.svg" width="260" alt="PicoLyne"></p>

# PicoLyne

A small language made for this board. It reads like Python, and the compiler that runs on the Pico itself turns it into native ARM code. There is no interpreter and no virtual machine, and nothing to install on a computer.

    # blink.lyne
    speed = 500

    every speed ms:
        led toggle

    when button:
        speed = speed // 2 if speed > 50 else 500
        print "now every {speed} ms"

    picolyne blink.lyne                    # compiles and runs it, in a few hundredths of a second
    picolyne -o /usr/local/bin/blink blink.lyne    # makes a command of it: this one has 340 bytes

`#!/bin/picolyne` as the first line makes a file a command, too. In `nano` and `vi`, files that end in `.lyne` get help with the indentation.

## Why another one
- **Fast.** Types are found by the compiler, not written: `x = 5` is a machine word in a register, a list of numbers is an array. A function is made once for each set of types that it is called with. Fractions are calculated by the processor's floating-point unit, which is one instruction for an addition.
- **No pauses.** Texts and lists belong to a variable and go away with it, so there is no garbage collector.
- **Events are part of the language.** `every 2 s:` and `when pin 14 == 0:` replace timers, interrupts and loops with `sleep`.
- **Small.** The compiler and the C library have 125 KB of flash together, shared with `cc`; programs begin at a few hundred bytes.
- **It is Linux around it.** Several programs run at once, a broken one dies alone, and `run("wifi")` or `fetch("https://..")` are one line.

| Microseconds, in the emulator | PicoLyne | `cc` on the board | gcc -O2 |
|---|---|---|---|
| Mandelbrot set, 48 x 24, 50 steps, fractions | 4192 | 4192 | 3509 |
| `fib(18)`, 8361 function calls | 1341 | 1164 | 553 |
| primes below 8192 | 3279 | 1591 | 1213 |

(`test/bench.lyne` here and `test/c/bench.c` in PicoLinux. PicoLyne checks every index and every division, the others do not.)

What it does not try to be: compatible with Python. The same text often runs in both, which is also how it is tested (thousands of random programs, compared with python3), but there are no classes, dictionaries, exceptions or imports.

## Values
| | |
|---|---|
| whole numbers | `42`, `0xff`, `0b101`, `1_000`: 32 bits, from -2147483648 to 2147483647, wrapping around |
| numbers with a fraction | `3.14`, `2e-3`: 32 bits, about 7 digits |
| `true`, `false` | |
| texts | `"..."` or `'...'`, `"""several lines"""`, `\n \t \e \x41`; bytes, not letters, are counted |
| lists | `[1, 2, 3]`, all elements of one kind |
| records | your own, see below |

A variable keeps its kind. When one gets both `1` and `0.5`, it holds fractions from the beginning; a number and a text in the same variable are an error.

Texts can contain values: `"x is {x}, half is {x / 2:.2f}"`. After the colon: width and digits as in C (`5`, `05`, `.2f`, `x`), `<8` to the left, `>8` to the right. `{{` is a bracket.

`b = a` copies a list; it does not give it a second name. Functions work on the caller's list.

## Calculating
`+ - * / // % **`, `& | ^ ~ << >>`, `== != < <= > >=` (also `1 < x < 10`), `and or not`, `in`, `not in`, `a if c else b`. As in Python, `/` always gives a fraction and `//` rounds down. Dividing by zero, an index outside of a list and a text that is not a number stop the program and name the line.

## Statements
    if x > 3:                     while x < 10:            for i in range(10):
        ...                           x += 1               for v in [3, 1, 2]:
    elif x == 3:                  repeat 5:                for c in "abc":
        ...                           ...
    else:                         forever:                 a, b = b, a
        ...                           ...                  break   continue   pass   stop

`print a, b, "text"` separates with blanks; `print a, end=""` stays on the line; brackets are allowed. `wait 0.5 s`, `wait 20 ms`, `wait 1 min`.

    def area(w, h=1):
        return w * h

Functions can be used before they are written, call themselves, and have defaults. The first use of a name in a function decides whose it is: `t = 0` makes a variable of its own, `count += 1` works with the one of the main program. `global items` at the beginning says it for names that only get a new value.

    record Ball:
        x = 0.0
        speed = 1.5
        alive = true

    balls = []
    b = Ball()
    b.x = 3
    balls.append(b)
    for ball in balls:
        ball.x += ball.speed

Fields are numbers or true/false.

## Events
    every 10 s:                   # also: every n ms:
    when temperature() > 40:      # once, each time that it becomes true
    when pin 14 == 0:

They stand at the left edge and wait their turn: the main program runs to its end, then the events take over until `stop` or Ctrl-C. Conditions are looked at about 100 times a second.

## The board
| | |
|---|---|
| `pin 15 on`, `off`, `toggle`, `pin 15 = x > 3` | drives a pin (0 to 22, 26 to 28) |
| `pin 14`, `pin 14 pullup`, `pulldown` | reads it; the resistor for a button |
| `led on`, `off`, `toggle` | the light on the board |
| `button` | the BOOTSEL button |
| `analog(26)` | volts on pin 26, 27 or 28 |
| `pwm(15, 1000, 50)`, `servo(15, 90)` | pin, hertz, percent; pin, degrees |
| `temperature()` | of the chip |
| `millis()`, `micros()`, `time("%H:%M")` | clocks |

## Functions
Numbers: `abs min max round floor ceil sqrt sin cos tan asin acos atan atan2 exp log log10 log2 hypot random(1, 6) pi int float bool str chr ord`

Lists: `len sum min max sorted list(100, 0)`, `l.append(x) l.insert(0, x) l.pop() l.remove(i) l.clear() l.sort() l.reverse() l.index(x)`, `l[0] l[-1]`. `remove` takes a position, not a value.

Texts: `len(t) t[0] t[-1] t[2:5] t * 3`, `t.upper() lower() strip() split(",") split() replace(a, b) find(x) count(x) startswith(x) endswith(x) isnumber()`, `", ".join(list)`

Files and the system: `read(file) write(file, text) append(file, text) exists(file) input("Name? ") eof() arg(1) args() run(command) output(command) fetch(url)`

More in `/usr/share/examples`.

## How it works
`src/picolyne.c` reads the text several times. Each time it learns more about the kinds of the variables, until nothing changes; then `src/gen.c`, which `cc` uses too, writes Thumb-2 code with the busiest variables in registers. What programs have in common (`libc/pl.c` for texts, lists, pins and events) is in flash once, at a fixed place.
