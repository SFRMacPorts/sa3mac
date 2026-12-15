-- Character charboxes.crawler (check CHARBOXES, cases d, f, h): Sonic's file, 12 x 36 standing,
-- 12 x 24 curled, and a "crawl" shape of 24 x 14 (the shape the move charboxes.crawl_shape asks
-- for). The slots of the move charboxes.walk show its own animations, in its folder
-- sprites/charboxes/crawler/, each giving its pose's box; walk_ball shows charboxes.short.ball,
-- another character's animation, whose pose names the shape "curled".
local d = require("lib.build").sized("CRAWLER", 65, { 12, 36 }, { 12, 24 })
d.collision.crawl = { 24, 14 }
d.animations.walk_plain = "charboxes.crawler.plain" -- no box of its own: the move's
d.animations.walk_crawl = "charboxes.crawler.crawl" -- 24 x 14
d.animations.walk_wide = "charboxes.crawler.wide" -- 40 x 28
d.animations.walk_high = "charboxes.crawler.high" -- 12 x 48
d.animations.walk_ball = "charboxes.short.ball" -- "curled": this character's 12 x 24
d.animations.walk_steps = "charboxes.crawler.steps" -- 20 x 30, then 16 x 20
d.animations.walk_own = "charboxes.crawler.own" -- its own hurt and attack boxes
d.animations.walk_reach = "charboxes.crawler.reach" -- an attack box 300 px long
d.animations.crawl_move = "charboxes.crawler.plain"
d.abilities.attack_ground_down = "charboxes.crawl_shape"
return d
