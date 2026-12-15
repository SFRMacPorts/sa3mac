---@meta
--- Sonic Advance 3 Lua Modding API — Characters, Physics, Abilities, Team Interactions & Hooks.
--- Covers `sa3.characters`, `Sa3CharacterDef`, `Sa3Interactions`, and all 7 character hooks.

-- ============================================================================
-- Character Enums & Aliases
-- ============================================================================

--- Named ability bit flags usable in `interactions[other].ability_bits`.
---@alias Sa3AbilityBit
---| "boost"
---| "spin_dash"
---| "amy_leap"
---| "attack_ground_v1"
---| "attack_ground_v2"
---| "attack_ground_down"
---| "spin_roll"
---| "jump_air_v1"
---| "jump_air_v2"
---| "fly_boost"
---| "glide_homing"
---| "glide_v1"
---| "glide_v2"
---| "hammer_bounce"
---| "attack_air_v1"
---| "attack_air_v2"
---| "attack_air_up"
---| "attack_air_down"
---| "cream_boost"
---| "water_float_cream"
---| "water_float_knuckles"
---| "underwater_swim"
---| "underwater_swim_alt"
---| "air_trick"

--- Move context keys usable in `interactions[other].moves`.
---@alias Sa3PairMoveContext
---| "jump_air"
---| "underwater_action"
---| "underwater_action_alt"
---| "attack_ground"
---| "attack_ground_down"
---| "attack_air"
---| "attack_air_up"
---| "attack_air_down"
---| "trick_up"
---| "trick_side"
---| "trick_neutral"
---| "trick_down"
---| "tag_ground"
---| "tag_air"
---| "rail_action"

--- Reference to an animation: `"anim_id"`, `{ "anim_id", variant }`, or `false` (none).
---@alias Sa3AnimRef string|{ [1]: string, [2]: integer }|false

-- ============================================================================
-- Character Sub-Tables
-- ============================================================================

--- Complete character movement & physics table (`character.physics`).
---@class Sa3CharacterPhysics
---@field max_speed number Top running speed, px/frame.
---@field boost_speed number Top speed in boost mode, px/frame.
---@field top_speed_margin number px/frame a slope or spring may take it over top speed.
---@field ring_accel number[] Ground acceleration at ring-speed levels 0..4 (5 numbers, px/frame^2).
---@field accel number Ground acceleration, px/frame^2.
---@field decel number Braking deceleration, px/frame^2.
---@field air_accel number|"twice_accel" Air acceleration, px/frame^2, or `"twice_accel"`.
---@field jump_force number Jump speed, px/frame.
---@field underwater_jump_force number Jump speed underwater, px/frame.
---@field gravity number Gravity, px/frame^2.
---@field underwater_gravity number Underwater gravity, px/frame^2.
---@field slope_factor number Slope acceleration factor (`0..16`).
---@field knockback { [1]: number, [2]: number } Hit knockback `{ x, y }` px/frame.
---@field death_impulse number Death bounce speed, px/frame.
---@field underwater_death_impulse number Underwater death bounce speed, px/frame.
---@field spindash_initial number Initial spin dash charge, px/frame.
---@field spindash_tap_boost number Spin dash charge added per tap, px/frame.
---@field spindash_max number Maximum spin dash charge, px/frame.
---@field roll_friction number Speed lost per frame while rolling, px/frame^2.
---@field spindash_release number[] Spin dash release speeds for charge levels 0..8 (9 numbers, px/frame).
---@field friction number Ground friction with no direction held, px/frame^2.
---@field jump_release_cap number Upward speed cap when jump is released, px/frame.
---@field underwater_jump_release_cap number Underwater upward speed cap when jump is released, px/frame.

--- Character capabilities, move bindings, and ability animation slots (`character.abilities`).
---@class Sa3CharacterAbilities
---@field can_fly boolean Whether the character can fly.
---@field can_glide boolean Whether the character can glide.
---@field can_climb boolean Whether the character can climb walls.
---@field can_air_dash boolean Whether the character can air dash.
---@field can_hammer_bounce boolean Whether the character can hammer-bounce.
---@field has_attack_companion boolean Whether the character has an attack companion (e.g. Cheese).
---@field is_super_capable boolean Whether the character can transform into Super form.
---@field can_homing_scan boolean Whether air-jump scans for homing targets.
---@field can_glide_target_scan boolean Whether glide scans for targets.
---@field can_air_trick boolean Whether the trick button performs air tricks.
---@field jump_air_allow_underwater boolean Whether air-jump works underwater.
---@field jump_air_cancels_tag_charge boolean Whether air-jump cancels a tag charge even with no air move.
---@field jump_air string|false Move ID for air jump, or `false`.
---@field underwater_action string|false Move ID for underwater air jump, or `false`.
---@field underwater_action_alt string|false Move ID for secondary underwater move, or `false`.
---@field attack_ground string|false Move ID for ground attack, or `false` (from interactions).
---@field attack_ground_down string|false Move ID for down + ground attack, or `false`.
---@field attack_air string|false Move ID for air attack, or `false` (from interactions).
---@field attack_air_up string|false Move ID for up + air attack, or `false`.
---@field attack_air_down string|false Move ID for down + air attack, or `false`.
---@field trick_up string|false Move ID for up air trick, or `false`.
---@field trick_down string|false Move ID for down air trick, or `false`.
---@field trick_neutral string|false Move ID for forward/neutral air trick, or `false`.
---@field tag_start string|false Animation slot shown when starting a tag attack, or `false`.
---@field tag_carry_start string|false Animation slot shown riding a gliding partner, or `false`.
---@field tag_carry_hold string|false Animation slot shown while a gliding partner turns, or `false`.
---@field partner_carry { [1]: string, [2]: string }|false `{ gliding, turning }` slots when carried, or `false`.
---@field partner_boost string|false Animation slot for up air trick launch, or `false`.
---@field partner_fly_launch string|false Animation slot for forward air trick launch, or `false`.
---@field trick_neutral_slot string|false Animation slot for neutral air trick, or `false`.
---@field trick_up_followup string|false Animation slot after up air trick, or `false`.
---@field trick_down_followup string|false Animation slot after down air trick, or `false`.
---@field land_reset string[] Animation slots that land as a plain landing.

--- Character HUD & UI sprites (`character.ui`).
---@class Sa3CharacterUi
---@field life_icon Sa3AnimRef Stage HUD life icon.
---@field intro_name Sa3AnimRef Stage intro name banner.
---@field itembox_icon Sa3AnimRef 1-UP item box icon.
---@field omochao Sa3AnimRef Omochao sprite when picked up by this character.
---@field select_name_tag? Sa3AnimRef|table<string, Sa3AnimRef> Optional character select name tag (single ref or locale-keyed map).
---@field select_name_tag_by_lang? table<string, Sa3AnimRef> Optional per-language character select name tags (`{ jp = ..., en = ..., ... }`).

--- Character colour lists (`character.colors`).
---@class Sa3CharacterColors
---@field normal string Colour list ID for normal rendering.
---@field underwater string|table<string|integer, string>|false Underwater colour list ID, per-zone map, or `false`.

--- Character looks (`character.looks`).
---@class Sa3CharacterLooks
---@field normal string|Sa3LookDef|false Normal look.
---@field underwater string|Sa3LookDef|false Underwater look.
---@field tag_flash string|Sa3LookDef|false Tag action flash look.
---@field afterimage string|Sa3LookDef|false Afterimage look.
---@field super string|Sa3LookDef|false Super form look.

-- ============================================================================
-- Team Interactions (`character.interactions`)
-- ============================================================================

--- Ground/air tag action binding in an interaction role.
---@class Sa3TagActionDef
---@field ground? string|(fun(self: Sa3Player, partner: Sa3Player): boolean?)|false Ground tag move ID, Lua callback, or `false`.
---@field air? string|(fun(self: Sa3Player, partner: Sa3Player): boolean?)|false Air tag move ID, Lua callback, or `false`.

--- Role-specific team interaction fields (`as_leader`, `as_partner`, or shared on an entry).
---@class Sa3InteractionRole
---@field sounds? table<string, string|false> Sound event overrides for this pairing.
---@field animations? table<string, Sa3AnimRef> Animation slot overrides for this pairing.
---@field moves? table<Sa3PairMoveContext, string|false> Move overrides by context.
---@field tag_action? Sa3TagActionDef Ground and air tag actions.
---@field ability_bits? Sa3AbilityBit[]|table<Sa3AbilityBit, boolean>|integer Team ability flags bitmask or list.
---@field team_type? string Team archetype name (e.g. `"speed"`, `"fly"`, `"power"`, `"special"`).
---@field team_name? string|table<string, string>|false Display name for this team pairing (plain string, `{ [lang] = string }`, or `false`).
---@field team_description? string|table<string, string>|false Short description for this team pairing (plain string, `{ [lang] = string }`, or `false`).
---@field team_banner? Sa3AnimRef|{ anim: string, variant?: integer }|table<string, Sa3AnimRef|{ anim: string, variant?: integer }>|false Optional team banner sprite (single ref or per-language map).
---@field partner_ai? string Partner AI ID from `sa3.partner_ai`.
---@field on_pair_init? fun(self: Sa3Player, other: Sa3Player): boolean? Called once on stage init for this pairing.
---@field on_pair_update? fun(self: Sa3Player, other: Sa3Player): boolean? Called every frame for this pairing.

--- One entry in `character.interactions` (e.g. `interactions.anyone` or `interactions["tails"]`).
---@class Sa3InteractionEntry : Sa3InteractionRole
---@field as_leader? Sa3InteractionRole Overrides when this character is the leader.
---@field as_partner? Sa3InteractionRole Overrides when this character is the partner.

--- Map of partner character ID (or `"anyone"`) to team interaction rules.
---@alias Sa3Interactions table<string, Sa3InteractionEntry>

-- ============================================================================
-- Character Definition (`Sa3CharacterDef`) & Registry (`sa3.characters`)
-- ============================================================================

--- Complete character definition table (`characters/<id>.lua` or `sa3.characters.add`).
---@class Sa3CharacterDef
---@field name string|table<string, string> Display name shown in menus (plain string up to 23 characters, or `{ [lang] = string }` map).
---@field name_by_lang? table<string, string> Optional per-language display name map (`{ en = ..., jp = ..., pt_br = ... }`).
---@field unlocked boolean `true` = playable from start; `false` = unlocked via `sa3.characters.unlock(id)`.
---@field select_order integer Position in character select order.
---@field hide_limbs boolean `true` = no separate limb sprite beside body (e.g. Tails' tails / Cream's ears).
---@field physics Sa3CharacterPhysics Complete physics configuration.
---@field animations table<string, Sa3AnimRef> Map of animation slot name to animation ref.
---@field effects table<string, Sa3AnimRef> Map of effect slot name to animation ref or `false`.
---@field sounds table<string, string|false> Map of player sound event name to cue ID or `false`.
---@field abilities Sa3CharacterAbilities Capabilities, move bindings, and ability slots.
---@field ui Sa3CharacterUi HUD & UI sprite references.
---@field colors Sa3CharacterColors Normal and underwater colour lists.
---@field looks Sa3CharacterLooks Normal, underwater, tag_flash, afterimage, and super looks.
---@field interactions Sa3Interactions Pairwise team interaction rules (`anyone` and per-partner IDs).
---@field collision table<string, Sa3CollisionShape> Collision boxes by shape name (`standing`, `curled`, etc.).
---@field boxes_follow_collision boolean Whether borrowed animations' hurt/attack boxes scale with this character's collision box.
---@field number? integer Optional engine character slot (`0..4` for vanilla characters).
---@field tuning? table<string, table<string, number|boolean|table>> Optional per-move tunable overrides (`{ [move_id] = { ... } }`).
---@field companion? string|false Optional companion ID from `sa3.companions`.
---@field on_init? fun(p: Sa3Player): boolean? Optional hook fired when this character initializes in a stage.
---@field on_update? fun(p: Sa3Player): boolean? Optional hook fired every frame for this character in a stage.
---@field on_hurt? fun(p: Sa3Player): boolean? Optional hook fired when this character takes damage.
---@field on_death? fun(p: Sa3Player): boolean? Optional hook fired when this character dies.
---@field on_ring_gain? fun(p: Sa3Player, count: integer, total: integer): boolean? Optional hook fired when this character gains rings.
---@field on_ring_loss? fun(p: Sa3Player, count: integer): boolean? Optional hook fired when this character loses rings.
---@field on_stage_clear? fun(p: Sa3Player, level: integer, timer: integer, rings: integer): boolean? Optional hook fired when this character clears a stage.

---@class Sa3Characters
local Sa3Characters = {}

--- Add a new playable character (load-time verb).
---@param id string
---@param def Sa3CharacterDef
function Sa3Characters.add(id, def) end

--- Partially overwrite fields of an existing character (load-time verb).
---@param id string
---@param patch table
function Sa3Characters.overwrite(id, patch) end

--- Replace an existing character definition (load-time verb).
---@param id string
---@param def Sa3CharacterDef
function Sa3Characters.replace(id, def) end

--- Disable an existing character (load-time verb).
---@param id string
function Sa3Characters.disable(id) end

--- Return a deep copy of a character's definition, or `nil`.
---@param id string
---@return Sa3CharacterDef?
function Sa3Characters.get(id) end

--- Return a list of all active character IDs.
---@return string[]
function Sa3Characters.list() end

--- Return metadata for a character ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Characters.info(id) end

--- Unlock character `id` persistently (syncing `sa3.sav` for vanilla slots and `sa3.modsave.json`).
---@param id string
---@return boolean unlocked
function Sa3Characters.unlock(id) end

--- Assign character `id` (or `nil` for Sonic) to `player_index` (`0..3`).
---@param player_index integer
---@param id? string
function Sa3Characters.set_player(player_index, id) end

--- Return `char_id`'s localized display name for `lang` (defaults to active language; falls back `lang -> fallback -> "en" -> name`).
---@param char_id string
---@param lang? string
---@return string?
function Sa3Characters.localized_name(char_id, lang) end
