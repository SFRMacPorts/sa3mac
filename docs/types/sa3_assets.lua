---@meta
--- Sonic Advance 3 Lua Modding API — Assets, Animations, Colors, Looks & Runtime Sprites.
--- Covers `sa3.animations`, `sa3.colors`, `sa3.looks`, `sa3.sprites`, `sa3.assets`, and `Sa3Sprite`.

-- ============================================================================
-- Animations (`sa3.animations`)
-- ============================================================================

--- One frame entry in an animation definition.
---@class Sa3AnimFrameDef
---@field picture? string|integer Picture path or pose index.
---@field time? integer Duration in frames.
---@field origin? { [1]: integer, [2]: integer } Anchor/origin offset `{ x, y }` in pixels.
---@field box? Sa3Box Optional hurt/attack box override.
---@field hurtbox? Sa3Box Optional hurtbox override.
---@field attack? Sa3Box Optional attack box override.
---@field look? string|Sa3LookDef Optional per-frame look override.

--- Definition table for `sa3.animations.add` / `sprites/<id>.lua`.
---@class Sa3AnimDef
---@field pictures? string Directory/animation ID whose pictures are used.
---@field colors? string|Sa3ColorListDef Colour list ID or inline table.
---@field look? string|Sa3LookDef Default look ID or inline effect table.
---@field full_color? boolean Whether frames are full RGBA (24/32-bit) rather than indexed.
---@field frames? Sa3AnimFrameDef[] Frame sequence for single-variant animations.
---@field variants? Sa3AnimFrameDef[][] Per-variant frame sequences (0-based in engine, 1-based in Lua).
---@field loop? boolean|integer Loop flag or loop-back frame index.

---@class Sa3Animations
local Sa3Animations = {}

--- Add a new animation definition (load-time verb).
---@param id string
---@param def Sa3AnimDef
function Sa3Animations.add(id, def) end

--- Partially overwrite fields of an existing animation (load-time verb).
---@param id string
---@param patch table
function Sa3Animations.overwrite(id, patch) end

--- Replace an existing animation definition (load-time verb).
---@param id string
---@param def Sa3AnimDef
function Sa3Animations.replace(id, def) end

--- Disable an existing animation (load-time verb).
---@param id string
function Sa3Animations.disable(id) end

--- Return a deep copy of an animation's definition, or `nil`.
---@param id string
---@return Sa3AnimDef?
function Sa3Animations.get(id) end

--- Return a list of all active animation IDs.
---@return string[]
function Sa3Animations.list() end

--- Return metadata for an animation ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Animations.info(id) end

-- ============================================================================
-- Colours / Palettes (`sa3.colors`)
-- ============================================================================

--- A colour list table mapping 0-based palette indices (`[0]` = transparent) to colours.
---@alias Sa3ColorListDef table<integer, Sa3Color>

---@class Sa3Colors
local Sa3Colors = {}

--- Add a new colour list from a table or `.pal`/`.gpl`/`.hex` file path (load-time verb).
---@param id string
---@param def Sa3ColorListDef|string
function Sa3Colors.add(id, def) end

--- Partially overwrite entries of an existing colour list (load-time verb).
---@param id string
---@param patch Sa3ColorListDef
function Sa3Colors.overwrite(id, patch) end

--- Replace an existing colour list (load-time verb).
---@param id string
---@param def Sa3ColorListDef|string
function Sa3Colors.replace(id, def) end

--- Disable an existing colour list (load-time verb).
---@param id string
function Sa3Colors.disable(id) end

--- Return a deep copy of a colour list (`table<integer, string>`), or `nil`.
---@param id string
---@return table<integer, string>?
function Sa3Colors.get(id) end

--- Return a list of all active colour list IDs.
---@return string[]
function Sa3Colors.list() end

--- Return metadata for a colour list ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Colors.info(id) end

--- Update entries of a live colour list at runtime (or create a runtime colour list).
---@param id string
---@param colors Sa3ColorListDef
function Sa3Colors.set(id, colors) end

-- ============================================================================
-- Looks / Colour Effects (`sa3.looks`)
-- ============================================================================

--- Definition table for a colour effect look in `sa3.looks.add` or inline on a sprite/character.
---@class Sa3LookDef
---@field replace? table<Sa3Color, Sa3Color> Exact colour replacements `{ [from] = to }`.
---@field tint? { [1]: Sa3Color, [2]: number } Tint towards colour `{ color, amount }`.
---@field lighten? number Lighten factor (`0.0..1.0`).
---@field darken? number Darken factor (`0.0..1.0`).
---@field flash? { [1]: Sa3Color, [2]: number }|Sa3Color Flash overlay colour and strength.
---@field alpha? number Alpha opacity multiplier (`0.0..1.0`).
---@field map? fun(r: integer, g: integer, b: integer, a: integer): integer, integer, integer, integer? Custom per-colour mapping function.

---@class Sa3Looks
local Sa3Looks = {}

--- Add a new look definition (load-time verb).
---@param id string
---@param def Sa3LookDef
function Sa3Looks.add(id, def) end

--- Partially overwrite fields of an existing look (load-time verb).
---@param id string
---@param patch table
function Sa3Looks.overwrite(id, patch) end

--- Replace an existing look definition (load-time verb).
---@param id string
---@param def Sa3LookDef
function Sa3Looks.replace(id, def) end

--- Disable an existing look (load-time verb).
---@param id string
function Sa3Looks.disable(id) end

--- Return a deep copy of a look's definition, or `nil`.
---@param id string
---@return Sa3LookDef?
function Sa3Looks.get(id) end

--- Return a list of all active look IDs.
---@return string[]
function Sa3Looks.list() end

--- Return metadata for a look ID, or `nil`.
---@param id string
---@return Sa3ContentInfo?
function Sa3Looks.info(id) end

-- ============================================================================
-- Runtime Sprites (`sa3.sprites` and `Sa3Sprite`)
-- ============================================================================

--- Options table accepted by `sa3.sprites.spawn(opts)`.
---@class Sa3SpriteSpawnOpts
---@field anim string Animation ID to spawn.
---@field x? number X position in pixels.
---@field y? number Y position in pixels.
---@field world_space? boolean Whether `(x, y)` is in world coordinates (`true`) or screen coordinates (`false`).
---@field variant? integer 0-based animation variant index.
---@field speed? number Playback speed multiplier (`1.0` = normal).
---@field flip_h? boolean Horizontal flip.
---@field flip_v? boolean Vertical flip.
---@field rotation? number Rotation in degrees.
---@field scale? number Uniform scale factor.
---@field scale_x? number Horizontal scale factor.
---@field scale_y? number Vertical scale factor.
---@field priority? integer GBA BG priority (`0..3`).
---@field order? integer OAM draw order (`0..31`).
---@field oam_order? integer Alias for `order` (`0..31`).
---@field colors? string|Sa3ColorListDef Colour list ID or inline table.
---@field look? string|Sa3LookDef Look ID or inline effect table.
---@field underwater? string|Sa3LookDef Underwater colour list ID or look.
---@field visible? boolean Whether the sprite is drawn.

--- Static metadata returned by `sa3.sprites.info(anim_id)`.
---@class Sa3SpriteInfo
---@field id string Animation ID.
---@field variants integer Number of variants.
---@field frames integer[] Frame count per variant.
---@field full_color boolean Whether frames are full colour.
---@field colors? string Default colour list ID, if indexed.

--- A live runtime sprite instance returned by `sa3.sprites.spawn`.
---@class Sa3Sprite
---@field valid boolean Whether the sprite instance is still alive (read-only).
---@field x number X position in pixels.
---@field y number Y position in pixels.
---@field world_space boolean World-space (`true`) vs screen-space (`false`).
---@field anim string Current animation ID.
---@field variant integer Current 0-based variant index.
---@field speed number Playback speed multiplier.
---@field flip_h boolean Horizontal flip flag.
---@field flip_v boolean Vertical flip flag.
---@field rotation number Rotation in degrees.
---@field scale number Write-only uniform scale setter (`scale_x = scale_y = v`).
---@field scale_x number Horizontal scale factor.
---@field scale_y number Vertical scale factor.
---@field priority integer GBA BG priority (`0..3`).
---@field order integer OAM draw order (`0..31`).
---@field oam_order integer Alias for `order` (`0..31`).
---@field colors string|Sa3ColorListDef|nil Active colour list ID or inline colours.
---@field look string|Sa3LookDef|nil Active look ID or inline effect table.
---@field underwater string|Sa3LookDef|nil Underwater colour list ID or look.
---@field visible boolean Visibility flag.
local Sa3Sprite = {}

--- Destroy this sprite instance immediately.
function Sa3Sprite:destroy() end

--- Query a box (`"hurtbox"` or `"attack"`) of the current frame in world/screen pixels.
---@param kind? "hurtbox"|"attack"
---@return Sa3Box?
function Sa3Sprite:box(kind) end

--- Deprecated alias (raises error pointing to `:box()`).
---@deprecated Use `sprite:box()` instead.
function Sa3Sprite:hitbox() end

--- Reset the sprite's animation playback to frame 0.
function Sa3Sprite:reset() end

---@class Sa3Sprites
local Sa3Sprites = {}

--- Spawn a runtime sprite instance from an options table or `(anim_id, x, y)`.
---@overload fun(anim_id: string, x?: number, y?: number): Sa3Sprite
---@param opts Sa3SpriteSpawnOpts
---@return Sa3Sprite
function Sa3Sprites.spawn(opts) end

--- Return static info about animation `anim_id`, or `nil`.
---@param anim_id string
---@return Sa3SpriteInfo?
function Sa3Sprites.info(anim_id) end

--- Search animation IDs matching a substring/pattern `query`.
---@param query? string
---@return string[]
function Sa3Sprites.find(query) end

-- ============================================================================
-- Low-Level Asset Store (`sa3.assets`)
-- ============================================================================

--- Asset metadata returned by `sa3.assets.get(path)`.
---@class Sa3AssetInfo
---@field path string Asset path.
---@field kind string Asset kind (`"palette"`, `"sprite"`, `"tiles"`, etc.).
---@field mod? string Mod ID that replaced this asset, if any.
---@field colors? integer[] Palette colour entries (for palette assets).

---@class Sa3Assets
local Sa3Assets = {}

--- Replace a raw game asset at `target_path` with a mod-relative `source_path`.
---@param target_path string
---@param source_path string
function Sa3Assets.replace(target_path, source_path) end

--- List known asset paths, optionally filtered by `prefix` or `kind`.
---@param filter? string
---@return string[]
function Sa3Assets.list(filter) end

--- Inspect an asset at `path`.
---@param path string
---@return Sa3AssetInfo?
function Sa3Assets.get(path) end
