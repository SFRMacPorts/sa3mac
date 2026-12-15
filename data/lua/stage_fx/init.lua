-- Loads all vanilla stage effect modules (`data/lua/stage_fx/*.lua`, Step 4A-2).
-- Registers background parallax, HBlank scanline shear, palette cycling, and water ranges
-- through `sa3.stage_fx` using the same API available to mods.

require("stage_fx/palettes")
require("stage_fx/water")
require("stage_fx/route_99")
require("stage_fx/sunset_hill")
require("stage_fx/ocean_base")
require("stage_fx/toy_kingdom")
require("stage_fx/twinkle_snow")
require("stage_fx/cyber_track")
require("stage_fx/chaos_angel")
require("stage_fx/final_zones")
