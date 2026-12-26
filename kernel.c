/* kernel.c - the kernel itself.
 *
 * There is no operating system under this code, so there is no printf, no
 * malloc and no #include <stdio.h>. The two headers below are allowed because
 * they only define types and come with the compiler. */

#include <stddef.h> /* size_t */
#include <stdint.h> /* uint8_t, uint16_t, uint32_t: integers of an exact size */

/* ---- Talking to devices through ports -----------------------------------
 * x86 has a second address space, just for devices, reached with the special
 * instructions "in" and "out". C has no syntax for them, so we use inline
 * Assembly. "a" means "put this in eax/al", "d" means "put this in edx/dx". */

static inline void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

/* ---- The screen: VGA text mode -------------------------------------------
 * The screen is an array in memory at 0xB8000: 25 rows of 80 cells, 2 bytes
 * each. The low byte is the character, the high byte is the colour. Writing
 * to the array changes the screen. */

#define VGA_WIDTH  80
#define VGA_HEIGHT 25

/* volatile: "every write matters". Without it the compiler may drop writes to
 * memory that the program never reads back. */
static volatile uint16_t *const vga = (volatile uint16_t *)0xB8000;

static size_t row;
static size_t column;
/**
 * VGA text color notation in C:
 *
 * A value such as 0x1E is a one-byte hexadecimal number. The 0x prefix means
 * "hexadecimal", and one byte has eight bits divided into two nibbles:
 *
 *     0x  1  E
 *         bg fg
 *
 * The first nibble (the high 4 bits) selects the background color, and the
 * second nibble (the low 4 bits) selects the foreground/text color.
 *
 * The 16 standard VGA color codes are:
 *
 *     0 = black       8 = dark gray
 *     1 = blue        9 = light blue
 *     2 = green       A = light green
 *     3 = cyan        B = light cyan
 *     4 = red         C = light red
 *     5 = magenta     D = light magenta
 *     6 = brown       E = yellow
 *     7 = light gray  F = white
 *
 * Hexadecimal letters are case-insensitive in C, so A and a mean 10, and F
 * and f mean 15. 0xA is the same byte as 0x0A.
 *
 * Examples:
 *     0x0F = (0 black background, F white foreground) => white on black
 *     0x1E = (1 blue background,  E yellow foreground) => yellow on blue
 *     0x2A = (2 green background, A light green foreground) => light green on green
 *     0x4C = (4 red background,   C light red foreground) => light red on red
 *     0x5B = (5 magenta background, B light cyan foreground) => light cyan on magenta
 *
 * In C, the nibbles can also be separated with a shift and a mask:
 *     uint8_t background = (color >> 4) & 0x0F;
 *     uint8_t foreground = color & 0x0F;
 */
static uint8_t colour = 0x0F; /* background 0 (black), text F (white) */

static uint16_t vga_cell(char c)
{
    return (uint16_t)((uint8_t)c | (uint16_t)(colour << 8));
}

/* VGA text mode: clear the screen and set the bottom row to a specific color.
 * VGA stands for Video Graphics Array.
 * Here we are working in text mode, where the screen is a grid of characters.
 */
static void vga_clear(void)
{
    for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        vga[i] = vga_cell(' ');
    row = 0;
    column = 0;
}

static void vga_newline(void)
{
    column = 0;
    row++;
    if (row == VGA_HEIGHT)
        row = 0; /* Exercise 3: scroll instead of starting again at the top. */
}

static void vga_putc(char c)
{
    if (c == '\n') {
        vga_newline();
        return;
    }
    vga[row * VGA_WIDTH + column] = vga_cell(c);
    column++;
    if (column == VGA_WIDTH)
        vga_newline();
}

/* ---- The serial port ------------------------------------------------------
 * A serial port sends one byte at a time down a wire. QEMU connects this one
 * to your terminal, which gives us a log we can copy and search. The same
 * idea (a "UART") is how you will debug microcontrollers. */

#define COM1 0x3F8

static void serial_init(void)
{
    outb(COM1 + 1, 0x00); /* no interrupts */
    outb(COM1 + 3, 0x80); /* the next two writes set the speed */
    outb(COM1 + 0, 0x03); /* 115200 / 3 = 38400 bits per second */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03); /* 8 data bits, no parity, 1 stop bit */
    outb(COM1 + 2, 0xC7); /* turn on the send and receive queues */
}

static void serial_putc(char c)
{
    while ((inb(COM1 + 5) & 0x20) == 0)
        ; /* wait until bit 5 says there is room to send */
    outb(COM1, (uint8_t)c);
}

/* ---- Printing: everything goes to both the screen and the serial port --- */

static void putc(char c)
{
    vga_putc(c);
    serial_putc(c);
}

static void print(const char *s)
{
    while (*s != '\0') {
        putc(*s);
        s++;
    }
}

/* Print a number as 8 hex digits. Each digit is 4 bits, highest first. */
static void print_hex(uint32_t n)
{
    print("0x");
    for (int shift = 28; shift >= 0; shift -= 4)
        putc("0123456789ABCDEF"[(n >> shift) & 0xF]);
}

/* ---- What the boot loader tells us ----------------------------------------
 * The start of the Multiboot information struct. The real one is longer, but
 * these are the only fields we use. */

#define MULTIBOOT_LOADED 0x2BADB002u

struct multiboot_info {
    uint32_t flags;     /* bit 0 set: the two memory fields are valid */
    uint32_t mem_lower; /* KiB of memory from address 0 */
    uint32_t mem_upper; /* KiB of memory from address 1 MiB */
};

/* boot.s calls this. It must never return: there is nothing to return to. */
void kernel_main(uint32_t magic, const struct multiboot_info *info)
{
    serial_init();
    vga_clear();
    /**
     * What this for loop does:
     * - Sets the bottom row of the screen to a specific color (0x40) with spaces (0x20).
     * - The color attribute is 0x40 (background color) and the character is 0x20 (space).
     * - The loop iterates over all 80 columns of the bottom row (row 24).
     */
    for (size_t i = 0; i < 80; i++)
        vga[24 * 80 + i] = 0x1020;

    colour = 0x0A; /* light green on black */
    print("Hello from my own kernel!\n\n");
    print("Hi, I'm John!\n\n");
    colour = 0x6E; /* yellow background, brown text */
    print("The majority of this code was written using Claude on December 25, 2026, around 11:00 A.M. CST.\n\n");
    print("This is a simple demonstration of VGA text mode and serial output.\n\n");
    print ("I added these extra lines myself to practice.\n");
    print("Super dab.\n");
    colour = 0x0F; /* white on black */

    if (magic != MULTIBOOT_LOADED) {
        print("Not started by a Multiboot loader. magic = ");
        print_hex(magic);
        print("\n");
    } else {
        print("kernel_main is at ");
        print_hex((uint32_t)&kernel_main);
        print("\n");
        if (info->flags & 1) {
            print("KiB of memory above 1 MiB: ");
            print_hex(info->mem_upper);
            print("\n");
        }
    }

    print("\nNothing left to do. Halting.\n");
    for (;;)
        __asm__ volatile("hlt");
}
