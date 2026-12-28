-- build_aseprite.lua
-- Lives in Aseprite's scripts folder (%APPDATA%\Aseprite\scripts\).
-- Run via File > Scripts > build_aseprite.
--
-- Shows a dialog to browse to any PNG in the target action folder,
-- then builds a layered .aseprite file from the exported frames.
--
-- Expected folder structure:
--   {ActionName}/
--     {ActionName}_1_s_000.png ... {ActionName}_8_sw_NNN.png
--
-- Output: {ActionName}/{ActionName}.aseprite
--   8 layers (1_s top → 8_sw bottom), N frames

local DIRECTIONS = { "1_s", "2_se", "3_e", "4_ne", "5_n", "6_nw", "7_w", "8_sw" }

-- ── Dialog ────────────────────────────────────────────────────────────────────
local dlg = Dialog("Build Aseprite File")

dlg:file{
    id       = "picked_file",
    label    = "Browse:",
    open     = true,
    filetypes = { "png" },
    onchange = function()
        local f = dlg.data.picked_file
        if f and f ~= "" then
            dlg:modify{ id = "folder_path", text = app.fs.filePath(f) }
        end
    end
}

dlg:entry{
    id    = "folder_path",
    label = "Folder:",
    text  = ""
}

dlg:button{ id = "build",  text = "Build",  focus = true }
dlg:button{ id = "cancel", text = "Cancel" }

dlg:show()

if not dlg.data.build then return end

local folder = dlg.data.folder_path
if not folder or folder == "" then
    app.alert{ title = "Error", text = "No folder specified." }
    return
end

-- Normalise separators
folder = folder:gsub("\\", "/")
-- Strip trailing slash
folder = folder:gsub("/$", "")

-- ── Derive action name ────────────────────────────────────────────────────────
local action_name = app.fs.fileName(folder)

-- ── Count frames for direction 1_s ───────────────────────────────────────────
local files = app.fs.listFiles(folder)
local frame_files = {}
for _, f in ipairs(files) do
    local prefix = action_name .. "_1_s_"
    if f:sub(1, #prefix) == prefix and f:sub(-4) == ".png" then
        table.insert(frame_files, f)
    end
end
table.sort(frame_files)

local frame_count = #frame_files
if frame_count == 0 then
    app.alert{
        title = "Error",
        text  = "No frames found matching:\n" .. action_name .. "_1_s_*.png\n\nCheck the folder path."
    }
    return
end

-- ── Canvas size from first image ─────────────────────────────────────────────
local first_path = folder .. "/" .. frame_files[1]
local probe = Image{ fromFile = first_path }
local canvas_w = probe.width
local canvas_h = probe.height

-- ── Build sprite ──────────────────────────────────────────────────────────────
local sprite = Sprite(canvas_w, canvas_h)

for i = 2, frame_count do
    sprite:newFrame()
end

-- Remember the default layer Aseprite creates so we can delete it later
local default_layers = {}
for _, layer in ipairs(sprite.layers) do
    table.insert(default_layers, layer)
end

-- Add layers in reverse so final order top→bottom is 1_s→8_sw
for i = #DIRECTIONS, 1, -1 do
    local dir   = DIRECTIONS[i]
    local layer = sprite:newLayer()
    layer.name  = dir

    for frame_idx = 1, frame_count do
        local frame_str = string.format("%03d", frame_idx - 1)
        local filename  = action_name .. "_" .. dir .. "_" .. frame_str .. ".png"
        local filepath  = folder .. "/" .. filename

        if app.fs.isFile(filepath) then
            local img = Image{ fromFile = filepath }
            sprite:newCel(layer, frame_idx, img, Point(0, 0))
        else
            app.alert{ title = "Warning", text = "Missing file:\n" .. filename }
        end
    end
end

-- Remove the original default layer(s)
for _, old_layer in ipairs(default_layers) do
    sprite:deleteLayer(old_layer)
end

-- ── Save ──────────────────────────────────────────────────────────────────────
local out_path = folder .. "/" .. action_name .. ".aseprite"
sprite:saveAs(out_path)

app.alert{
    title = "Done",
    text  = "Saved: " .. action_name .. ".aseprite\n"
         .. #DIRECTIONS .. " layers, " .. frame_count .. " frames."
}
