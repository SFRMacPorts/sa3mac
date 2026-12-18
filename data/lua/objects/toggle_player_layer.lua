-- Toggle Player Layer (ids: toggle_player_layer, toggle_player_layer_swap, toggle_player_layer_front, toggle_player_layer_back).
-- Ported from src/game/sa3/interactables/toggle_player_layer.c (Step 4B-1b).
-- Moves players between foreground front (layer 0) and back (layer 1) planes.

local function get_rect(self)
    local props = self.props or {}
    local udata = props.udata
    local sdata = props.sdata
    local w = props.width or ((udata and udata[3] and udata[3] > 0) and (udata[3] * 8) or 16)
    local h = props.height or ((udata and udata[4] and udata[4] > 0) and (udata[4] * 8) or 64)
    local ox = props.offset_x or ((sdata and sdata[1]) and (sdata[1] * 8) or 0)
    local oy = props.offset_y or ((sdata and sdata[2]) and (sdata[2] * 8) or 0)
    return self.x + ox, self.y + oy, w, h
end

local function apply_layer(p, mode)
    if mode == "front" then
        p.layer = 0
    elseif mode == "back" then
        p.layer = 1
    else
        p.layer = (p.layer == 0) and 1 or 0
    end
end

return {
    mode = "swap", -- "swap" | "front" | "back" (mods may overwrite)
    require_ground = false,
    auto_cull = true,
    cull_margin = 128,
    priority = 0x2000,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        self.mode = (props and props.mode) or cfg.mode or "swap"
        if self.id == "toggle_player_layer_front" then
            self.mode = "front"
        elseif self.id == "toggle_player_layer_back" then
            self.mode = "back"
        elseif props and props.from_map_entity and props.mode == nil then
            if props.index == 1 then
                self.mode = "front"
            elseif props.index == 2 then
                self.mode = "back"
            end
        end
        self.require_ground = (props and props.require_ground) or cfg.require_ground or false
        self.from_map_entity = (props and props.from_map_entity == true) or false
        if self.from_map_entity then
            local udata = props.udata
            self.map_w = (udata and udata[3] or 0) * 8
            self.map_h = (udata and udata[4] or 0) * 8
        end
        self.inside = {}
    end,

    on_update = function(self)
        if self.from_map_entity then
            local x0 = self.x
            local y0 = self.y
            local x1 = x0 + self.map_w
            local y1 = y0 + self.map_h
            local single_pak = (sa3.mp and sa3.mp.mode and sa3.mp.mode() == "single_pak")
            local p0 = sa3.player and sa3.player() or sa3.players.get(0)
            local targets = {}
            if p0 then
                targets[1] = p0
                if not single_pak and p0.partner then
                    targets[2] = p0.partner
                end
            end
            for i = 1, #targets do
                local p = targets[i]
                local role = p.role
                if (role == 1 or role == 2 or role == 4) and p.state ~= "maze_travel" then
                    local px = math.floor(p.x)
                    local py = math.floor(p.y)
                    if x0 <= px and px <= x1 and y0 <= py and py <= y1 then
                        if (not self.require_ground) or p.on_ground then
                            apply_layer(p, self.mode)
                        end
                    end
                end
            end
            return
        end

        local rx, ry, rw, rh = get_rect(self)
        local hits = sa3.collision.players_in_rect(rx, ry, rw, rh)
        local now_inside = {}

        for i = 1, #hits do
            local p = hits[i]
            local idx = p.index
            now_inside[idx] = true
            if not self.inside[idx] then
                if (not self.require_ground) or p.on_ground then
                    apply_layer(p, self.mode)
                end
            end
        end

        self.inside = now_inside
    end,
}
