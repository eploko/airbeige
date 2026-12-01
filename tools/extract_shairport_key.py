#!/usr/bin/env python3
"""Write the AirPort Express private key, as a PEM file, from a shairport-sync checkout.

AirBeige does not keep this key in its repository. Run this once against a
shairport-sync source tree and pass the resulting file to CMake as
AIRBEIGE_KEY_PEM.

Usage: extract_shairport_key.py <shairport-sync source dir> <output.pem>
"""
import ast
import pathlib
import re
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    source = pathlib.Path(sys.argv[1]) / "common.c"
    text = source.read_text(encoding="utf-8", errors="replace")
    match = re.search(r"super_secret_key\[\]\s*=\s*((?:\s*\"(?:[^\"\\]|\\.)*\")+)\s*;", text)
    if not match:
        sys.exit(f"{source}: super_secret_key not found")
    literals = re.findall(r"\"(?:[^\"\\]|\\.)*\"", match.group(1))
    pem = "".join(ast.literal_eval(literal) for literal in literals).rstrip("\0")
    if not pem.startswith("-----BEGIN RSA PRIVATE KEY-----"):
        sys.exit(f"{source}: super_secret_key is not a PKCS#1 PEM")
    pathlib.Path(sys.argv[2]).write_text(pem + ("" if pem.endswith("\n") else "\n"), encoding="ascii")


if __name__ == "__main__":
    main()
