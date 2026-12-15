-- Fixture for check CHARS: overwrite changes only the fields it names; the rest of Sonic stays the game's.
sa3.characters.overwrite("sonic", {
    name = "MODSONIC",
    physics = {
        max_speed = 8.25,
    },
    sounds = {
        ["voice.hurt"] = "voice.sonic.yeah",
    },
})
