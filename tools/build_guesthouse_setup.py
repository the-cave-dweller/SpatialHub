"""Build an isolated, reproducible Python entry point for Windows Support."""
from pathlib import Path
import sys
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED


def build(output):
    root = Path(__file__).resolve().parent
    with ZipFile(output, "w") as archive:
        for module in ("setup", "host", "media", "plugins", "vm"):
            source = root / f"guesthouse_{module}.py"
            code = source.read_bytes()
            compile(code, source.name, "exec")
            archive.writestr(ZipInfo("__main__.py" if module == "setup" else source.name), code, ZIP_DEFLATED)


if __name__ == "__main__":
    build(sys.argv[1])
