local temp = os.getenv("TEMP")
if not temp or temp == "" then
    temp = os.getenv("TMP")
end
local logPath = temp and temp ~= "" and (temp .. "/Expedition33CursorLock.log")

local function log(message, mode)
    local line = "[Expedition33CursorLock] " .. tostring(message)
    print(line .. "\n")

    if logPath then
        local file, reason = io.open(logPath, mode or "ab")
        if file then
            file:write(os.date("%H:%M:%S"), " ", line, "\r\n")
            file:close()
        elseif mode == "wb" then
            print("[Expedition33CursorLock] Could not open diagnostic log: " .. tostring(reason) .. "\n")
        end
    end
end

log(os.date("%Y-%m-%d") .. " diagnostic build: Lua entry point reached.", "wb")
local cursorDll, searchError = package.searchpath("E33CursorGuard", package.cpath)
if not cursorDll then
    log("DLL lookup failed: " .. tostring(searchError))
    return
end

local start, startError = package.loadlib(cursorDll, "luaopen_E33CursorGuard")
local toggle, toggleError = package.loadlib(cursorDll, "luaopen_E33CursorGuardToggle")
local mark, markError = package.loadlib(cursorDll, "luaopen_E33CursorGuardMark")
if not (start and toggle and mark) then
    log("DLL load failed: " .. tostring(startError or toggleError or markError))
    return
end

log("Native DLL loaded. Starting cursor guard.")
start()
local modifiers = {ModifierKey.CONTROL, ModifierKey.ALT}
RegisterKeyBind(Key.F8, modifiers, function()
    log("Ctrl+Alt+F8: toggle requested.")
    toggle()
end)
RegisterKeyBind(Key.F7, modifiers, function()
    log("Ctrl+Alt+F7: diagnostic marker requested.")
    mark()
end)
log("Hotkeys registered. Ctrl+Alt+F7 marks the log. Ctrl+Alt+F8 toggles confinement.")
