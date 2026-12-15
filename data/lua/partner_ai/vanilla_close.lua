-- Close-follow vanilla partner AI (`"vanilla_close"`).
-- Used by Cream (all pairings) and Tails when partnering with Sonic,
-- matching the tighter [-Q(16), +Q(16)) horizontal follow offset of `partner_ai.c:176`.
-- Inherits Phase 5B solo (`team_size == 1`) no-op handling from `"vanilla"`.

local def = sa3.partner_ai.get("vanilla")
def.tunables.follow_offset_mask = 0x1FFF -- random X offset range [0, Q(32))
def.tunables.follow_offset_bias_q = 0x1000 -- Q(16): center offset -> [-Q(16), +Q(16))
return def
