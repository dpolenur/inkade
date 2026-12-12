-- Shared page furniture, packaged locally in each Lua cartridge.
local gfx = ink.gfx
local width, height = ink.display.size()
local paper = {width = width, height = height, dirty = true}

function paper.start(title, subtitle)
  paper.dirty = false
  gfx.clear(15)
  gfx.text(22, 22, title, "large", 0)
  gfx.text(22, 68, subtitle, "ui", 0)
  gfx.rect(22, 110, width - 44, 2, 0, true)
end

function paper.center(x, y, text, font, color)
  local w, h = gfx.measureText(text, font)
  gfx.text(x - w // 2, y - h // 2, text, font, color)
end

function paper.paragraph(text, top, font)
  local line = ""
  local function drawLine()
    gfx.text(26, top, line, font, 0)
    top = top + 40
    line = ""
  end
  for word in text:gmatch("%S+") do
    if line ~= "" and gfx.measureText(line .. " " .. word, font) > width - 52 then drawLine() end
    if line ~= "" then line = line .. " " end
    for _, code in utf8.codes(word) do
      local char = utf8.char(code)
      if gfx.measureText(line .. char, font) > width - 52 then drawLine() end
      line = line .. char
    end
  end
  drawLine()
end

function paper.finish(first, second)
  gfx.rect(22, height - 104, width - 44, 2, 0, true)
  gfx.text(22, height - 84, first, "ui", 0)
  gfx.text(22, height - 48, second, "ui", 0)
  ink.display.flush("fast")
end

function ink.buttonUp(key)
  if key == "back" then ink.sys.exit() end
end

return paper
