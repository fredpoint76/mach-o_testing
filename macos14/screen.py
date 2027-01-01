#!/usr/bin/env python3
"""screen.py SOCKET ACTION...: use the virtual machine without its window.

  window:SECONDS      wait until an application shows a window, or fail
  wait:SECONDS        do nothing
  click:X,Y           click there, from the top left of the screen
  type:TEXT           type letters, digits and . , - / ' as on a keyboard of the US
  picture:FILE.png    save the screen
  power               press the power key
  quit                stop the virtual machine at once"""
import json
import os
import socket
import struct
import sys
import tempfile
import time
import zlib

WIDTH, HEIGHT = 1920, 1080
MENU_BAR = 24
KEYS = {" ": "spc", ".": "dot", ",": "comma", "-": "minus", "/": "slash", "'": "apostrophe"}


class Machine:
    def __init__(self, path):
        self.socket = socket.socket(socket.AF_UNIX)
        for _ in range(100):
            try:
                self.socket.connect(path)
                break
            except OSError:
                time.sleep(0.1)
        else:
            sys.exit(f"screen.py: no virtual machine at {path}")
        self.file = self.socket.makefile("rw")
        self.file.readline()
        self.ask("qmp_capabilities")

    def ask(self, command, **arguments):
        try:
            self.file.write(json.dumps({"execute": command, "arguments": arguments}) + "\n")
            self.file.flush()
            while line := self.file.readline():
                answer = json.loads(line)
                if "error" in answer:
                    sys.exit(f"screen.py: {command}: {answer['error']['desc']}")
                if "return" in answer:
                    return
        except OSError:
            pass
        print("screen.py: the virtual machine has stopped", file=sys.stderr)
        # Nothing is left to send
        os._exit(1)

    def send(self, *events):
        self.ask("input-send-event", events=list(events))

    def key(self, name, down):
        self.send({"type": "key", "data": {"key": {"type": "qcode", "data": name}, "down": down}})

    def type(self, text):
        for letter in text:
            name = KEYS.get(letter, letter.lower())
            if letter.isupper():
                self.key("shift", True)
            self.key(name, True)
            time.sleep(0.03)
            self.key(name, False)
            if letter.isupper():
                self.key("shift", False)
            time.sleep(0.05)

    def click(self, x, y):
        self.send({"type": "abs", "data": {"axis": "x", "value": x * 32767 // (WIDTH - 1)}},
                  {"type": "abs", "data": {"axis": "y", "value": y * 32767 // (HEIGHT - 1)}})
        for down in True, False:
            time.sleep(0.1)
            self.send({"type": "btn", "data": {"button": "left", "down": down}})

    def screen(self):
        """Width, height, and 3 bytes for each pixel"""
        with tempfile.TemporaryDirectory() as directory:
            path = os.path.join(directory, "screen.ppm")
            self.ask("screendump", filename=path)
            with open(path, "rb") as file:
                file.readline()
                width, height = map(int, file.readline().split())
                file.readline()
                return width, height, file.read()

    def has_window(self):
        """Both a menu bar, and something under it that is more than the pointer"""
        width, height, pixels = self.screen()
        below = pixels[MENU_BAR * width * 3:]
        return (width, height) == (WIDTH, HEIGHT) and any(pixels[:width * 3]) and \
            len(below) - below.count(0) > 30000


def save(path, width, height, pixels):
    def part(name, data):
        return struct.pack(">I", len(data)) + name + data + \
            struct.pack(">I", zlib.crc32(name + data))

    lines = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" +
                   part(b"IHDR", struct.pack(">2I5B", width, height, 8, 2, 0, 0, 0)) +
                   part(b"IDAT", zlib.compress(lines)) + part(b"IEND", b""))


def main():
    machine = Machine(sys.argv[1])
    for action in sys.argv[2:]:
        name, _, value = action.partition(":")
        if name == "window":
            end = time.time() + float(value)
            while not machine.has_window():
                if time.time() > end:
                    sys.exit(f"screen.py: no window after {value} seconds")
                time.sleep(1)
        elif name == "wait":
            time.sleep(float(value))
        elif name == "click":
            machine.click(*map(int, value.split(",")))
        elif name == "type":
            machine.type(value)
        elif name == "picture":
            save(value, *machine.screen())
        elif name == "power":
            machine.key("power", True)
            machine.key("power", False)
        elif name == "quit":
            machine.ask("quit")
        else:
            sys.exit(__doc__)


main()
