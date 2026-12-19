---@meta
--- Sonic Advance 3 Lua Modding API — Moves, Partner AI, Companions & Player Proxy.
--- Covers `sa3.moves`, `Sa3MoveDef`, `sa3.partner_ai`, `Sa3PartnerAi`, `sa3.companions`, `Sa3Companion`, and `Sa3Player`.

-- ============================================================================
-- Moves (`sa3.moves` and `Sa3MoveDef`)
-- ============================================================================

--- Definition table for a player move/state (`moves/<id>.lua` or `sa3.moves.add`).
---@class Sa3MoveDef
---@field on_enter? fun(p: Sa3Player) Called once when the player enters this move.
---@field on_update fun(p: Sa3Player) Called every frame while the player is in this move (required).
---@field on_exit? fun(p: Sa3Player) Called once when the player exits this move.
---@field sounds? table<string, string|false> Sound overrides (`enter`, `exit`, `loop`, or custom event names).
---@field slots? string[] Animation slots that any character binding this move must provide.
---@field sound_events? string[] Custom sound event names declared by this move.
---@field effects? string[] Effect slots that any character binding this move must provide.
---@field shapes? string[] Collision shape names that any character binding this move must provide.
---@field tunables? table<string, number|boolean|table> Default named tunable parameters (overridable in `character.tuning`).
---@field no_itembox_bounce? boolean If `true`, breaking an item box in this move does not bounce the player.
---@field break_tier? integer Breakable-object tier (`1..3`, default `1`).

---@class Sa3Moves
---@overload fun(): string[]
local Sa3Moves = {}

--- Add a new player move/state (load-time verb).
---@param id string
---@param def Sa3MoveDef
function Sa3Moves.add(id, def) end

--- Partially overwrite fields of an existing move (load-time verb).
---@param id string
---@param patch table
function Sa3Moves.overwrite(id, patch) end

--- Replace an existing move definition (load-time verb).
---@param id string
---@param def Sa3MoveDef
function Sa3Moves.replace(id, def) end

--- Disable an existing move (load-time verb).
---@param id string
function Sa3Moves.disable(id) end

--- Return a deep copy of a move's definition, or `nil`.
---@param id string
---@return Sa3MoveDef?
function Sa3Moves.get(id) end

--- Return a list of all active move IDs.
---@return string[]
function Sa3Moves.list() end

--- Return metadata for a move ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Moves.info(id) end

--- Return a table of registered custom move entries.
---@return table
function Sa3Moves.moves() end

-- ============================================================================
-- Partner AI (`sa3.partner_ai` and `Sa3PartnerAi`)
-- ============================================================================

--- Definition table for a partner AI (`partner_ai/<id>.lua` or `sa3.partner_ai.add`).
---@class Sa3PartnerAiDef
---@field init? fun(ai: Sa3PartnerAi, partner: Sa3Player, leader: Sa3Player)
---@field update fun(ai: Sa3PartnerAi, partner: Sa3Player, leader: Sa3Player)
---@field teardown? fun(ai: Sa3PartnerAi, partner: Sa3Player, leader: Sa3Player)
---@field enemy_cue? fun(ai: Sa3PartnerAi, partner: Sa3Player, leader: Sa3Player, x_q: integer, y_q: integer): boolean?
---@field target_cue? fun(ai: Sa3PartnerAi, partner: Sa3Player, leader: Sa3Player, x_q: integer, y_q: integer): boolean?
---@field tunables? table<string, any>

---@class Sa3PartnerAiRegistry
local Sa3PartnerAiRegistry = {}

--- Add a new partner AI (load-time verb).
---@param id string
---@param def Sa3PartnerAiDef
function Sa3PartnerAiRegistry.add(id, def) end

--- Partially overwrite fields of an existing partner AI (load-time verb).
---@param id string
---@param patch table
function Sa3PartnerAiRegistry.overwrite(id, patch) end

--- Replace an existing partner AI (load-time verb).
---@param id string
---@param def Sa3PartnerAiDef
function Sa3PartnerAiRegistry.replace(id, def) end

--- Disable an existing partner AI (load-time verb).
---@param id string
function Sa3PartnerAiRegistry.disable(id) end

--- Return a deep copy of a partner AI definition, or `nil`.
---@param id string
---@return Sa3PartnerAiDef?
function Sa3PartnerAiRegistry.get(id) end

--- Return a list of all active partner AI IDs.
---@return string[]
function Sa3PartnerAiRegistry.list() end

--- Return metadata for a partner AI ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3PartnerAiRegistry.info(id) end

--- Live partner AI proxy passed to `Sa3PartnerAiDef` callbacks.
---@class Sa3PartnerAi
---@field state table Mutable Lua scratch table persisted for the current stage (read-only reference).
---@field tunables table Read-only reference to the active partner AI's `tunables` table.
---@field mode integer AI state/mode enum (`ai->actionId`).
---@field offset_x_q integer Follow X offset in Q24.8.
---@field offset_y_q integer Follow Y offset in Q24.8.
---@field frame_count integer AI frame counter.
---@field stuck_frames integer Consecutive stuck frame count.
---@field enemy_cue_flag integer Enemy cue state flag.
---@field activity_timer integer Activity countdown timer.
---@field hurt_cooldown integer Post-hurt cooldown frames.
---@field target_x_q integer Target world X in Q24.8.
---@field target_y_q integer Target world Y in Q24.8.
---@field target_dist_sq integer Squared distance to target.
---@field keys integer Current buffered key mask.
---@field keys_pressed integer Newly pressed key mask.
---@field input_index integer Current input ring-buffer index.
---@field history_index integer Current leader history ring-buffer index.
local Sa3PartnerAi = {}

--- Advance the input ring buffer and push `keys` as the new frame input.
---@param keys integer
function Sa3PartnerAi:push_input(keys) end

--- Overwrite the current input ring-buffer slot with `keys`.
---@param keys integer
function Sa3PartnerAi:set_input(keys) end

--- Reset the underlying C partner AI struct to initial defaults.
function Sa3PartnerAi:reset_struct() end

--- Clear the 32-entry leader position history ring buffer.
function Sa3PartnerAi:history_clear() end

--- Record `leader`'s current position, velocity, angle, and layer into the history buffer.
---@param leader Sa3Player
function Sa3PartnerAi:history_push(leader) end

--- Read history entry `index` (`1..32`).
---@param index integer
---@return integer x_q
---@return integer y_q
---@return integer speed_x_q
---@return integer speed_y_q
---@return integer ground_speed_q
---@return integer angle
---@return integer layer
function Sa3PartnerAi:history_get(index) end

-- ============================================================================
-- Companions (`sa3.companions` and `Sa3Companion`)
-- ============================================================================

--- Definition table for a companion entity (`companions/<id>.lua` or `sa3.companions.add`).
---@class Sa3CompanionDef
---@field init? fun(c: Sa3Companion, owner: Sa3Player)
---@field update fun(c: Sa3Companion, owner: Sa3Player)
---@field command? fun(c: Sa3Companion, owner: Sa3Player, cmd: integer, arg?: any)
---@field tunables? table<string, any>

---@class Sa3CompanionsRegistry
local Sa3CompanionsRegistry = {}

--- Add a new companion definition (load-time verb).
---@param id string
---@param def Sa3CompanionDef
function Sa3CompanionsRegistry.add(id, def) end

--- Partially overwrite fields of an existing companion (load-time verb).
---@param id string
---@param patch table
function Sa3CompanionsRegistry.overwrite(id, patch) end

--- Replace an existing companion definition (load-time verb).
---@param id string
---@param def Sa3CompanionDef
function Sa3CompanionsRegistry.replace(id, def) end

--- Disable an existing companion (load-time verb).
---@param id string
function Sa3CompanionsRegistry.disable(id) end

--- Return a deep copy of a companion definition, or `nil`.
---@param id string
---@return Sa3CompanionDef?
function Sa3CompanionsRegistry.get(id) end

--- Return a list of all active companion IDs.
---@return string[]
function Sa3CompanionsRegistry.list() end

--- Return metadata for a companion ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3CompanionsRegistry.info(id) end

--- Live companion proxy passed to `Sa3CompanionDef` callbacks.
---@class Sa3Companion
---@field valid boolean Whether the companion task is still alive (read-only).
---@field state table Mutable Lua scratch table for this companion (read-only reference).
---@field tunables table Read-only reference to the companion's `tunables` table.
---@field x_q integer World X in Q24.8.
---@field y_q integer World Y in Q24.8.
---@field target_x_q integer Target X in Q24.8.
---@field target_y_q integer Target Y in Q24.8.
---@field offset_x integer Local X offset in pixels.
---@field offset_y integer Local Y offset in pixels.
---@field speed_q integer Movement speed in Q24.8.
---@field move_state integer Companion movement state enum.
---@field facing_left boolean Horizontal facing flag.
---@field attacking boolean Whether the companion is currently attacking.
---@field invisible boolean Whether the companion is hidden.
---@field cmd integer Pending command code.
---@field anim_idx integer Current animation index.
---@field timer integer General-purpose frame timer.
---@field phase integer Behaviour phase counter.
---@field owner_facing integer Cached owner facing direction.
---@field owner_angle integer Cached owner ground angle.
---@field owner? Sa3Player Current owner player (or `nil`).
---@field lent_from? Sa3Player Original owner when lent to partner (or `nil`).
---@field anim_done boolean Whether the current animation finished playing.
---@field frame_flags integer Raw sprite `frameFlags`.
---@field oam_flags integer Raw sprite `oamFlags`.
---@field anim_speed integer Raw sprite `animSpeed`.
---@field sprite_anim integer Current sprite numeric animation ID (read-only).
---@field sprite_variant integer Current sprite variant index (read-only).
local Sa3Companion = {}

--- Set the companion's sprite animation by numeric ID or string name and variant.
---@param anim string|integer
---@param variant? integer
function Sa3Companion:set_anim(anim, variant) end

--- Advance sprite animation and draw the companion sprite.
function Sa3Companion:update_and_draw() end

--- Advance the companion's sprite animation without drawing.
function Sa3Companion:update_sprite() end

--- Draw the companion's sprite without advancing its animation.
function Sa3Companion:draw_sprite() end

--- Clear the companion's active hitboxes.
function Sa3Companion:hitboxes_clear() end

--- Broadcast MP Cheese ownership transfer to `player` (`MpSync_QueueOpponentChoiceEvent`).
---@param player Sa3Player
function Sa3Companion:send_mp_owner(player) end

--- Destroy the companion task.
function Sa3Companion:destroy() end

-- ============================================================================
-- Player Proxy (`Sa3Player`)
-- ============================================================================

--- 8-byte per-player scratchpad userdata (`p.scratch8[1..8]`).
---@class Sa3Scratch8
---@field [integer] integer

--- Table returned by `p:capabilities()`.
---@class Sa3PlayerCapabilities
---@field can_fly boolean
---@field can_glide boolean
---@field can_climb boolean
---@field can_air_dash boolean
---@field can_hammer_bounce boolean
---@field has_attack_companion boolean
---@field is_super_capable boolean
---@field can_homing_scan boolean
---@field can_glide_target_scan boolean
---@field can_air_trick boolean
---@field jump_air_allow_underwater boolean
---@field jump_air_cancels_tag_charge boolean

--- Live player proxy returned by `sa3.player(index)` and passed to move/character/event hooks.
---@class Sa3Player
-- Core high-level fields (`mod_lua_api.c`)
---@field x number World X position in pixels.
---@field y number World Y position in pixels.
---@field speed_x number Horizontal air/world speed in px/frame.
---@field speed_y number Vertical air/world speed in px/frame.
---@field ground_speed number Ground speed along slope in px/frame.
---@field max_speed number Current top running speed in px/frame.
---@field accel number Current ground acceleration in px/frame^2.
---@field move_state integer Bitmask of `MOVESTATE_*` flags.
---@field move_state2 integer Secondary move-state flags bitmask.
---@field facing_left boolean `true` when facing left.
---@field in_air boolean `true` when airborne.
---@field dead boolean `true` when dead (read-only).
---@field character integer Vanilla character index (`0..4`, read-only).
---@field index integer Player slot index (`0` = leader, `1` = partner, read-only).
---@field char_id string Character string ID (e.g. `"sonic"`, `"author.char"`, read-only).
---@field roster_id integer 16-bit roster index (read-only).
---@field partner_index integer Partner player slot index (read-only).
---@field is_controlled boolean Whether this player is user-controlled (read-only).
---@field layer integer Collision layer (`0` or `1`).
---@field keys integer Currently held GBA key bitmask.
---@field anim integer Current character animation state ID (read-only).
---@field anim_id string Current sprite animation string ID (read-only).
---@field invulnerable_frames integer Remaining post-hit invulnerability frames.
---@field invincible_frames integer Remaining invincibility monitor frames.
---@field speed_up_frames integer Remaining speed-shoes frames.
---@field boosting boolean Whether boost mode is active (read-only).
-- Extended high-level fields (`mod_lua_api_ext.c`)
---@field state string Current player state/move name (read-only).
---@field rotation number Ground/surface angle in degrees.
---@field ground_angle number Alias for `rotation`.
---@field on_ground boolean Inverse of `in_air`.
---@field jumping boolean Whether `MOVE_FLAGS_JUMPING` is set (read-only).
---@field grinding boolean Whether `MOVE_FLAG_GRINDING` is set (read-only).
---@field gravity_flipped boolean Whether gravity is inverted.
---@field input_locked boolean Whether player input is ignored.
---@field tag_charging boolean Whether tag action is charging (read-only).
---@field tag_charged boolean Whether tag action is fully charged (read-only).
---@field underwater boolean Whether the player is underwater (read-only).
---@field keys_pressed integer Newly pressed GBA key bitmask this frame.
---@field partner? Sa3Player Partner player proxy, or `nil` (read-only).
---@field is_partner boolean `true` if this player is the partner (read-only).
---@field role "leader"|"partner" Role string (read-only).
---@field shield "none"|"normal"|"magnet" Active shield type.
---@field invincible boolean Whether invincibility is active (read-only).
---@field slow_frames integer Remaining slow-down effect frames.
---@field spindash_charge number Spin dash charge in px/frame (read-only).
---@field idle_frames integer Consecutive idle frame counter.
---@field ring_speed_factor integer Current ring-speed tier (`0..4`, read-only).
---@field collision string|Sa3CollisionShape Current collision shape name or `{ width, height }`.
---@field sprite_offset_x number Sprite draw X offset in pixels.
---@field sprite_offset_y number Sprite draw Y offset in pixels.
---@field cam_offset_x number Camera lead X offset in pixels.
---@field cam_offset_y number Camera lead Y offset in pixels.
---@field anim_variant integer Current body sprite variant index (read-only).
---@field sprite_anim string Current body sprite animation string ID (read-only).
---@field sprite_variant integer Alias for `anim_variant` (read-only).
---@field animation string|nil Active animation override or current animation name.
---@field animation_override string|nil Active mod animation override ID, or `nil` (read-only).
---@field screen_x number Player screen-space X in pixels (read-only).
---@field screen_y number Player screen-space Y in pixels (read-only).
-- Low-level Q24.8 & move engine fields (`mod_lua_moves_api.c`)
---@field x_q integer World X in Q24.8 fixed-point.
---@field y_q integer World Y in Q24.8 fixed-point.
---@field speed_x_q integer Horizontal speed in Q24.8.
---@field speed_y_q integer Vertical speed in Q24.8.
---@field ground_speed_q integer Ground speed in Q24.8.
---@field ability_bits integer Active team ability bitmask (read-only).
---@field angle integer Raw 8-bit ground angle (`0..255`).
---@field half_width integer Collision half-width in pixels (read-only).
---@field half_height integer Collision half-height in pixels (read-only).
---@field anim_state integer Raw `charFlags.anim0` (read-only).
---@field anim_prev integer Raw `charFlags.anim1`.
---@field anim_step integer Raw `charFlags.state1`.
---@field anim_done boolean Whether the body sprite's current animation has completed.
---@field max_speed_q integer Max speed in Q24.8.
---@field accel_q integer Ground acceleration in Q24.8.
---@field decel_q integer Braking deceleration in Q24.8.
---@field speed_cap_q integer Top speed cap in Q24.8.
---@field air_accel_q integer Air acceleration in Q24.8 (read-only).
---@field friction_q integer Ground friction in Q24.8 (read-only).
---@field roll_friction_q integer Rolling friction in Q24.8 (read-only).
---@field spindash_initial_q integer Spindash initial charge in Q24.8 (read-only).
---@field spindash_tap_boost_q integer Spindash tap boost in Q24.8 (read-only).
---@field spindash_max_q integer Spindash max charge in Q24.8 (read-only).
---@field knockback_x_q integer Knockback X in Q24.8 (read-only).
---@field knockback_y_q integer Knockback Y in Q24.8 (read-only).
---@field wall_lock_frames integer Control-lock frames after wall/slope.
---@field boost_counter integer Boost effect frame counter.
---@field cam_offset_x_q integer Camera X offset in Q24.8.
---@field cam_offset_y_q integer Camera Y offset in Q24.8.
---@field spindash_q integer Spindash charge velocity in Q24.8.
---@field items integer Active shield/item flags (`p->shieldFlags`).
---@field items2 integer Shield currently drawn (`p->displayedShield`).
---@field tag_delay integer Tag action delay timer.
---@field tag_charge integer Tag action charge timer.
---@field reserved_2b_bit5 boolean `identityBits.reserved2BBit5`.
---@field force_anim_restart boolean `identityBits.forceAnimRestart`.
---@field launched_into_air boolean `identityBits.launchedIntoAir`.
---@field state_step integer `identityBits.stateStep` (`0..15`).
---@field grind_rail_id integer `identityBits.grindRailId` (`0..15`).
---@field air_action_phase integer `identityBits.airActionPhase`.
---@field reserved_99 integer `p->reserved99`.
---@field reserved_9a integer `p->reserved9A`.
---@field dust_spawn_counter integer `p->dustSpawnCounter`.
---@field sfx_timer integer `p->sfxTimer`.
---@field cheese_lent boolean Whether companion (Cheese) is currently lent.
---@field air_timer_a integer Air move timer A.
---@field air_timer_b integer Air move timer B.
---@field homing_target boolean Whether a homing target is locked.
---@field homing_angle integer Angle to homing target.
---@field homing_x_q integer Homing target X in Q24.8.
---@field homing_y_q integer Homing target Y in Q24.8.
---@field homing_dist integer Distance to homing target.
---@field has_attack_companion boolean Whether character has an attack companion (read-only).
---@field input_source integer `identityBits.inputSource`.
---@field tag_join_x_q integer `p->qTagJoinX` (Q24.8).
---@field tag_join_y_q integer `p->qTagJoinY` (Q24.8).
---@field anchor_x_q integer `p->qAnchorX` (Q24.8).
---@field anchor_y_q integer `p->qAnchorY` (Q24.8).
---@field tag_join_timer integer `p->tagJoinTimer`.
---@field ring_collect_blocked integer `p->ringCollectBlocked`.
---@field reserved_58 integer `p->reserved58`.
---@field reserved_59 integer `p->reserved59`.
---@field goal_pose_delay integer `p->goalPoseDelay`.
---@field pad_5d integer `p->pad5D`.
---@field timer_confusion integer `p->timerConfusion`.
---@field reserved_64 integer `p->reserved64`.
---@field timer_invisibility integer `p->timerInvisibility`.
---@field reserved_68 integer `p->reserved68`.
---@field reserved_69 integer `p->reserved69`.
---@field pad_98 integer `p->pad98`.
---@field pad_9b integer `p->pad9B`.
---@field sprite_scale_x_q integer `p->qSpriteScaleX`.
---@field sprite_scale_y_q integer `p->qSpriteScaleY`.
---@field gimmick_arg integer `p->gimmickArg`.
---@field homing_target_x_q integer `p->qHomingTargetX` (partner-assist / homing target X in Q24.8, or `-1`).
---@field homing_target_y_q integer `p->qHomingTargetY` (partner-assist / homing target Y in Q24.8, or `-1`).
---@field super_sonic_charge_frames integer Safe `p->moveScratch.bossData->superSonic.chargeFrames` (Nonaggression boss state; `0` otherwise).
---@field super_sonic_tag_power_frames integer Safe `p->moveScratch.bossData->superSonic.tagPowerFrames` (Nonaggression Sonic tag charge timer; `0` otherwise).
---@field super_sonic_out_of_lives integer Safe `p->moveScratch.bossData->superSonic.outOfLives` (Nonaggression 0-lives death flag; `0` otherwise).
---@field super_sonic_paralysis_timer integer Safe `p->moveScratch.bossData->superSonic.paralysisTimer` (Nonaggression Sonic paralysis/action state; `0` otherwise).
---@field super_sonic_boost_engage_delay integer Safe `p->moveScratch.bossData->superSonic.boostEngageDelay` (Nonaggression cooldown; `0` otherwise).
---@field eggmobile_is_attacking integer Safe `p->moveScratch.bossData->eggmobile.isAttacking` (Nonaggression Eggman launched-shell flag; `0` otherwise).
---@field scratch8 Sa3Scratch8 8-byte move scratch buffer.
---@field move_u8_1 integer Move state scratch byte 1 (`moveScratch.scratchBytes[0]`).
---@field move_u8_2 integer Move state scratch byte 2 (`moveScratch.scratchBytes[1]`).
---@field move_u8_3 integer Move state scratch byte 3 (`moveScratch.scratchBytes[2]`).
---@field move_u8_4 integer Move state scratch byte 4 (`moveScratch.scratchBytes[3]`).
---@field move_s16_1 integer Move state scratch s16 1 (`moveScratch.scratchHalves[0]`).
---@field move_s16_2 integer Move state scratch s16 2 (`moveScratch.scratchHalves[1]`).
---@field move2_u8_1 integer Secondary move scratch byte 1 (`moveScratch2.scratchBytes[0]`).
---@field move2_u8_2 integer Secondary move scratch byte 2 (`moveScratch2.scratchBytes[1]`).
---@field move2_u8_3 integer Secondary move scratch byte 3 (`moveScratch2.scratchBytes[2]`).
---@field move2_u8_4 integer Secondary move scratch byte 4 (`moveScratch2.scratchBytes[3]`).
---@field move2_s16_1 integer Secondary move scratch s16 1 (`moveScratch2.scratchHalves[0]`).
---@field move2_s16_2 integer Secondary move scratch s16 2 (`moveScratch2.scratchHalves[1]`).
-- Stage object & interactable parity fields (`mod_objects.c`)
---@field visible boolean Player visibility (inverse of `MOVE_FLAG_OBJECT_CONTROLLED`).
---@field frame integer Current body sprite frame number (`spriteInfoBody->s.frameNum`).
---@field sprite_rotation integer Raw 10-bit body sprite transform rotation (`0..1023`).
---@field sprite_scale_x number Body sprite horizontal transform scale (`1.0` = normal).
---@field sprite_scale_y number Body sprite vertical transform scale (`1.0` = normal).
---@field standing_on_object boolean Whether `MOVE_FLAG_ON_ENTITY` is set (writing `false` also clears `sprColliding`).
---@field has_colliding_ent boolean `true` when `MOVE_FLAG_ON_ENTITY` is set and `touchedSprite ~= NULL` (read-only).
---@field rolling boolean `true` when `MOVE_FLAG_SPINNING` (curled/rolling) is set (read-only).
---@field attacking boolean `true` when curled, boosting, invincible, or attack hitbox is active (read-only).
---@field interactable_immune boolean `true` when interactables should ignore this player (`EntitiesManager_IsPlayerIntangible`, read-only).
---@field interactive boolean `true` when the player can interact with stage entities (`!EntitiesManager_IsPlayerOutOfLocalPlay`, read-only).
---@field slide_zone_contact integer Raw `identityBits.slideZoneContact` bit (`0` or `1`).
---@field hide_limbs_once integer Raw `identityBits.hideLimbsOnce` bit (`0` or `1`).
---@field anim_index integer Secondary character animation state (`identityBits.animIndex`).
---@field state_mode integer Raw `identityBits.stateMode` value (`0..7`).
---@field state_extra_bit integer Raw `identityBits.stateExtraBit` bit (`0` or `1`).
---@field partner_thrown boolean `true` when the player's partner is in its throw animation slot (read-only).
---@field no_itembox_bounce boolean `true` if the player's active move disables item-box bounce (read-only).
---@field break_tier integer Active move's breakable-object tier (`1..3`, read-only).
local Sa3Player = {}

-- ---- Core Player Methods (`mod_lua_api.c`) ----

--- Bounce the player upward with `vy` (px/frame).
---@param vy number
function Sa3Player:bounce(vy) end

--- Launch the player with velocity `(vx, vy)` (px/frame).
---@param vx number
---@param vy number
function Sa3Player:launch(vx, vy) end

--- Add `amount` rings to the player/stage.
---@param amount integer
function Sa3Player:give_rings(amount) end

--- Check whether all bits in `mask` are set in `player.move_state`.
---@param mask integer
---@return boolean
function Sa3Player:has_state(mask) end

-- ---- Extended Player Methods (`mod_lua_api_ext.c`) ----

--- Transition the player into state/move `name`.
---@param name string
function Sa3Player:set_state(name) end

--- Move the player by `(dx, dy)` and resolve stage collision.
---@param dx? number
---@param dy? number
function Sa3Player:move_and_collide(dx, dy) end

--- Apply gravity (optional custom `grav` in px/frame^2).
---@param grav? number
function Sa3Player:apply_gravity(grav) end

--- Apply standard horizontal air control.
function Sa3Player:air_control() end

--- Query vertical distance to the floor in pixels.
---@return number
function Sa3Player:floor_dist() end

--- Override the player's body animation with `anim_id`.
---@param anim_id string
---@param opts? { variant?: integer, speed?: number, restart?: boolean }
function Sa3Player:set_animation(anim_id, opts) end

--- Clear any active mod animation override.
function Sa3Player:clear_animation() end

--- Query the player's `"hurtbox"`, `"attack"`, or `"collision"` box in world pixels.
---@param kind? "hurtbox"|"attack"|"collision"
---@return Sa3Box?
function Sa3Player:box(kind) end

--- Set the player's collision box by shape name or `(width, height)` with optional anchor (`"feet"` or `"centre"`).
---@overload fun(self: Sa3Player, width: integer, height: integer, opts?: { anchor?: "feet"|"centre" })
---@param shape string
---@param opts? { anchor?: "feet"|"centre" }
function Sa3Player:set_collision(shape, opts) end

--- Deprecated alias (raises error pointing to `:box()`).
---@deprecated Use `player:box()` instead.
function Sa3Player:hitbox() end

--- Inflict damage on the player.
---@return boolean
function Sa3Player:hurt() end

--- Kill the player immediately.
function Sa3Player:kill() end

--- Grant an item box reward (`sa3.constants.ITEM_*`).
---@param item_kind integer
function Sa3Player:give_item(item_kind) end

--- Teleport the player to world position `(x, y)`.
---@param x number
---@param y number
function Sa3Player:teleport(x, y) end

--- Set or clear bits in `player.move_state`.
---@param mask integer
---@param enabled boolean
function Sa3Player:set_flag(mask, enabled) end

--- Enable or disable boost mode.
---@param enabled boolean
function Sa3Player:set_boost(enabled) end

--- Play a character animation slot or animation ID on the player.
---@param slot_or_anim string
---@param opts? { variant?: integer, speed?: number, restart?: boolean }
function Sa3Player:play(slot_or_anim, opts) end

--- Spawn a character effect slot at the player.
---@param effect_slot string
---@param opts? table
function Sa3Player:effect(effect_slot, opts) end

--- Play a character or move sound event on the player.
---@param event_name string
---@param opts? table
---@return Sa3AudioHandle?
function Sa3Player:sound(event_name, opts) end

--- Stop a playing sound event on the player.
---@param event_name string
function Sa3Player:stop_sound(event_name) end

-- ---- Low-Level Move Primitives (`mod_lua_moves_api.c`) ----

--- Clear colliding/object-standing flags on the player.
function Sa3Player:clear_colliding() end

--- Project `ground_speed_q` along `angle` into `speed_x_q` and `speed_y_q`.
function Sa3Player:ground_to_air_speed() end

--- Integrate `speed_x_q` / `speed_y_q` into `x_q` / `y_q`.
function Sa3Player:move() end

--- Run standard air terrain collision.
function Sa3Player:collide_air() end

--- Run full 4-direction air terrain collision.
function Sa3Player:collide_air_all() end

--- Run standard ground terrain collision.
---@return boolean grounded
function Sa3Player:collide_ground() end

--- Follow ground contours and update `angle`.
---@return boolean grounded
function Sa3Player:follow_ground() end

--- Resolve horizontal wall collisions.
function Sa3Player:collide_walls() end

--- Apply slope gravity factor to `ground_speed_q`.
function Sa3Player:apply_slope() end

--- Run a player-relative terrain sensor probe.
---@param dir integer
---@param offset_x? integer
---@param offset_y? integer
---@return integer dist
---@return integer angle
---@return integer extra
---@return string? ev
function Sa3Player:sensor(dir, offset_x, offset_y) end

--- Run a raw player-relative terrain sensor probe without water-surface side effects (`Player_ProbeTerrainRaw`).
---@param dir integer
---@return integer dist
---@return integer angle
---@return integer extra
function Sa3Player:sensor_raw(dir) end

--- Return the number of animation variants available for character slot `slot`.
---@param slot string
---@return integer
function Sa3Player:slot_variants(slot) end

--- Check ceiling/floor clearance for a given half-height.
---@param half_height? integer
---@return integer
function Sa3Player:clearance(half_height) end

--- Run glide-specific terrain collision.
---@return integer result
function Sa3Player:collide_glide() end

--- Check for a climbable wall while gliding.
---@return boolean
function Sa3Player:glide_wall_check() end

--- Perform standard landing transition from air to ground.
function Sa3Player:land() end

--- Check and handle ramp launch contact.
---@return boolean
function Sa3Player:ramp_contact() end

--- Check whether the player has fallen below the stage death plane.
---@return boolean
function Sa3Player:below_stage() end

--- Run another player state/move's update function directly.
---@param state_id string
function Sa3Player:run_state(state_id) end

--- Check whether the player is currently in state `state_id`.
---@param state_id string
---@return boolean
function Sa3Player:in_state(state_id) end

--- Read a move tunable parameter (character override -> move default -> fallback).
---@param key string
---@param default? any
---@return any
function Sa3Player:tunable(key, default) end

--- Query the move ID bound to context `ctx` for this player (including team interactions).
---@param ctx Sa3PairMoveContext
---@return string?
function Sa3Player:bound_move(ctx) end

--- Return whether logical button `"jump"`, `"attack"`, `"trick"`, or raw mask is held.
---@param btn string|integer
---@return boolean
function Sa3Player:button(btn) end

--- Return whether logical button `"jump"`, `"attack"`, `"trick"`, or raw mask was pressed this frame.
---@param btn string|integer
---@return boolean
function Sa3Player:pressed(btn) end

--- Set raw `charFlags.anim0` (and optional variant/reset).
---@param anim_id integer|string
---@param reset? boolean
function Sa3Player:set_anim(anim_id, reset) end

--- Check whether `charFlags.anim0` matches `anim_id`.
---@param anim_id integer|string
---@return boolean
function Sa3Player:anim_is(anim_id) end

--- Show a named character animation slot on the player.
---@param slot string
---@param restart? boolean
function Sa3Player:show_slot(slot, restart) end

--- Check whether secondary animation slot matches `anim_id`.
---@param anim_id integer|string
---@return boolean
function Sa3Player:anim_index_is(anim_id) end

--- Test for a solid wall in front of the player.
---@param dir? integer
---@return boolean
function Sa3Player:wall_test(dir) end

--- Return whether the partner is currently carrying this player.
---@return boolean
function Sa3Player:partner_is_carrying() end

--- Keep a looping sound event alive for this frame.
---@param event_name string
function Sa3Player:sound_continue(event_name) end

--- Fire the engine's landing event for this player.
function Sa3Player:land_event() end

--- Issue a command to the player's active companion (e.g. Cheese attack).
--- Accepts command names (`"follow"`, `"return"`, `"hurt"`, `"fly_exhausted"` / `"attack_return"`,
--- `"act_clear"` / `"lend"`, `"act_clear_gold"` / `"lend_air"`, `"attack"`, `"attack_air"`,
--- `"tag_hold"`, `"trick_attack"`) or raw integer `0..15`.
---@param cmd string|integer
---@param arg? any
function Sa3Player:command_companion(cmd, arg) end

--- Fire the engine's death event for this player.
function Sa3Player:death_event() end

--- Spawn the tag-action visual effect sprite.
function Sa3Player:tag_effect_spawn() end

--- Advance the tag-action visual effect sprite by one frame.
function Sa3Player:tag_effect_advance() end

--- Clear/destroy the tag-action visual effect sprite.
function Sa3Player:tag_effect_clear() end

--- Return whether the tag-action visual effect is currently active.
---@return boolean
function Sa3Player:tag_effect_active() end

--- Spawn the tag-charge aura sprite.
function Sa3Player:tag_aura_spawn() end

--- Clear the tag-charge aura sprite.
function Sa3Player:tag_aura_clear() end

--- Query the resolved tag action for `"ground"` or `"air"` (`move_id` or `"lua_fn"` or `nil`).
---@param mode "ground"|"air"
---@return string?
function Sa3Player:tag_action(mode) end

--- Invoke the resolved tag action for `"ground"` or `"air"`.
---@param mode "ground"|"air"
---@return boolean handled
function Sa3Player:invoke_tag_action(mode) end

--- Return the active team archetype string (e.g. `"speed"`, `"fly"`, `"power"`).
---@return string?
function Sa3Player:team_type() end

--- Return the active team display name string.
---@return string?
function Sa3Player:team_name() end

--- Return the active team description string.
---@return string?
function Sa3Player:team_description() end

--- Return the active partner AI ID string.
---@return string?
function Sa3Player:partner_ai_id() end

--- Return the character's companion ID string, or `nil`.
---@return string?
function Sa3Player:companion_id() end

--- Check whether the character has capability `name` (e.g. `"can_fly"`, `"can_glide"`).
---@param name string
---@return boolean
function Sa3Player:has_capability(name) end

--- Return a table of all 12 character capability booleans.
---@return Sa3PlayerCapabilities
function Sa3Player:capabilities() end

--- Query a character ability animation slot (e.g. `"tag_start"`, `"partner_boost"`).
---@param field string
---@return string|string[]|nil
function Sa3Player:ability_slot(field) end

--- Check whether this character defines animation slot `slot`.
---@param slot string
---@return boolean
function Sa3Player:has_slot(slot) end

--- Switch collision shape to a named shape declared by the current move.
---@param shape_name string
function Sa3Player:move_shape(shape_name) end

--- Scale a jump impulse by the character's jump_force ratio (in Q24.8).
---@param impulse_q integer
---@param underwater? boolean
---@return integer
function Sa3Player:scale_jump_impulse(impulse_q, underwater) end

--- Return the character's spin dash release speed in Q24.8 for charge `level` (`0..8`).
---@param level integer
---@return integer
function Sa3Player:spindash_release_q(level) end

--- Return the character's jump release velocity cap in Q24.8.
---@param underwater? boolean
---@return integer
function Sa3Player:jump_release_cap_q(underwater) end

--- Return the character's death bounce impulse in Q24.8.
---@param underwater? boolean
---@return integer
function Sa3Player:death_impulse_q(underwater) end

--- Return whether this character can perform air tricks.
---@return boolean
function Sa3Player:can_air_trick() end

--- Return whether air-jump cancels a tag charge for this character.
---@return boolean
function Sa3Player:jump_air_cancels_tag() end

--- Return whether the given animation slot resets to a plain landing.
---@param slot? string
---@return boolean
function Sa3Player:land_resets(slot) end
