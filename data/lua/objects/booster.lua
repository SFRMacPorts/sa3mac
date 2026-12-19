-- Speed Boosters (SP 035..040, MP 014).
-- 1:1 GBA parity port of src/game/sa3/interactables/booster.c.

local KIND_INDEX = {
    booster_default          = 0,
    booster_tilt_right_small = 1,
    booster_tilt_left_small  = 2,
    booster_tilt_right_big   = 3,
    booster_tilt_left_big    = 4,
    booster_wall             = 5,
}

return {
    anim = "booster",
    sound = "se.speed_booster",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local key = (props and props.kind) or self.id
        local kind = KIND_INDEX[key] or 0
        local u4 = (props and props.u4) or 0
        local x_flip_param = u4 & 1
        local y_flip_param = (u4 >> 1) & 1

        self.kind = kind
        self.x_flip_param = x_flip_param
        self.y_flip_param = y_flip_param

        -- Wall-mounted booster is rotated 90 degrees so X/Y flip bits swap.
        local flip_h = false
        local flip_v = false
        if y_flip_param ~= 0 then
            if kind == 5 then flip_h = true else flip_v = true end
        end
        if x_flip_param ~= 0 then
            if kind == 5 then flip_v = true else flip_h = true end
        end

        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        self.sprite = self:add_sprite({
            anim = cfg.anim or "booster",
            variant = single_pak and 0 or kind,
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
        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        for i = 0, 1 do
            if not (single_pak and i ~= 0) then
                local p = (i == 0) and p0 or p1
                if p and sa3.collision.is_player_valid_role(p)
                    and sa3.collision.is_player_active(p)
                    and not p.in_air
                    and spr:collide_player(p, 0, 0, wx, wy)
                then
                    sa3.objects.player_play_song(p, cfg.sound or "se.speed_booster")
                    p.reserved_99 = 0
                    p.cam_offset_y_q = 0

                    local q_spd
                    if not single_pak and (p.ability_bits & 1) ~= 0 and not p.tag_charged then
                        p:set_boost(true)
                        q_spd = 12 * 256
                    else
                        q_spd = 2432 -- Q(9.5)
                    end

                    if self.x_flip_param ~= 0 then q_spd = -q_spd end
                    if self.y_flip_param ~= 0 then q_spd = -q_spd end
                    if p.gravity_flipped then q_spd = -q_spd end

                    local cur = p.ground_speed_q
                    if cur < 0 then
                        if q_spd < 0 then
                            if cur > q_spd then
                                p.ground_speed_q = q_spd
                            end
                        else
                            p.facing_left = false
                            p.ground_speed_q = q_spd
                        end
                    elseif q_spd < 0 then
                        p.facing_left = true
                        p.ground_speed_q = q_spd
                    else
                        if cur < q_spd then
                            p.ground_speed_q = q_spd
                        end
                    end

                    if p.tag_charged then
                        p:set_state("tag.hold_walk_update")
                    elseif p.anim_state == 11 then
                        p:set_state("shared.spin_roll")
                    else
                        p:set_state("shared.run")
                    end
                    p:run_state()
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
