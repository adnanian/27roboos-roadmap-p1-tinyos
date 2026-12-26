#!/usr/bin/env python3
"""dev.py - rebuild and reboot the OS on every save, in the same window.

QEMU stays open the whole time. When you save a file, this script:
  1. runs make
  2. resets the pretend PC, like pressing its reset button
  3. pauses it just before your kernel starts, puts the new kernel in its
     memory, and lets it run

It controls QEMU through QEMU's debugger connection, the one gdb also uses.
You don't need to understand this file to work on your OS.
"""
import glob
import os
import select
import socket
import struct
import subprocess
import sys
import tempfile
import time

KERNEL = "build/kernel.elf"
WATCH = ("*.c", "*.h", "*.s", "*.ld", "Makefile")


def say(text):
    print("\n[dev] " + text, flush=True)


def build():
    return subprocess.run(["make", "-s", KERNEL], stdin=subprocess.DEVNULL).returncode == 0


def snapshot():
    """When each watched file last changed."""
    times = {}
    for pattern in WATCH:
        for name in glob.glob(pattern):
            try:
                times[name] = os.stat(name).st_mtime_ns
            except FileNotFoundError:
                pass  # some editors replace a file while saving it
    return times


def read_elf(path):
    """Return the kernel's start address and its pieces as (address, bytes)."""
    with open(path, "rb") as f:
        data = f.read()
    entry, table = struct.unpack_from("<II", data, 24)
    size, count = struct.unpack_from("<HH", data, 42)
    pieces = []
    for i in range(count):
        kind, offset, _, address, in_file, in_memory = struct.unpack_from(
            "<6I", data, table + i * size)
        if kind == 1:  # a piece that belongs in memory
            content = data[offset:offset + in_file]
            pieces.append((address, content + bytes(in_memory - in_file)))
    return entry, pieces


class Debugger:
    """The small part of the gdb protocol that we need."""

    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX)
        for _ in range(100):
            try:
                self.sock.connect(path)
                break
            except OSError:
                time.sleep(0.1)
        else:
            raise ConnectionError("QEMU did not start")
        self.sock.settimeout(10)
        self.buffer = b""

    def send(self, text):
        body = text.encode()
        self.sock.sendall(b"$" + body + b"#%02x" % (sum(body) % 256))

    def receive(self):
        while True:
            start = self.buffer.find(b"$")
            end = self.buffer.find(b"#", start)
            if start >= 0 and end >= 0 and len(self.buffer) >= end + 3:
                body = self.buffer[start + 1:end].decode()
                self.buffer = self.buffer[end + 3:]
                self.sock.sendall(b"+")
                return body
            more = self.sock.recv(4096)
            if not more:
                raise ConnectionError("QEMU closed")
            self.buffer += more

    def ask(self, text):
        self.send(text)
        reply = self.receive()
        while reply.startswith("O") and reply != "OK":
            reply = self.receive()
        if reply.startswith("E"):
            raise RuntimeError("QEMU refused " + text[:20])
        return reply

    def stopped(self):
        """Has the PC paused by itself since we last looked?"""
        if b"$" not in self.buffer and not select.select([self.sock], [], [], 0)[0]:
            return False
        more = b"" if b"$" in self.buffer else self.sock.recv(4096)
        if not more and b"$" not in self.buffer:
            raise ConnectionError("QEMU closed")
        self.buffer += more
        return b"$" in self.buffer and bool(self.receive())


def start_kernel(gdb, stop_at):
    """The PC is paused where the kernel starts. Swap in the new one and go."""
    entry, pieces = read_elf(KERNEL)
    for address, content in pieces:
        for i in range(0, len(content), 1024):
            part = content[i:i + 1024]
            gdb.ask("M%x,%x:%s" % (address + i, len(part), part.hex()))
    gdb.ask("P8=" + struct.pack("<I", entry).hex())  # register 8 is eip
    gdb.ask("z1,%x,1" % stop_at)  # step past our own stopping point
    gdb.ask("s")
    gdb.ask("Z1,%x,1" % stop_at)
    gdb.send("c")


def main():
    seen = snapshot()
    while not build():
        say("Fix the error above and save.")
        while snapshot() == seen:
            time.sleep(0.2)
        seen = snapshot()

    command = ["qemu-system-i386", "-kernel", KERNEL, "-serial", "stdio", "-S"]
    if sys.platform == "darwin":
        command += ["-display", "cocoa,zoom-to-fit=on,show-cursor=on"]
    command += sys.argv[1:]

    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "gdb")
        qemu = subprocess.Popen(
            command + ["-gdb", "unix:" + path + ",server=on,wait=off"],
            stdin=subprocess.DEVNULL)
        try:
            gdb = Debugger(path)
            stop_at = read_elf(KERNEL)[0]
            gdb.ask("?")
            gdb.ask("Z1,%x,1" % stop_at)
            gdb.ask("c")  # runs until the kernel is about to start
            start_kernel(gdb, stop_at)
            running = True
            say("Running. Save a file to reboot. Press Ctrl+C here to stop.")

            while qemu.poll() is None:
                time.sleep(0.2)
                if running and gdb.stopped():
                    running = False
                    say("Your OS crashed and the PC reset. Fix it and save.")
                now = snapshot()
                if now == seen:
                    continue
                seen = now
                if not build():
                    say("Not rebooted. Fix the error above and save.")
                    continue
                if running:
                    gdb.sock.sendall(b"\x03")  # pause
                    gdb.receive()
                    gdb.ask("qRcmd," + b"system_reset".hex())
                    gdb.ask("c")
                start_kernel(gdb, stop_at)
                running = True
                say("Rebooted.")
        except ConnectionError:
            pass  # the window was closed
        finally:
            qemu.terminate()
            qemu.wait()
    say("Stopped.")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
