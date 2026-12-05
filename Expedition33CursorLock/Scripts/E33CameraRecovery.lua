local camera = {}

local function valid(object)
    return object and object:IsValid()
end

local function queryBoolean(controller, name)
    local ok, value = pcall(function() return controller[name](controller) end)
    if ok and type(value) == "boolean" then
        return value
    end
    return nil
end

local function readState(controller)
    return ("cursor=%s look_ignored=%s move_ignored=%s pawn=%s"):format(
        tostring(controller.bShowMouseCursor),
        tostring(queryBoolean(controller, "IsLookInputIgnored")),
        tostring(queryBoolean(controller, "IsMoveInputIgnored")),
        tostring(not not valid(controller.Pawn)))
end

function camera.create(log, mark, canRecover)
    local function getController()
        return require("UEHelpers").GetPlayerController()
    end

    local function observe(label)
        local ok, state = pcall(function()
            local controller = getController()
            return valid(controller) and readState(controller) or "controller unavailable"
        end)
        log("Camera " .. label .. ": " .. (ok and state or "unavailable (" .. tostring(state) .. ")"))
        mark()
    end

    local function recover()
        if not canRecover() then
            log("Camera recovery skipped while a timed sequence or mod settings menu is active.")
            return
        end
        local ok, reason = pcall(function()
            local controller = getController()
            local library = StaticFindObject("/Script/UMG.Default__WidgetBlueprintLibrary")
            assert(valid(controller) and valid(controller.Pawn) and valid(library),
                   "The local player or viewport is unavailable.")

            log("Camera before manual recovery: " .. readState(controller))
            library:SetInputMode_GameOnly(controller, true)
            controller.bShowMouseCursor = false
            if queryBoolean(controller, "IsLookInputIgnored") == true then
                local reset, resetError = pcall(function() controller:ResetIgnoreLookInput() end)
                if not reset then
                    log("Could not clear the look-input lock: " .. tostring(resetError))
                end
            end
            log("Camera after manual recovery: " .. readState(controller))
        end)
        if not ok then
            log("Camera recovery failed: " .. tostring(reason))
        end
        mark()
    end

    return {Observe = observe, Recover = recover}
end

return camera
