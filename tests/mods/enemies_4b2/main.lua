-- Step 4B-2' fixture: exercises Rule 13 verbs on sa3.enemies (overwrite, replace, disable, get, list, info).

-- 1. Overwrite spinner's speed (Check 4B-2')
sa3.enemies.overwrite("spinner", {
    speed = 1.5,
})

-- 2. Replace akatento with a custom fast-patrol version
sa3.enemies.replace("akatento", {
    anim = "akatento",
    variant = 0,
    oam_order = 18,
    priority = 1,
    hp = 1,
    score = 150,
    speed = 2.5,
    on_spawn = function(self, data)
        local ox = (data and data.offset_x) or 0
        local w = (data and data.width) or 64
        self.q_left = self.qx + ox * 256
        self.q_right = self.q_left + w * 256
    end,
    on_update = function(self)
        self:snap_to_floor()
        if not self.stage_paused then
            local q_step = math.floor((self.def.speed or 2.5) * 256 + 0.5)
            if self.flip_x then
                self.qx = self.qx + q_step
                if self.qx >= self.q_right then
                    self.qx = self.q_right
                    self.flip_x = false
                end
            else
                self.qx = self.qx - q_step
                if self.qx <= self.q_left then
                    self.qx = self.q_left
                    self.flip_x = true
                end
            end
        end
    end,
})

-- 3. Disable aotento (Rule 13 item 11)
sa3.enemies.disable("aotento")

-- 4. Verify get/list/info invariants at load time
local sp = sa3.enemies.get("spinner")
assert(sp and sp.speed == 1.5, "enemies_4b2: spinner overwrite did not apply")

local ak = sa3.enemies.get("akatento")
assert(ak and ak.speed == 2.5 and ak.score == 150, "enemies_4b2: akatento replace did not apply")

local ao = sa3.enemies.get("aotento")
assert(ao ~= nil, "enemies_4b2: disabled aotento must remain readable via get()")

local info_sp = sa3.enemies.info("spinner")
assert(info_sp ~= nil, "enemies_4b2: info('spinner') returned nil")

local enabled_list = sa3.enemies.list()
local seen = {}
for i = 1, #enabled_list do
    seen[enabled_list[i]] = true
end
assert(seen["spinner"], "enemies_4b2: spinner missing from list()")
assert(seen["akatento"], "enemies_4b2: akatento missing from list()")
assert(not seen["aotento"], "enemies_4b2: disabled aotento should not appear in list()")
