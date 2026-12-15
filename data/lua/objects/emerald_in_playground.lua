-- Emerald in Playground (IA 144).
-- 1:1 GBA port of emerald_in_playground.c.
-- Displays the collected Chaos Emerald pedestal for the current zone.

return {
    anim = "chaomap_emerald",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)

        local zone = sa3.stage and sa3.stage.zone or 0
        local emerald_idx = props.emerald_index or (props.from_map_entity and zone) or props.index or 0
        self.emerald_index = emerald_idx
        self.namespace = props.namespace or "sa3.emeralds"

        local collected = false
        if props.from_map_entity and sa3.emeralds and sa3.emeralds.has then
            collected = sa3.emeralds.has(zone)
        elseif sa3.collectibles and sa3.collectibles.has then
            collected = sa3.collectibles.has(self.namespace, emerald_idx)
        end

        if not collected then
            -- GBA CreateEntity_EmeraldInPlayground leaves me->x uninitialized when not collected.
            self:despawn(true)
            return
        end

        self.spr = self:add_sprite({
            anim = props.anim or cfg.anim or "chaomap_emerald",
            variant = emerald_idx % 7,
            priority = 1,
            oam_order = 24,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end
        if self.spr then
            self.spr:update()
            self.spr:display(wx, wy)
        end
    end,
}
