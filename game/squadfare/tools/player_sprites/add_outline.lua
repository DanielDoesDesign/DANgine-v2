-- add_outline.lua
-- Lives in Aseprite's scripts folder (%APPDATA%\Aseprite\scripts\).
-- Run via File > Scripts > add_outline.
--
-- Adds a 1px black outline to every cel in the currently active sprite.
-- All changes are wrapped in a single transaction (one Ctrl+Z to undo).
--
-- Note: outline pixels at the image edge will be clipped.
-- Ensure sprites have 1px of empty padding around the character.

local sprite = app.activeSprite
if not sprite then
    app.alert{ title = "Error", text = "No sprite is open.\nOpen a .aseprite file first." }
    return
end

-- ── Confirmation dialog ───────────────────────────────────────────────────────
local filename = app.fs.fileName(sprite.filename)

local dlg = Dialog("Add Outline")
dlg:label{ text = "Add 1px black outline to all cels in:" }
dlg:label{ text = "  " .. filename }
dlg:separator{}
dlg:button{ id = "run",    text = "Run",    focus = true }
dlg:button{ id = "cancel", text = "Cancel" }
dlg:show()

if not dlg.data.run then return end

-- ── Outline logic ─────────────────────────────────────────────────────────────
local black = app.pixelColor.rgba(0, 0, 0, 255)

app.transaction(function()
    for _, layer in ipairs(sprite.layers) do
        for _, frame in ipairs(sprite.frames) do
            local cel = layer:cel(frame.frameNumber)
            if cel then
                local src = cel.image
                local w   = src.width
                local h   = src.height
                local dst = Image(w, h, src.colorMode)

                -- Pass 1: stamp black on transparent neighbours of opaque pixels
                for px, py, pc in src:pixels() do
                    if app.pixelColor.rgbaA(pc) > 0 then
                        local neighbours = { {px-1, py}, {px+1, py}, {px, py-1}, {px, py+1} }
                        for _, nb in ipairs(neighbours) do
                            local nx, ny = nb[1], nb[2]
                            if nx >= 0 and ny >= 0 and nx < w and ny < h then
                                if app.pixelColor.rgbaA(src:getPixel(nx, ny)) == 0 then
                                    dst:drawPixel(nx, ny, black)
                                end
                            end
                        end
                    end
                end

                -- Pass 2: paint original pixels on top of the outline
                dst:drawImage(src, Point(0, 0))

                cel.image = dst
            end
        end
    end
end)

app.alert{ title = "Done", text = "Outline added to all cels in:\n" .. filename }
