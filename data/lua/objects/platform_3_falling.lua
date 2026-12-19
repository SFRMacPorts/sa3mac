-- 4-platform rotating conveyor loop (id "platform_3_falling", vanilla id 103).
-- 1:1 GBA parity with platform_3_falling.c (PlatformTreadEntity) using sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        self.spawn_ix = math.floor(self.x)
        self.spawn_iy = math.floor(self.y)
        local u4 = I.u8(props.u4 or 0)
        self.reserved_b0 = 2
        self.forward_direction = (u4 >> 7) & 1
        self.timer = 0
        self.off_x = {  40,  40, -40, -40 }
        self.off_y = {  18, -24,  18, -24 }

        local anim = props.anim or "platform_3_0"
        local variant = props.variant or 0
        self.sprs = {}
        for i = 1, 4 do
            self.sprs[i] = self:add_sprite({
                anim = anim,
                variant = variant,
                priority = 1,
                oam_order = 24,
                auto_update = false,
                update_on_spawn = true,
            })
        end
    end,

    on_update = function(self)
        local world_x = self.spawn_ix
        local world_y = self.spawn_iy
        self.timer = OBJ.get_stage_field("timer") & 0x1FF

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 3 do
            local idx = i + 1
            local r3 = (self.timer + (i << 7)) & 0x1FF
            local prev_x = self.off_x[idx]
            local prev_y = self.off_y[idx]
            local nx, ny

            if r3 < 0x40 then
                local ang = (r3 * 8) & 1023
                ny = -4 - I.asr(I.cos(ang) * 22, 14)
                nx = -0x60 - I.asr(I.sin(ang) * 22, 14)
            elseif r3 < 0x100 then
                nx = r3 - 0xA0
                ny = 18
            elseif r3 < 0x140 then
                local ang = ((r3 - 0xC0) * 8) & 1023
                ny = -4 - I.asr(I.cos(ang) * 22, 14)
                nx = 0x60 - I.asr(I.sin(ang) * 22, 14)
            else
                nx = 0x1A0 - r3
                ny = -26
            end

            if self.forward_direction == 0 then
                nx = -nx
            end

            self.off_x[idx] = nx
            self.off_y[idx] = ny

            local sb = prev_x - nx
            local r8 = prev_y - ny
            local spr = self.sprs[idx]

            for pid = 0, 1 do
                local p = (pid == 0) and p0 or p1
                if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
                    if spr:is_player_standing(p) then
                        p.x_q = p.x_q - sb * 256
                        p.y_q = p.y_q + 1024 - r8 * 256
                    end

                    local res = spr:collide_solid(p, 0, nx + world_x, ny + world_y)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(res << 8)
                    end
                end
            end
        end

        -- PlatformTread_DisplayOrDestroy: draw each active sprite (normal + X_FLIP) and cull if origin & all 4 sprites inactive
        local should_cull = not COL.is_world_pt_active(world_x, world_y)
        local cam_x = sa3.camera.x
        local cam_y = sa3.camera.y
        local base_sx = world_x - cam_x
        local base_sy = world_y - cam_y

        for i = 1, 4 do
            local spr = self.sprs[i]
            local wx = self.off_x[i] + world_x
            local wy = self.off_y[i] + world_y
            local sx = self.off_x[i] + base_sx
            local sy = self.off_y[i] + base_sy

            if COL.is_screen_pt_active_128(sx, sy) then
                spr.x = wx
                spr.y = wy
                spr:update()
                spr.flip_h = false
                spr:display(wx, wy)
                spr.flip_h = true
                spr:display(wx, wy)
                should_cull = false
            end
        end

        if should_cull then
            for i = 1, 4 do
                local spr = self.sprs[i]
                if p0 ~= nil then spr:detach_player(p0) end
                if p1 ~= nil then spr:detach_player(p1) end
            end
            self:despawn(true)
        end
    end,
}
