-- Special Key (IA 141).
-- 1:1 GBA port of special_key.c.
-- Spawns in Single Player once all 10 Chao in the current zone are rescued
-- and sets gStageData.flagSpKey = 1 upon collection.

local I = sa3.int

local GAME_MODE_SINGLE_PLAYER = 0
local CHAO_COLLECTED_ALL      = 0x3FF

return {
    anim = "special_key",
    auto_cull = false,
    priority = 0x2100,
    sound_collect = "se.special_key",

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.world_id = props.world_id or ""
        self.collecting = false

        local u4 = props.u4 or 0
        local bits = sa3.objects.first_set_bit(u4, 8)
        self.key_bit = bits

        if self.from_map_entity then
            local zone = sa3.stage.zone
            local chao_mask = (sa3.save and sa3.save.get_chao) and sa3.save:get_chao(zone) or 0
            local flag_sp_key = sa3.objects.get_stage_field("flag_sp_key")
            local ok_u86, unk86 = pcall(sa3.objects.get_stage_field, "unk86")
            local parity_ok = (not ok_u86) or (I.band(bits, 1) == I.band(unk86, 1))

            if sa3.stage.game_mode ~= GAME_MODE_SINGLE_PLAYER
                or flag_sp_key ~= 0
                or chao_mask ~= CHAO_COLLECTED_ALL
                or not parity_ok then
                -- GBA CreateEntity_SpecialKey always marks map entity initialized.
                self:despawn(false)
                return
            end
        end

        self.spr = self:add_sprite({
            anim = props.anim or cfg.anim or "special_key",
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
        local cue = cfg.sound_collect or "se.special_key"

        -- Task_804E934: play ring collect effect to completion, then destroy permanently.
        if self.collecting then
            if self.spr then
                if self.spr:update() then
                    self:despawn(false)
                    return
                end
                self.spr:display(wx, wy)
            else
                self:despawn(false)
            end
            return
        end

        local p = sa3.player()
        if p and self.spr and self.spr:collide_player(p, 0, 0, wx, wy) then
            self.spr.anim = "ring_collect_effect"
            self.spr.variant = 0
            self.collecting = true
            sa3.objects.set_stage_field("flag_sp_key", 1)
            sa3.objects.play_se(cue)
            if (not self.from_map_entity) and sa3.collectibles and sa3.collectibles.collect then
                sa3.collectibles.collect("special_key", self.world_id, 1)
            end
            return
        end

        -- Cheese companion collection check (matches special_key.c Cheese branch).
        local comp = sa3.stage and sa3.stage.companion
        if comp and comp.valid then
            local owner = comp.owner
            if owner and (owner.role == 1 or owner.role == 4) and I.band(comp.move_state, 0x6) == 0x6 then
                local cx = I.asr(comp.x_q, 8)
                local cy = I.asr(comp.y_q, 8)
                if math.abs(cx - wx) <= 16 and math.abs(cy - wy) <= 16 then
                    sa3.objects.set_stage_field("flag_sp_key", 1)
                    sa3.objects.play_se(cue)
                    self:despawn(false)
                    return
                end
            end
        end

        -- sub_804E8AC: cull & render.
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
