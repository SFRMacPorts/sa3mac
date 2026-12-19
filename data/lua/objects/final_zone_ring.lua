-- Hub Portal Object: Final Zone Ring (IA 142).
-- 1:1 GBA port of final_zone_ring.c with sa3.hubs custom-portal support.

local I = sa3.int

local ZONE_INDEX_FINALE      = 7
local LEVEL_ID_ALTAR_EMERALD = 71
local MS_BLOCK_ENTER         = 0x01000300 -- MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT | MOVE_FLAG_DEAD

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil
        self.portal_id = props.portal_id or "final_zone_ring"
        self.custom_triggered = false
        self.custom_timer = 0

        if self.from_map_entity then
            -- GBA FinalZoneRing_Create: marks map entity initialized even when locked.
            local unlocked_zones = (sa3.save and sa3.save.unlocked_zones) or 1
            if unlocked_zones <= ZONE_INDEX_FINALE then
                self:despawn(false)
                return
            end
        elseif self.hub_id and sa3.hubs and sa3.hubs.is_portal_unlocked then
            if not sa3.hubs.is_portal_unlocked(self.hub_id, self.portal_id) then
                self:despawn(false)
                return
            end
        end

        self.sprite = self:add_sprite({
            anim = props.icon or "finalzone_ring",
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
        local p = sa3.player()

        if self.custom_triggered then
            self.custom_timer = self.custom_timer + 1
            if self.custom_timer >= 40 then
                self.custom_triggered = false
                if sa3.hubs and sa3.hubs.enter_portal and self.hub_id then
                    sa3.hubs.enter_portal(self.hub_id, self.portal_id, 0)
                end
            end
        elseif p and I.band(p.move_state, MS_BLOCK_ENTER) == 0 and sa3.stage.player_index == 0 then
            if self.sprite and self.sprite:collide_player(p, 0, 0, wx, wy) then
                if self.from_map_entity then
                    sa3.objects.player_reset_move_fx(p)
                    sa3.objects.set_stage_field("next_map_index", LEVEL_ID_ALTAR_EMERALD)
                    sa3.objects.set_stage_field("next_warp_id", 0)
                    p:set_state("warp_ring_enter")

                    local partner = p.partner
                    if partner and partner.role == 2 then
                        partner:set_state("warp_ring_enter")
                    end

                    sa3.objects.player_play_song(p, "se.big_warp_ring")
                    if (sa3.stage.game_mode or 0) >= 5 and p.input_source == 1 then
                        sa3.objects.mp_notify_stage_warp(LEVEL_ID_ALTAR_EMERALD, 0, 0)
                    end
                elseif self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                    self.custom_triggered = true
                    self.custom_timer = 0
                    sa3.objects.player_play_song(p, "se.big_warp_ring")
                    p:set_state("stage_flow.final_ring_warp")
                    local partner = p.partner
                    if partner and partner.role == 2 then
                        partner:set_state("stage_flow.final_ring_warp")
                    end
                end
            end
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end
        if self.sprite then
            self.sprite:update()
            self.sprite:display(wx, wy)
        end
    end,
}
