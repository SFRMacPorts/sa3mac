-- Button-activated solid platform (id "platform_enabled_by_button", vanilla SP 067..068).
-- 1:1 GBA parity port of src/game/sa3/interactables/platform_enabled_by_button.c,
-- preserving compatibility with blue_red_button.lua and boss_2.lua.

local I = sa3.int
local OBJ = sa3.objects
local COL = sa3.collision

local BTN_PLATFORM_ANIMS = {
    [0] = "button_blue",
    [1] = "platform_with_switch_w02",
    [2] = "platform_with_switch_w03",
    [3] = "platform_with_switch_w04",
    [4] = "platform_with_switch_w05",
    [5] = "platform_crumble_6",
    [6] = "platform_with_switch_w07",
}

-- Exact port of PlatformShared_ComputePhase (platform_shared.c) for sine-path initial phase offset phaseOffset.
local function compute_phase_offset(kind, world_x, world_y, s0, s1, u2, u3)
    if u2 == 0 and u3 == 0 then
        return 0
    end
    local r6 = (u3 >= u2)
    local half_px, r1, r0
    if not r6 then
        half_px = u2 * 4
        r1 = world_x
        r0 = world_x + s0 * 8
    else
        half_px = u3 * 4
        r1 = world_y
        r0 = world_y + s1 * 8
    end
    if half_px == 0 then
        return 0
    end
    local target = I.s16(I.div((r1 - (r0 + half_px)) * 16384, half_px))
    if target >= 0 then
        local i = 0
        while i < 256 and target > I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return 512 - i
        elseif kind == 1 then
            return r6 and i or (512 - i)
        elseif kind == 2 then
            return (not r6) and i or (512 - i)
        else
            return i
        end
    else
        local i = 512
        while i < 768 and target < I.sin(i) do
            i = i + 4
        end
        if kind == 0 then
            return i
        elseif kind == 1 then
            return (not r6) and i or (1536 - i)
        elseif kind == 2 then
            return r6 and i or (1536 - i)
        elseif kind == 3 then
            return 1536 - i
        end
    end
    return 0
end

local function update_path_pos(self)
    local timer = OBJ.get_stage_field("timer")
    self.theta = ((timer + (self.phase_offset >> 2)) & 0xFF) << 2
    local sv = I.sin(self.theta)
    self.q_x = self.q_mid_x + I.asr(sv * self.q_half_w, 14)
    self.q_y = self.q_mid_y + I.asr(sv * self.q_half_h, 14)
end

local function get_sp_players()
    local p0 = sa3.players.get(sa3.stage.player_index)
    local p1 = p0 and p0.partner or nil
    return p0, p1
end

return {
    auto_cull = false,
    priority = 0x2100,
    starts_enabled = false,
    anim = "platform_with_switch_w02",

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}

        self.from_map_entity = (props.from_map_entity == true)
        self.spawn_ix = math.floor(self.x + 0.5)
        self.spawn_iy = math.floor(self.y + 0.5)
        self.q_x = self.spawn_ix * 256
        self.q_y = self.spawn_iy * 256

        self.s0 = I.s8((props.sdata and props.sdata[1]) or props.s0 or props.data0 or 0)
        self.s1 = I.s8((props.sdata and props.sdata[2]) or props.s1 or props.data1 or 0)
        self.u2 = I.u8((props.udata and props.udata[3]) or props.u2 or props.data2 or 0)
        self.u3 = I.u8((props.udata and props.udata[4]) or props.u3 or props.data3 or 0)

        local q_half_w = (self.u2 * 4) * 256
        local q_half_h = (self.u3 * 4) * 256
        self.q_half_w = q_half_w
        self.q_half_h = q_half_h
        self.q_mid_x = self.q_x + (self.s0 * 8) * 256 + q_half_w
        self.q_mid_y = self.q_y + (self.s1 * 8) * 256 + q_half_h

        local sk = props.shared_kind
        if sk == nil then
            sk = (props.index == 68 or props.kind == "b" or self.id == "button_platform_b") and 3 or 0
        end
        self.shared_kind = sk
        self.phase_offset = compute_phase_offset(sk, self.spawn_ix, self.spawn_iy, self.s0, self.s1, self.u2, self.u3)
        self.theta = 0
        self.sink_step = 0

        if self.from_map_entity then
            self.enable_bit = OBJ.first_set_bit(I.u8((props.udata and props.udata[5]) or props.u4 or 0), 8)
            self.channel = self.enable_bit
        else
            self.channel = props.channel or 0
            self.enable_bit = self.channel
        end

        local bit_active = ((OBJ.get_stage_field("platform_timer_bits") & (1 << self.enable_bit)) ~= 0)
        self.is_active = bit_active or (props.starts_enabled == true) or (cfg.starts_enabled == true)
        self.enabled = self.is_active

        local zone = (sa3.stage and sa3.stage.zone) or 1
        local act = (sa3.stage and sa3.stage.act) or 0
        -- ACT_SLOT_BONUS_ENEMIES == 9 on GBA (boss acts are 7 and keep their zone's platform sprite).
        local idx = (act == 9) and 0 or zone
        local zone_anim = BTN_PLATFORM_ANIMS[idx] or "platform_with_switch_w02"
        local anim_name = props.anim or ((cfg.anim ~= "platform_with_switch_w02") and cfg.anim) or zone_anim

        self.spr = self:add_sprite({
            anim = anim_name,
            variant = props.variant or 0,
            priority = 1,
            oam_order = 24,
            auto_update = false,
            update_on_spawn = true,
        })
        if self.spr then
            self.spr.visible = self.is_active
        end
    end,

    on_update = function(self)
        local spr = self.spr
        if spr == nil then
            return
        end

        local p0, p1 = get_sp_players()
        local sl = 0

        if self.is_active then
            local prev_qx = self.q_x
            local prev_qy = self.q_y
            update_path_pos(self)
            local dx = prev_qx - self.q_x
            local dy = prev_qy - self.q_y

            local wx = I.i(self.q_x)
            local wy = I.i(self.q_y)

            local players = { p0, p1 }
            for i = 1, 2 do
                local p = players[i]
                if p ~= nil and COL.is_player_active(p) then
                    if spr:is_player_standing(p) then
                        p.x_q = p.x_q - dx
                        p.y_q = p.y_q - (dy - 1024)
                        sl = 1
                    elseif sl == 0 then
                        sl = -1
                    end

                    local res = spr:collide_solid(p, 0, wx, wy)
                    if (res & 0x10000) ~= 0 then
                        p.y_q = p.y_q + I.s16(res << 8)
                    end
                end
            end

            if sl == 1 and self.sink_step < 16 then
                self.sink_step = self.sink_step + 1
            elseif sl == -1 and self.sink_step > 0 then
                self.sink_step = self.sink_step - 1
            end

            self.q_y = self.q_y + I.asr(I.sin(self.sink_step * 16), 5)
        end

        local wx = I.i(self.q_x)
        local wy = I.i(self.q_y)
        self.x = wx
        self.y = wy

        local cam = sa3.camera
        local sx = wx - cam.x
        local sy = wy - cam.y

        if not COL.is_pt_or_screen_active(self.spawn_ix, self.spawn_iy, sx, sy) then
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
            self:despawn(true)
            return
        end

        local bit_active = ((OBJ.get_stage_field("platform_timer_bits") & (1 << self.enable_bit)) ~= 0)
        local should_be_active = bit_active or ((not self.from_map_entity) and (self.enabled == true))

        if should_be_active then
            if not self.is_active then
                spr.variant = 1
                self.is_active = true
                self.enabled = true
                update_path_pos(self)
                wx = I.i(self.q_x)
                wy = I.i(self.q_y)
                self.x = wx
                self.y = wy
            elseif bit_active and OBJ.get_stage_field("platform_timer", self.enable_bit) < 120 then
                if spr.variant ~= 2 then
                    spr.variant = 2
                end
            elseif spr.variant == 2 then
                spr.variant = 0
            end
        elseif self.is_active then
            self.is_active = false
            self.enabled = false
            if p0 ~= nil then spr:detach_player(p0) end
            if p1 ~= nil then spr:detach_player(p1) end
        end

        spr.visible = self.is_active
        if self.is_active then
            local ended = spr:update()
            if ended and spr.variant == 1 then
                spr.variant = 0
            end
            spr:display(wx, wy)
        end
    end,
}
