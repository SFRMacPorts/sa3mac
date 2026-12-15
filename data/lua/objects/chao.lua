-- Chao in Stage (IA 140) & Chao in Playground (IA 143).
-- 1:1 GBA port of chao.c.

local I = sa3.int

local GAME_MODE_SINGLE_PLAYER = 0
local GAME_MODE_MP_STORY_COOP = 5
local MOVESTATE_10000000      = 0x10000000
local DISMISS_KEYS            = 0x0001 -- A_BUTTON (matches stage_notifications.c)

local CHAO_ANIMS = {
    [0] = "chao_neutral",
    [1] = "chao_unsure",
    [2] = "chao_look_out",
    [3] = "chao_sitting",
    [4] = "chao_standing",
    [5] = "chao_walking",
}

-- gUnknown_080D0410[zone 0..6][chao_idx 0..9] = { pose_idx, y_offset }
local PLAYGROUND_CHAO_DATA = {
    [0] = {
        [0] = { 3, 0  }, [1] = { 4, 0  }, [2] = { 5, 0  }, [3] = { 0, 16 }, [4] = { 1, 24 },
        [5] = { 2, 16 }, [6] = { 0, 28 }, [7] = { 4, 0  }, [8] = { 3, 0  }, [9] = { 5, 0  },
    },
    [1] = {
        [0] = { 3, 0  }, [1] = { 4, 0  }, [2] = { 0, 16 }, [3] = { 1, 24 }, [4] = { 5, 0  },
        [5] = { 3, 0  }, [6] = { 4, 0  }, [7] = { 2, 24 }, [8] = { 3, 0  }, [9] = { 1, 16 },
    },
    [2] = {
        [0] = { 0, 16 }, [1] = { 0, 24 }, [2] = { 1, 20 }, [3] = { 4, 0  }, [4] = { 3, 0  },
        [5] = { 1, 16 }, [6] = { 2, 24 }, [7] = { 4, 0  }, [8] = { 1, 20 }, [9] = { 5, 0  },
    },
    [3] = {
        [0] = { 3, 0  }, [1] = { 4, 0  }, [2] = { 2, 16 }, [3] = { 0, 24 }, [4] = { 5, 0  },
        [5] = { 1, 16 }, [6] = { 4, 0  }, [7] = { 2, 16 }, [8] = { 0, 24 }, [9] = { 3, 0  },
    },
    [4] = {
        [0] = { 3, 0  }, [1] = { 4, 0  }, [2] = { 0, 16 }, [3] = { 1, 24 }, [4] = { 2, 28 },
        [5] = { 5, 0  }, [6] = { 2, 24 }, [7] = { 1, 16 }, [8] = { 5, 0  }, [9] = { 4, 0  },
    },
    [5] = {
        [0] = { 1, 16 }, [1] = { 3, 0  }, [2] = { 4, 0  }, [3] = { 0, 16 }, [4] = { 2, 24 },
        [5] = { 4, 0  }, [6] = { 0, 16 }, [7] = { 5, 0  }, [8] = { 3, 0  }, [9] = { 5, 0  },
    },
    [6] = {
        [0] = { 0, 16 }, [1] = { 3, 0  }, [2] = { 4, 0  }, [3] = { 3, 0  }, [4] = { 2, 16 },
        [5] = { 1, 24 }, [6] = { 5, 0  }, [7] = { 3, 0  }, [8] = { 4, 0  }, [9] = { 4, 0  },
    },
}

return {
    anim = "chao_sitting",
    auto_cull = false,
    priority = 0x2100,
    sound_happy = "se.chao_happy",

    on_spawn = function(self, props)
        props = props or {}
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.world_id = props.world_id or ""

        local u4 = props.u4 or 0
        local chao_kind = props.chao_index or I.band(u4, 0xF)
        local is_playground = (props.kind == "playground") or (props.entity_id == 143)
        self.is_playground = is_playground
        self.chao_kind = chao_kind

        local zone = sa3.stage and sa3.stage.zone or 0
        local mode = sa3.stage and sa3.stage.game_mode or GAME_MODE_SINGLE_PLAYER
        local chao_mask = (sa3.save and sa3.save.get_chao) and sa3.save:get_chao(zone) or 0
        local already_collected = (I.band(chao_mask, I.shl(1, chao_kind)) ~= 0)

        local pose
        if is_playground then
            if self.from_map_entity then
                if (mode ~= GAME_MODE_SINGLE_PLAYER and mode ~= GAME_MODE_MP_STORY_COOP) or (not already_collected) then
                    self:despawn(false)
                    return
                end
            end
            local zone_tbl = PLAYGROUND_CHAO_DATA[zone] or PLAYGROUND_CHAO_DATA[0]
            local entry = zone_tbl[chao_kind] or { 3, 0 }
            pose = props.pose or entry[1]
            self.world_y = self.world_y - entry[2]
        else
            if self.from_map_entity then
                if mode ~= GAME_MODE_SINGLE_PLAYER or already_collected then
                    self:despawn(false)
                    return
                end
            end
            pose = props.pose or I.lsr(u4, 4)
        end

        local pose_anim = CHAO_ANIMS[pose] or "chao_sitting"
        local anim_name = props.anim or ((cfg.anim and cfg.anim ~= "chao_sitting") and cfg.anim) or pose_anim

        self.spr = self:add_sprite({
            anim = anim_name,
            variant = 0,
            priority = 1,
            oam_order = 24,
            world_space = true,
            auto_update = false,
            update_on_spawn = true,
        })
        self.state = "idle"
        self.timer = 0
        self.blend = 16
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        local p = sa3.player()

        -- Collection freeze & notification sequence (matches chao.c Task_804E1AC..Task_804E41C).
        if self.state ~= "idle" then
            if self.state == "flash_in" then
                self.timer = self.timer - 1
                if self.timer <= 0 then
                    self.state = "flash_out"
                    self.timer = 16
                end
            elseif self.state == "flash_out" then
                self.timer = self.timer - 1
                if self.timer <= 0 then
                    local zone = sa3.stage.zone
                    if p then
                        sa3.objects.player_play_song(p, "se.pickup_omochao_2")
                        local count = (sa3.save and sa3.save.get_chao_count) and sa3.save:get_chao_count(zone) or 1
                        if count >= 10 then
                            sa3.objects.player_play_song(p, (self.config and self.config.sound_happy) or "se.chao_happy")
                        else
                            sa3.objects.player_play_song(p, "voice.chao.collected")
                        end
                    end
                    self.blend = 16
                    self.state = "box_open"
                end
            elseif self.state == "box_open" then
                self.blend = self.blend - 1
                if p then
                    p.cam_offset_y_q = (p.cam_offset_y_q or 0) - 64 -- -Q(0.25)
                end
                if self.blend <= 0 then
                    self.state = "box_wait"
                    self.timer = 0
                end
            elseif self.state == "box_wait" then
                self.timer = self.timer + 1
                if p then
                    p.cam_offset_y_q = -1024 -- -Q(4.0)
                end
                local dismissed = p and p.keys_pressed and (I.band(p.keys_pressed, DISMISS_KEYS) ~= 0)
                if dismissed and self.timer >= 90 then
                    self.blend = 16
                    self.state = "box_close"
                end
            elseif self.state == "box_close" then
                self.blend = self.blend - 1
                if p then
                    p.cam_offset_y_q = (p.cam_offset_y_q or 0) + 64 -- +Q(0.25)
                end
                if self.blend <= 0 then
                    if p then
                        p.move_state = I.band(p.move_state, I.bnot(MOVESTATE_10000000))
                        local partner = p.partner
                        if partner and partner.role == 2 then
                            partner.move_state = I.band(partner.move_state, I.bnot(MOVESTATE_10000000))
                        end
                    end
                    sa3.objects.set_stage_field("unk4", 3)
                    sa3.objects.set_stage_field("unkb9", 0)
                    sa3.objects.set_stage_field("unk85", 0)
                    self:despawn(false)
                    return
                end
            end
            return
        end

        if not self.is_playground then
            if p and sa3.collision.is_player_interactive(p) and self.spr and self.spr:collide_player(p, 0, 0, wx, wy) then
                local zone = sa3.stage.zone
                if sa3.save and sa3.save.set_chao then
                    local mask = sa3.save:get_chao(zone)
                    sa3.save:set_chao(zone, I.bor(mask, I.shl(1, self.chao_kind)))
                end
                if (not self.from_map_entity) and self.world_id ~= "" and sa3.collectibles and sa3.collectibles.collect then
                    sa3.collectibles.collect("chao", self.world_id, self.chao_kind)
                end

                p.cam_offset_y_q = 0
                sa3.objects.set_stage_field("unk4", 4)
                sa3.objects.set_stage_field("unkb9", I.shl(1, sa3.stage.player_index or 0))
                sa3.objects.set_stage_field("unk85", 1)
                p.move_state = I.bor(p.move_state, MOVESTATE_10000000)
                local partner = p.partner
                if partner and partner.role == 2 then
                    partner.move_state = I.bor(partner.move_state, MOVESTATE_10000000)
                end

                self.state = "flash_in"
                self.timer = 17
                return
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
}
