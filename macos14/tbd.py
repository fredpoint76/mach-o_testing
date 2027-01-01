#!/usr/bin/env python3
"""tbd.py OUT FILE.o...: for each library, write in OUT a .tbd that names the
symbols that the objects take from it, and print the names of these files."""
import re
import subprocess
import sys

FRAMEWORK = "/System/Library/Frameworks/%s.framework/Versions/A/%s"
LIBRARIES = [
    ("tcc", "/System/Library/PrivateFrameworks/TCC.framework/Versions/A/TCC", r"_TCC"),
    ("iokit", FRAMEWORK % ("IOKit", "IOKit"), r"_IO"),
    ("corefoundation", FRAMEWORK % ("CoreFoundation", "CoreFoundation"), r"_CF"),
    ("system", "/usr/lib/libSystem.B.dylib", r"."),
]
TEXT = """--- !tapi-tbd
tbd-version: 4
targets: [ arm64-macos ]
install-name: '%s'
current-version: 1
compatibility-version: 1
exports:
  - targets: [ arm64-macos ]
    symbols: [ %s ]
...
"""

out, objects = sys.argv[1], sys.argv[2:]
nm = subprocess.run(["llvm-nm", "-u", *objects], capture_output=True, text=True, check=True)
wanted = {line.split()[-1] for line in nm.stdout.splitlines() if line.strip() and not line.endswith(":")}
wanted.add("dyld_stub_binder")
for name, path, pattern in LIBRARIES:
    symbols = {symbol for symbol in wanted if re.match(pattern, symbol)}
    wanted -= symbols
    if symbols:
        with open(f"{out}-{name}.tbd", "w") as file:
            file.write(TEXT % (path, ", ".join(f"'{s}'" for s in sorted(symbols))))
        print(f"{out}-{name}.tbd")
