"""Common helpers for deterministic portable asset extraction from baserom_sa3.gba."""

import hashlib
from pathlib import Path

ROM_SHA1 = "685af3a2dc0f1b3f8922e73ec42c1dc92e210e39"


def load_rom(rom_path: str = "baserom_sa3.gba") -> bytes:
    """Load and verify baserom_sa3.gba against the expected SHA1."""
    path = Path(rom_path)
    if not path.is_file():
        raise FileNotFoundError(
            f"Missing ROM file '{rom_path}'. Supply a Sonic Advance 3 (Europe) ROM."
        )
    data = path.read_bytes()
    digest = hashlib.sha1(data).hexdigest()
    if digest != ROM_SHA1:
        raise ValueError(
            f"SHA1 mismatch for '{rom_path}': expected {ROM_SHA1}, got {digest}"
        )
    return data


def write_if_changed(path: Path, content: str) -> bool:
    """Write text content to path only if missing or changed. Returns True if written."""
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file():
        existing = path.read_text(encoding="utf-8")
        if existing == content:
            return False
    path.write_text(content, encoding="utf-8")
    return True


def write_bytes_if_changed(path: Path, data: bytes) -> bool:
    """Write binary data to path only if missing or changed. Returns True if written."""
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file():
        existing = path.read_bytes()
        if existing == data:
            return False
    path.write_bytes(data)
    return True
