#!/usr/bin/env python3
"""Package declarative default sample mods into deterministic .zip archives."""

from pathlib import Path
import zipfile

ROOT_DIR = Path(__file__).resolve().parent.parent
MODS_DIR = ROOT_DIR / "mods"
DEFAULT_MODS = ("100_percent_save", "all_chao")
FIXED_ZIP_TIME = (2025, 1, 1, 0, 0, 0)


def build_mod_zip(mod_name: str) -> Path:
    src_dir = MODS_DIR / mod_name
    out_zip = MODS_DIR / f"{mod_name}.zip"
    if not src_dir.is_dir():
        raise FileNotFoundError(f"Missing mod source directory: {src_dir}")

    files = sorted(
        p for p in src_dir.rglob("*") if p.is_file() and p.name != ".DS_Store"
    )
    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for path in files:
            rel = path.relative_to(src_dir).as_posix()
            info = zipfile.ZipInfo(rel, date_time=FIXED_ZIP_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            zf.writestr(info, path.read_bytes())
    return out_zip


def main() -> None:
    for mod_name in DEFAULT_MODS:
        out_zip = build_mod_zip(mod_name)
        print(f"Packaged {out_zip}")


if __name__ == "__main__":
    main()
