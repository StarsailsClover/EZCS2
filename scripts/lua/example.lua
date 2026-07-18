-- EZCS2 Lua Sandbox 示例脚本
-- 演示白名单 API：log / utils / filesystem / client / database
-- 把 .lua 丢进 scripts/lua/ 即生效，重启 EZCS2 后自动加载

log("example.lua loaded")

-- 注册事件回调：GSI state-diff 触发时由 C++ 侧推送
client.add_event_callback("map_load", function(data)
    log("map_load: " .. tostring(data.mapName))
    database.save("last_map", tostring(data.mapName))
end)

client.add_event_callback("round_end", function(data)
    log("round_end: winner=" .. tostring(data.roundWinner) ..
        " CT=" .. tostring(data.ctScore) ..
        " T=" .. tostring(data.tScore))
    -- 累计回合数
    local played = database.load("rounds_played")
    played = tonumber(played) or 0
    database.save("rounds_played", tostring(played + 1))
end)

client.add_event_callback("player_death", function(data)
    -- 本地玩家击杀事件（基于 GSI round_kills diff）
    log("player_death: roundKills=" .. tostring(data.roundKills) ..
        " headshots=" .. tostring(data.roundHeadshots))
end)

-- 启动时读一次 KV
local started = database.load("boot_count")
started = tonumber(started) or 0
database.save("boot_count", tostring(started + 1))
log("boot_count = " .. tostring(started + 1))

-- 演示 utils
local r = utils.random(1, 100)
log("utils.random(1,100) = " .. tostring(r))
log("utils.clamp(150, 0, 100) = " .. tostring(utils.clamp(150, 0, 100)))
log("utils.lerp(0, 100, 0.5) = " .. tostring(utils.lerp(0, 100, 0.5)))

-- 演示 filesystem（沙盒限定到 scripts/lua/）
if not filesystem.exists("boot.log") then
    filesystem.write("boot.log", "first boot at " .. os.date("%Y-%m-%d %H:%M:%S") .. "\n")
else
    filesystem.append("boot.log