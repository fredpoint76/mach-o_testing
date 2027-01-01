#!/usr/bin/env python3
"""links.py ARCHIVE DIRECTORY PATH...: make the symbolic links that 7z refuses.

For safety, 7z does not extract a link to an absolute path. These are for the disk
of macOS, where / is its own root. Nothing here follows them."""
import os
import subprocess
import sys

archive, directory, *paths = sys.argv[1:]
listing = subprocess.run(["7z", "l", "-slt", archive, *paths], capture_output=True)
made, path = 0, None
for line in listing.stdout.decode("utf-8", "surrogateescape").splitlines():
    if line.startswith("Path = "):
        path = line[7:]
    elif line.startswith("Symbolic Link = ") and path and line[16:]:
        if path.startswith("/") or ".." in path.split("/"):
            sys.exit(f"links.py: {path} is not in the directory")
        name = os.path.join(directory, path)
        # In place of a link, 7z can leave an empty file
        if os.path.isfile(name) and not os.path.islink(name) and not os.path.getsize(name):
            os.unlink(name)
        if not os.path.lexists(name):
            os.makedirs(os.path.dirname(name), exist_ok=True)
            os.symlink(line[16:], name)
            made += 1
print(f"{made} links")
