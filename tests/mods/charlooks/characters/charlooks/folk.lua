-- Character charlooks.folk (check CHARLOOKS, case f): its animations in sprites/charlooks/folk/:
-- idle.lua (its own timings), wave.lua and spin/ (PNGs alone). Its idle and the two slots of the
-- move charlooks.dance (bound to attack on the ground) name them; every other slot shows
-- charlooks.mono.
local d = require("lib.build").mono()
d.name = "FOLK"
d.select_order = 52
d.animations.idle = "charlooks.folk.idle"
d.animations.wave = "charlooks.folk.wave"
d.animations.twirl = "charlooks.folk.spin"
d.abilities.attack_ground = "charlooks.dance"
return d
