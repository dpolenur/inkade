local page = require("paper")
local mines, opened, flags = {}, {}, {}
local x, y, cleared, marked = 3, 3, 0, 0
local result

local size = math.min(55, (page.width - 40) // 8)

local function neighbors(cell, visit)
  local col, row = (cell - 1) % 8, (cell - 1) // 8
  for r = math.max(0, row - 1), math.min(7, row + 1) do
    for c = math.max(0, col - 1), math.min(7, col + 1) do
      local index = r * 8 + c + 1
      if index ~= cell then visit(index) end
    end
  end
end

local function plant(first)
  local safe = {[first] = true}
  neighbors(first, function(i) safe[i] = true end)
  local choices = {}
  for i = 1, 64 do
    if not safe[i] then choices[#choices + 1] = i end
  end
  for i = 1, 10 do
    mines[table.remove(choices, math.random(#choices))] = true
  end
end

local function uncover(first)
  if cleared == 0 then plant(first) end
  if mines[first] then
    result = "Mine hit"
    return
  end
  local pending = {first}
  while #pending > 0 do
    local cell = table.remove(pending)
    if not opened[cell] and not flags[cell] then
      local count = 0
      neighbors(cell, function(i) if mines[i] then count = count + 1 end end)
      opened[cell] = count
      cleared = cleared + 1
      if count == 0 then
        neighbors(cell, function(i) if not opened[i] then pending[#pending + 1] = i end end)
      end
    end
  end
  if cleared == 54 then result = "Survey complete" end
end

function ink.init()
  math.randomseed(ink.sys.millis(), os.time())
  print("Mine Atlas ready")
end

local function selectCell()
  local i = y * 8 + x + 1
  if result then
    mines, opened, flags = {}, {}, {}
    cleared, marked, result = 0, 0, nil
  elseif flags[i] then
    flags[i], marked = nil, marked - 1
  elseif not opened[i] then
    local choice = cleared == 0 and 1 or ink.ui.menu("Survey square", {"Reveal", "Mark mine"})
    if choice == 1 then
      uncover(i)
    elseif choice == 2 and marked < 10 then
      flags[i], marked = true, marked + 1
    end
  end
end

function ink.buttonDown(key, repeated)
  if key == "confirm" and not repeated then selectCell()
  elseif key == "left" then x = (x + 7) % 8
  elseif key == "right" then x = (x + 1) % 8
  elseif key == "up" then y = (y + 7) % 8
  elseif key == "down" then y = (y + 1) % 8
  else return end
  page.dirty = true
end

function ink.touchTap(tx, ty)
  local col, row = (tx - 20) // size, (ty - 150) // size
  if col >= 0 and col < 8 and row >= 0 and row < 8 then
    x, y = col, row
    ink.buttonDown("confirm", false)
  end
end

function ink.draw(g)
  if not page.dirty then return end
  page.start("Mine Atlas", result or ("Cleared " .. cleared .. "/54     Flags " .. marked .. "/10"))
  for i = 1, 64 do
    local col, row = (i - 1) % 8, (i - 1) // 8
    local left, top = 20 + col * size, 150 + row * size
    local covered = not opened[i]
    local selected = col == x and row == y
    g.rect(left + 2, top + 2, size - 4, size - 4, 0, selected)
    if covered then
      g.rect(left + 7, top + 7, size - 14, size - 14, selected and 15 or 0, false)
    end
    local label = result and mines[i] and "*" or flags[i] and "F" or
                  opened[i] and opened[i] > 0 and tostring(opened[i]) or ""
    page.center(left + size // 2, top + size // 2, label, "ui", selected and 15 or 0)
  end
  g.text(22, 620, "A number counts adjacent mines.", "ui", 0)
  page.finish(result and "Confirm   New survey" or "Confirm   Reveal / flag / unflag", "Arrows   Move       Back   Exit")
end
