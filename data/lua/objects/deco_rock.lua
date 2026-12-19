-- Destructible Decorative Rock (SP 064).
-- 1:1 GBA parity port of src/game/sa3/interactables/deco_rock.c.

local function q8_low(res)
    return sa3.int.s8(res & 0xFF) * 256
end

local function q8_high(res)
    return sa3.int.s16(res & 0xFF00)
end

return {
    anim = "deco_rock",
    sound = "se.smash_rock",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local anim_name = cfg.anim or "deco_rock"
        local hp = (props and props.u0) or 1
        if hp == 0 then hp = 1 end

        self.hp = hp
        self.shake_timer = 0
        self.broken = false

        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)
        self.qx = { [0] = wx * 256, [1] = wx * 256, [2] = wx * 256, [3] = wx * 256 }
        self.qy = { [0] = wy * 256, [1] = wy * 256, [2] = wy * 256, [3] = wy * 256 }
        self.vx = { [0] = 0, [1] = 0, [2] = 0, [3] = 0 }
        self.vy = { [0] = 0, [1] = 0, [2] = 0, [3] = 0 }

        self.s = self:add_sprite({
            anim = anim_name,
            variant = 0,
            priority = 1,
            oam_order = 23,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
        self.s2 = self:add_sprite({
            anim = anim_name,
            variant = 1,
            priority = 0,
            oam_order = 8,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = false,
        })
        self.s3 = self:add_sprite({
            anim = anim_name,
            variant = 2,
            priority = 0,
            oam_order = 8,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = false,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)

        if self.broken then
            -- DecoRock_TaskShatter
            if self.shake_timer > 0 then
                self.shake_timer = self.shake_timer - 1
            end

            if (self.shake_timer & 2) ~= 0 or self.shake_timer > 30 then
                if not sa3.collision.is_world_pt_active(wx, wy) then
                    self:despawn(true)
                    return
                end
                for i = 0, 3 do
                    local pspr = (i == 0 or i == 3) and self.s2 or self.s3
                    self.vy[i] = self.vy[i] + 128 -- Q(0.5)
                    self.qx[i] = self.qx[i] + self.vx[i]
                    self.qy[i] = self.qy[i] + self.vy[i]

                    local dist = sa3.collision.terrain_scan_v(sa3.int.i(self.qy[i]), sa3.int.i(self.qx[i]), 1, 8)
                    if dist < 0 then
                        self.qy[i] = self.qy[i] + dist * 256
                        self.vx[i] = sa3.int.asr(self.vx[i] * 3, 2)
                        self.vy[i] = sa3.int.asr(-self.vy[i] * 3, 2)
                    end

                    pspr:update()
                    pspr:display(sa3.int.i(self.qx[i]), sa3.int.i(self.qy[i]))
                end
            end

            if self.shake_timer == 0 then
                self:despawn(true)
            end
            return
        end

        -- DecoRock_TaskIntact: DecoRock_CollidePlayers + DecoRock_DisplayShaking
        local spr = self.s
        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner
        local broke_now = false

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p and sa3.collision.is_player_active(p) then
                local hit_attack = false
                if spr:collide_player(p, 0, 1, wx, wy) and p.speed_y_q >= 0 and (p.move_state & 0x10) == 0 then
                    if self.shake_timer < 8 then
                        self.shake_timer = 16
                    end
                    hit_attack = true
                    if self.hp ~= 0 then
                        self.hp = self.hp - 1
                    end
                end

                local res = spr:collide_solid(p, 0, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + q8_low(res)
                elseif (res & 0x40000) ~= 0 then
                    p.x_q = p.x_q + q8_high(res)
                    p.ground_speed_q = 0
                    if (p.keys & 0x20) ~= 0 then
                        p.x_q = p.x_q - 256
                        p.move_state = p.move_state | 0x40
                    end
                elseif (res & 0x80000) ~= 0 then
                    p.x_q = p.x_q + q8_high(res)
                    p.ground_speed_q = 0
                    if (p.keys & 0x10) ~= 0 then
                        p.x_q = p.x_q + 256
                        p.move_state = p.move_state | 0x40
                    end
                end

                if self.hp ~= 0 then
                    if hit_attack then
                        p:set_state("shared.ground")
                        p.move_state = (p.move_state & ~0x12) | 0x40
                    end
                else
                    for j = 0, 3 do
                        local vx = ((j & 1) ~= 0) and -208 or 208 -- Q(0.8125)
                        vx = vx + (((j & 2) ~= 0) and 48 or -48)  -- Q(0.1875)
                        self.vx[j] = vx
                        self.vy[j] = ((j & 2) ~= 0) and (-5 * 256) or (-6 * 256)
                    end
                    self.shake_timer = 90
                    self.broken = true
                    broke_now = true

                    p.speed_x_q = sa3.int.asr(p.speed_x_q, 1)
                    p.speed_y_q = -3 * 256
                    p:set_state("airborne_spin_ball")
                    sa3.objects.play_se(cfg.sound or "se.smash_rock")
                end
            end
        end

        if broke_now then
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.visible then
                    spr:detach_player(p)
                end
            end
        end

        -- DecoRock_DisplayShaking
        local ox = ((self.shake_timer & 2) ~= 0) and -2 or 2
        local oy = ((self.shake_timer & 4) ~= 0) and -1 or 1
        if self.shake_timer > 0 then
            self.shake_timer = self.shake_timer - 1
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            if p0 then spr:detach_player(p0) end
            if p1 then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(wx + ox, wy + oy)
    end,
}
