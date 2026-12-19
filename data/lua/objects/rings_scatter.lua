-- Scattered Rings (id: rings_scatter).
-- Ported from src/game/ring_burst.c (Step 4B-1b) preserving plan/steps/rings.md:
--   1. Exact GBA scatter speeds, 32-ring cap (16 in VS/Single-Pak), alternate mirroring,
--      gravity-flip support, and deterministic sa3.rng bounce-vs-fall-through choice.
--   2. Wide-view visibility: drawn across the full viewport (sa3.camera.view_width x sa3.camera.view_height)
--      with GBA margins (-7..W+7, -7..H+7) instead of hardcoded 240x160.
--   3. Blinking during final 31 frames (timer <= 31 and (timer & 2) ~= 0).

local TWO_PI = math.pi * 2.0
local GRAVITY = 0.09375      -- Q(24/256) per frame (GBA SA3 ring gravity)
local BOUNCE_DAMP = -0.75    -- 3/4 vertical bounce retention
local RECOLLECT_LOCK = 148   -- cannot be recollected during first 32 frames (180 - 32)
local LIFETIME = 180         -- 0xB4 frames

local function gba_sin_q14(idx1024)
    return math.sin((idx1024 % 1024) * (TWO_PI / 1024.0)) * 16384.0
end

local function gba_cos_q14(idx1024)
    return math.cos((idx1024 % 1024) * (TWO_PI / 1024.0)) * 16384.0
end

return {
    anim = "ring",
    sound_loss = "se.lost_rings",
    sound_collect = "se.ring_old",
    max_rings_sp = 32,
    max_rings_vs = 16,
    auto_cull = false, -- scattered rings manage their own 180-frame lifetime

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local count = (props and props.count) or 0
        local layer = (props and props.layer) or 0
        local grav_flip = (props and props.gravity_flipped) or false

        local is_vs = (sa3.mp.mode() == "vs" or sa3.mp.mode() == "single_pak")
        local cap = is_vs and (cfg.max_rings_vs or 16) or (cfg.max_rings_sp or 32)
        if count > cap then count = cap end

        self.rings = {}
        self.gravity_flipped = grav_flip

        if count <= 0 then
            self:despawn(false)
            return
        end

        if not (props and props.silent) then
            sa3.audio.play(cfg.sound_loss or "se.lost_rings")
        end

        local anim_id = cfg.anim or sa3.sprites.find("ring") or "ring"

        -- Exact GBA RingBurst_ScatterFromPlayer angle & speed progression
        local angle_state = 0x488
        local vx_q, vy_q = 0, 0
        for i = 0, count - 1 do
            if angle_state >= 0 then
                local shift = angle_state >> 8
                if shift > 5 then
                    shift = 9 - shift
                end
                local ang = (angle_state & 0xFF) * 4
                vx_q = math.floor(gba_sin_q14(ang) / (2 ^ shift))
                vy_q = math.floor(gba_cos_q14(ang) / (2 ^ shift))
                vx_q = vx_q - math.floor(vx_q / 4)
                vy_q = vy_q - math.floor(vy_q / 4)
                angle_state = (angle_state + 0x10) | 0x80
            end

            local r_vx = vx_q / 256.0
            local r_vy = vy_q / 256.0
            if grav_flip then
                r_vy = -r_vy
            end

            angle_state = -angle_state
            vx_q = -vx_q

            -- Deterministic bounce-vs-fall-through + 4-frame staggered phase (matches particle->phaseFlags)
            local can_bounce = ((sa3.rng.next() & 0x10000) ~= 0)

            local spr = self:add_sprite({
                anim = anim_id,
                variant = 0,
                speed = 2.0,
                x = self.x,
                y = self.y,
                priority = 1,
                oam_order = 16,
            })

            local init_dist = grav_flip
                and sa3.collision.ceil_dist(self.x, self.y - 8, layer, 8)
                or sa3.collision.floor_dist(self.x, self.y + 8, layer, 8)

            self.rings[i + 1] = {
                x = self.x,
                y = self.y,
                vx = r_vx,
                vy = r_vy,
                timer = LIFETIME,
                layer = layer,
                can_bounce = can_bounce,
                bounce_phase = i & 3,
                in_solid = (init_dist < 0),
                sprite = spr,
            }
        end
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local cam_x = sa3.camera and sa3.camera.x or 0
        local cam_y = sa3.camera and sa3.camera.y or 0
        local view_w = (sa3.camera and sa3.camera.view_width) or 426
        local view_h = (sa3.camera and sa3.camera.view_height) or 240
        local grav = self.gravity_flipped and -GRAVITY or GRAVITY
        local alive = 0

        for i = 1, #self.rings do
            local r = self.rings[i]
            if r.timer > 0 then
                r.timer = r.timer - 1
                r.x = r.x + r.vx
                r.y = r.y + r.vy
                r.vy = r.vy + grav

                -- Floor / ceiling bounce for rings that collide with terrain (matches !(7 & particle->phaseFlags)).
                -- Track when a ring enters solid terrain (spawns inside walls or rises into ceilings)
                -- so it falls cleanly out instead of snapping upward through solid tiles.
                if r.can_bounce then
                    if not self.gravity_flipped then
                        if r.vy > 0 then
                            if r.in_solid then
                                if sa3.collision.floor_dist(r.x, r.y + 8, r.layer, 8) > 0 then
                                    r.in_solid = false
                                end
                            elseif (r.bounce_phase & 3) == 0 then
                                local dist = sa3.collision.floor_dist(r.x, r.y + 8, r.layer, 8)
                                if dist <= 0 then
                                    local max_drop = math.floor(r.vy * 4) + 2
                                    if max_drop < 8 then max_drop = 8 end
                                    if dist > -17 and (-dist) <= max_drop then
                                        r.y = r.y + dist
                                        r.vy = r.vy * BOUNCE_DAMP
                                    else
                                        r.in_solid = true
                                    end
                                end
                            end
                        else
                            local dist = sa3.collision.floor_dist(r.x, r.y + 8, r.layer, 8)
                            if dist < 0 then
                                r.in_solid = true
                            elseif dist > 0 then
                                r.in_solid = false
                            end
                        end
                    else
                        if r.vy < 0 then
                            if r.in_solid then
                                if sa3.collision.ceil_dist(r.x, r.y - 8, r.layer, 8) > 0 then
                                    r.in_solid = false
                                end
                            elseif (r.bounce_phase & 3) == 0 then
                                local dist = sa3.collision.ceil_dist(r.x, r.y - 8, r.layer, 8)
                                if dist <= 0 then
                                    local max_rise = math.floor((-r.vy) * 4) + 2
                                    if max_rise < 8 then max_rise = 8 end
                                    if dist > -17 and (-dist) <= max_rise then
                                        r.y = r.y - dist
                                        r.vy = r.vy * BOUNCE_DAMP
                                    else
                                        r.in_solid = true
                                    end
                                end
                            end
                        else
                            local dist = sa3.collision.ceil_dist(r.x, r.y - 8, r.layer, 8)
                            if dist < 0 then
                                r.in_solid = true
                            elseif dist > 0 then
                                r.in_solid = false
                            end
                        end
                    end
                end
                r.bounce_phase = (r.bounce_phase + 1) & 3

                -- Recollection check after initial invulnerability lock
                if r.timer <= RECOLLECT_LOCK then
                    local hits = sa3.collision.players_in_rect(r.x - 8, r.y - 8, 16, 16)
                    for j = 1, #hits do
                        local p = hits[j]
                        local partner_dead = (p.input_source == 2) and p.partner and p.partner.dead
                        local still_hurt = (p.anim_state == 0x66) and ((p.frames_invulnerable or 0) ~= 0)
                        if (not p.dead) and (not partner_dead) and (not still_hurt) then
                            p:give_rings(1)
                            sa3.audio.play(cfg.sound_collect or "se.ring_old")
                            r.timer = 0
                            break
                        end
                    end
                end

                if r.timer > 0 then
                    alive = alive + 1
                    if r.sprite then
                        -- Wide-view visibility check (steps/rings.md: -7..W+7, -7..H+7)
                        local sx = r.x - cam_x
                        local sy = r.y - cam_y
                        local in_view = (sx > -8 and sx < view_w + 8 and sy > -8 and sy < view_h + 8)
                        local blink_hide = (r.timer <= 31 and ((r.timer & 2) ~= 0))
                        r.sprite.x = r.x
                        r.sprite.y = r.y
                        r.sprite.visible = in_view and (not blink_hide)
                    end
                else
                    if r.sprite then
                        r.sprite.visible = false
                    end
                end
            end
        end

        if alive == 0 then
            self:despawn(false)
        end
    end,
}
