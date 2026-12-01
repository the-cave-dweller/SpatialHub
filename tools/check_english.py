#!/usr/bin/env python3
"""Lists added comments, log messages and commit messages that look Spanish (CONTRIBUTING.md, issue #6).

  check_english.py              working tree and index against HEAD (untracked files included)
  check_english.py BASE..HEAD   a range: its diff and its commit messages

Only added lines are looked at: existing Spanish is translated when its block changes, not all at once. Interface strings
(idioma::tr / trf) and quotes («...»), even over several lines, are skipped. Exit status: 0 = nothing found, 1 = something to look at, 2 = git failed.
"""
import re
import subprocess
import sys

CODE = (".cpp", ".h", ".frag", ".vert", ".comp", ".glsl", ".py", ".sh", ".in", ".txt")
# the translation tables are Spanish by design
SKIP = re.compile(r"^(CAMBIOS\.md|docs/|third_party/|src/idioma_tabla\.inc|tools/traducciones(_ru)?\.py|tools/check_english\.py)")
WORDS = set("""el la los las un una unos unas del al de que y en con sin por para como pero si no se su sus lo le les es son
esta este esto estos estas ese esa eso aqui aquí ahora antes despues después cuando donde mas más menos ya solo sólo cada
hay tiene tienen va van puede pueden hace hacen sale salen segun según entre sobre hasta desde porque tambien también
pantalla juego cuadro cuadros ventana profundidad rotulo mapa imagen visor tarjeta guarda lee escribe""".split())
# also English words: they do not count as evidence
AMBIGUOUS = {"no", "a", "es", "se", "si", "me", "son", "van", "sin", "al", "las", "los", "la", "el", "y", "le", "un"}


def git(*args):
    r = subprocess.run(["git", *args], capture_output=True, text=True, errors="replace")
    if r.returncode:
        print(r.stderr.strip(), file=sys.stderr)
        sys.exit(2)
    return r.stdout


def spanish(text):
    """True when a piece of prose looks Spanish."""
    text = re.sub(r"«[^»]*»?|`[^`]*`|https?://\S+|\S+[/_.]\S+", " ", text)
    if "¿" in text or "¡" in text:
        return True
    words = re.findall(r"[a-záéíóúüñ]+", text.lower())
    if len(words) < 3:
        return False
    hits = [w for w in words if w in WORDS]
    strong = [w for w in hits if w not in AMBIGUOUS]
    return len(strong) >= 1 and len(hits) >= 2 and len(hits) / len(words) >= 0.2


def added(diff):
    """(file, line number, text) of every added line of a unified diff."""
    path, n = None, 0
    for line in diff.split("\n"):
        if line.startswith("+++ "):
            path = line[6:] if line.startswith("+++ b/") else None
        elif line.startswith("@@"):
            n = int(re.search(r"\+(\d+)", line).group(1))
        elif path and line.startswith("+"):
            yield path, n, line[1:]
            n += 1


def prose(path, line):
    """The comment and log parts of a line of code; a line inside a block comment has no marker and comes back whole."""
    line = re.sub(r"idioma::trf?\(\s*\"(?:[^\"\\]|\\.)*\"", " ", line)
    out = []
    if path.endswith((".py", ".sh", ".txt", ".in")):
        m = re.search(r"(?:^|\s)#(?!!)(.*)", line)
        if m:
            out.append(m.group(1))
        if re.search(r"\b(print|echo|printf)\b", line):
            out += [a or b for a, b in re.findall(r"\"((?:[^\"\\]|\\.)*)\"|'([^']*)'", line)]
        return out
    for m in re.finditer(r"//(.*)|/\*(.*?)(?:\*/|$)", line):
        out.append(m.group(1) or m.group(2) or "")
    if re.search(r"printf\s*\(|anota\s*\(", line):
        out += re.findall(r"\"((?:[^\"\\]|\\.)*)\"", line)
    if not out and not re.search(r"[;{}=\"]|^\s*#|\)\s*$", line):   # most likely the inside of a block comment
        out.append(line)
    return out


def main():
    spec = sys.argv[1] if len(sys.argv) > 1 else None
    if spec in ("-h", "--help"):
        print(__doc__)
        return 0
    found = []
    if spec:
        lines = list(added(git("diff", "-U0", spec)))
        for block in git("log", "--format=%h%x00%B%x01", spec).split("\x01"):
            if "\x00" not in block:
                continue
            h, body = block.strip().split("\x00", 1)
            for text in body.split("\n"):
                if not text.startswith(("Co-Authored-By", "Signed-off-by")) and spanish(text):
                    found.append(("commit " + h, 0, text.strip()))
    else:
        lines = list(added(git("diff", "-U0", "HEAD")))
        for path in git("ls-files", "--others", "--exclude-standard").split("\n"):
            if path.endswith(CODE):
                with open(path, encoding="utf-8", errors="replace") as f:
                    lines += [(path, i, t) for i, t in enumerate(f.read().split("\n"), 1)]
    last, inside = None, False   # a quote («...») may run over several lines
    for path, n, line in lines:
        if not path.endswith(CODE) or SKIP.match(path):
            continue
        text = line
        inside = inside and last == (path, n - 1)
        closes = "»" in line and line.split("»")[0].count("«") == 0   # its start may be on an unchanged line
        if closes:
            text = line.split("»", 1)[1]
        elif inside:
            text = ""
        last, inside = (path, n), (inside and "»" not in line) or line.rfind("«") > line.rfind("»")
        if any(spanish(p) for p in prose(path, text)):
            found.append((path, n, line.strip()))
    for path, n, text in found:
        print("%s: %s" % (path + (":%d" % n if n else ""), text[:140]))
    print("%d added lines look Spanish" % len(found))
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
