-- Check 3G' (Step 3G): record loaded limb counts for vanilla & custom characters.
local giant = sa3.characters.get("char3g.giant")
local tails = sa3.characters.get("tails")
local cream = sa3.characters.get("cream")
local sonic = sa3.characters.get("sonic")

sa3.storage.set("giant_loaded", giant ~= nil)
sa3.storage.set("giant_limbs", giant and giant.limbs and #giant.limbs or -1)
sa3.storage.set("tails_limbs", tails and tails.limbs and #tails.limbs or -1)
sa3.storage.set("cream_limbs", cream and cream.limbs and #cream.limbs or -1)
sa3.storage.set("sonic_limbs", sonic and sonic.limbs and #sonic.limbs or -1)
sa3.storage.save()
