-- Animation charboxes.crawler.reach (check CHARBOXES, case f): an attack box reaching 300 px ahead.
-- Boxes are written as the pose is drawn, facing left: ahead is negative x (mirrored facing right).
return {
    frames = { { picture = "1.png", time = 8, hurtbox = { -6, -18, 6, 18 }, attack = { -300, -10, 0, 10 } } },
}
