-- Hub Portal Object: Factory Ring (IA 098).
-- 1:1 GBA port of factory_ring.c with sa3.hubs custom-portal support.

local I = sa3.int

local MS_BLOCK_ENTER = 0x01000300 -- MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT | MOVE_FLAG_DEAD
local SPAWN_SPEED_Q  = 0x400      -- Q(4.0)

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil
        self.portal_id = props.portal_id or "factory_ring"
        self.custom_triggered = false
        self.custom_timer = 0

        self.sprite = self:add_sprite({
            anim = props.icon or "factory_ring",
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
        elseif p then
            local in_start_wait = sa3.objects.player_is_state(p, "stage_start_wait")
                or sa3.objects.player_is_state(p, "stage_start_wait_update")

            if not in_start_wait then
                if I.band(p.move_state, MS_BLOCK_ENTER) == 0 and sa3.stage.player_index == 0 then
                    if self.sprite and self.sprite:collide_player(p, 0, 0, wx, wy) then
                        if self.from_map_entity then
                            -- Exact GBA factory_ring.c warp transition via PlayerGimmick_EnterFactoryRingWarp.
                            sa3.objects.player_reset_move_fx(p)
                            p:set_boost(false)
                            sa3.objects.player_play_song(p, "se.big_warp_ring")
                            p:set_state("factory_ring_enter")

                            local partner = p.partner
                            if partner and partner.role == 2 then
                                partner:set_state("factory_ring_enter")
                            end

                            if (sa3.stage.game_mode or 0) >= 5 then
                                sa3.objects.mp_notify_stage_warp(1, sa3.stage.zone, 1)
                            end

                            sa3.objects.set_stage_field("stage_state", 8)
                        elseif self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                            self.custom_triggered = true
                            self.custom_timer = 0
                            sa3.objects.player_play_song(p, "se.big_warp_ring")
                            p:set_state("stage_flow.factory_ring_warp")
                            local partner = p.partner
                            if partner and partner.role == 2 then
                                partner:set_state("stage_flow.factory_ring_warp")
                            end
                        end
                    end
                end
            else
                -- Returning from Sonic Factory (warp_id == 0): launch players out to the right.
                if sa3.stage.warp_id == 0 then
                    local pl = p
                    for i = 0, 1 do
                        if i == 1 then
                            pl = p.partner
                        end
                        if pl and sa3.collision.is_player_valid_role(pl) then
                            pl.speed_x_q = SPAWN_SPEED_Q
                            pl.facing_left = false
                        end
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
