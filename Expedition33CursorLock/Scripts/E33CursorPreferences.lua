local preferences = {}

preferences.title = "Input Settings"
preferences.rows = {
    {id = "CursorLock", label = "Lock cursor to game", default = true},
    {id = "HideCombatCursor", label = "Hide cursor in combat", default = true},
    {id = "BlockCombatMouseMovement", label = "Block combat mouse movement", default = true},
    {id = "RecoverCombatInput", label = "Recover combat inputs", default = true},
}

local function decodeForKeys(contents)
    local first, second = contents:byte(1, 2)
    if first == 255 and second == 254 or first == 254 and second == 255 then
        -- INI section names, keys and boolean values used here are ASCII.
        local littleEndian = first == 255
        return (contents:sub(3):gsub("(.)" .. "(.)", function(a, b)
            local low, high = a, b
            if not littleEndian then
                low, high = b, a
            end
            return high == "\0" and low or "?"
        end))
    end
    return (contents:gsub("^\239\187\191", ""))
end

local function readSections(path)
    local sections = {}
    local file = io.open(path, "rb")
    if not file then
        return sections
    end
    local contents = file:read("*a")
    file:close()
    local current
    for line in decodeForKeys(contents):gmatch("[^\r\n]+") do
        local section = line:match("^%s*%[([^%]]+)%]")
        if section then
            section = section:lower()
            if not sections[section] then
                sections[section] = {}
            end
            current = sections[section]
        elseif current then
            local key, value = line:match("^%s*([%w_]+)%s*=%s*([^;#]*)")
            if key then
                key = key:lower()
                if current[key] == nil then
                    current[key] = value:match("^%s*(.-)%s*$"):gsub("^['\"]", ""):gsub("['\"]$", ""):lower()
                end
            end
        end
    end
    return sections
end

local function asBoolean(value)
    if value == "1" or value == "true" or value == "enabled" or value == "on" then
        return true
    end
    if value == "0" or value == "false" or value == "disabled" or value == "off" then
        return false
    end
    return nil
end

function preferences.read()
    local appdata = os.getenv("LOCALAPPDATA")
    local mod = {}
    if appdata and appdata ~= "" then
        local saved = appdata .. "/Sandfall/Saved/"
        mod = readSections(saved .. "Expedition33CursorLock.ini")
    end
    local state = {}
    local input = mod.input or {}
    for _, row in ipairs(preferences.rows) do
        local value = asBoolean(input[row.id:lower()])
        if value == nil then
            value = row.default
        end
        state[row.id] = value
    end
    return state
end

return preferences
