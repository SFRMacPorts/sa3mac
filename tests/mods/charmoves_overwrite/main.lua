-- Step 3C4 CHARMOVES cases (c) & (f):
-- Overwrites tunables on vanilla moves with no rebuild.
sa3.moves.overwrite("shared.jump", {
    tunables = {
        impulse_q = 0x700,
    },
})

sa3.moves.overwrite("knuckles.glide", {
    tunables = {
        speed = 5.0,
    },
})
