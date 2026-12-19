-- Hub Portal Object: Warp (IA 004).
-- 1:1 GBA port of warp.c with sa3.hubs custom-portal support.

local I = sa3.int

local PLAY_MODE_SOLO       = 0
local MS_IGNORE_OR_TAG_SUMMONED = 0x09000000 -- MOVE_FLAG_IGNORE_INPUT | MOVE_FLAG_TAG_SUMMONED
local MS_PULL_FLAGS        = 0x10000002 -- MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_SPINNING

local SLOT_DEFAULTS = {
    [0] = "return_to_hub",
    [1] = "chao_playground",
    [2] = "character_select",
    [3] = "sonic_factory",
}

local function execute_warp(self)
    local id = self.warp_slot
    if (not self.from_map_entity) and self.hub_id and sa3.hubs and sa3.hubs.enter_portal then
        sa3.hubs.enter_portal(self.hub_id, self.portal_id, 0)
        return
    end

    if id ~= 2 then
        sa3.objects.teardown_stage_for_warp()
    end

    if id == 0 then
        local dest = sa3.stage.zone * 10 + 2
        if (sa3.stage.game_mode or 0) >= 5 then
            sa3.objects.mp_notify_stage_warp(dest, 0, 0)
        end
        sa3.stage.warp(dest, 0)
    elseif id == 1 then
        if sa3.stage.game_mode == PLAY_MODE_SOLO or sa3.stage.game_mode == 5 then
            sa3.stage.warp(11, 0)
        end
    elseif id == 2 then
        if sa3.stage.game_mode == 5 then
            sa3.objects.mp_coop_warp_player()
            self:despawn(false)
            return
        elseif sa3.hubs and sa3.hubs.open_character_select then
            sa3.hubs.open_character_select("sonic_factory")
        end
    elseif id == 3 then
        local cam = sa3.camera
        sa3.stage_fx.set_dispcnt_bits(0x4000, 0)
        sa3.stage_fx.set_win(1, 0, cam.view_width, 0, cam.view_height, 0x3F00, 0)
        sa3.stage_fx.set_blend(0x00BF, 0, 16)
        sa3.stage.warp(1, 2)
    end
end

return {
    auto_cull = false,
    priority = 0x2000,

    on_spawn = function(self, props)
        props = props or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)

        local slot
        if self.from_map_entity then
            slot = sa3.objects.first_set_bit(props.u4 or 0, 4)
            -- GBA Warp_Create: Chao Playground warp only spawns in Single Player (still marks initialized).
            if slot == 1 and sa3.stage.game_mode ~= PLAY_MODE_SOLO then
                self:despawn(false)
                return
            end
            self.box_w = (props.u2 or 0) * 8
            self.box_h = (props.u3 or 0) * 8
        else
            slot = props.slot or props.id or 0
            self.box_w = props.width or ((props.u2 or 4) * 8)
            self.box_h = props.height or ((props.u3 or 4) * 8)
        end

        self.warp_slot = slot
        self.hub_id = props.hub_id or (sa3.hubs and sa3.hubs.active and sa3.hubs.active()) or nil
        self.portal_id = (type(props.portal_id) == "string" and props.portal_id ~= "") and props.portal_id
            or SLOT_DEFAULTS[slot] or ("warp_" .. tostring(slot))
        self.phase = "idle"
        self.counter = 0
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y

        if self.phase == "exec" then
            execute_warp(self)
            return
        end

        if self.phase == "spin_wait" then
            local p = sa3.player()
            if p then
                p.hide_limbs_once = 1
            end
            self.counter = self.counter + 1
            if self.counter >= 120 then
                self.phase = "exec"
            end
            return
        end

        if self.phase == "pull" then
            local p = sa3.player()
            if not p then
                self.phase = "idle"
                return
            end
            local qwx = I.shl(wx, 8)
            local qwy = I.shl(wy, 8)
            local q_target_y = qwy + 0x500

            if qwx ~= p.x_q then
                if qwx < p.x_q then
                    p.x_q = p.x_q - 0x200
                    if p.x_q <= qwx then p.x_q = qwx end
                else
                    p.x_q = p.x_q + 0x200
                    if p.x_q >= qwx then p.x_q = qwx end
                end
            end

            if q_target_y ~= p.y_q then
                if q_target_y < p.y_q then
                    p.y_q = p.y_q - 0x200
                    if p.y_q <= q_target_y then p.y_q = q_target_y end
                else
                    p.y_q = p.y_q + 0x200
                    if p.y_q >= q_target_y then p.y_q = q_target_y end
                end
            end

            if p.x_q == qwx and p.y_q == q_target_y then
                self.phase = "spin_wait"
            end
            return
        end

        -- Idle (Warp_TaskDetectPlayer): only active for player_index == 0.
        if sa3.stage.player_index ~= 0 then
            return
        end

        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local p = sa3.player()
        if not p then
            return
        end

        if I.band(p.move_state, MS_IGNORE_OR_TAG_SUMMONED) == 0 then
            local px = I.asr(p.x_q, 8)
            local py = I.asr(p.y_q, 8)
            if wx <= px and (wx + self.box_w) >= px and wy <= py and (wy + self.box_h) >= py then
                if self.warp_slot == 2 and self.counter == 0 then
                    sa3.objects.player_reset_move_fx(p)
                    p.move_state = I.bor(p.move_state, MS_PULL_FLAGS)
                    p:set_anim("spin_neutral")
                    p.ground_speed_q = 0
                    p.speed_x_q = 0
                    p.speed_y_q = 0
                    sa3.objects.play_se("se.spin_attack")
                    self.phase = "pull"
                    return
                end
                self.phase = "exec"
            end
        end
    end,
}
