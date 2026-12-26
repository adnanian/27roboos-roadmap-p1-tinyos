# tiny-os

A 32-bit x86 kernel that boots in QEMU, prints to the screen and the serial
port, and halts. It is a starting point for learning, not a usable system.

| File | What it does |
| --- | --- |
| `boot.s` | First code to run: sets up a stack and calls C |
| `kernel.c` | Screen, serial port, printing and `kernel_main` |
| `linker.ld` | Decides where the kernel sits in memory |
| `Makefile` | Builds and boots it |

Mac: `brew install qemu i686-elf-gcc`
Ubuntu or Debian on an Intel or AMD PC: `sudo apt install build-essential qemu-system-x86`

Then run `make run` to boot it in a window, or `make test` to boot it without
one and check the output. Close the window or press Ctrl-C to stop.
