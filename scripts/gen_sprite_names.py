#!/usr/bin/env python3
"""Generates scripts/extractors/sprite_names.json: a readable name for every animation number the
game's code names, from include/constants/animations.h. The sprite extractor
(scripts/extractors/sprites.py) names each animation's folder after it:

    the five characters' animations (Sonic 0.., Cream 163.., Tails 326.., Knuckles 489.., Amy 652..)
        ANIM_SA3_CHARACTERS__SONIC__IDLE   ->  "sonic/idle"
    every other named animation
        ANIM_ITEM_BOX                      ->  "item_box"
        ANIM_MP_RESULT_EN                  ->  "mp_result_en"

Numbers the code does not name get no entry here; the extractor puts them in "unnamed/NNNN".
Size and pattern constants (..._WIDTH, ..._HEIGHT, ..._COUNT, PAT_...) are not names. When one
number has several names, the first in the header is used and the others are listed as aliases.

Run from the repository root after naming an animation in animations.h."""
import json
import re
import subprocess
import sys

SRC = "include/constants/animations.h"
OUT = "scripts/extractors/sprite_names.json"
CHARACTERS = (("sonic", 0), ("cream", 163), ("tails", 326), ("knuckles", 489), ("amy", 652))
CHARANIMS_PER_CHARACTER = 163
NOT_A_NAME = re.compile(r".*(_WIDTH|_HEIGHT|_COUNT|_PATTERN_\w+)$")

text = subprocess.run(["clang", "-E", "-P", "-dD", "-Iinclude", SRC], capture_output=True, text=True, check=True).stdout


ALL_VALUES = {}


def enum_values(body):
    values, v = {}, -1
    for entry in body.split(","):
        entry = re.sub(r"//.*", "", entry).strip()
        if not entry:
            continue
        if "=" in entry:
            key, expr = (x.strip() for x in entry.split("=", 1))
            v = int(eval(expr, {}, {**ALL_VALUES, **values}))
        else:
            key = entry
            v += 1
        values[key] = v
    ALL_VALUES.update(values)
    return values


enums = {m.group(2): enum_values(m.group(1)) for m in re.finditer(r"typedef enum\s*\{(.*?)\}\s*(\w+);", text, re.S)}
names = {}  # number -> [names]

# the characters' own names first (ANIM_SA3_CHARACTERS__CREAM__CRY), then the shared slot names
for const, number in enums["EAnimationsSA3"].items():
    m = re.fullmatch(r"ANIM_SA3_CHARACTERS__([A-Z]+)__(\w+)", const)
    if m and not NOT_A_NAME.match(const):
        names.setdefault(number, []).append(f"{m.group(1).lower()}/{m.group(2).lower()}")
charanims = enums["ECharacterAnimsSA3"]
for character, base in CHARACTERS:
    for const, k in charanims.items():
        if not const.startswith("SA3_CHARANIM_") or k >= CHARANIMS_PER_CHARACTER:
            continue
        names.setdefault(base + k, []).append(f"{character}/{const[len('SA3_CHARANIM_'):].lower()}")

for const, number in enums["EAnimationsSA3"].items():
    if not const.startswith("ANIM_") or NOT_A_NAME.match(const) or const.startswith("ANIM_SA3_CHARACTERS__"):
        continue
    names.setdefault(number, []).append(const[len("ANIM_"):].lower())
for m in re.finditer(r"#define\s+(ANIM_\w+)\s+(\d+)\s*$", text, re.M):
    const, number = m.group(1), int(m.group(2))
    if NOT_A_NAME.match(const) or number >= 1524:
        continue
    names.setdefault(number, []).append(const[len("ANIM_"):].lower())

out = {}
used = {}
problems = []
for number in sorted(names):
    first = None
    for n in names[number]:
        n = re.sub(r"__+", "_", n)
        if not re.fullmatch(r"[a-z0-9_]+(/[a-z0-9_]+)?", n):
            problems.append(f"cannot use {n} for {number}")
            continue
        if n in used and used[n] != number:
            continue  # a name two numbers share names neither
        used[n] = number
        if first is None:
            first = n
    if first is not None:
        out[str(number)] = first

if problems:
    print("\n".join(problems), file=sys.stderr)
    sys.exit(1)
with open(OUT, "w") as f:
    json.dump(out, f, indent=1, sort_keys=False)
    f.write("\n")
print(f"{len(out)} animation names written to {OUT}")
