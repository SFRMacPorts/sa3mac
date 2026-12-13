#!/usr/bin/env python3
"""Send one command to scripts/audio/mgba_capture.lua running in /Applications/mGBA.app and wait for it.

    emu_ctl.py probe
    emu_ctl.py steps '[["keys",8,2],["wait",60],["shot","title"]]' [shot_dir]
    emu_ctl.py shot <png>          emu_ctl.py savestate <file>     emu_ctl.py loadstate <file>
    emu_ctl.py peek <addr> <len>   emu_ctl.py reset                emu_ctl.py trace
    emu_ctl.py batch <batch.lua>

The Lua script polls build/audio_audit/emu/control.lua and answers in status.txt.
"""
import json
import os
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EMU_DIR = os.path.join(ROOT, "build", "audio_audit", "emu")
CONTROL = os.path.join(EMU_DIR, "control.lua")
STATUS = os.path.join(EMU_DIR, "status.txt")
SEQ = os.path.join(EMU_DIR, "seq.txt")


def lua_value(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if v is None:
        return "nil"
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return '"' + v.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'
    if isinstance(v, (list, tuple)):
        return "{" + ",".join(lua_value(x) for x in v) + "}"
    if isinstance(v, dict):
        return "{" + ",".join("[%s]=%s" % (lua_value(k), lua_value(x)) for k, x in v.items()) + "}"
    raise TypeError(type(v))


def send(cmd, timeout=600.0, quiet=False):
    os.makedirs(EMU_DIR, exist_ok=True)
    try:
        seq = int(open(SEQ).read()) + 1
    except (OSError, ValueError):
        seq = int(time.time()) % 100000000
    open(SEQ, "w").write(str(seq))
    cmd = dict(cmd, seq=seq)
    tmp = CONTROL + ".tmp"
    with open(tmp, "w") as f:
        f.write("return " + lua_value(cmd) + "\n")
    os.replace(tmp, CONTROL)
    deadline = time.time() + timeout
    last = ""
    while time.time() < deadline:
        try:
            text = open(STATUS).read()
        except OSError:
            text = ""
        if text.startswith("seq=%d\n" % seq):
            if "state=done" in text:
                return text
            if text != last and not quiet:
                last = text
        time.sleep(0.05)
    raise TimeoutError("no answer from mgba_capture.lua for seq %d (is the script loaded and the game running?)" % seq)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    name = argv[1]
    a = argv[2:]
    if name == "steps":
        from rom_symbols import fn_addresses

        cmd = {"cmd": "steps", "steps": json.loads(a[0]), "fn_addr": fn_addresses()}
        if len(a) > 1:
            cmd["shot_dir"] = os.path.abspath(a[1])
    elif name in ("shot", "savestate", "loadstate"):
        cmd = {"cmd": name, "path": os.path.abspath(a[0])}
    elif name == "peek":
        cmd = {"cmd": "peek", "addr": int(a[0], 0), "len": int(a[1], 0)}
    elif name == "batch":
        cmd = {"cmd": "batch", "table": os.path.abspath(a[0])}
    else:
        cmd = {"cmd": name}
    timeout = float(os.environ.get("EMU_TIMEOUT", "600"))
    print(send(cmd, timeout))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
