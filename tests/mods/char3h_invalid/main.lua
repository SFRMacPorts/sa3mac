-- Step 3H invalid fixture (char3h.invalid):
-- Intentionally registers a malformed character so `--validate-mod` reports
-- clear diagnostics and exits with code 1.

sa3.characters.add("char3h.broken", {
    name = "BROKEN3H",
    nonexistent_field = 123,
    collision = {
        standing = { 2048, 28 },
        curled = { 12, 18 },
    },
})
