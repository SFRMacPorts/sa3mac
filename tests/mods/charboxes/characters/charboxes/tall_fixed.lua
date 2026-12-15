-- Character charboxes.tall_fixed (check CHARBOXES, case f): charboxes.tall with
-- boxes_follow_collision = false: Amy's hurt and attack boxes as her animations write them.
local d = require("lib.build").tall("TALLFIX", 62)
d.boxes_follow_collision = false
return d
