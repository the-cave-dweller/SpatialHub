#!/usr/bin/env python3
"""Proves that a change only touches comments: the code with its comments removed must be identical on both sides.

  same_code.py [BASE] FILE...   compares FILE with its version in BASE (default HEAD)

For C, C++ and GLSL files. Translate comments one file at a time, run this, and commit only if every file says "same".
"""
import re
import subprocess
import sys

# strings and raw strings first, so that a // inside one is not taken for a comment
TOKEN = re.compile(r'R"(?P<d>[^\s()\\]{0,16})\(.*?\)(?P=d)"|"(?:\\.|[^"\\\n])*"|(?<![0-9A-Fa-f])\'(?:\\.|[^\'\\\n])+\'|/\*.*?\*/|//[^\n]*', re.S)


def strip(text):
    text = TOKEN.sub(lambda m: " " if m.group(0).startswith(("/*", "//")) else m.group(0), text)
    return [re.sub(r"\s+", " ", line).strip() for line in text.split("\n") if line.strip()]


def joined(text):
    return " ".join(strip(text))


def main():
    args = sys.argv[1:]
    if not args or args[0] in ("-h", "--help"):
        print(__doc__)
        return 2
    base = "HEAD"
    if len(args) > 1 and subprocess.run(["git", "rev-parse", "-q", "--verify", args[0] + "^{commit}"], capture_output=True).returncode == 0:
        base = args.pop(0)
    bad = 0
    for path in args:
        r = subprocess.run(["git", "show", "%s:./%s" % (base, path)], capture_output=True)
        if r.returncode:
            print("%s: not in %s" % (path, base))
            bad += 1
            continue
        with open(path, encoding="utf-8") as f:
            now = f.read()
        same = joined(r.stdout.decode("utf-8")) == joined(now)
        print("%s: %s" % (path, "same" if same else "CODE CHANGED"))
        bad += not same
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
