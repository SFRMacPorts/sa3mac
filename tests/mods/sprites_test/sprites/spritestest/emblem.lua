-- The emblem (check SPRITES): a sheet of four 48x48 poses, cut on a grid; the last pose has a hurtbox.
return {
    sheet = "emblem.png",
    grid = { w = 48, h = 48, anchor_x = 24, anchor_y = 24, time = 6 },
    frames = { 0, 1, 2, { cell = 3, hurtbox = { -16, -16, 16, 16 } } },
    loop_frame = 0,
}
