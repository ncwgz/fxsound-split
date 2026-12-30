"""Stage only the files needed to run the Windows x64 fork."""
import hashlib
import shutil
import struct
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile


def verify_x64(path):
    with path.open("rb") as stream:
        if stream.read(2) != b"MZ":
            raise ValueError(f"Missing PE executable header in {path}")
        stream.seek(0x3C)
        offset, = struct.unpack("<I", stream.read(4))
        stream.seek(offset)
        if stream.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"Expected an x64 executable at {path}")


def package(root):
    binaries = root / "bin/x64"
    app = binaries / "FxSound.exe"
    checker = binaries / "FxSound-Split-Check.exe"
    verify_x64(app)
    verify_x64(checker)
    presets = sorted((binaries / "Factsoft").glob("*.fac"))
    if not presets:
        raise ValueError("Missing factory presets")

    dist = root / "dist"
    dist.mkdir(exist_ok=True)
    archive = dist / "FxSound-Split-windows-x64.zip"
    with ZipFile(archive, "w", ZIP_DEFLATED) as output:
        for path in [app, checker, *presets]:
            output.write(path, path.relative_to(binaries))
        output.write(root / "docs/STEREO_SPLIT.md", "STEREO_SPLIT.md")
        output.write(root / "LICENSE", "LICENSE")
        output.write(root / ".ci-juce/LICENSE.md", "JUCE-LICENSE.md")

    standalone = dist / checker.name
    shutil.copyfile(checker, standalone)
    with (dist / "SHA256SUMS.txt").open("wb") as sums:
        for path in (archive, standalone):
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            sums.write(f"{digest}  {path.name}\n".encode("ascii"))


if __name__ == "__main__":
    package(Path(__file__).resolve().parents[2])
