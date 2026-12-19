-- Standard Directional Springs (SP 005..014, MP 004..007).
-- 1:1 GBA parity port of src/game/sa3/interactables/spring.c.

local DIR_INDEX = {
    spring_up             = 0,
    spring_down           = 1,
    spring_right          = 2,
    spring_left           = 3,
    spring_up_right       = 4,
    spring_down_right     = 5,
    spring_up_left        = 6,
    spring_down_left      = 7,
    spring_small_up_right = 8,
    spring_small_up_left  = 9,
}

local BOOST_ANIMS = {
    [168] = true,
    [184] = true,
    [204] = true,
    [230] = true,
    [254] = true,
    [255] = true,
    [256] = true,
    [258] = true,
    [259] = true,
    [260] = true,
}

local function resolve_anim(cfg)
    local mode = sa3.stage and sa3.stage.game_mode or 0
    if mode ~= 7 then -- not PLAY_MODE_MP_ONE_CART
        local act = sa3.stage and sa3.stage.act or 0
        local zone = sa3.stage and sa3.stage.zone or 0
        if act >= 3 and act <= 8 then -- ACT_SLOT_STAGE_1 .. ACT_SLOT_BONUS_CAPSULE
            if zone == 5 then -- ZONE_INDEX_5
                return cfg.anim_zone6 or "spring_6"
            elseif zone == 3 then -- ZONE_INDEX_3
                return cfg.anim_zone4 or "spring_4"
            end
        end
    end
    return cfg.anim or "spring"
end

local function is_boost_anim(p)
    local anim = p.anim_state
    return BOOST_ANIMS[anim] or (anim == 213 and p.anim_step == 1)
end

return {
    anim = "spring",
    anim_zone4 = "spring_4",
    anim_zone6 = "spring_6",
    sound = "se.spring",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local dir_key = (props and props.direction) or self.id
        local dir = DIR_INDEX[dir_key]
        if dir == nil then
            dir = (props and props.dir) or 0
        end

        self.direction = dir
        self.launch_speed_index = sa3.objects.first_set_bit((props and props.u4) or 0, 8)
        self.touched_bits = 0

        local variant
        local flip_h = false
        local flip_v = false
        if (dir & 8) ~= 0 then
            variant = 6
            flip_h = (dir & 1) ~= 0
        elseif (dir & 4) ~= 0 then
            variant = 4
            flip_h = (dir & 2) ~= 0
            flip_v = (dir & 1) ~= 0
        elseif (dir & 2) ~= 0 then
            variant = 2
            flip_h = (dir & 1) ~= 0
        else
            variant = 0
            flip_v = (dir & 1) ~= 0
        end

        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        self.sprite = self:add_sprite({
            anim = resolve_anim(cfg),
            variant = variant,
            flip_h = flip_h,
            flip_v = flip_v,
            mosaic = single_pak,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = false,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        local dir = self.direction
        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        for i = 0, 1 do
            if not (single_pak and i ~= 0) then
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

                        if (spr.variant & 1) == 0 then
                            spr.variant = spr.variant + 1
                        end

                        local swap_v = (dir == 1 or dir == 5 or dir == 7)
                        if p.gravity_flipped then
                            swap_v = not swap_v
                        end

                        if sb ~= 0 then
                            if not swap_v then
                                if p.speed_x_q > 640 then
                                    p:set_state("spring_launch_up_strong")
                                else
                                    p:set_state("spring_launch_boosted")
                                end
                            else
                                p:set_state("spring_launch_down_strong")
                            end
                        elseif not swap_v then
                            if p.speed_x_q > 640 then
                                p:set_state("spring_launch_up")
                            else
                                p:set_state("spring_launch")
                            end
                        else
                            p:set_state("spring_launch_down")
                        end

                        p.gimmick_arg = ((dir & 0xF) << 4) | (self.launch_speed_index & 0xF)
                    else
                        self.touched_bits = self.touched_bits & ~(1 << i)
                    end
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        if spr:update() then
            if (spr.variant & 1) ~= 0 then
                spr.variant = spr.variant - 1
            end
        end
        spr:display(wx, wy)
    end,
}
