-- Bungee Cord (Interactable 092, Sunset Hill).
-- 1:1 port of src/game/sa3/interactables/bungee_cord.c.

local CORD_JOINT_COUNT = 8

local function sp_players()
    local p0 = sa3.player()
    if not p0 then
        return nil, nil
    end
    return p0, p0.partner
end

return {
    persist = false,
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local p = props or {}
        self.wx = math.floor(self.x)
        self.wy = math.floor(self.y)
        self.s0 = p.s0 or 0
        self.s1 = p.s1 or 0
        self.u2 = p.u2 or 0
        self.u3 = p.u3 or 0
        self.tethered = { nil, nil }

        self.spr = self:add_sprite({
            anim = "bungee_cord",
            variant = 0,
            priority = 1,
            oam_order = 12,
            auto_update = false,
            world_space = true,
        })
    end,

    on_update = function(self)
        local I = sa3.int
        local objs = sa3.objects
        local col = sa3.collision
        local spr = self.spr
        local wx = self.wx
        local wy = self.wy

        local q_top = (wy + self.s1 * 8) * 256
        local q_bottom = q_top + (self.u3 * 8) * 256
        local q_left = (wx + self.s0 * 8) * 256
        local q_right = q_left + (self.u2 * 8) * 256

        local p0, p1 = sp_players()
        local targets = { p0, p1 }
        for i = 1, 2 do
            local p = targets[i]
            if p and col.is_player_valid_role(p) and col.is_player_interactive(p)
                and (p.move_state & 0x4) == 0 then
                local px = p.x_q
                local py = p.y_q
                if px > q_left and px < q_right and py > q_top and py < q_bottom then
                    objs.player_reset_move_fx(p)
                    p:set_state("bungee_cord")
                    spr:attach_player(p)
                    p.move_state = p.move_state | 0x4 -- MOVE_FLAG_IN_AIR
                    self.tethered[i] = p
                end
            end
        end

        -- Build segment positions (BungeeCord_BuildSegmentPositions)
        local stage_state = objs.get_stage_field("stage_state")
        local is_coop = (sa3.mp and sa3.mp.mode() == "coop")
        local count = 0
        for i = 1, 2 do
            local p = self.tethered[i]
            if p then
                if spr:is_player_standing(p) then
                    count = count + 1
                else
                    self.tethered[i] = nil
                end
                if (stage_state == 5 or stage_state == 6) and is_coop then
                    self.tethered[i] = nil
                end
            end
        end

        local pos_x = {}
        local pos_y = {}
        if count == 0 then
            for idx = 1, CORD_JOINT_COUNT do
                pos_x[idx] = wx
                pos_y[idx] = wy
            end
        else
            local shift = 4 - count
            local segs = 1 << shift
            local out = 1
            for i = 1, 2 do
                local p = self.tethered[i]
                if p then
                    local px = I.i(p.x_q)
                    local py = I.i(p.y_q)
                    local r4 = I.asr((px - wx) * 16, shift)
                    local r3 = I.asr((py - wy) * 16, shift)
                    for j = 0, segs - 1 do
                        if out <= CORD_JOINT_COUNT then
                            pos_x[out] = wx + I.asr(r4 * j, 4)
                            pos_y[out] = wy + I.asr(r3 * j, 4)
                            out = out + 1
                        end
                    end
                end
            end
            while out <= CORD_JOINT_COUNT do
                pos_x[out] = wx
                pos_y[out] = wy
                out = out + 1
            end
        end

        local cam = sa3.camera
        local last_sx = pos_x[CORD_JOINT_COUNT] - cam.x
        local last_sy = pos_y[CORD_JOINT_COUNT] - cam.y
        if count == 0 and not col.is_screen_pt_active_128(last_sx, last_sy) then
            self:despawn(true)
            return
        end

        spr:update()
        spr:display(pos_x[CORD_JOINT_COUNT], pos_y[CORD_JOINT_COUNT])
        for idx = 1, CORD_JOINT_COUNT - 1 do
            spr:display(pos_x[idx], pos_y[idx])
        end
    end,
}
