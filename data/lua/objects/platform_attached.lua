-- Hook-attached orbiting platform with chain links (id "platform_attached", vanilla id 088).
-- 1:1 GBA parity with platform_attached.c using Q24.8 math and sa3.ObjectSprite.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local ZONE_INDEX_1 = 1
local ZONE_INDEX_5 = 5
local ACT_SLOT_BONUS_ENEMIES = 9

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local s0 = I.s8(props.s0 or 0)
        local u2 = I.u8(props.u2 or 0)
        local u3 = I.u8(props.u3 or 0)

        local diameter = (u3 * 8) * 2 + 128
        if s0 ~= 0 then
            diameter = -diameter
        end

        self.angular_speed = I.s16(diameter)
        self.q_arm_length = I.s16((u2 * 8) * 256 + 256)
        self.angle = 0

        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.q_pivot_x = ix * 256
        self.q_pivot_y = iy * 256

        local q_dir_x = OBJ.sin(self.angle)
        local q_dir_y = OBJ.cos(self.angle)
        self.q_x = I.i(self.q_pivot_x + I.qmul(q_dir_x, self.q_arm_length))
        self.q_y = I.i(self.q_pivot_y + I.qmul(q_dir_y, self.q_arm_length))

        local zone = sa3.stage.zone or 0
        local act = sa3.stage.act or 0
        local plat_anim, plat_var, link_anim, link_var
        if zone == ZONE_INDEX_1 or (zone ~= ZONE_INDEX_5 and act == ACT_SLOT_BONUS_ENEMIES) then
            plat_anim, plat_var = "platform_2_2", 0
            link_anim, link_var = "bungee_cord", 0
        else
            plat_anim, plat_var = "attached_platform", 0
            link_anim, link_var = "attached_platform", 2
        end

        self.spr = self:add_sprite({
            anim = props.anim or plat_anim,
            variant = props.variant or plat_var,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
        self.spr_link = self:add_sprite({
            anim = props.link_anim or link_anim,
            variant = props.link_variant or link_var,
            priority = 1,
            oam_order = 25,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local timer = OBJ.get_stage_field("timer")
        self.angle = I.lsr(I.shl(I.u32(timer * self.angular_speed), 14), 22)

        local spr = self.spr
        local dx = self.q_x
        local dy = self.q_y

        local q_dir_x = OBJ.sin(self.angle)
        local q_dir_y = OBJ.cos(self.angle)

        self.q_x = self.q_pivot_x + I.qmul(q_dir_x, self.q_arm_length)
        self.q_y = self.q_pivot_y + I.qmul(q_dir_y, self.q_arm_length)

        dx = dx - self.q_x
        dy = dy - self.q_y

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        local p0 = sa3.players.get(sa3.stage.player_index)
        local p1 = p0 and p0.partner or nil

        for i = 0, 1 do
            local p = (i == 0) and p0 or p1
            if p ~= nil and COL.is_player_valid_role(p) and COL.is_player_active(p) then
                if spr:is_player_standing(p) then
                    p.x_q = p.x_q - dx
                    p.y_q = p.y_q - dy
                    if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                        p.y_q = p.y_q - 256
                    else
                        p.y_q = p.y_q + 256
                    end
                end

                local res = spr:collide_solid(p, 0, wx, wy)
                if (res & 0x10000) ~= 0 then
                    p.y_q = p.y_q + I.s16(res << 8)
                end
            end
        end

        local hook_wx = I.i(self.q_pivot_x)
        local hook_wy = I.i(self.q_pivot_y)
        local hook_sx = hook_wx - sa3.camera.x
        local hook_sy = hook_wy - sa3.camera.y

        if not COL.is_pt_or_screen_active(hook_wx, hook_wy, hook_sx, hook_sy) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        local link = self.spr_link
        link:update()

        local q_rad_max = self.q_arm_length - 22 * 256
        local q_rad = 0
        while q_rad < q_rad_max do
            q_rad = q_rad + 22 * 256
            local lx = I.i(self.q_pivot_x + I.qmul(q_dir_x, q_rad))
            local ly = I.i(self.q_pivot_y + I.qmul(q_dir_y, q_rad))
            link:display(lx, ly)
        end

        spr.x = wx
        spr.y = wy
        spr:update()
        spr:display(wx, wy)
    end,
}
