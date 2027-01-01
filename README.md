<p align="center"><img src="logo/logo.svg" width="260" alt="PicoLyne"></p>

<p align="center"><b><a href="https://andrei-staicu.github.io/picolyne/">Website</a></b> &nbsp;|&nbsp; <a href="https://andrei-staicu.github.io/picolinux/#install">Get it with PicoLinux</a></p>

# PicoLyne

A small language made for one board, the Raspberry Pi Pico 2 W with PicoLinux. It reads like Python. The compiler runs on the board and turns a program into native ARM code in a few hundredths of a second: there is no interpreter and no virtual machine, and nothing to install on a computer.

> **Public beta**, running on real boards. PicoLyne is part of [PicoLinux](https://github.com/andrei-staicu/picolinux), comes in the same file and has the same version number. To get it, [install PicoLinux](https://github.com/andrei-staicu/picolinux#install-macos-linux-windows).

    # blink.lyne
    speed = 500

    every speed ms:
        led toggle

    when button:
        speed = speed // 2 if speed > 50 else 500
        print "now every {speed} ms"

A web page with the temperature and a switch for the light is not much longer:

    when request "/":
        reply "<h1>{temp():.1f} C</h1><a href=/on>light on</a>"
    when request "/on":
        led on
        reply "it is on"

## The first five minutes
Log in to the board and type `picolyne`. Every line is compiled and runs at once:

    >>> led on
    >>> temp()
    27.0914
    >>> l = [3, 1, 2]
    >>> sorted(l), sum(l)
    [1, 2, 3] 6
    >>> for i in range(3): print i * i
    0
    1
    4

The arrows bring earlier lines back, `help` shows examples, Ctrl-C ends what is running, `stop` or Ctrl-D leaves. A program is a file: write it with `nano blink.lyne` (it helps with the indentation), then

    picolyne blink.lyne                            # compiles and runs it
    picolyne -o /usr/local/bin/blink blink.lyne    # makes a command of it: this one has 292 bytes

`#!/bin/picolyne` as the first line and `chmod +x` make a file a command, too. More programs are in `/usr/share/examples`.

When something is wrong, the compiler shows the place and what was probably meant:

    blink.lyne:5: error: there is no function 'tepm'. Is it 'temp'?
        print tepm()
              ^

## Why another one
- **Fast.** Kinds are found by the compiler, not written: `x = 5` is a machine word in a register, a list of numbers is an array. A function is made once for each set of kinds that it is called with.
- **No pauses.** Texts, lists and dictionaries belong to a variable and go away with it. There is no garbage collector that stops the program for a moment.
- **Events are part of the language.** `every 2 s:`, `when pin 14 falls:`, `when request "/":`, `when input:` replace timers, interrupts, sockets and loops with `sleep`. They all work in one program at the same time.
- **Mistakes are found early.** A misspelled name or a text where a number belongs is an error before the program starts, not after an hour.
- **It is Linux around it.** Several programs run at once, a broken one dies alone, and `run("wifi")` or `fetch("https://..")` are one line.

### Compared with MicroPython
The same text (`test/speed.lyne`, ten small jobs) on the same Pico 2 W at 150 MHz, one after the other, in microseconds; the best of ten runs for PicoLyne and of five for MicroPython:

| | PicoLyne | MicroPython 1.29 | with `@micropython.native` | PicoLyne is faster than MicroPython by |
|---|---|---|---|---|
| Mandelbrot set, fractions | 3 354 | 798 226 | 716 964 | 238 x |
| `fib(18)`, 8361 calls | 596 | 58 890 | 35 855 | 99 x |
| primes below 8192 | 2 320 | 99 340 | 49 781 | 43 x |
| bubble sort of 150 numbers | 1 615 | 153 575 | 97 174 | 95 x |
| 2000 fractions into a list, their average | 1 853 | 31 387 | 26 258 | 17 x |
| matrix 12 x 12, lists in lists | 621 | 13 627 | 9 134 | 22 x |
| dictionary with 1000 numbers, 3000 searches | 5 917 | 220 242 | 213 552 | 37 x |
| a text grows by 500 pieces | 4 705 | 127 105 | 128 950 | 27 x |
| `sort()` of 1000 numbers | 2 435 | 8 856 | 7 622 | 4 x |
| counting words: split and dictionary | 2 720 | 8 225 | 7 714 | 3 x |

How this was measured, so that you can judge it: MicroPython 1.29.0 was built from its sources for `RPI_PICO2` with its normal settings; only its file system was left out, so that the files of PicoLinux stayed on the board. PicoLyne's whole numbers have 32 bits and wrap around, MicroPython's grow; its fractions are 32 bits in both. `@micropython.viper` can be faster than `native` for whole numbers, but the program has to be written for it with types. MicroPython runs on many boards, has classes, exceptions of many kinds and a big library: if you need those, use it. `test/speed.sh` repeats the MicroPython part in the simulator, which does not count the waits for the flash; the board needs up to 14 % more time.

Against C, the same eleven jobs written the way one writes them in each language (`test/versus.lyne`, `test/c/versus.c` in PicoLinux, run with `test/versus.sh`), best of thirty runs on a real Pico 2 W with PicoLinux 1.13.3, in microseconds; `gcc -O3` was measured with 1.13.0, best of ten:

| | PicoLyne | gcc -O2 | gcc -O3 | PicoLyne needs, of the time of -O2 |
|---|---|---|---|---|
| sum of 2000 fractions | 74 | 87 | 93 | 0.85 |
| `fib(18)` | 600 | 663 | 671 | 0.90 |
| matrix 16 x 16 in flat lists | 258 | 283 | 142 | 0.91 |
| primes below 8192 | 1 325 | 1 408 | 1 419 | 0.94 |
| Mandelbrot set, 48 x 24 | 3 335 | 3 538 | 3 539 | 0.94 |
| product of two lists of 2000 fractions | 101 | 104 | 116 | 0.97 |
| greatest common divisor, 59 x 59 pairs | 970 | 979 | 986 | 0.99 |
| mean of neighbours in a list of 2000 | 182 | 181 | 170 | 1.01 |
| CRC-16 of 256 numbers | 101 | 99 | 80 | 1.02 |
| Collatz, all numbers below 1000 | 3 529 | 3 244 | 3 121 | 1.09 |
| bubble sort of 150 numbers | 1 415 | 1 289 | 1 291 | 1.10 |

PicoLyne wins seven of them against `gcc -O2` and loses four. `gcc -O3` is faster than PicoLyne in five of the eleven, by up to a half. PicoLyne checks every index and every division on top, C does not.

Up to 1.13.1 the two jobs that add up fractions from a list were the weak place, 17 and 31 % slower than C. That was the price of memory protection: the first look at a list cost more than 20 microseconds, until the kernel had allowed the program its memory. Since 1.13.3 it costs 2. In the middle of thirty runs, on the same board on the same day, the sum went from 138 to 89 microseconds and the product from 154 to 116. The other side of it: a short job right after a line of output takes some 10 microseconds more than before, in C too.

The same eleven jobs in MicroPython 1.29, on the same board, in microseconds, the best of five runs, beside PicoLyne in 1.13.0:

| | PicoLyne | MicroPython | with `@micropython.native` | PicoLyne is faster than MicroPython by |
|---|---|---|---|---|
| `fib(18)` | 609 | 58 915 | 35 865 | 97 x |
| primes below 8192 | 1 325 | 89 715 | 47 296 | 68 x |
| Mandelbrot set, 48 x 24 | 3 337 | 905 781 | 819 652 | 271 x |
| matrix 16 x 16 in flat lists | 273 | 31 944 | 20 656 | 117 x |
| CRC-16 of 256 numbers | 107 | 9 280 | 4 666 | 87 x |
| greatest common divisor, 59 x 59 pairs | 976 | 36 123 | 14 623 | 37 x |
| mean of neighbours in a list of 2000 | 191 | 39 464 | 33 467 | 207 x |
| Collatz, all numbers below 1000 | 3 530 | 305 293 | 167 895 | 86 x |
| bubble sort of 150 numbers | 1 413 | 152 418 | 96 852 | 108 x |
| sum of 2000 fractions | 109 | 15 736 | 14 044 | 144 x |
| product of two lists of 2000 fractions | 148 | 20 816 | 17 172 | 141 x |

Between 37 and 271 times, and between 15 and 246 times with `native`. (`test/versus-mp.sh` does it in the simulator.)

### What comes next
More speed. The weak place of the first versions, fractions from a list, is done; next are the jobs where C is still ahead: bubble sort and Collatz.

### What it does not try to be
Compatible with Python. Much text runs in both, which is also how it is tested (thousands of random programs, compared with python3), but there are no classes, tuples, sets or generators, a variable keeps its kind, and whole numbers have 32 bits. Fractions have about seven digits, of which `print` shows six, and texts inside of a printed list have double quotes.

# The language
## Values
| | |
|---|---|
| whole numbers | `42`, `0xff`, `0b101`, `1_000`: 32 bits, from -2147483648 to 2147483647, wrapping around |
| numbers with a fraction | `3.14`, `2e-3`: 32 bits, about 7 digits |
| `true`, `false` | also `True`, `False` |
| texts | `"..."` or `'...'`, `"""several lines"""`, `\n \t \e \x41`; bytes, not letters, are counted |
| lists | `[1, 2, 3]`, all elements of one kind; also lists in lists |
| dictionaries | `{"ann": 31, "bob": 25}`; the keys are texts or whole numbers; they stay in order |
| records | your own, see below |

A variable keeps its kind. When one gets both `1` and `0.5`, it holds fractions from the beginning; a number and a text in the same variable are an error. The variable of a `for` loop may be used again for something else.

Texts can contain values: `"x is {x}, half is {x / 2:.2f}"`, `"{x=}"` also prints the name. After the colon: a sign for the side `<` `>` `^` (with another letter than a blank before it, if you like), the width, the digits, and `x` for hexadecimal: `{name:<10}`, `{n:05}`, `{t:8.1f}`, `{title:=^20}`. `{{` is a bracket; `{"a": 1}` inside of a text is left as it is.

`b = a` copies a list, a dictionary or a record; it does not give it a second name. Functions work on the caller's list, and `for row in grid:` on the elements themselves.

## Calculating
`+ - * / // % **`, `& | ^ ~ << >>`, `== != < <= > >=` (also `1 < x < 10`), `and or not`, `in`, `not in`, `a if c else b`. As in Python, `/` always gives a fraction and `//` rounds down.

## Statements
    if x > 3:                     while x < 10:            for i in range(10):
        ...                           x += 1               for v in [3, 1, 2]:
    elif x == 3:                  repeat 5:                for c in "abc":
        ...                           ...                  for i, v in enumerate(l):
    else:                         forever:                 for a, b in zip(l, m):
        ...                           ...                  for key, value in d.items():

    a, b = b, a      break   continue   pass   stop        del d["key"]

`print a, b, "text"` separates with blanks; `print a, end=""` stays on the line, `sep=", "` puts something else between them; brackets are allowed. A text alone on its line does nothing: it describes the program or a function, as in Python. `stop` or `exit()` ends the program. `wait 0.5 s`, `wait 20 ms`, `wait 1 min`.

## Lists and dictionaries
    squares = [x * x for x in range(10) if x % 2 == 0]
    grid = [[0] * 8 for y in range(4)]
    grid[2][5] = 1
    last = squares[-1]
    part = squares[1:3]               # also [::2], [::-1]; the same for texts

    count = {}
    for w in text.split(): count[w] = count.get(w, 0) + 1
    for w in sorted(count): print w, count[w]
    if "ann" in count: del count["ann"]

`l.append(x) l.insert(0, x) l.extend(m) l.pop() l.pop(i) l.remove(x) l.clear() l.sort() l.sort(reverse=true) l.reverse() l.index(x) l.count(x) l.copy()`, `l + m`, `l * 3`, `l += m`, `l == m`

`sorted(l)` gives a new list, `sorted(l, reverse=true)` the other way round, `sorted(records, key=speed)` by a field.

`d[k] d.get(k, 0) d.keys() d.values() d.items() d.remove(k) d.clear() len(d)`

`sum(x * x for x in l)` works for `sum min max any all sorted`.

## Functions
    def area(w, h=1):
        return w * h

    print area(3), area(3, 4), area(h=2, w=5)

    def smallest_and_largest(l):
        return min(l), max(l)

    lo, hi = smallest_and_largest([4, 9, 2])      # `return f(x)` passes all of them on

Functions can be used before they are written and call themselves. The first use of a name in a function decides whose it is: `t = 0` makes a variable of its own, `count += 1` works with the one of the main program. `global items` at the beginning says it for names that only get a new value.

## Records
    record Ball:
        x = 0.0
        speed = 1.5
        name = "ball"
        trace = []

    balls = [Ball(), Ball(3, 0.5), Ball(name="red")]
    for ball in balls:
        ball.x += ball.speed
        ball.trace.append(ball.x)
    balls.sort(key=x, reverse=true)

A field is a number, true or false, a text, a list or a dictionary. Records can be results of functions and elements of lists and dictionaries.

## Errors
An index outside of a list, a missing key, a division by zero, a text that is not a number or a file that is not there stop the program and name the line. Inside of `try` they do not:

    try:
        n = int(input("How many? "))
    except e:
        print "that did not work:", e

`raise "too hot"` makes an error of your own. There is one kind of error only, a text. What a function had in memory when it went wrong is given back.

## Several files
`import tools` uses `tools.lyne` beside the program (or in `/usr/local/lib/lyne`, or `/usr/local/share/lyne`, where packages put theirs): `tools.area(3)`, `tools.limit`. Also `import tools as t`, `import tools, motor` and `from tools import area, Ball`. What stands outside of functions there runs once.

### Ready-made modules
Every minute into a file, and now at `http://pico.local/climate`:

    import bme280
    bme280.start()
    now = ""
    def measure():
        t, p, h = bme280.read()
        now = "{t:.1f} C, {p:.0f} hPa, {h:.0f} %"
        append("/data/climate.csv", time("%Y-%m-%d %H:%M") + ",{t:.2f},{p:.1f},{h:.1f}\n")
    measure()
    every 1 min: measure()
    when request "/climate": reply "<h1>{now}</h1>"

They are in `/usr/share/lyne`, as text that you can read and copy; `import NAME` is enough. (`stepper` is not in the image, to save room: copy `lib/stepper.lyne` from here to `/usr/local/lib/lyne`.)

| | |
|---|---|
| `bme280` | BME280 and BMP280: `bme280.start()`, then `t, p, h = bme280.read()`: C, hPa, % |
| `dht22` | DHT22, AM2302: `t, h = dht22.read(15)` |
| `hcsr04` | distance by ultrasound: `hcsr04.distance(2, 3)`, in cm |
| `mpu6050` | `mpu6050.start()`, `x, y, z = mpu6050.acceleration()`, `rotation()`, `roll, pitch = mpu6050.tilt()` |
| `stepper` | 28BYJ-48 with its driver board: `stepper.start(10, 11, 12, 13)`, `stepper.turn(90)` |

Programs to begin with are in `/usr/share/examples`: `climate.lyne`, `humidity.lyne`, `distance.lyne` and `tilt.lyne`. They print plain numbers, so `picolyne climate.lyne | plot` draws them, and so does Plot in CodeLyne.
For robots there is the package [`robot-parts`](../packages/robot-parts) with `motor` `encoder` `pid` `diffdrive` `pca9685`, see [docs/robots.md](../docs/robots.md): `pkg install robot-parts`.

A display with an SSD1306 needs none: `run("oled at 0 'Kitchen'")` writes line 0, `run("oled -b '{t:.1f} C'")` in large letters.

**None of them has seen its part yet.** The arithmetic is tested (`test/sensors.lyne`: the BME280 with the example of the datasheet and with values calculated in 64 bits), and that they stop with a clear message when nothing is connected. If one works or does not work for you, please say so.

## Events
    every 10 s:                   # also ms, min, h
    when temp() > 40:             # once, each time that it becomes true
    when pin 14 falls:            # rises, changes: the chip remembers it, none is missed between two looks
    when input:                   # a line was typed: input() has it
    when serial:                  # a line came in on the serial port: receive() has it
    when request "/light":        # a web browser asks for http://pico.local/light
    when fetched:                 # an answer from start_fetch(url): fetched() has it, "" if there is none

They stand at the left edge and wait their turn: the main program runs to its end, then the events take over until `stop` or Ctrl-C. Conditions are looked at about 100 times a second. A real button bounces: it gives several edges for one press, so look at the clock, too:

    last = 0
    when pin 14 falls:
        if millis() - last > 50: print "pressed"
        last = millis()

 One event runs at a time, so two of them never change a variable at the same moment; one that takes long makes the others wait.

## The board
| | |
|---|---|
| `pin 15 on`, `off`, `toggle`, `pin 15 = x > 3` | drives a pin (0 to 22, 26 to 28) |
| `pin 14`, `pin 14 pullup`, `pulldown` | reads it; the resistor for a button |
| `led on`, `off`, `toggle` | the light on the board |
| `button` | the BOOTSEL button |
| `analog(26)` | volts on pin 26, 27 or 28 |
| `pwm(15, 1000, 50)`, `servo(15, 90)` | pin, hertz, percent; pin, degrees |
| `pulse(14, 1, 30000)` | how long the pin stays at 1, in microseconds; 0 after 30000 |
| `pixels(2, [0xff0000, 0x00ff00])` | a chain of WS2812 lights on a pin, 0xRRGGBB each |
| `i2c_read(0x76, 0xd0, 1)`, `i2c_write(0x76, [0xf4, 0x27])` | address, register, how many bytes: a list; SDA is pin 4, SCL pin 5 |
| `serial(9600)`, `send "text"`, `receive()` | the serial port on pins 0 and 1; `serial(9600, 4)` on 4 and 5 |
| `temp()` | the temperature of the chip |
| `peek(0x40028004)`, `poke(0x40023000, 1 << 11)` | a register of the chip, for what has no word of its own: the RP2350 datasheet has their numbers |
| `millis()`, `micros()`, `time("%H:%M")` | clocks |

The serial port has no memory of its own beyond 32 characters: at 9600 baud a long event does no harm for 30 ms, at 115200 for 2 ms.

## The network
| | |
|---|---|
| `fetch(url)`, `fetch(url, data)` | what a server answers, http or https; with data it is a POST; an error when it fails |
| `start_fetch(url)`, `when fetched:` | the same without waiting |
| `json(text, "main.temp")`, `json(text, "list.0.name", "")` | one value out of JSON, as a text; with a third value there is no error when it is missing |
| `reply "text"` | answers a request; what begins with `<` is a page, with `{` or `[` JSON |
| `path()`, `query("name")` | what was asked for: `/set?name=5`, also from a form |

The pages are at `http://pico.local`, one request at a time, about half a second for each (in the simulator). PicoLinux's own web server passes them on: for each `when request` there is a small file in `/root/www`, which stays there and says that the program is not running when it is not. The names `/board /status /led /pin /img /scope /tone /moon` belong to the board. Everybody on the network can open the pages, unless `web password` has set a password for them; an address that only has to be opened to switch something can also be opened by a link in somebody else's page.

### Servers and callers
A chat for everybody on the network, `nc pico.local 7000`:

    record Client:                # what the program wants to know about each of them; .id and .address are there anyway
        name = ""

    when client on 7000:
        print "Your name? ", end="" to client
    when line from client:
        if not client.name: client.name = line
        else: print client.name, "says", line to clients
    when client leaves:
        print client.name, "has left" to clients

| | |
|---|---|
| `print .. to client`, `to clients` | to the one whose event it is; to all of them. `clients` is a list of records |
| `close client`, `client.id`, `client.address` | hangs up; a number that no other has; where the call comes from |
| `tv = connect("192.168.1.20", 5000)` | calls somebody; an error when nobody answers |
| `print "on" to tv`, `when line from tv:`, `when tv leaves:` | the same for a call of your own |
| `connected(tv)`, `receive(tv)`, `close(tv)` | is it still there; what has come without the end of a line |

Up to five callers at a time.

## Games, and other programs that fill the terminal
    x = 10
    y = 5
    clear()                       # the first of these takes the whole screen; it comes back as it was at the end
    while true:
        draw(x, y, "@", "yellow")
        k = key(100)              # waits 100 ms for a key; "" when there is none
        draw(x, y, " ")
        if k == "left" and x > 0: x -= 1
        elif k == "right" and x < width() - 1: x += 1
        elif k == "q": break

| | |
|---|---|
| `draw(x, y, text, colour)` | writes at a place; 0, 0 is the corner at the top left. The colour may be left out |
| `box(x, y, width, height)`, `clear()` | a frame; an empty screen |
| `leave()` | back to the lines that were there before, and `print` goes on as always. The end of the program does it too |
| `colour("bold red")`, `colour("white on blue")`, `colour()` | for what is printed from now on; back to normal. `color` is the same |
| `key(ms)` | `"a"`, `"enter"`, `"esc"`, `"up"`, `"down"`, `"left"`, `"right"`, `"pageup"`, ..; `key(-1)` waits as long as it takes |
| `width()`, `height()` | of the terminal, also after it has changed |

[`tetris`](https://github.com/andrei-staicu/picolinux/tree/main/packages/tetris), `2048` and `mines` in the store are made with these.

## Modules from the store
`import` looks beside the program first, then for modules that were installed. `pkg install menu table` brings two: `menu.choose("What?", ["tea", "coffee"])` lets people choose with the arrows, `table.show(rows)` prints columns, `table.parse(read("list.csv"))` reads files with commas. `pkg new NAME lib` begins one of your own.

## More functions
Numbers: `abs min max round floor ceil sqrt sin cos tan asin acos atan atan2 exp log log10 log2 hypot random(1, 6) seed(1) pi int float bool hex bin chr ord`. `round(2.5)` is 3. `int("ff", 16)` reads another base. After `seed(1)` the random numbers are the same every time.

Lists: `len sum min max any all sorted reversed list(100, 0)`

Texts: `len(t) t[0] t[-1] t[2:5] t * 3 str(x)`, `t.upper() lower() strip() lstrip() rstrip() split(",") split() split("=", 1) splitlines() replace(a, b) find(x) index(x) count(x) startswith(x) endswith(x) isnumber() isdigit() ljust(n) rjust(n) center(n)`, `", ".join(list)`

Files and the system: `read(file) write(file, text) append(file, text) exists(file) input("Name? ") eof() arg(1) args() run(command) output(command)`

# Behind it
## How it works
`src/picolyne.c` reads the text several times. Each time it learns more about the kinds of the variables, until nothing changes; then `src/gen.c`, which `cc` uses too, writes Thumb-2 code. It finds out which variables are needed at the same time and shares the registers among the others, keeps address and length of a list in registers while a loop does not change it, and leaves out the check of an index that cannot be wrong.

Loops get most of the attention, in `src/facts.c` and `src/fast.c`. First the compiler finds out what is certain about the whole numbers of a function: a counter from 0 to 15 is never negative, `b` is not 0 inside of `while b:`. Corrections and questions that this makes needless go away. What comes out the same in every round is calculated once, before the loop. A counting loop is then made twice: one question in front of it tells whether every index in it will be right. If so, a copy without any checks runs, two or four rounds at a time; if not, the loop as it was written, which stops at the right line with the right message. At the end, loads move in front of calculations that would have to wait, and loops begin at addresses that the processor fetches in one go.

What programs have in common (`src/runtime.c` for texts, lists, pins and events) is in flash once, at a fixed place. When you type at `picolyne`, the same code goes to memory instead of a file and is called.

A text or a list has one owner. What an expression makes on the way is on a chain and goes away at the end of the line.

## Limits
Variables in a function: as many as you like, 128 of them can be in registers. 8 parameters, 8 results, 31 fields of a record, 65000 keys in a dictionary. Compiling needs memory: 100 KB for a program of 100 lines, 140 KB for one of 330, 200 KB for one of 960 (26 KB of text), which is about the largest that fits next to an SSH session. That one takes 3 seconds. From 5000 characters on only small loops are made twice, from 12 000 on only the smallest, and the variables of the main part are then all in memory instead of registers, to keep it that small. A loop over a list of records or lists may add elements to that list, but should not take any away.

## Contributing
Everything is in this folder and has no other dependencies than a C compiler for ARM.

- **A program** that shows something useful in few lines: put it in `examples/`.
- **A module** that others could use: a `.lyne` file in `lib/` with a comment at the top that says how. A driver for a sensor is a few lines with `i2c_read`; keep its arithmetic in a function of its own and test it in `test/sensors.lyne`.
- **An error message** that did not help: add the program to `test/errors.txt` and write the message that you would have liked.
- **A function for the runtime**: write it in `src/runtime.c`, add its name at the end of `libc/libc.def` in PicoLinux (never change the order), and a line in the table `builtin` of `src/picolyne.c`: name, function, kinds of the result and the arguments.
- **Speed**: `test/versus.lyne`, `test/bench.lyne` and `test/speed.lyne`; `test/loops.py` compares random loops with python3, run it after every change; `src/gen.c` begins with an overview.

Tests, on a computer with `qemu-arm` (see `test/pc.sh` in PicoLinux for the folder ROOT and the script RUN):

    test/all.sh ROOT RUN              # the programs with known output, the error messages, what is typed
    test/fuzz.py ROOT RUN 1 1000      # random programs, compared with python3
    test/board.lyne                   # pins, I2C, serial port and lights, on a board or the simulated one

`editor/` has the colours for VS Code: copy the folder to `~/.vscode/extensions/picolyne`.

## Author
PicoLyne is created by [Andrei-Alexandru Staicu](https://github.com/andrei-staicu), as the language of PicoLinux.

## License
PicoLyne is free software under the [GNU General Public License, version 2](LICENSE). The programs that you write in it are yours: what the compiler puts into them of its own sets no condition on how you share them.
