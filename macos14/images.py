#!/usr/bin/env python3
"""images.py BuildManifest.plist: print the version of macOS, then the names of the
images of the system and of its shared libraries, in a file .ipsw."""
import plistlib
import sys

with open(sys.argv[1], "rb") as file:
    manifest = plistlib.load(file)
parts = manifest["BuildIdentities"][0]["Manifest"]
print(manifest["ProductBuildVersion"])
for name in "OS", "Cryptex1,SystemOS":
    print(parts[name]["Info"]["Path"])
