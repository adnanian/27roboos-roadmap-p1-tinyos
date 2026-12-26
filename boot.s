# boot.s - the first code of ours that the CPU runs.
#
# Its only job is to get the machine ready for C, then call kernel_main().
# C needs one thing that nobody has set up yet: a stack.

.intel_syntax noprefix          # "mov destination, source", with no % or $ signs

# --- The Multiboot header -------------------------------------------------
# The boot loader searches the first 8 KiB of our file for this magic number.
# The three values must add up to zero (in 32 bits), which is how the loader
# knows it found a real header and not a coincidence.

.set MAGIC,    0x1BADB002       # "I am a Multiboot kernel"
.set FLAGS,    0x00000002       # bit 1: please tell me how much memory there is
.set CHECKSUM, -(MAGIC + FLAGS)

.section .multiboot, "a"        # "a" = loaded into memory with the kernel
.align 4
.long MAGIC                     # .long writes a 32-bit number into the file
.long FLAGS
.long CHECKSUM

# --- The stack --------------------------------------------------------------
# .bss is memory that takes no space in the file and starts out as zeros.
# The x86 stack grows DOWN, so the starting point is the highest address.

.section .bss
.align 16
stack_bottom:
.skip 16384                     # 16 KiB
stack_top:

# --- The entry point --------------------------------------------------------
# linker.ld names _start as the entry point. On arrival, the loader has put:
#   eax = 0x2BADB002, proof that a Multiboot loader started us
#   ebx = the address of a struct describing the machine

.section .text
.global _start                  # make the name visible to the linker
_start:
    cli                         # no interrupts: we have no handlers for them yet
    mov esp, offset stack_top   # from here on, push and call work

    # Call kernel_main(magic, info). In 32-bit C, arguments go on the stack,
    # last one first. The calling convention also wants esp to be a multiple
    # of 16 at the call, so skip 8 bytes to go with the 8 we push.
    sub esp, 8
    push ebx                    # second argument: info
    push eax                    # first argument:  magic
    call kernel_main

    # kernel_main should never return. If it does, stop here, or the CPU would
    # carry on and run whatever bytes happen to come next.
hang:
    hlt                         # sleep until an interrupt
    jmp hang                    # some interrupts cannot be turned off: sleep again

.section .note.GNU-stack, "", @progbits   # tells the linker: stack is not code
