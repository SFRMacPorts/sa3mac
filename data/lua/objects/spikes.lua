-- Spikes (SP 029..034, MP 013).
-- 1:1 GBA parity port of src/game/sa3/interactables/spikes.c.

local KIND_INDEX = {
    spikes_up          = 0,
    spikes_down        = 1,
    spikes_left        = 2,
    spikes_right       = 3,
    spikes_hiding_up   = 4,
    spikes_hiding_down = 5,
}

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

local function collide_narrow_x(spr, p, wx, wy)
    local bx1, by1, bx2, by2 = spr:box(0)
    if not bx1 then
        return spr:collide_solid(p, 0, wx, wy)
    end
    local sx = math.floor(spr.x + 0.5)
    local sy = math.floor(spr.y + 0.5)
    local l = math.floor(bx1 - sx + 0.5)
    local t = math.floor(by1 - sy + 0.5)
    local r = math.floor(bx2 - sx + 0.5)
    local b = math.floor(by2 - sy + 0.5)
    spr:set_hitbox(0, l + 1, t, r - 1, b)
    local res2 = spr:collide_solid(p, 0, wx, wy)
    spr:set_hitbox(0, l, t, r, b)
    return res2
end

local function resolve_anim(cfg, single_pak)
    if not single_pak then
        local zone = sa3.stage and sa3.stage.zone or 0
        if zone == 3 then -- ZONE_INDEX_3
            return cfg.anim_zone4 or "spikes_4"
        end
    end
    return cfg.anim or "spikes"
end

return {
    anim = "spikes",
    anim_zone4 = "spikes_4",
    sound = "se.spikes",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local key = (props and props.kind) or self.id
        local kind = KIND_INDEX[key] or 0
        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)

        self.kind = kind
        self.is_hiding = (not single_pak) and (kind >= 4)

        local variant
        local flip_h = false
        local flip_v = false
        if self.is_hiding then
            local timer = (sa3.stage and sa3.stage.timer or 0) % 128
            if timer < 62 then
                variant = 1
            elseif timer < 64 then
                variant = 2
            elseif timer < 124 then
                variant = 0
            elseif timer < 126 then
                variant = 2
            else
                variant = 1
            end
            flip_v = (kind & 1) == 1
        else
            if single_pak then
                variant = 0
            else
                variant = (kind < 2) and 0 or 3
            end
            flip_v = (kind & 3) == 1
            flip_h = (kind == 2)
        end

        self.sprite = self:add_sprite({
            anim = resolve_anim(cfg, single_pak),
            variant = variant,
            flip_h = flip_h,
            flip_v = flip_v,
            mosaic = single_pak,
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
        local kind = self.kind
        local single_pak = (sa3.stage and sa3.stage.game_mode == 7)
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner

        if self.is_hiding then
            local timer = (sa3.stage and sa3.stage.timer or 0) % 128

            -- Spikes_UpdateHidingSprite: cull + hiding animation update/display
            if not sa3.collision.is_world_pt_active(wx, wy) then
                self:despawn(true)
                return
            end

            if timer < 60 then
                spr.variant = 1
                spr:clear_hitbox(0)
                spr:update()
            else
                if timer == 60 or timer == 126 then
                    spr.variant = 1
                    spr:clear_hitbox(0)
                elseif timer == 62 or timer == 124 then
                    spr.variant = 2
                    spr:clear_hitbox(0)
                elseif timer == 64 then
                    spr.variant = 0
                    spr:clear_hitbox(0)
                end
                spr:update()
                spr:display(wx, wy)
            end

            -- Retracted phase: detach any player standing on the spike box
            if timer < 64 or timer >= 124 then
                for i = 0, 1 do
                    local p = (i == 0) and p0 or p1
                    if p and spr:is_player_standing(p) then
                        spr:detach_player(p)
                    end
                end
                return
            end

            local mask = (kind == 4) and 0x10000 or 0x20000
            local phase_time = timer - 60

            for i = 0, 1 do
                if not (single_pak and i ~= 0) then
                    local p = (i == 0) and p0 or p1
                    if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                        local res = spr:collide_solid(p, 0, wx, wy)
                        if res ~= 0 then
                            if (res & mask) ~= 0 or phase_time < 5 then
                                res = collide_narrow_x(spr, p, wx, wy)
                                if (res & mask) ~= 0 or (res ~= 0 and phase_time < 5) then
                                    if p.invulnerable_frames == 0 and p.invincible_frames == 0 then
                                        if p.interactive then
                                            p:hurt()
                                            sa3.objects.player_play_song(p, cfg.sound or "se.spikes")
                                        end
                                    else
                                        p.y_q = p.y_q + q8_low(res)
                                        p.speed_y_q = 0
                                    end
                                end
                            end

                            if sa3.collision.is_player_active(p) then
                                if phase_time < 5 then
                                    local _, by1, _, by2 = spr:box(0)
                                    if mask ~= 0x20000 then
                                        if not p.standing_on_object then
                                            p.move_state = p.move_state & ~4
                                            spr:attach_player(p)
                                        end
                                        if by1 then
                                            p.y_q = (math.floor(by1 + 0.5) - p.half_height) * 256
                                        end
                                        p.speed_y_q = 0
                                    else
                                        if by2 then
                                            p.y_q = (math.floor(by2 + 0.5) + p.half_height) * 256
                                        end
                                        p.speed_y_q = 0
                                    end
                                elseif (res & 0xC0000) ~= 0 then
                                    p.speed_x_q = 0
                                    p.ground_speed_q = 0
                                    p.x_q = p.x_q + q8_high(res)
                                    if (res & 0x40000) ~= 0 and (p.keys & 0x20) ~= 0 then
                                        p.x_q = p.x_q - 256
                                        p.move_state = p.move_state | 0x40
                                    elseif (res & 0x80000) ~= 0 and (p.keys & 0x10) ~= 0 then
                                        p.x_q = p.x_q + 256
                                        p.move_state = p.move_state | 0x40
                                    end
                                else
                                    p.y_q = p.y_q + q8_low(res)
                                    local grav = p.gravity_flipped
                                    if ((res & 0x20000) ~= 0 and not grav) or ((res & 0x10000) ~= 0 and grav) then
                                        p.speed_y_q = 0
                                    end
                                end
                            end
                        end
                    end
                end
            end
            return
        end

        -- Spikes_TaskHurtPlayers (static directional spikes: kind 0..3)
        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p and sa3.collision.is_player_valid_role(p) and sa3.collision.is_player_active(p) then
                local mask = 0
                if kind == 0 then
                    mask = p.gravity_flipped and 0x20000 or 0x10000
                elseif kind == 1 then
                    mask = p.gravity_flipped and 0x10000 or 0x20000
                elseif kind == 2 then
                    mask = 0x80000
                elseif kind == 3 then
                    mask = 0x40000
                end

                local res = spr:collide_solid(p, 0, wx, wy)
                if res ~= 0 then
                    if (res & mask) ~= 0 then
                        local res2
                        if (mask & 0x30000) ~= 0 then
                            res2 = collide_narrow_x(spr, p, wx, wy)
                        else
                            res2 = res
                        end

                        if (res2 & mask) ~= 0 then
                            if p.invulnerable_frames == 0 and p.invincible_frames == 0 then
                                if p.interactive then
                                    p:hurt()
                                    sa3.objects.player_play_song(p, cfg.sound or "se.spikes")
                                end
                            else
                                p.y_q = p.y_q + q8_low(res2)
                                p.speed_y_q = 0
                            end
                        end
                    end

                    if (res & 0xC0000) ~= 0 then
                        p.speed_x_q = 0
                        p.ground_speed_q = 0
                        p.x_q = p.x_q + q8_high(res)
                        if (res & 0x40000) ~= 0 and (p.keys & 0x20) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | 0x40
                        elseif (res & 0x80000) ~= 0 and (p.keys & 0x10) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | 0x40
                        end
                    elseif (res & mask) == 0 then
                        p.y_q = p.y_q + q8_low(res)
                        if (res & 0x20000) ~= 0 then
                            p.y_q = p.y_q + (p.gravity_flipped and -256 or 256)
                            p.speed_y_q = 0
                        end
                    end
                end
            end
        end

        -- Spikes_DisplayOrDestroy
        if not sa3.collision.is_world_pt_active(wx, wy) then
            if p0 then spr:detach_player(p0) end
            if p1 then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx, wy)
    end,
}
