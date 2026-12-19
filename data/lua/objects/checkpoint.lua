-- Checkpoint / Star Post (SP 054).
-- 1:1 GBA parity port of src/game/sa3/interactables/checkpoint.c.

local OBJ_MODE_SEMI_TRANS = 0x0080 -- FRAME_BIT_FIELD(OBJ_MODE, 1)

return {
    anim = "checkpoint",
    sound = "se.checkpoint",
    auto_cull = false,
    priority = 0x2100,

    on_spawn = function(self, props)
        local cfg = self.config or {}
        local u4 = (props and props.u4) or 0
        self.checkpoint_id = sa3.objects.first_set_bit(u4, 8) + 1

        local already_passed = (sa3.objects.get_stage_field("last_checkpoint_id") >= self.checkpoint_id)
        self.sprite = self:add_sprite({
            anim = cfg.anim or "checkpoint",
            variant = already_passed and 2 or 0,
            priority = 1,
            oam_order = 24,
            speed = 1.0,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_update = function(self)
        local cfg = self.config or {}
        local spr = self.sprite
        local wx = math.floor(self.x + 0.5)
        local wy = math.floor(self.y + 0.5)

        if spr.variant == 0 then
            local p0 = sa3.players.get(sa3.stage.player_index)
            local p1 = p0 and p0.partner
            for i = 0, 1 do
                local p = (i == 0) and p0 or p1
                if p and p.input_source ~= 2 and p.interactive and spr:collide_player(p, 0, 0, wx, wy) then
                    spr.variant = 1
                    sa3.objects.play_se(cfg.sound or "se.checkpoint")
                    sa3.objects.set_stage_field("last_checkpoint_id", self.checkpoint_id)
                    sa3.stage.checkpoint_time = sa3.stage.level_timer
                    sa3.stage.respawn_x = wx - 16
                    sa3.stage.respawn_y = wy - 12
                    sa3.objects.fire_checkpoint_event(p, wx, wy)
                    if (sa3.stage.game_mode or 0) >= 5 and p.input_source == 1 then
                        sa3.objects.mp_notify_checkpoint(self.checkpoint_id & 0x7, sa3.stage.respawn_x, sa3.stage.respawn_y)
                    end
                end
            end
        end

        -- Checkpoint_RenderOrDespawn
        if not sa3.collision.is_world_pt_active(wx, wy) then
            self:despawn(true)
            return
        end

        local invisible = false
        local stage_state = sa3.objects.get_stage_field("stage_state")
        if stage_state == 1 then
            local intro_obj_flags = sa3.objects.get_stage_field("intro_obj_flags")
            if (intro_obj_flags & 1) ~= 0 then
                spr.frame_flags = spr.frame_flags | OBJ_MODE_SEMI_TRANS
            else
                spr.frame_flags = spr.frame_flags & ~OBJ_MODE_SEMI_TRANS
            end
            if (intro_obj_flags & 2) ~= 0 then
                invisible = true
            end
        else
            spr.frame_flags = spr.frame_flags & ~OBJ_MODE_SEMI_TRANS
        end

        if spr:update() and spr.variant == 1 then
            spr.variant = 2
        end

        if not invisible then
            spr:display(wx, wy)
        end
    end,
}
