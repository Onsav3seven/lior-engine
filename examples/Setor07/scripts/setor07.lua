-- Setor 07: attach this script to the game camera.
local rounds = 8
local limit = 45
local sin, cos, rad = math.sin, math.cos, math.rad

local function reset(player)
    local state = player.vars
    state.elapsed, state.hits, state.shots = 0, 0, 0
    state.cleared = {}
    player.pos = {x = 0, y = 1.65, z = 8}
    player.rot = {x = 0, y = -90, z = 0}
end

local function targetName(index)
    return string.format("Drone %02d", index)
end

local function placeTargets(state)
    for index = 1, rounds do
        local target = find(targetName(index))
        if target then
            local row = math.floor((index - 1) / 4)
            local phase = state.elapsed * (0.95 + index * 0.09) + index * 1.6
            target.pos.x = ((index - 1) % 4 - 1.5) * 3.8 + sin(phase) * 0.8
            target.pos.y = state.cleared[index] and -5 or 1.05 + row * 1.25 + cos(phase) * 0.42
            target.pos.z = -2.5 - row * 5.5
        end
    end
end

local function status(state)
    if state.hits == rounds then
        hud(string.format("Concluido / %d disparos / R: repetir", state.shots))
    elseif state.elapsed >= limit then
        hud(string.format("Tempo esgotado / %d de %d / R: repetir", state.hits, rounds))
    else
        hud(string.format("Alvos %02d/%02d   /   %02ds   /   Tiros %02d",
            state.hits, rounds, math.ceil(limit - state.elapsed), state.shots))
    end
end

function onStart(player)
    reset(player)
    placeTargets(player.vars)
    status(player.vars)
end

function onUpdate(player, dt)
    local state = player.vars
    if input.pressed("r") then
        onStart(player)
        return
    end
    local dx, dy = input.mouseDelta()
    local yaw = (player.rot.y + dx * 0.19 + 180) % 360 - 180
    local pitch = math.max(-85, math.min(85, player.rot.x - dy * 0.19))
    player.rot.y, player.rot.x = yaw, pitch

    local forward = (input.down("w") and 1 or 0) - (input.down("s") and 1 or 0)
    local strafe = (input.down("d") and 1 or 0) - (input.down("a") and 1 or 0)
    local speed = input.down("shift") and 7.5 or 4.5
    local step = speed * dt / math.max(1, math.sqrt(forward^2 + strafe^2))
    local x, z = cos(rad(yaw)), sin(rad(yaw))
    player.pos.x = math.max(-9.35, math.min(9.35, player.pos.x + (x * forward - z * strafe) * step))
    player.pos.z = math.max(-11.35, math.min(9.35, player.pos.z + (z * forward + x * strafe) * step))

    if state.elapsed >= limit or state.hits == rounds then return end
    if input.pressed("mouse1") then
        state.shots = state.shots + 1
        local direction = {x = x * cos(rad(pitch)), y = sin(rad(pitch)), z = z * cos(rad(pitch))}
        local impact = raycast(player.pos, direction, 60)
        local hit = impact and tonumber(impact.name:match("^Drone (%d%d)$"))
        if hit and (hit < 1 or hit > rounds or state.cleared[hit]) then hit = nil end
        if hit then
            state.cleared[hit] = true
            state.hits = state.hits + 1
        end
        shotFlash(hit ~= nil)
    end
    state.elapsed = math.min(limit, state.elapsed + dt)
    placeTargets(state)
    status(state)
end
