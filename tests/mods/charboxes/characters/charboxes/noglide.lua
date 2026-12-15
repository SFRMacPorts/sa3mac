-- Character charboxes.noglide (check CHARBOXES, case h): charboxes.glider without a glide shape,
-- which Knuckles' glide asks for. Refused at load: the message names the shape and the move.
return require("lib.build").glider("NOGLIDE", 67, false)
