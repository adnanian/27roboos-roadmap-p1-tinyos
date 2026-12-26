# make        build the kernel
# make run    boot it in a QEMU window, with the serial log in this terminal
# make test   boot it with no window and check what it printed
# make debug  boot it frozen, waiting for a debugger on port 1234
# make clean  delete everything that was built
# make dev    automatically rebuild and run the kernel when source files change

# Use the i686-elf cross-compiler if it is installed (Mac). Otherwise use the
# normal gcc, which can build 32-bit code on an x86 Linux machine.
ifneq ($(shell command -v i686-elf-gcc 2>/dev/null),)
CC = i686-elf-gcc
LD = i686-elf-ld
else
CC = gcc -m32
LD = ld
endif

QEMU = qemu-system-i386

# -ffreestanding          there is no operating system or C library
# -fno-pic                the kernel has a fixed address (see linker.ld)
# -fno-stack-protector    that feature needs help from an operating system
# -mgeneral-regs-only     no floating point or SSE: we have not turned them on
# -Og                     optimise a little, but keep the code easy to debug
CFLAGS = -std=c11 -ffreestanding -fno-pic -fno-stack-protector \
         -mgeneral-regs-only -Og -g -Wall -Wextra

build/kernel.elf: build/boot.o build/kernel.o linker.ld
	$(LD) -m elf_i386 -T linker.ld --build-id=none -o $@ build/boot.o build/kernel.o

build/boot.o: boot.s | build
	$(CC) -g -c $< -o $@

build/kernel.o: kernel.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p build

run: build/kernel.elf
	$(QEMU) -kernel $< -serial stdio -no-reboot -display cocoa,zoom-to-fit=on,show-cursor=on

test: build/kernel.elf
	@rm -f build/serial.log
	@$(QEMU) -kernel $< -display none -serial file:build/serial.log -no-reboot & \
	  pid=$$!; sleep 3; kill $$pid
	@cat build/serial.log
	@grep -q "Halting" build/serial.log && echo "PASS: the kernel booted and reached the end"

debug: build/kernel.elf
	$(QEMU) -kernel $< -serial stdio -no-reboot -s -S

clean:
	rm -rf build

dev:
	# This line uses entr to watch for changes in source files and automatically 
	# rebuild and run the kernel.
	# ls *.c *.s *.ld Makefile | entr -r $(MAKE) run
	
	# This line, however, runs the dev.sh script which manages the QEMU window position on macOS.
	# This combines entr's file watching with the dev.sh script to manage the QEMU window.
	# ls *.c *.s *.ld Makefile | entr -r sh dev.sh
	
	# The bash file would not work, so this python script
	# should do the trick.
	python3 dev.py

.PHONY: dev run test debug clean

