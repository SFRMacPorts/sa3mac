"""Extractors for trivial, pointer-free raw asset files (Phase 1)."""

from extractors.palettes import extract_stage_ui_singlepak_palettes

TRIVIAL_TARGETS = {
    "stage_ui_singlepak_palettes": extract_stage_ui_singlepak_palettes,
}
