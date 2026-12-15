-- Animation charboxes.crawler.steps (check CHARBOXES, case d): a box per step, as written: 20 x 30
-- for 30 frames, then 16 x 20 for 30 frames, and round again.
return {
    variants = {
        {
            { show = "1.png", time = 30, collision = { 20, 30 } },
            { show = "2.png", time = 30, collision = { 16, 20 } },
            { loop = 0 },
        },
    },
}
