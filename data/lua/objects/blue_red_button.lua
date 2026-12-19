-- Blue / Red timed button switch (id "blue_red_button", vanilla SP 028 blue & 071 red).
-- 1:1 GBA parity with blue_red_button.c while maintaining compatibility with boss_2.lua & platform_enabled_by_button.lua.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local MOVE_FLAG_PUSHING = 0x00000040
local MOVE_FLAG_ATTACK_ACTION = 0x00008000
local MOVE_FLAG_GRAVITY_FLIPPED = 0x00010000
local DPAD_RIGHT = 0x10
local DPAD_LEFT = 0x20
local GBA_FPS = 60

local function sync_lua_platforms(channel, enabled)
    if not (sa3.objects and sa3.objects.all) then
        return
    end
    local targets = sa3.objects.all("platform_enabled_by_button")
    for i = 1, #targets do
        local t = targets[i]
        if t.channel == channel then
            t.enabled = enabled
        end
    end
end

local function apply_button(self)
    local spr = self.spr
    local v = spr.variant
    if not self.is_red then
        if v == 3 or v == 7 then
            local bits = OBJ.get_stage_field("platform_timer_bits")
            OBJ.set_stage_field("platform_timer_bits", bits | (1 << self.channel))
            OBJ.set_stage_field("platform_timer", self.duration, self.channel)
            spr.variant = v + 1
            OBJ.play_se("se.button_hit")
            self.pressed = true
            self.timer = self.duration
            sync_lua_platforms(self.channel, true)
        end
    else
        if v == 15 or v == 19 then
            local bits = OBJ.get_stage_field("spring_timer_bits")
            OBJ.set_stage_field("spring_timer_bits", bits | (1 << self.channel))
            OBJ.set_stage_field("spring_timer", self.duration, self.channel)
            spr.variant = v + 1
            OBJ.play_se("se.button_hit")
            self.pressed = true
            self.timer = self.duration
        end
    end
end

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local ix = math.floor(self.x)
        local iy = math.floor(self.y)
        self.world_x = ix
        self.world_y = iy

        self.is_red = (props.color == "red") or (props.index == 71)

        local orient
        if props.from_map_entity then
            local u1 = I.u8(props.u1 or 0)
            self.orientation = (u1 == 0) and 1 or u1
            orient = self.orientation - 1
            local ch = OBJ.first_set_bit(I.u8(props.u4 or 0), 8)
            if ch > 7 then ch = 7 end
            self.channel = ch
            self.duration = math.max(0, I.s8(props.s0 or 0) * GBA_FPS)
        else
            orient = props.orient or 0
            if orient < 0 or orient > 3 then orient = 0 end
            self.orientation = orient + 1
            self.channel = props.channel or 0
            self.duration = props.duration or 240
        end

        local flip_v = (orient == 1)
        local flip_h = (orient == 3)
        local is_wall = (orient & 2) ~= 0

        local bits_field = self.is_red and "spring_timer_bits" or "platform_timer_bits"
        local timer_field = self.is_red and "spring_timer" or "platform_timer"
        local active = (OBJ.get_stage_field(bits_field) & (1 << self.channel)) ~= 0

        local anim, variant
        if not self.is_red then
            anim = props.anim or "button_blue"
            self.base_variant = is_wall and 7 or 3
            variant = active and (is_wall and 9 or 5) or self.base_variant
        else
            anim = props.anim or "button_spring_1"
            self.base_variant = is_wall and 19 or 15
            variant = active and (is_wall and 21 or 17) or self.base_variant
        end

        self.pressed = active
        self.timer = active and OBJ.get_stage_field(timer_field, self.channel) or 0
        self.destroy = function(btn)
            local p0 = sa3.players.get(sa3.stage.player_index)
            local p1 = p0 and p0.partner or nil
            if btn.spr then
                if p0 ~= nil then btn.spr:detach_player(p0) end
                if p1 ~= nil then btn.spr:detach_player(p1) end
            end
            btn:despawn(false)
        end

        self.spr = self:add_sprite({
            anim = anim,
            variant = variant,
            flip_h = flip_h,
            flip_v = flip_v,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local spr = self.spr
        local wx = self.world_x
        local wy = self.world_y
        local v = spr.variant
        if v == 3 or v == 7 or v == 15 or v == 19 then
            OBJ.cheese_register_target(wx, wy)
        end

        local p = sa3.players.get(sa3.stage.player_index)

        if p ~= nil and COL.is_player_interactive(p) then
            local r6 = 0x10000 << (self.orientation - 1)
            if (p.move_state & MOVE_FLAG_GRAVITY_FLIPPED) ~= 0 then
                if r6 == 0x10000 then
                    r6 = 0x20000
                elseif r6 == 0x20000 then
                    r6 = 0x10000
                end
            end

            local res = spr:collide_solid(p, 0, wx, wy)
            if res ~= 0 then
                if (res & r6) ~= 0 then
                    apply_button(self)
                    p.y_q = p.y_q + I.s16(res << 8)
                elseif (res & 0xC0000) ~= 0 and p.anim_state ~= 239 then
                    p.speed_x_q = 0
                    p.ground_speed_q = 0
                    p.x_q = p.x_q + I.s16(res & 0xFF00)

                    if (p.move_state & MOVE_FLAG_ATTACK_ACTION) == 0 then
                        if (res & 0x40000) ~= 0 and (p.keys & DPAD_LEFT) ~= 0 then
                            p.x_q = p.x_q - 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        elseif (res & 0x80000) ~= 0 and (p.keys & DPAD_RIGHT) ~= 0 then
                            p.x_q = p.x_q + 256
                            p.move_state = p.move_state | MOVE_FLAG_PUSHING
                        end
                    end
                else
                    p.y_q = p.y_q + I.s16(res << 8)
                end

                if (res & 0x20000) ~= 0 then
                    p.speed_y_q = 0
                end
            else
                if spr:collide_cheese(true, wx, wy) then
                    apply_button(self)
                end
                if spr:collide_player(p, 0, 1, wx, wy) then
                    apply_button(self)
                end
            end
        end

        if not COL.is_world_pt_active(wx, wy) then
            local p1 = p and p.partner or nil
            if p ~= nil then spr:detach_player(p) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        spr.x = wx
        spr.y = wy
        local ended = spr:update()
        local is_wall = ((self.orientation - 1) & 2) ~= 0
        local bits_field = self.is_red and "spring_timer_bits" or "platform_timer_bits"
        local timer_field = self.is_red and "spring_timer" or "platform_timer"
        local bit_on = (OBJ.get_stage_field(bits_field) & (1 << self.channel)) ~= 0

        if not self.is_red then
            if is_wall then
                if ended and spr.variant == 8 then
                    spr.variant = 9
                elseif (not bit_on) and spr.variant == 9 then
                    spr.variant = 10
                elseif ended and spr.variant == 10 then
                    spr.variant = 7
                end
            else
                if ended and spr.variant == 4 then
                    spr.variant = 5
                elseif (not bit_on) and spr.variant == 5 then
                    spr.variant = 6
                elseif ended and spr.variant == 6 then
                    spr.variant = 3
                end
            end
        else
            if is_wall then
                if ended and spr.variant == 20 then
                    spr.variant = 21
                elseif (not bit_on) and spr.variant == 21 then
                    spr.variant = 22
                elseif ended and spr.variant == 22 then
                    spr.variant = 19
                end
            else
                if ended and spr.variant == 16 then
                    spr.variant = 17
                elseif (not bit_on) and spr.variant == 17 then
                    spr.variant = 18
                elseif ended and spr.variant == 18 then
                    spr.variant = 15
                end
            end
        end

        -- Keep Lua-visible fields in sync for boss_2.lua and platform_enabled_by_button.lua.
        local was_pressed = self.pressed
        self.pressed = bit_on
        self.timer = bit_on and OBJ.get_stage_field(timer_field, self.channel) or 0
        if was_pressed and not bit_on and not self.is_red then
            sync_lua_platforms(self.channel, false)
        end

        spr:display(wx, wy)
    end,
}
