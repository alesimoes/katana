-- Joga a historia de um recurso FiveM gerado, com natives de mentira: texlua fivem_mock.lua <pasta do recurso> <opcao em cada escolha>
-- O "jogador" so ve o que o cliente mostra: vai para onde a marca (DrawMarker/blip) aponta, aperta E quando ha um aviso e escolhe pelo numero.
local dir, pick = arg[1], tonumber(arg[2] or 1)
local V = {}
V.__index = V
V.__sub = function(a, b) return vector3(a.x - b.x, a.y - b.y, a.z - b.z) end
V.__len = function(a) return math.sqrt(a.x ^ 2 + a.y ^ 2 + a.z ^ 2) end
function vector3(x, y, z) return setmetatable({ x = x, y = y, z = z }, V) end
local now, ents, nextid, pressed, mark, helped, notes, threads, kvp, cmds = 0, {}, 1, {}, nil, nil, {}, {}, {}, {}
local buf, shown = '', {}
local function ent(kind, x, y, z) nextid = nextid + 1; ents[nextid] = { kind = kind, pos = vector3(x, y, z), hp = 200 }; return nextid end
local me = ent('player', 0, 0, 0)
local env = {}
local quiet = { 'SetTextFont', 'SetTextScale', 'SetTextColour', 'SetTextOutline', 'SetTextCentre', 'SetTextWrap', 'RequestModel', 'SetModelAsNoLongerNeeded', 'SetEntityAsMissionEntity', 'SetPedMaxHealth', 'SetPedRelationshipGroupHash',
    'SetPedCombatAttributes', 'SetPedFleeAttributes', 'SetEntityInvincible', 'SetBlockingOfNonTemporaryEvents', 'TaskWanderInArea', 'FreezeEntityPosition', 'SetVehicleOnGroundProperly', 'NetworkOverrideClockTime', 'SetWeatherTypeNowPersist',
    'SetEntityAsNoLongerNeeded', 'SetBlipColour', 'SetBlipRoute', 'RequestAnimDict', 'TaskPlayAnim', 'GiveWeaponToPed', 'DisableControlAction', 'TriggerEvent' }
for _, n in ipairs(quiet) do _G[n] = function() end end
function GetCurrentResourceName() return 'story' end
function GetGameTimer() return now end
function Wait(ms) coroutine.yield(ms) end
function CreateThread(f) threads[#threads + 1] = { co = coroutine.create(f), at = 0 } end
function PlayerPedId() return me end
function GetEntityCoords(e) return assert(ents[e], 'entity is gone').pos end
function SetEntityCoords(e, x, y, z) ents[e].pos = vector3(x, y, z) end
function GetGroundZFor_3dCoord() return true, 30.0 end
function GetHashKey(s) return s end
function IsModelInCdimage() return true end
function HasModelLoaded() return true end
function IsWeaponValid() return true end
function DoesAnimDictExist() return true end
function HasAnimDictLoaded() return true end
function CreatePed(_, _, x, y, z) return ent('ped', x, y, z) end
function CreateVehicle(_, x, y, z) return ent('car', x, y, z) end
function TaskCombatPed(p) ents[p].foe = true end
function SetEntityHealth(e, n) ents[e].hp = n end
function DoesEntityExist(e) return ents[e] ~= nil end
function DeleteEntity(e) ents[e] = nil end
function IsEntityDead(e) return ents[e].hp < 100 end
function IsPedInVehicle(p, c) return ents[p].car == c end
function IsPedInAnyVehicle(p) return ents[p].car ~= nil end
function NetworkIsSessionStarted() return true end
function GetResourceKvpString(k) return kvp[k] end
function SetResourceKvp(k, v) kvp[k] = v end
local dark = false      -- passando por uma porta
function DoScreenFadeOut() dark = true end
function DoScreenFadeIn() dark = false end
json = { encode = function(t) return t end, decode = function(t) return t end }
function RegisterCommand(n, f) cmds[n] = f end
function AddEventHandler() end
local function begin(tag) assert(tag == 'CELL_EMAIL_BCON'); buf = '' end
BeginTextCommandDisplayText, BeginTextCommandThefeedPost, BeginTextCommandDisplayHelp = begin, begin, begin
function AddTextComponentSubstringPlayerName(s) assert(#s <= 99); assert(utf8.len(s), 'a letter was cut'); buf = buf .. s end
function EndTextCommandDisplayText() shown[#shown + 1] = buf end
function EndTextCommandThefeedPostTicker() notes[#notes + 1] = buf; print('note: ' .. buf) end
function EndTextCommandDisplayHelp() helped = buf end
function IsControlJustPressed(_, k) local p = pressed[k]; pressed[k] = nil; return p == true end
IsDisabledControlJustPressed = IsControlJustPressed
function AddBlipForCoord(x, y, z) mark = vector3(x, y, z); return 1 end
function SetBlipCoords(_, x, y, z) mark = vector3(x, y, z) end
function RemoveBlip() mark = nil end
function DrawMarker() end

dofile(dir .. '/config.lua')
local start = Game.places[Game.place]
ents[me].pos = vector3(start.origin[1] + start.spawn[1], start.origin[2] - start.spawn[3], start.origin[3] + start.spawn[2])
dofile(dir .. '/client.lua')
local keys = { 157, 158, 160, 164 }
for frame = 1, 60000 do
    now = now + 50
    shown, helped, pressed = {}, nil, pressed
    for _, t in ipairs(threads) do
        if t.at <= now then
            local ok, ms = coroutine.resume(t.co)
            if not ok then print('ERROR: ' .. debug.traceback(t.co, ms)); os.exit(1) end
            t.at = now + (ms or 0)
        end
    end
    pressed = {}
    local p, goal = ents[me], table.concat(shown, ' | ')
    if frame % 4 == 0 and not dark then
        local there = not mark or #(mark - p.pos) < 0.5      -- primeiro chega na marca, depois aperta
        pressed[38] = (helped ~= nil and there) or nil
        for i, k in ipairs(keys) do if i == pick then pressed[k] = true end end
        local fight = false
        for _, e in pairs(ents) do if e.foe and e.hp >= 100 then fight = true; if #(e.pos - p.pos) < 100 and not goal:find('Fuja') and not goal:find('Escape') then e.hp = 0; break end end end
        if (goal:find('Fuja') or goal:find('Escape')) and not mark and fight then p.pos = p.pos - vector3(-3, 0, 0)
        elseif mark and not there then
            local boarded = false
            for id, e in pairs(ents) do if e.kind == 'car' and #(e.pos - mark) < 0.1 and not p.car then p.car = id; p.pos = e.pos; boarded = true end end
            if not boarded then p.pos = mark; if p.car then ents[p.car].pos = mark end end
        end
        if p.car and not goal:find('Leve') and not goal:find('Drive') and not goal:find('Entre em') and not goal:find('Get in') then p.car = nil end
    end
    for _, n in ipairs(notes) do
        if n:find('terminou') or n:find('is over') then
            local n_done = 0
            for _ in pairs(select(2, next(kvp)).done) do n_done = n_done + 1 end
            cmds.story(nil, {}); cmds.story(nil, { 'reset' })
            print('story over after ' .. n_done .. ' missions')
            os.exit(0)
        end
    end
end
print('ERROR: the story did not end; last text: ' .. table.concat(shown, ' | '))
os.exit(1)
