-- Hub Portal Object: Act Ring (IA 096).
-- 1:1 GBA port of act_ring.c with sa3.hubs custom-portal support.

local I = sa3.int

local MS_BLOCK_ENTER = 0x01000300 -- MOVE_FLAG_TAG_SUMMONED | MOVE_FLAG_EXITING_ACT | MOVE_FLAG_DEAD
local EXIT_SPEED_Q   = 0x400      -- Q(4.0)

return {
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)

        local zone = sa3.stage and sa3.stage.zone or 0
        local act
        if self.from_map_entity then
            local u4 = props.u4 or 0
            act = 3
            for bit = 0, 2 do
                if I.band(u4, I.shl(1, bit)) ~= 0 then
                    act = bit
                    break
                end
            end
            self.exit_left = (I.lsr(u4, 7) ~= 0)
            local stage_bits = (sa3.save and sa3.save.get_stage_bits) and sa3.save:get_stage_bits(zone) or 0
            self.was_completed = (I.band(stage_bits, I.shl(1, act)) ~= 0)
        else
            act = (props.act_index and (props.act_index - 1)) or props.slot or 0
            self.exit_left = (props.facing_left == true)
            self.was_completed = (props.completed == true)
        end

        self.act = act
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil
        self.portal_id = props.portal_id or ("act_" .. tostring(act + 1))
        self.custom_timer = 0
        self.custom_triggered = false

        local anim_id = props.icon or "act_ring"
        local ring_var = props.variant ~= nil and props.variant or (act % 3)
        self.sprite = self:add_sprite({
            anim = anim_id,
            variant = ring_var,
            priority = 1,
            oam_order = 24,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        if self.was_completed then
            self.crown_sprite = self:add_sprite({
                anim = anim_id,
                variant = 3,
                priority = 1,
                oam_order = 24,
                world_space = true,
                auto_update = false,
                update_on_spawn = true,
            })
        end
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
                            -- Exact GBA act_ring.c warp transition via PlayerGimmick_EnterWarpRing.
                            sa3.objects.player_reset_move_fx(p)
                            p:set_boost(false)
                            sa3.objects.player_play_song(p, "se.big_warp_ring")

                            local next_map = sa3.stage.level_id(sa3.stage.zone, self.act) + 3 -- + ACT_SLOT_STAGE_1
                            sa3.objects.set_stage_field("next_map_index", next_map)
                            sa3.objects.set_stage_field("next_warp_id", 0)

                            p:set_state("warp_ring_enter")
                            local partner = p.partner
                            if partner and partner.role == 2 then
                                partner:set_state("warp_ring_enter")
                            end

                            if (sa3.stage.game_mode or 0) >= 5 then
                                sa3.objects.mp_notify_stage_warp(I.band(next_map, 0xFF), 0, 0)
                            end

                            sa3.objects.set_stage_field("stage_state", 8)
                        elseif self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
                            if (not sa3.hubs.is_portal_unlocked) or sa3.hubs.is_portal_unlocked(self.hub_id, self.portal_id) then
                                self.custom_triggered = true
                                self.custom_timer = 0
                                sa3.objects.player_play_song(p, "se.big_warp_ring")
                                p:set_state("stage_flow.act_ring_warp")
                                local partner = p.partner
                                if partner and partner.role == 2 then
                                    partner:set_state("stage_flow.act_ring_warp")
                                end
                            end
                        end
                    end
                end
            else
                -- Launch players out of the ring when returning from this act.
                if sa3.stage.warp_id == (self.act + 1) then
                    for i = 0, 1 do
                        local pl = sa3.player(i)
                        if pl and sa3.collision.is_player_valid_role(pl) then
                            if self.exit_left then
                                pl.speed_x_q = -EXIT_SPEED_Q
                                pl.facing_left = true
                            else
                                pl.speed_x_q = EXIT_SPEED_Q
                                pl.facing_left = false
                            end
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
        if self.crown_sprite then
            self.crown_sprite:update()
            self.crown_sprite:display(wx, wy)
        end
    end,
}
