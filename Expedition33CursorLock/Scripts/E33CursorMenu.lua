local preferences = require("E33CursorPreferences")
local cinzel = require("E33CursorLabels")
local menu = {}
local sharedMenuKey = "Expedition33InputMenuWidget"

local labelScript = package.searchpath("E33CursorLabels", package.path)
local directory = labelScript and labelScript:match("^(.*[/\\])")

local function readFontScale()
    local config = directory and io.open(directory .. "E33Menu.ini", "r")
    if config then
        for line in config:lines() do
            local value = tonumber(line:match("^%s*FontScale%s*=%s*([^;#]+)"))
            if value then
                config:close()
                return math.max(0.80, math.min(1.60, value))
            end
        end
        config:close()
    end
    return 1.30
end

local fontScale = readFontScale()

local function scaled(value)
    return math.floor(value * fontScale + 0.5)
end

local function valid(object)
    return object and object:IsValid()
end

local function later(callback)
    if ExecuteInGameThreadWithDelay then
        ExecuteInGameThreadWithDelay(40, callback)
    else
        ExecuteWithDelay(40, function()
            ExecuteInGameThread(callback)
        end)
    end
end

local function margin(left, top, right, bottom)
    return {Left = scaled(left), Top = scaled(top), Right = scaled(right), Bottom = scaled(bottom)}
end

local function makeWidget(name, outer)
    local class = StaticFindObject("/Script/UMG." .. name)
    assert(valid(class), "UMG class unavailable: " .. name)
    local widget = StaticConstructObject(class, outer, 0, 0, 0, nil, false, false, nil)
    assert(valid(widget), "Unable to create " .. name)
    return widget
end

local function setText(widget, value)
    widget:SetText(FText(value))
end

local function text(parent, value)
    local label = makeWidget("TextBlock", parent)
    setText(label, value)
    pcall(function()
        local font = label.Font
        font.Size = scaled(14)
        label:SetFont(font)
        label:SetWrapTextAt(scaled(270))
    end)
    return label
end

local function labelRenderer(gameInstance, widgetLibrary, log)
    local rendering = StaticFindObject("/Script/Engine.Default__KismetRenderingLibrary")
    local fallbackLogged = false
    local textures = {}

    local function setCinzel(image, value)
        local art = cinzel[value]
        if art and directory and valid(rendering) then
            local ok, painted = pcall(function()
                local texture = textures[value]
                if not valid(texture) then
                    texture = rendering:ImportFileAsTexture2D(gameInstance, directory .. "Cinzel/" .. art.file)
                    if not valid(texture) then
                        return false
                    end
                    textures[value] = texture
                end
                image:SetBrush(widgetLibrary:MakeBrushFromTexture(texture, scaled(art.width), scaled(art.height)))
                return true
            end)
            if ok and painted then
                return true
            end
        end
        if art and not fallbackLogged then
            fallbackLogged = true
            log("Cinzel label textures unavailable. Using Unreal text for affected labels.")
        end
        return false
    end

    local function label(parent, value)
        local image = makeWidget("Image", parent)
        if setCinzel(image, value) then
            image:SetVisibility(4) -- SelfHitTestInvisible
            return image
        end
        return text(parent, value)
    end

    local function status(parent)
        local overlay = makeWidget("Overlay", parent)
        local image = makeWidget("Image", overlay)
        local plain = text(overlay, "")
        overlay:AddChildToOverlay(image):SetHorizontalAlignment(1)
        overlay:AddChildToOverlay(plain):SetHorizontalAlignment(1)
        local function set(value)
            local painted = value ~= "" and setCinzel(image, value)
            overlay:SetVisibility(value == "" and 1 or 4) -- Collapsed when there's no message.
            image:SetVisibility(painted and 4 or 1)
            plain:SetVisibility(not painted and 4 or 1)
            if not painted then
                setText(plain, value)
            end
        end
        set("")
        return overlay, set
    end

    return label, status
end

local function addRow(parent, widget, top, bottom, fill)
    local slot = parent:AddChildToVerticalBox(widget)
    slot:SetPadding(margin(0, top, 0, bottom))
    if not fill then
        slot:SetHorizontalAlignment(1) -- Left
    end
end

local actionBrushes = {
    "UncheckedImage", "UncheckedHoveredImage", "UncheckedPressedImage",
    "CheckedImage", "CheckedHoveredImage", "CheckedPressedImage",
    "UndeterminedImage", "UndeterminedHoveredImage", "UndeterminedPressedImage",
    "BackgroundImage", "BackgroundHoveredImage", "BackgroundPressedImage",
}

local function actionButton(parent, title, label)
    -- Keep the toggle state for dispatch, with text as the only visible artwork.
    local button = makeWidget("CheckBox", parent)
    local style = button.WidgetStyle
    style.CheckBoxType = 1 -- ToggleButton
    style.Padding = margin(3, 2, 3, 2)
    for _, field in ipairs(actionBrushes) do
        pcall(function() style[field].DrawAs = 0 end) -- NoDrawType
    end
    local size = makeWidget("SizeBox", button)
    size:SetMinDesiredWidth(scaled(title == "?" and 24 or 44))
    size:SetMinDesiredHeight(scaled(22))
    local contentSlot = size:SetContent(label(size, title))
    contentSlot:SetHorizontalAlignment(2)
    contentSlot:SetVerticalAlignment(2)
    button:SetContent(size)
    button:SetToolTipText(FText(title == "?" and "Open the mod on GitHub" or title))
    local slot = parent:AddChildToHorizontalBox(button)
    slot:SetPadding(margin(0, 0, title == "?" and 0 or 10, 0))
    return button
end

function menu.create(native, log)
    local active
    local panel

    local function close(restoreInput)
        if not active then
            return
        end
        local current = active
        active = nil
        if current.inViewport then
            pcall(function()
                if valid(current.viewport) and valid(current.root) then
                    current.viewport:RemoveWidget(current.root)
                end
            end)
            if ModRef then
                ModRef:SetSharedVariable(sharedMenuKey, nil)
            end
        end
        if current.inputChanged then
            local ok, reason = pcall(function()
                if valid(current.controller) then
                    if restoreInput then
                        if current.cursorWasVisible then
                            current.widgetLibrary:SetInputMode_GameAndUIEx(current.controller, nil, 0, false, true)
                        else
                            current.widgetLibrary:SetInputMode_GameOnly(current.controller, true)
                        end
                    end
                    current.controller.bShowMouseCursor = current.cursorWasVisible
                end
            end)
            if not ok then
                log("Could not restore game input mode: " .. tostring(reason))
            end
        end
        if native.MenuClosed then
            native.MenuClosed()
        end
    end

    local function update(current)
        if active ~= current then
            return
        end
        local ok, reason = pcall(function()
            if not valid(current.root) or not valid(current.controller) or
                not current.viewport:IsWidgetAdded(current.root) then
                close(false)
                return
            end
            if current.help and current.help:IsChecked() then
                current.help:SetIsChecked(false)
                native.Help()
            end
            if current.logging and current.logging:IsChecked() then
                current.logging:SetIsChecked(false)
                native.Mark()
                current.setStatus("Diagnostic marker recorded.")
            end
            for _, row in ipairs(preferences.rows) do
                local control = current.controls[row.id]
                local checked = control:IsChecked()
                if checked ~= current.state[row.id] then
                    native[(checked and "Enable" or "Disable") .. row.id]()
                    local saved = preferences.read()
                    current.state[row.id] = saved[row.id]
                    control:SetIsChecked(saved[row.id])
                    if saved[row.id] ~= checked then
                        current.setStatus("Could not save setting.")
                    elseif row.gameKey then
                        current.setStatus("Input.ini updated.")
                        if row.id == "NoSmoothing" then
                            pcall(preferences.applySmoothing, saved.smoothing)
                        end
                    else
                        current.setStatus("")
                    end
                end
            end
            if current.done:IsChecked() then
                close(true)
                return
            end
            later(function() update(current) end)
        end)
        if not ok then
            log("Viewport menu update failed: " .. tostring(reason))
            close(true)
        end
    end

    local function createPanel(gameInstance, library)
        local root = makeWidget("Border", gameInstance)
        root:SetBrushColor({R = 0, G = 0, B = 0, A = 1})
        pcall(function() root:SetClipping(1) end) -- ClipToBounds
        root:SetPadding(margin(12, 10, 12, 10))
        local label, statusLabel = labelRenderer(gameInstance, library, log)
        local panelWidth = makeWidget("SizeBox", root)
        panelWidth:SetWidthOverride(scaled(320) - 2 * scaled(12))
        local list = makeWidget("VerticalBox", panelWidth)
        panelWidth:SetContent(list)
        root:SetContent(panelWidth)
        addRow(list, label(list, preferences.title), 0, 6)
        local controls = {}
        for _, row in ipairs(preferences.rows) do
            local control = makeWidget("CheckBox", root)
            control:SetContent(label(control, row.label))
            addRow(list, control, 3, 3)
            controls[row.id] = control
        end
        local actions = makeWidget("HorizontalBox", root)
        local logging = native.Mark and actionButton(actions, "Logging", label)
        local done = actionButton(actions, "Done", label)
        local help
        if native.Help then
            local spacer = makeWidget("Spacer", actions)
            actions:AddChildToHorizontalBox(spacer):SetSize({SizeRule = 1, Value = 1})
            help = actionButton(actions, "?", label)
        end
        addRow(list, actions, 8, 3, true)
        local status, setStatus = statusLabel(list)
        addRow(list, status, 0, 0)

        -- The viewport tracks a plain UWidget weakly. Keep one reusable panel
        -- alive through the GameInstance's normal GC reference list.
        local references = gameInstance.ReferencedObjects
        assert(references and references:IsValid(), "GameInstance widget references unavailable")
        references[#references + 1] = root
        return {root = root, controls = controls, logging = logging, done = done,
                help = help, setStatus = setStatus, owner = gameInstance:GetAddress()}
    end

    local function open()
        local helper = require("UEHelpers")
        local controller = helper.GetPlayerController()
        local gameInstance = helper.GetGameInstance()
        local viewport = FindFirstOf("GameViewportSubsystem")
        local library = StaticFindObject("/Script/UMG.Default__WidgetBlueprintLibrary")
        assert(valid(controller) and valid(gameInstance) and valid(viewport) and valid(library),
               "Game viewport or local controller unavailable")
        local otherMenu = ModRef and ModRef:GetSharedVariable(sharedMenuKey)
        if valid(otherMenu) and viewport:IsWidgetAdded(otherMenu) then
            return
        end

        if not panel or not valid(panel.root) or panel.owner ~= gameInstance:GetAddress() then
            panel = createPanel(gameInstance, library)
        end
        local current = {
            root = panel.root, controls = panel.controls, logging = panel.logging,
            done = panel.done, help = panel.help, setStatus = panel.setStatus, controller = controller,
            viewport = viewport, widgetLibrary = library, state = preferences.read(),
            cursorWasVisible = controller.bShowMouseCursor,
        }
        current.done:SetIsChecked(false)
        if current.logging then
            current.logging:SetIsChecked(false)
        end
        if current.help then
            current.help:SetIsChecked(false)
        end
        current.setStatus("")
        for _, row in ipairs(preferences.rows) do
            current.controls[row.id]:SetIsChecked(current.state[row.id])
        end
        active = current

        local corner = {X = 1, Y = 0}
        local slot = {
            Anchors = {Minimum = corner, Maximum = corner},
            Alignment = corner,
            -- A zero size makes the viewport slot use the widget's desired size.
            Offsets = {Left = -16, Top = 16, Right = 0, Bottom = 0},
            ZOrder = 10000,
            bAutoRemoveOnWorldRemoved = true,
        }
        assert(viewport:AddWidget(current.root, slot), "Unreal did not add the settings widget to the viewport")
        current.inViewport = true
        if ModRef then
            ModRef:SetSharedVariable(sharedMenuKey, current.root)
        end
        if native.MenuOpened then
            native.MenuOpened()
        end
        current.inputChanged = true
        controller.bShowMouseCursor = true
        library:SetInputMode_UIOnlyEx(controller, nil, 0, true)
        later(function() update(current) end)
        log(preferences.title .. " opened in the game viewport.")
    end

    local function toggle()
        if active then
            close(true)
            return
        end
        local ok, reason = pcall(open)
        if not ok then
            close(true)
            log("Viewport menu unavailable: " .. tostring(reason))
            if native.Menu then
                native.Menu()
            end
        end
    end

    return {Toggle = toggle, Close = close, IsOpen = function() return active ~= nil end}
end

return menu
