-- Button-Activated Spring (SP 046..053).
-- 1:1 GBA parity port of src/game/sa3/interactables/button_spring.c.

local INDEX_TO_DIR = {
    [46] = 0, -- Up
    [47] = 1, -- Down
    [48] = 3, -- Left
    [49] = 2, -- Right
    [50] = 6, -- Up-Left
    [51] = 7, -- Down-Left
    [52] = 4, -- Up-Right
    [53] = 5, -- Down-Right
}

local SPEED_TABLE = {
    [0] = 120, [1] = 144, [2] = 168, [3] = 192,
    [4] = 216, [5] = 240, [6] = 255, [7] = 120,
}

-- kSpringLaunchVectors[10][2] (Q(HEADING_UNIT_X), -Q(HEADING_UNIT_Y))
local DIR_NORMALS = {
    [0] = {    0, -256 },
    [1] = {    0,  256 },
    [2] = {  256,    0 },
    [3] = { -256,    0 },
    [4] = {  181, -181 },
    [5] = {  181,  181 },
    [6] = { -181, -181 },
    [7] = { -181,  181 },
}

local BOOST_ANIMS = {
    [168] = true, [184] = true, [204] = true, [230] = true,
    [254] = true, [255] = true, [256] = true, [258] = true,
    [259] = true, [260] = true,
}

local function base_variant_for(dir)
    if dir > 1 then
        return (dir < 4) and 5 or 10
    end
    return 0
end

local function is_boost_anim(p)
    local anim = p.anim_state
    return BOOST_ANIMS[anim] or (anim == 213 and p.anim_step == 1)
end

return {
    anim = "button_spring_1",
    anim_zone6 = "button_spring_6",
    sound = "se.spring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local idx = props and props.index
        local dir = INDEX_TO_DIR[idx] or (props and props.direction) or 0
        self.direction = dir
        self.touched_bits = 0
        self.button_bit = sa3.objects.first_set_bit((props and props.u4) or 0, 8)
        self.active = 0
        self.speed_idx = ((props and props.s0) or 0) & 0xFF

        local bvar = base_variant_for(dir)
        local flip_h = false
        local flip_v = false
        if dir == 1 then
            flip_v = true
        elseif dir == 3 then
            flip_h = true
        elseif dir >= 4 and dir <= 7 then
            -- Match GBA button_spring.c lines 263-269 verbatim (bit 2 overwrites mask)
            if (dir & 2) ~= 0 then
                flip_h = true
            elseif (dir & 1) ~= 0 then
                flip_v = true
            end
        end

        local zone = sa3.stage and sa3.stage.zone or 0
        local act = sa3.stage and sa3.stage.act or 0
        local anim_name = (zone == 5 and act ~= 9) and (cfg.anim_zone6 or "button_spring_6")
            or (cfg.anim or "button_spring_1")

        self.sprite = self:add_sprite({
            anim = anim_name,
            variant = bvar,
            flip_h = flip_h,
            flip_v = flip_v,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local dir = self.direction
        local bvar = base_variant_for(dir)
        local timer_bits = sa3.objects.get_stage_field("spring_timer_bits")
        local enabled = ((timer_bits & (1 << self.button_bit)) ~= 0)

        if enabled and spr.variant == bvar and self.active == 0 then
            spr.variant = bvar + 1
            self.active = 1
        elseif not enabled and spr.variant == bvar + 2 and self.active == 1 then
            spr.variant = bvar + 4
            self.active = 0
        end

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        if self.active ~= 0 then
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                    local sb = 0
                    if is_boost_anim(p) and spr:collide_player(p, 0, 1, wx, wy) then
                        sb = 1
                    end

                    if sb ~= 0 or spr:collide_player(p, 0, sb, wx, wy) then
                        local bit = 1 << i
                        if (self.touched_bits & bit) == 0 then
                            self.touched_bits = self.touched_bits | bit
                            sa3.objects.player_play_song(p, cfg.sound or "se.spring")
                        end

                        if spr.variant ~= bvar + 3 then
                            spr.variant = bvar + 3
                        end

                        if dir == 0 then
                            p.anim_prev = -1
                        end

                        if dir == 1 or dir == 5 or dir == 7 then
                            p:set_state("spring_launch_down")
                        else
                            if p.speed_x_q > 640 then
                                p:set_state("button_spring_launch_fast")
                            else
                                p:set_state("launched_air")
                            end
                        end

                        local norm = DIR_NORMALS[dir] or DIR_NORMALS[0]
                        local mag = SPEED_TABLE[self.speed_idx] or 120
                        p.launched_into_air = true
                        if norm[1] ~= 0 then
                            p.speed_x_q = sa3.int.asr(mag * norm[1], 4)
                        end
                        if norm[2] ~= 0 then
                            p.speed_y_q = sa3.int.asr(mag * norm[2], 4)
                        end
                        if p.gravity_flipped then
                            p.speed_y_q = -p.speed_y_q
                        end
                        if sb ~= 0 then
                            p.speed_x_q = p.speed_x_q + sa3.int.asr(p.speed_x_q, 1)
                            p.speed_y_q = p.speed_y_q + sa3.int.asr(p.speed_y_q, 1)
                        end
                    else
                        self.touched_bits = self.touched_bits & ~(1 << i)
                    end
                end
            end
        end

        -- ButtonSpring_UpdateSprite
        if not sa3.collision.is_world_pt_active(wx, wy) then
            if p0 then spr:detach_player(p0) end
            if p1 then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        if spr:update() then
            local v = spr.variant
            if v == bvar + 1 then
                spr.variant = bvar + 2
            elseif v == bvar + 3 then
                if (sa3.objects.get_stage_field("spring_timer_bits") & (1 << self.button_bit)) ~= 0 then
                    spr.variant = bvar + 2
                else
                    spr.variant = bvar
                    self.active = 0
                end
            elseif v == bvar + 4 then
                spr.variant = bvar
            end
        end
        spr:display(wx, wy)
    end,
}
