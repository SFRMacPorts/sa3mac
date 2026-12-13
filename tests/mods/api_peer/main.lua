-- Fixture for HEADLESS_TEST_API: the exporting side of sa3.export / sa3.import.
sa3.export({
    add = function(a, b) return a + b end,
    name = "peer",
})
