-- Character char3g.giant (check 3G'): 96x64 & 96x96 large frames (>64 tiles),
-- matching collision shapes + per-pose boxes, and 3 custom limbs exercising
-- "velocity", "ground_angle", and "fixed" follow modes with non-zero offsets.
local d = sa3.characters.get("sonic")
d.number = nil
d.name = "GIANT"
d.select_order = 80
d.collision.standing = { 48, 56 }
d.collision.curled = { 36, 36 }

d.animations.idle = "char3g.giant.stand"
d.animations.run = "char3g.giant.stand"
d.animations.spin_jump_a = "char3g.giant.spin"
d.animations.spin_jump_b = "char3g.giant.spin"
d.animations.spin_neutral = "char3g.giant.spin"
d.animations.spin_attack_3 = "char3g.giant.spin"

d.limbs = {
    {
        anim = "char3g.giant.limb_vel",
        follow = "velocity",
        offset_x = -12,
        offset_y = 4,
        oam_order_offset = 1,
        show_on = {
            { slot = "spin_jump_a", state = 1 },
            { slot = "spin_jump_b", state = 1 },
            { slot = "spin_neutral", state = 0 },
            { slot = "spin_attack_3", state = 0 },
        },
    },
    {
        anim = "char3g.giant.limb_ground",
        follow = "ground_angle",
        offset_x = 8,
        offset_y = -16,
        oam_order_offset = -1,
        show_on = "always",
    },
    {
        anim = "char3g.giant.limb_fixed",
        follow = "fixed",
        offset_x = -10,
        offset_y = -8,
        oam_order_offset = 2,
        show_on = "always",
    },
}

return d
