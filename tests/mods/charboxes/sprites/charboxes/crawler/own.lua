-- Animation charboxes.crawler.own (check CHARBOXES, case f): the character's own animation, so its
-- hurt and attack boxes are used as written (never scaled), whatever box is in force. Written as the
-- pose is drawn, facing left (ahead is negative x); facing right the game mirrors them.
return {
    frames = { { picture = "1.png", time = 8, hurtbox = { -9, -20, 9, 18 }, attack = { -16, -6, -4, 6 } } },
}
