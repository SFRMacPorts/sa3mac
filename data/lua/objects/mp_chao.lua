-- Multiplayer Scramble-for-Chao Target (MP IA 024).
-- 1:1 GBA port of mp_chao.c.

return {
    anim = "chao_sitting",
    auto_cull = false,
    priority = 0x2100,
    follow_lerp = 0.18,
    sound_pickup = "voice.vs.chao_collected",

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.chao_slot = props.u4 or 0
        self.holder = nil
        self.pickup_cooldown = 0

        -- GBA MpChao_Create: only spawns when gStageData.cheeseTask == NULL and gMpLinkSyncSession.characterChoice == rawParams[4].
        local comp = sa3.stage and sa3.stage.companion
        if self.from_map_entity then
            local chao_group = sa3.objects.get_stage_field("mp_chao_group")
            if (comp and comp.valid) or (chao_group ~= self.chao_slot) then
                self:despawn(false)
                return
            end
        end

        self.spr = self:add_sprite({
            anim = props.anim or cfg.anim or "chao_sitting",
            variant = 0,
            priority = 1,
            oam_order = 24,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        local cfg = self.config or {}

        -- If the active MP Chao task already exists, remove this pickup spawn.
        local comp = sa3.stage and sa3.stage.companion
        if self.from_map_entity and comp and comp.valid then
            self:despawn(false)
            return
        end

        if self.holder then
            local p = self.holder
            if p.dead then
                self.holder = nil
                self.pickup_cooldown = 30
            else
                local tx = p.x + (p.facing_left and 18 or -18)
                local ty = p.y - 12
                local k = cfg.follow_lerp or 0.18
                self.x = self.x + (tx - self.x) * k
                self.y = self.y + (ty - self.y) * k
                if self.spr then
                    self.spr.flip_h = p.facing_left
                    self.spr:update()
                    self.spr:display(self.x, self.y)
                end
                return
            end
        end

        if self.pickup_cooldown > 0 then
            self.pickup_cooldown = self.pickup_cooldown - 1
        else
            local p = sa3.players.get(sa3.stage.player_index)
            if p and self.spr and self.spr:collide_player(p, 0, 0, wx, wy) then
                if self.from_map_entity then
                    sa3.objects.mp_notify_chao_collect(sa3.stage.player_index or 0)
                    sa3.objects.spawn_mp_chao(p, wx, wy)
                    self:despawn(false)
                    return
                else
                    sa3.objects.play_se(cfg.sound_pickup or "voice.vs.chao_collected")
                    self.holder = p
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end
        if self.spr then
            self.spr:update()
            self.spr:display(wx, wy)
        end
    end,

    on_despawn = function(self)
        self.holder = nil
    end,
}
