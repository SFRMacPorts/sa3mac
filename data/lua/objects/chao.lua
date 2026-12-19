-- Chao in Stage (IA 140) & Chao in Playground (IA 143).
-- 1:1 GBA port of chao.c.

local I = sa3.int

local PLAY_MODE_SOLO              = 0
local GAME_MODE_MP_STORY_COOP     = 5
local MOVE_FLAG_OBJECT_CONTROLLED = 0x10000000
local DISPCNT_WIN0_ON             = 0x2000
local DISPCNT_WIN1_ON             = 0x4000
local BLDCNT_WHITE_FADE           = 0x00BF -- BLDCNT_EFFECT_LIGHTEN | BLDCNT_TGT1_ALL
local BLDCNT_WIN1_LIGHTEN         = 0x3FAF -- BLDCNT_EFFECT_LIGHTEN | (BLDCNT_TGT1_ALL & ~BLDCNT_TGT1_OBJ) | BLDCNT_TGT2_ALL
local WININ_CHAO_BOX              = 0x3F1F -- WININ_WIN1_ALL | (WININ_WIN0_BG_ALL | WININ_WIN0_OBJ)
local WINOUT_CHAO_BOX             = 0x001F -- WINOUT_WIN01_BG_ALL | WINOUT_WIN01_OBJ

-- Text IDs for Chao count 1..10 (gStageData -> chao.c:325)
local CHAO_NOTIF_IDS = { 52, 53, 54, 55, 56, 57, 58, 59, 60, 51 }

local CHAO_ANIMS = {
    [0] = "chao_neutral",
    [1] = "chao_unsure",
    [2] = "chao_look_out",
    [3] = "chao_sitting",
    [4] = "chao_standing",
    [5] = "chao_walking",
}

-- kChaoPlaygroundPlacement[zone 0..6][chao_idx 0..9] = { pose_idx, y_offset }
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
        self.state = "idle"
        self.timer = 0
        self.phase_counter = 2
        self.fade_q = 0
        self.blend = 16
        self.notif = nil
        self.owns_win_blend = false
        local cfg = self.config or {}
        self.world_x = math.floor(self.x + 0.5)
        self.world_y = math.floor(self.y + 0.5)
        self.from_map_entity = (props.from_map_entity == true)
        self.world_id = props.world_id or ""

        local u4 = props.u4 or 0
        local chao_slot = props.chao_index or I.band(u4, 0xF)
        local is_playground = (props.kind == "playground") or (props.index == 143)
        self.is_playground = is_playground
        self.chao_slot = chao_slot

        local zone = sa3.stage and sa3.stage.zone or 0
        local mode = sa3.stage and sa3.stage.game_mode or PLAY_MODE_SOLO
        local chao_mask = (sa3.save and sa3.save.get_chao) and sa3.save:get_chao(zone) or 0
        local already_collected = (I.band(chao_mask, I.shl(1, chao_slot)) ~= 0)

        local pose
        if is_playground then
            if self.from_map_entity then
                if (mode ~= PLAY_MODE_SOLO and mode ~= GAME_MODE_MP_STORY_COOP) or (not already_collected) then
                    self:despawn(false)
                    return
                end
            end
            local zone_tbl = PLAYGROUND_CHAO_DATA[zone] or PLAYGROUND_CHAO_DATA[0]
            local entry = zone_tbl[chao_slot] or { 3, 0 }
            pose = props.pose or entry[1]
            self.world_y = self.world_y - entry[2]
        else
            if self.from_map_entity then
                if mode ~= PLAY_MODE_SOLO or already_collected then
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
        self.s2 = self:add_sprite({
            anim = "ui_prompt_button",
            variant = 0,
            priority = 0,
            oam_order = 0,
            world_space = false,
            auto_update = false,
            update_on_spawn = true,
        })
    end,

    on_despawn = function(self)
        if self.notif then
            self.notif:destroy()
            self.notif = nil
        end
        if self.owns_win_blend then
            self.owns_win_blend = false
            sa3.stage_fx.clear_win(DISPCNT_WIN1_ON)
            sa3.stage_fx.clear_blend()
        end
    end,

    on_update = function(self)
        local wx, wy = self.world_x, self.world_y
        local p = sa3.players.get(sa3.stage.player_index)
        local vw = sa3.camera.view_width or 240
        local vh = sa3.camera.view_height or 160
        local off_x = (vw - 240) // 2
        if vw < 240 and off_x < -36 then off_x = -36 end
        local off_y = (vh < 96) and math.max(-32, vh - 96) or 0
        local win_x0 = (vw == 240) and 32 or math.max(4, 32 + off_x)
        local win_x1 = (vw == 240) and 208 or math.min(vw - 4, math.max(win_x0 + 16, 208 + off_x))

        -- Collection freeze & notification sequence (matches chao.c Chao_TaskCollectFlash..Chao_TaskCloseMessageBox).
        if self.state ~= "idle" then
            if self.state == "flash_in" then
                if self.spr then
                    self.spr:update()
                    self.spr:display(wx, wy)
                end
                if self.fade_q < 4096 then
                    self.fade_q = math.min(4096, self.fade_q + 512)
                    sa3.stage_fx.set_blend(BLDCNT_WHITE_FADE, 0, I.asr(self.fade_q, 8))
                else
                    sa3.stage_fx.set_blend(BLDCNT_WHITE_FADE, 0, 16)
                    self.phase_counter = self.phase_counter - 1
                    if self.phase_counter <= 0 then
                        sa3.objects.save_if_dirty()
                        local zone = sa3.stage.zone
                        local count = (sa3.save and sa3.save.get_chao_count) and sa3.save:get_chao_count(zone) or 1
                        if count < 1 then count = 1 elseif count > 10 then count = 10 end
                        local text_id = CHAO_NOTIF_IDS[count] or 52
                        self.notif = sa3.objects.notif_new(self.s2, text_id)
                        if p then
                            if p.drown_timer < 6 then
                                sa3.objects.pause_drowning_bgm()
                            end
                            sa3.objects.player_play_song(p, "se.pickup_omochao_2")
                            if count >= 10 then
                                sa3.objects.player_play_song(p, (self.config and self.config.sound_happy) or "se.chao_happy")
                            else
                                sa3.objects.player_play_song(p, "voice.chao.collected")
                            end
                        end
                        self.fade_q = 0
                        self.state = "flash_out"
                    end
                end
            elseif self.state == "flash_out" then
                self.fade_q = math.min(4096, self.fade_q + 512)
                local fade_amount = math.max(0, 16 - I.asr(self.fade_q, 8))
                sa3.stage_fx.set_blend(BLDCNT_WHITE_FADE, 0, fade_amount)
                if self.fade_q >= 4096 then
                    sa3.stage_fx.clear_blend()
                    self.blend = 16
                    self.state = "box_open"
                end
            elseif self.state == "box_open" then
                self.blend = self.blend - 1
                sa3.stage_fx.set_dispcnt_bits(DISPCNT_WIN1_ON, DISPCNT_WIN0_ON)
                local y0 = math.max(0, self.blend * 2 + 24 + off_y)
                local y1 = math.min(vh, math.max(y0, 88 - self.blend * 2 + off_y))
                sa3.stage_fx.set_win(1, win_x0, win_x1, y0, y1, WININ_CHAO_BOX, WINOUT_CHAO_BOX)
                sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, 8 - (self.blend // 2))
                if p then
                    p.cam_offset_y_q = (p.cam_offset_y_q or 0) - 64 -- -Q(0.25)
                end
                if self.blend <= 0 then
                    self.state = "box_wait"
                end
            elseif self.state == "box_wait" then
                sa3.stage_fx.set_win(1, win_x0, win_x1, math.max(0, 24 + off_y), math.min(vh, 88 + off_y))
                sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, 8)
                if p then
                    p.cam_offset_y_q = -1024 -- -Q(4.0)
                end
                local done = self.notif and self.notif:step()
                if self.notif then
                    self.notif:draw()
                end
                if done then
                    self.blend = 16
                    self.state = "box_close"
                end
            elseif self.state == "box_close" then
                self.blend = self.blend - 1
                if p then
                    p.cam_offset_y_q = (p.cam_offset_y_q or 0) + 64 -- +Q(0.25)
                end
                if self.blend > 0 then
                    local bld = (16 - self.blend) * 2
                    local y0 = math.max(0, bld + 24 + off_y)
                    local y1 = math.min(vh, math.max(y0, 88 - bld + off_y))
                    sa3.stage_fx.set_win(1, win_x0, win_x1, y0, y1)
                    sa3.stage_fx.set_blend(BLDCNT_WIN1_LIGHTEN, 0, self.blend // 2)
                else
                    self.owns_win_blend = false
                    sa3.stage_fx.clear_win(DISPCNT_WIN1_ON)
                    sa3.stage_fx.clear_blend()
                    if self.notif then
                        self.notif:destroy()
                        self.notif = nil
                    end
                    if p then
                        p.move_state = I.band(p.move_state, I.bnot(MOVE_FLAG_OBJECT_CONTROLLED))
                        local partner = p.partner
                        if partner and partner.role == 2 then
                            partner.move_state = I.band(partner.move_state, I.bnot(MOVE_FLAG_OBJECT_CONTROLLED))
                        end
                    end
                    sa3.objects.set_stage_field("stage_state", 3)
                    sa3.objects.set_stage_field("pause_owner_mask", 0)
                    sa3.objects.set_stage_field("hud_hidden", 0)
                    if p and p.drown_timer < 6 then
                        sa3.objects.resume_drowning_bgm()
                    end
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
                    sa3.save:set_chao(zone, I.bor(mask, I.shl(1, self.chao_slot)))
                end
                if (not self.from_map_entity) and self.world_id ~= "" and sa3.collectibles and sa3.collectibles.collect then
                    sa3.collectibles.collect("chao", self.world_id, self.chao_slot)
                end

                p.cam_offset_y_q = 0
                self.owns_win_blend = true
                sa3.stage_fx.set_blend(BLDCNT_WHITE_FADE, 0, 0)
                sa3.objects.set_stage_field("stage_state", 4)
                sa3.objects.set_stage_field("pause_owner_mask", I.shl(1, sa3.stage.player_index or 0))
                sa3.objects.set_stage_field("hud_hidden", 1)
                p.move_state = I.bor(p.move_state, MOVE_FLAG_OBJECT_CONTROLLED)
                local partner = p.partner
                if partner and partner.role == 2 then
                    partner.move_state = I.bor(partner.move_state, MOVE_FLAG_OBJECT_CONTROLLED)
                end

                self.state = "flash_in"
                self.fade_q = 0
                self.phase_counter = 2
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
