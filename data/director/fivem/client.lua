-- The story of config.lua played on a FiveM client. Written again by katana at every GameProject op=fivem: change the project, not this file.
-- Everything here is local to each player: people, vehicles and progress are not shared. The rules are the same as those of the Godot game.
-- Place metres (x, y up, z) become map metres (x, -z, y) plus the origin of the place.

local G = Game
local KEY = 'katana_story_' .. GetCurrentResourceName()
local E, NEAR, FAR = 38, 140.0, 190.0
local PT = {
    go = 'Vá até %s', find = 'Encontre %s', spot = 'o local marcado', talk = 'Fale com %s', get = 'Pegue %s (%d de %d)', deliver = 'Entregue %s para %s', drive = 'Leve %s até %s', enter = 'Entre em %s',
    defeat = 'Vença %s (%d de %d)', escape = 'Fuja de %s', survive = 'Resista por %d segundos', choose = 'Decida', key = '[E] %s', door = '[E] Entrar: %s', leave = '[E] Sair para %s', next = '[E]',
    done = 'Missão cumprida: %s', failed = 'Missão falhou: %s', got = 'Recebeu: %s', ended = 'A história terminou.', none = 'Nenhuma missão agora.', reset = 'A história recomeçou.', money = 'Dinheiro da história: %d', lost = 'O modelo %s não existe neste servidor.',
}
local EN = {
    go = 'Go to %s', find = 'Find %s', spot = 'the marked spot', talk = 'Talk to %s', get = 'Get %s (%d of %d)', deliver = 'Deliver %s to %s', drive = 'Drive %s to %s', enter = 'Get in %s',
    defeat = 'Defeat %s (%d of %d)', escape = 'Escape from %s', survive = 'Hold out for %d seconds', choose = 'Decide', key = '[E] %s', door = '[E] Enter: %s', leave = '[E] Leave to %s', next = '[E]',
    done = 'Mission complete: %s', failed = 'Mission failed: %s', got = 'Received: %s', ended = 'The story is over.', none = 'No mission now.', reset = 'The story starts again.', money = 'Money of the story: %d', lost = 'The model %s does not exist on this server.',
}
local W = G.language == 'pt' and PT or EN
local S                          -- progress: done, flags, items, beaten, taken, money, mission, step
local missions = {}
local cast, cars, loot, foes = {}, {}, {}, {}
local spots, left, clock, held = {}, 0, nil, 0
local lines, after_lines, choice = {}, nil, nil
local blip, told, over = nil, {}, false

for _, m in ipairs(G.missions) do missions[m.id] = m end

local function fresh() return { done = {}, flags = {}, items = {}, beaten = {}, taken = {}, money = 0, step = 0 } end

local function save()
    local keep = {}
    for k, v in pairs(S) do keep[k] = v end
    keep.mission, keep.step = nil, 0            -- a mission starts again from its first step
    SetResourceKvp(KEY, json.encode(keep))
end

-- ---- text ----
local function add_text(text)                   -- the game takes at most 99 bytes a piece; never cut a letter in two
    local i = 1
    while i <= #text do
        local j = math.min(i + 89, #text)
        while j < #text and (text:byte(j + 1) & 0xC0) == 0x80 do j = j - 1 end
        AddTextComponentSubstringPlayerName(text:sub(i, j))
        i = j + 1
    end
end

local function write(text, x, y, size, center)
    SetTextFont(4)
    SetTextScale(size, size)
    SetTextColour(255, 255, 255, 235)
    SetTextOutline()
    SetTextCentre(center == true)
    SetTextWrap(0.1, 0.9)
    BeginTextCommandDisplayText('CELL_EMAIL_BCON')
    add_text(text)
    EndTextCommandDisplayText(x, y)
end

local function note(text)
    BeginTextCommandThefeedPost('CELL_EMAIL_BCON')
    add_text(text)
    EndTextCommandThefeedPostTicker(false, true)
end

local function hint(text)
    BeginTextCommandDisplayHelp('CELL_EMAIL_BCON')
    add_text(text)
    EndTextCommandDisplayHelp(0, false, false, -1)
end

-- ---- positions ----
local function at(place, p)                     -- on the map of the game (place without its own model) the height comes from the ground there
    local pl = G.places[place]
    local o = pl.origin
    local v = vector3(o[1] + p[1], o[2] - p[3], o[3] + p[2])
    if not pl.streamed and not pl['in'] then
        local ok, z = GetGroundZFor_3dCoord(v.x, v.y, v.z + 60.0, false)
        if ok then return vector3(v.x, v.y, z), true end
        return v, false
    end
    return v, true
end

local function me() return GetEntityCoords(PlayerPedId()) end
local function close(v, r)
    local p = me()
    return (p.x - v.x) ^ 2 + (p.y - v.y) ^ 2 < r * r and math.abs(p.z - v.z) < 4.0
end

local function model(name)
    local h = GetHashKey(name)
    if not IsModelInCdimage(h) then
        if not told[name] then told[name] = true; note(W.lost:format(name)) end
        return nil
    end
    RequestModel(h)
    local limit = GetGameTimer() + 10000
    while not HasModelLoaded(h) do
        if GetGameTimer() > limit then return nil end
        Wait(10)
    end
    return h
end

-- ---- how they move: only what the game already has, by name. Movements of the project need .ycd files, which katana does not write ----
local ARMS = {      -- words of `weapon` -> the closest one of the game; bows and crossbows do not exist there, so those people use their hands
    { 'facao', 'WEAPON_MACHETE' }, { 'machete', 'WEAPON_MACHETE' }, { 'espada', 'WEAPON_MACHETE' }, { 'katana', 'WEAPON_MACHETE' }, { 'sword', 'WEAPON_MACHETE' }, { 'faca', 'WEAPON_KNIFE' }, { 'knife', 'WEAPON_KNIFE' },
    { 'punhal', 'WEAPON_KNIFE' }, { 'machado', 'WEAPON_HATCHET' }, { 'axe', 'WEAPON_HATCHET' }, { 'taco', 'WEAPON_BAT' }, { 'bat', 'WEAPON_BAT' }, { 'lanca', 'WEAPON_POOLCUE' }, { 'spear', 'WEAPON_POOLCUE' }, { 'staff', 'WEAPON_POOLCUE' },
}
local GESTURES = { { 'gestures@m@standing@casual', 'gesture_hand_down' }, { 'gestures@m@standing@casual', 'gesture_shrug_hard' } }

local function arm(ped, words)
    if not words then return end
    words = words:lower():gsub('ã', 'a'):gsub('ç', 'c')
    for _, a in ipairs(ARMS) do
        if words:find(a[1], 1, true) then
            local h = GetHashKey(a[2])
            if IsWeaponValid(h) then GiveWeaponToPed(ped, h, 1, false, true) end
            return
        end
    end
end

local function gesture(ped, n)
    local g = GESTURES[n % #GESTURES + 1]
    if not ped or not DoesEntityExist(ped) or not DoesAnimDictExist(g[1]) then return end
    RequestAnimDict(g[1])
    local limit = GetGameTimer() + 1000
    while not HasAnimDictLoaded(g[1]) do
        if GetGameTimer() > limit then return end
        Wait(10)
    end
    TaskPlayAnim(ped, g[1], g[2], 4.0, -4.0, 2500, 48, 0.0, false, false, false)      -- 48: upper body, while standing
end

-- ---- people, vehicles and things: made near the player, removed far from him ----
local function make_ped(id, pos, foe)
    local c = G.characters[id]
    local h = model(c.gta)
    if not h then return nil end
    local ped = CreatePed(4, h, pos.x, pos.y, pos.z, (c.yaw or 0) + 0.0, false, false)
    SetModelAsNoLongerNeeded(h)
    SetEntityAsMissionEntity(ped, true, true)
    if foe then
        local life = math.floor(100 + (c.health or 60))      -- the game counts a person as dead below 100
        SetPedMaxHealth(ped, life)
        SetEntityHealth(ped, life)
        SetPedRelationshipGroupHash(ped, GetHashKey('HATES_PLAYER'))
        SetPedCombatAttributes(ped, 46, true)
        SetPedFleeAttributes(ped, 0, false)
        arm(ped, c.weapon)
        TaskCombatPed(ped, PlayerPedId(), 0, 16)
    else
        SetEntityInvincible(ped, true)
        SetBlockingOfNonTemporaryEvents(ped, true)
        if c.role == 'civil' then TaskWanderInArea(ped, pos.x, pos.y, pos.z, 18.0, 4.0, 6.0) else FreezeEntityPosition(ped, true) end
    end
    return ped
end

local function drop(ped) if ped and DoesEntityExist(ped) then DeleteEntity(ped) end end

local step_now, open_missions

local function talked_to(id)                    -- an enemy one also talks to stays where he lives
    for _, m in ipairs(G.missions) do
        if m.giver == id then return true end
        for _, s in ipairs(m.steps) do
            if (s['do'] == 'talk' or s['do'] == 'deliver') and s.who == id then return true end
        end
    end
    return false
end

local function populate()
    local s = step_now()
    for id, c in pairs(G.characters) do
        if id ~= G.player and c.place and c.pos and not G.places[c.place].missing and (c.role ~= 'enemy' or talked_to(id)) then
            local pos, sure = at(c.place, c.pos)
            local fighting = s and s.who == id and (s['do'] == 'defeat' or s['do'] == 'escape')
            local want = sure and not S.beaten[id] and not fighting and close({ x = pos.x, y = pos.y, z = me().z }, cast[id] and FAR or NEAR) and math.abs(me().z - pos.z) < 200
            if want and not (cast[id] and DoesEntityExist(cast[id])) then cast[id] = make_ped(id, pos, false)
            elseif not want and cast[id] then drop(cast[id]); cast[id] = nil end
        end
    end
    for id, v in pairs(G.vehicles) do
        if v.place and v.pos and not G.places[v.place].missing and not (cars[id] and DoesEntityExist(cars[id]) and not IsEntityDead(cars[id])) then
            local pos, sure = at(v.place, v.pos)
            if sure and close(pos, NEAR) then
                drop(cars[id])
                local h = model(v.gta)
                if h then
                    cars[id] = CreateVehicle(h, pos.x, pos.y, pos.z + 0.3, (v.yaw or 0) + 0.0, false, false)
                    SetEntityAsMissionEntity(cars[id], true, true)
                    SetVehicleOnGroundProperly(cars[id])
                    SetModelAsNoLongerNeeded(h)
                end
            end
        end
    end
end

-- ---- story: the same rules as scripts/story.gd of the Godot game ----
step_now = function()
    local m = S.mission and missions[S.mission]
    return m and m.steps[S.step + 1] or nil
end

local function is_open(m)
    if S.done[m.id] or m.id == S.mission then return false end
    local got = 0
    for _, a in ipairs(m.after) do if S.done[a] then got = got + 1 end end
    if #m.after > 0 and ((m.any and got == 0) or (not m.any and got < #m.after)) then return false end
    for _, f in ipairs(m['if'] or {}) do if not S.flags[f] then return false end end
    for _, i in ipairs(m.needs) do if (S.items[i] or 0) < 1 then return false end end
    return true
end

open_missions = function()
    local o = {}
    for _, m in ipairs(G.missions) do if is_open(m) then o[#o + 1] = m end end
    return o
end

local function say(list, done)
    lines, after_lines = {}, done
    for _, l in ipairs(list or {}) do lines[#lines + 1] = l end
    if #lines == 0 then after_lines = nil; done() end
end

local function clear_step()
    for _, f in ipairs(foes) do drop(f) end
    foes, loot = {}, {}
end

local function foe(id, pos) foes[#foes + 1] = make_ped(id, pos, true) end

local function step_place()                     -- what the objective puts in the world, once its place is loaded
    local s = step_now()
    local place = s.place
    if s['do'] == 'survive' then
        if not s.who then return true end
        local p, n = me(), s.count or 3
        for i = 1, n do
            local a = 2 * math.pi * i / n
            foe(s.who, vector3(p.x + math.cos(a) * 14.0, p.y + math.sin(a) * 14.0, p.z))
        end
        return true
    end
    if s['do'] ~= 'defeat' and s['do'] ~= 'escape' then return true end
    local first, sure = at(place, s.pos)
    if not sure or not close(first, 90.0) then return false end
    drop(cast[s.who]); cast[s.who] = nil
    if s['do'] == 'escape' then foe(s.who, first) else for _, q in ipairs(spots) do foe(s.who, (at(place, q))) end end
    return true
end

local placed = false
local step_begin

local function mission_begin(id)
    S.mission, S.step = id, 0
    local m = missions[id]
    note(m.title)
    for _, c in ipairs(G.chapters) do
        if c.id == m.chapter then
            local hour, sky = m.hour or c.hour, m.weather or c.weather
            if hour then NetworkOverrideClockTime(math.floor(hour) % 24, math.floor(hour * 60) % 60, 0) end
            if sky then SetWeatherTypeNowPersist(({ clear = 'CLEAR', cloudy = 'OVERCAST', rain = 'RAIN', fog = 'FOGGY' })[sky]) end
        end
    end
    clock = m.seconds
    say(m.say, step_begin)
end

step_begin = function()
    local s = step_now()
    if not s then return end
    spots, placed, held, choice = {}, false, 0, nil
    for _, p in ipairs(s.spots or {}) do spots[#spots + 1] = p end
    left = s.count or 1
    if s.seconds then clock = s.seconds elseif not missions[S.mission].seconds then clock = nil end
    if s['do'] == 'get' then for _, p in ipairs(spots) do loot[#loot + 1] = { item = s.item, place = s.place, pos = p } end end
    if s['do'] == 'choose' then choice = s
    elseif s['do'] == 'defeat' or s['do'] == 'escape' or s['do'] == 'survive' then say(s.say, function() end) end
end

local function step_done()
    local m, s = missions[S.mission], step_now()
    clear_step()
    if s.seconds then clock = nil end
    S.step = S.step + 1
    if S.step < #m.steps then step_begin(); return end
    S.done[m.id] = true
    S.money = S.money + (m.money or 0)
    local got = {}
    for _, i in ipairs(m.gives) do
        S.items[i] = (S.items[i] or 0) + 1
        got[#got + 1] = G.items[i].name
    end
    S.mission, S.step, clock = nil, 0, nil
    note(W.done:format(m.title))
    if #got > 0 then note(W.got:format(table.concat(got, ', '))) end
    TriggerEvent('katana:mission', GetCurrentResourceName(), m.id, m.money or 0)      -- for other resources: pay real money, log
    save()
end

local function fail()
    local id = S.mission
    local m = missions[id]
    note(W.failed:format(m.title))
    clear_step()
    lines, after_lines, choice = {}, nil, nil
    for _, s in ipairs(m.steps) do
        if s['do'] == 'get' then S.items[s.item] = nil end
        if s['do'] == 'drive' and cars[s.vehicle] then drop(cars[s.vehicle]); cars[s.vehicle] = nil end
    end
    S.mission, S.step, clock = nil, 0, nil
    while IsEntityDead(PlayerPedId()) do Wait(200) end      -- the server decides how one comes back
    Wait(1500)
    mission_begin(id)
end

-- ---- where to go ----
local function where_am_i()                     -- inside a place that is in another one, or outside (nil)
    for id, p in pairs(G.places) do
        if p['in'] and not p.missing and close((at(id, p.spawn)), 120.0) and math.abs(me().z - at(id, p.spawn).z) < 40.0 then return id end
    end
end

local function route(place, pos)                -- the point itself, or the door on the way to it
    local here = where_am_i()
    local inside = G.places[place]['in'] and place or nil
    if here == inside or not G.places[place] then return (at(place, pos)) end
    if here then return (at(here, G.places[here].spawn)) end
    return (at(G.places[inside]['in'], G.places[inside].at))
end

local function target()                         -- position, kind
    local s = step_now()
    if not S.mission then
        for _, m in ipairs(open_missions()) do
            if m.giver then local c = G.characters[m.giver]; return route(c.place, c.pos), 'person' end
            if m.pos then return route(m.place, m.pos), 'spot' end
        end
        return nil
    end
    if s['do'] == 'drive' and not (cars[s.vehicle] and IsPedInVehicle(PlayerPedId(), cars[s.vehicle], false)) then
        local v = G.vehicles[s.vehicle]
        if where_am_i() then return route(v.place, v.pos), 'car' end
        return cars[s.vehicle] and GetEntityCoords(cars[s.vehicle]) or (at(v.place, v.pos)), 'car'
    end
    if s['do'] == 'get' then return loot[1] and route(loot[1].place, loot[1].pos), 'loot' end
    if s['do'] == 'defeat' then
        for _, f in ipairs(foes) do if DoesEntityExist(f) and not IsEntityDead(f) then return GetEntityCoords(f), 'foe' end end
    end
    if s['do'] == 'escape' and placed then return nil end
    if s.pos then return route(s.place, s.pos), 'spot' end
end

local function goal()
    local s = step_now()
    if not s then return nil end
    if s.text then return s.text end
    local who, item = s.who and G.characters[s.who].name, s.item and G.items[s.item].name
    local d = s['do']
    if d == 'go' then return who and W.find:format(who) or W.go:format(s.name or W.spot) end
    if d == 'talk' then return W.talk:format(who) end
    if d == 'get' then return W.get:format(item, (s.count or 1) - left, s.count or 1) end
    if d == 'deliver' then return W.deliver:format(item, who) end
    if d == 'drive' then
        local v = G.vehicles[s.vehicle].name
        return cars[s.vehicle] and IsPedInVehicle(PlayerPedId(), cars[s.vehicle], false) and W.drive:format(v, s.name or W.spot) or W.enter:format(v)
    end
    if d == 'defeat' then return W.defeat:format(who, (s.count or 1) - left, s.count or 1) end
    if d == 'escape' then return W.escape:format(who) end
    if d == 'survive' then return W.survive:format(math.ceil(clock or 0)) end
    return W.choose
end

local function pass(to)                         -- through a door
    DoScreenFadeOut(300)
    Wait(350)
    SetEntityCoords(PlayerPedId(), to.x, to.y, to.z, false, false, false, false)
    Wait(500)
    DoScreenFadeIn(300)
end

local function offer(text)                      -- shows the action; true when the key was pressed
    hint(text)
    return IsControlJustPressed(0, E)
end

local function act()                            -- what the key E does here
    local s = step_now()
    if IsPedInAnyVehicle(PlayerPedId(), false) then return end
    if s and (s['do'] == 'talk' or s['do'] == 'deliver') and close((at(s.place, s.pos)), 2.6) then
        if offer(W.key:format(goal())) then
            if s['do'] == 'deliver' then S.items[s.item] = nil end
            say(s.say, step_done)
        end
        return
    end
    for i, l in ipairs(loot) do
        if close((at(l.place, l.pos)), 1.8) then
            if offer(W.key:format(G.items[l.item].name)) then
                table.remove(loot, i)
                S.items[l.item] = (S.items[l.item] or 0) + 1
                left = left - 1
                if left <= 0 then say(s.say, step_done) end
            end
            return
        end
    end
    if not S.mission then
        for _, m in ipairs(open_missions()) do
            local c = m.giver and G.characters[m.giver]
            if c and close((at(c.place, c.pos)), 2.6) then
                if offer(W.key:format(m.title)) then mission_begin(m.id) end
                return
            end
        end
    end
    for id, p in pairs(G.places) do
        if p['in'] and not p.missing then
            local out, inn = at(p['in'], p.at), at(id, p.spawn)
            if close(out, 1.8) then if offer(W.door:format(p.name)) then pass(inn) end return end
            if close(inn, 1.8) then if offer(W.leave:format(G.places[p['in']].name)) then pass(out) end return end
        end
    end
end

local function rules(dt)
    if not S.mission then
        local list = open_missions()
        for _, m in ipairs(list) do
            if not m.giver and (not m.pos or close((at(m.place, m.pos)), 3.0)) then mission_begin(m.id); return end
        end
        if #list == 0 and not over then over = true; note(W.ended) end
        return
    end
    local s = step_now()
    if IsEntityDead(PlayerPedId()) then fail(); return end
    if clock then
        clock = clock - dt
        if clock <= 0 then
            if s['do'] == 'survive' then clock = nil; step_done() else fail() end
            return
        end
    end
    if not placed then placed = step_place(); return end
    if s['do'] == 'go' and close((at(s.place, s.pos)), IsPedInAnyVehicle(PlayerPedId(), false) and 7.0 or 3.0) then say(s.say, step_done)
    elseif s['do'] == 'drive' and cars[s.vehicle] and IsPedInVehicle(PlayerPedId(), cars[s.vehicle], false) and close((at(s.place, s.pos)), 7.0) then say(s.say, step_done)
    elseif s['do'] == 'defeat' then
        for i = #foes, 1, -1 do
            if not DoesEntityExist(foes[i]) or IsEntityDead(foes[i]) then
                SetEntityAsNoLongerNeeded(foes[i])
                table.remove(foes, i)
                left = left - 1
            end
        end
        if left <= 0 or #foes == 0 then
            if (s.count or 1) == 1 and (G.characters[s.who].count or 1) == 1 then S.beaten[s.who] = true end
            step_done()
        end
    elseif s['do'] == 'escape' then
        local gap = 1e9
        for _, f in ipairs(foes) do if DoesEntityExist(f) then gap = math.min(gap, #(GetEntityCoords(f) - me())) end end
        held = gap > s.distance and held + dt or 0
        if held > 0.5 then step_done() end
    end
end

local function draw()
    local g = goal()
    if g then write(g, 0.5, 0.9, 0.5, true) end
    if clock then write(('%d:%02d'):format(clock // 60, math.floor(clock % 60)), 0.5, 0.03, 0.6, true) end
    local to = target()
    if to then
        if #(to - me()) < 120.0 then DrawMarker(2, to.x, to.y, to.z + 2.2, 0.0, 0.0, 0.0, 0.0, 180.0, 0.0, 0.35, 0.35, 0.35, 255, 205, 90, 210, true, true, 2, false, nil, nil, false) end
        if not blip then
            blip = AddBlipForCoord(to.x, to.y, to.z)
            SetBlipColour(blip, 5)
            SetBlipRoute(blip, true)
        else SetBlipCoords(blip, to.x, to.y, to.z) end
    elseif blip then RemoveBlip(blip); blip = nil end
end

local spoken, turn = nil, 0
local function talk()
    local l = lines[1]
    if l ~= spoken then
        spoken, turn = l, turn + 1
        gesture(cast[l.who], turn)
    end
    local c = l.who == 'player' and G.characters[G.player] or G.characters[l.who]
    write((c and c.name .. ': ' or '') .. l.text, 0.5, 0.82, 0.5, true)
    hint(W.next)
    if IsControlJustPressed(0, E) then
        table.remove(lines, 1)
        if #lines == 0 then local f = after_lines; after_lines = nil; f() end
    end
end

local function choose()
    local s = choice
    write(s.ask, 0.5, 0.66, 0.55, true)
    for i, o in ipairs(s.options) do
        write(('%d. %s'):format(i, o.text), 0.5, 0.67 + 0.04 * i, 0.45, true)
        if IsDisabledControlJustPressed(0, ({ 157, 158, 160, 164 })[i]) then
            choice = nil
            S.flags[o.flag] = true
            say(o.say, step_done)
            return
        end
    end
    for _, k in ipairs({ 157, 158, 160, 164 }) do DisableControlAction(0, k, true) end      -- the same keys change the weapon
end

RegisterCommand('story', function(_, args)
    if args[1] == 'reset' then
        clear_step()
        S, clock, over = fresh(), nil, false
        lines, after_lines, choice = {}, nil, nil
        save()
        note(W.reset)
        return
    end
    local m = S.mission and missions[S.mission] or open_missions()[1]
    note(m and m.title .. (m.text and ': ' .. m.text or '') or W.none)
    note(W.money:format(S.money))
end, false)

AddEventHandler('onResourceStop', function(name)
    if name ~= GetCurrentResourceName() then return end
    clear_step()
    for _, p in pairs(cast) do drop(p) end
    for _, c in pairs(cars) do drop(c) end
    if blip then RemoveBlip(blip) end
end)

CreateThread(function()
    while not NetworkIsSessionStarted() do Wait(200) end
    local kept = GetResourceKvpString(KEY)
    S = kept and json.decode(kept) or fresh()
    for k, v in pairs(fresh()) do if S[k] == nil then S[k] = v end end
    local last, slow = GetGameTimer(), 0
    while true do
        Wait(0)
        local now = GetGameTimer()
        local dt = math.min((now - last) / 1000, 0.25)
        last = now
        if now > slow then slow = now + 700; populate() end
        if #lines > 0 then talk() elseif choice then choose() else act(); if #lines == 0 and not choice then rules(dt) end end
        draw()
    end
end)
