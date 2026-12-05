local temp = os.getenv("TEMP")
if not temp or temp == "" then
    temp = os.getenv("TMP")
end
local logPath = temp and temp ~= "" and (temp .. "/Expedition33CursorLock.log")

local function log(message, mode)
    local line = "[Expedition33CursorLock] " .. tostring(message)
    print(line .. "\n")
    if not logPath then
        return
    end
    local file, reason = io.open(logPath, mode or "ab")
    if file then
        file:write(os.date("%H:%M:%S"), " ", line, "\r\n")
        file:close()
    elseif mode == "wb" then
        print("[Expedition33CursorLock] Could not open diagnostic log: " .. tostring(reason) .. "\n")
    end
end

log(os.date("%Y-%m-%d") .. " camera recovery build: Lua entry point reached.", "wb")
local cursorDll, searchError = package.searchpath("E33CursorGuard", package.cpath)
if not cursorDll then
    log("DLL lookup failed: " .. tostring(searchError))
    return
end

local preferences = require("E33CursorPreferences")
local entries = {"", "Menu", "Mark", "Help", "BeginSequence", "EndSequence", "MenuOpened", "MenuClosed"}
for _, option in ipairs(preferences.rows) do
    entries[#entries + 1] = "Enable" .. option.id
    entries[#entries + 1] = "Disable" .. option.id
end
local native = {}
for _, entry in ipairs(entries) do
    local callback, reason = package.loadlib(cursorDll, "luaopen_E33CursorGuard" .. entry)
    if not callback then
        log("DLL load failed: " .. tostring(reason))
        return
    end
    native[entry == "" and "Start" or entry] = callback
end

native.Start()
native.EndSequence()
native.MenuClosed()

local menu = require("E33CursorMenu").create(native, log)
local modifiers = {ModifierKey.CONTROL, ModifierKey.ALT}
RegisterKeyBind(Key.F8, modifiers, function()
    local ok, reason = pcall(ExecuteInGameThread, menu.Toggle)
    if not ok then
        log("Could not schedule the viewport menu: " .. tostring(reason))
        native.Menu()
    end
end)
RegisterKeyBind(Key.ESCAPE, function()
    if menu.IsOpen() then
        ExecuteInGameThread(function() menu.Close(true) end)
    end
end)
log("Ctrl+Alt+F8 opens Input Settings. Ctrl+Alt+F6 restores the gameplay camera.")

local battleListener = "/Game/Gameplay/BP_BattleListener.BP_BattleListener_C"
local battleCharacter = "/Game/jRPGTemplate/Blueprints/Basics/BP_jRPG_Character_Battle_Base.BP_jRPG_Character_Battle_Base_C"

local active = {}
local activeCount = 0
local sequenceHooksReady = false
local battleRevision = 0

local camera = require("E33CameraRecovery").create(log, native.Mark, function()
    local otherMenu = ModRef and ModRef:GetSharedVariable("Expedition33InputMenuWidget")
    local viewport = otherMenu and otherMenu:IsValid() and FindFirstOf("GameViewportSubsystem")
    return activeCount == 0 and not menu.IsOpen() and
           not (viewport and viewport:IsValid() and viewport:IsWidgetAdded(otherMenu))
end)
RegisterKeyBind(Key.F6, modifiers, function()
    ExecuteInGameThread(camera.Recover)
end)

local function clearBattle()
    battleRevision = battleRevision + 1
    active = {}
    activeCount = 0
    native.EndSequence()
end

local function battleFinished()
    clearBattle()
    local revision = battleRevision
    local function observeAfterBattle()
        if revision == battleRevision and activeCount == 0 then
            camera.Observe("after battle")
        end
    end
    if ExecuteInGameThreadWithDelay then
        ExecuteInGameThreadWithDelay(250, observeAfterBattle)
    else
        ExecuteWithDelay(250, function() ExecuteInGameThread(observeAfterBattle) end)
    end
end

local function characterId(context)
    local object = context:get()
    return object and object:IsValid() and object:GetAddress()
end

local function sequenceStart(context)
    if not sequenceHooksReady then
        return
    end
    local id = characterId(context)
    if not id or active[id] then
        return
    end
    active[id] = true
    activeCount = activeCount + 1
    if activeCount == 1 then
        native.BeginSequence()
    end
end

local function sequenceEnd(context)
    local id = characterId(context)
    if not id or not active[id] then
        return
    end
    active[id] = nil
    activeCount = activeCount - 1
    if activeCount == 0 then
        native.EndSequence()
    end
end

local hooks = {
    {path = battleListener .. ":BPI_OnBattleStart", callback = clearBattle},
    {path = battleListener .. ":OnBattleStop", callback = battleFinished},
    {path = battleCharacter .. ":OnBattleSequenceStarts", callback = sequenceStart},
    {path = battleCharacter .. ":OnBattleSequenceFinished", callback = sequenceEnd},
}
local function registerBattleHooks()
    local missing = 0
    for _, hook in ipairs(hooks) do
        if not hook.registered then
            local target = StaticFindObject(hook.path)
            if target and target:IsValid() then
                local ok, result = pcall(RegisterHook, hook.path, hook.callback)
                if ok then
                    hook.registered = true
                    log("Hooked " .. hook.path)
                elseif not hook.warned then
                    hook.warned = true
                    log("Unable to hook " .. hook.path .. ": " .. tostring(result))
                end
            end
            if not hook.registered then
                missing = missing + 1
            end
        end
    end
    sequenceHooksReady = hooks[3].registered and hooks[4].registered
    return missing
end

local function onTravel()
    menu.Close(false)
    clearBattle()
    registerBattleHooks()
end

local restart = "/Script/Engine.PlayerController:ClientRestart"
local ok, reason = pcall(RegisterHook, restart, function() end, onTravel)
if not ok then
    log("Could not register ClientRestart: " .. tostring(reason))
end
if RegisterLoadMapPostHook then
    local mapOK, mapError = pcall(RegisterLoadMapPostHook, onTravel)
    if not mapOK then
        log("Could not register map-load reset: " .. tostring(mapError))
    end
end

if registerBattleHooks() > 0 then
    -- Battle Blueprints may load after UE4SS initializes Lua.
    local function retry()
        if registerBattleHooks() == 0 then
            return
        end
        if ExecuteInGameThreadWithDelay then
            ExecuteInGameThreadWithDelay(2000, retry)
        else
            ExecuteWithDelay(2000, function()
                ExecuteInGameThread(retry)
            end)
        end
    end
    local scheduled, scheduleError = pcall(retry)
    if not scheduled then
        log("Could not schedule battle hook retry: " .. tostring(scheduleError))
    end
end
