-- Toggle Gravity (interactables 117..119, Cyber Track).
-- Ported from src/game/sa3/interactables/toggle_gravity.c:
--   117 -> "toggle" (flips gravity when exiting the region)
--   118 -> "invert" (sets gravity_flipped = true while inside)
--   119 -> "normal" (sets gravity_flipped = false while inside)
local helpers = require("lib/object_helpers")

return {
    persist = false,
    auto_cull = true,
    cull_margin = 128,

    on_spawn = function(self, props)
        -- mode: "toggle" (117), "invert" (118), "normal" (119)
        local mode = props and props.mode
        if mode == nil and props and props.from_map_entity then
            if props.index == 118 then
                mode = "invert"
            elseif props.index == 119 then
                mode = "normal"
            else
                mode = "toggle"
            end
        end
        self.mode = mode or "toggle"
        self.from_map_entity = (props and props.from_map_entity == true) or false
        if self.from_map_entity then
            local s0 = (props and props.s0) or 0
            local s1 = (props and props.s1) or 0
            local u2 = (props and props.u2) or 0
            local u3 = (props and props.u3) or 0
            self.left = self.x + s0 * 8
            self.right = self.left + u2 * 8
            self.top = self.y + s1 * 8
            self.bottom = self.top + u3 * 8
        else
            local ox = (props and props.s0 and props.s0 * 8) or (props and props.offset_x) or -16
            local oy = (props and props.s1 and props.s1 * 8) or (props and props.offset_y) or -16
            self.rect_x = self.x + ox
            self.rect_y = self.y + oy
            self.rect_w = (props and props.u2 and props.u2 * 8) or (props and props.width) or 32
            self.rect_h = (props and props.u3 and props.u3 * 8) or (props and props.height) or 32
        end
        self.inside = {}
    end,

    on_update = function(self)
        if self.from_map_entity then
            local p0 = sa3.player and sa3.player() or sa3.players.get(0)
            local targets = {}
            if p0 then
                targets[1] = p0
                if p0.partner then
                    targets[2] = p0.partner
                end
            end
            for i = 1, #targets do
                local p = targets[i]
                local role = p.role
                if (role == 1 or role == 2 or role == 4)
                    and (p.move_state & 0x11000100) == 0
                    and p.state ~= "stage_clear_pose_wait"
                    and p.state ~= "maze_travel" then
                    local px = math.floor(p.x)
                    local py = math.floor(p.y)
                    local outside = (self.left > px) or (self.right < px) or (self.top > py) or (self.bottom < py)
                    if outside then
                        if self.mode == "toggle" and self.inside[i] then
                            self.inside[i] = false
                            p.gravity_flipped = not (p.gravity_flipped and true or false)
                        end
                    else
                        if self.mode == "toggle" then
                            self.inside[i] = true
                        elseif self.mode == "invert" then
                            p.gravity_flipped = true
                        elseif self.mode == "normal" then
                            p.gravity_flipped = false
                        end
                    end
                end
            end
            return
        end

        helpers.for_each_player(function(p, idx)
            local hit = helpers.overlap_player(p, self.rect_x, self.rect_y, self.rect_w, self.rect_h)
            if hit and not self.inside[idx] then
                self.inside[idx] = true
                local prev = p.gravity_flipped and true or false
                local next_val = prev
                if self.mode == "invert" then
                    next_val = true
                elseif self.mode == "normal" then
                    next_val = false
                else
                    next_val = not prev
                end
                if next_val ~= prev then
                    p.gravity_flipped = next_val
                    sa3.audio.play("se.gravity_flip", { position = { p.x, p.y } })
                end
            elseif not hit then
                self.inside[idx] = false
            end
        end)
    end,
}
