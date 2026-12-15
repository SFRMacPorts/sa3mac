-- Character charlooks.noglide (check CHARLOOKS, case b): charlooks.hero without the slots of
-- Knuckles' glide, which it still binds. Refused at load: the message names the slot and the move.
local build = require("lib.build")
return build.hero(build.glide_only)
