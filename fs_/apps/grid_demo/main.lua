-- Ink Grid Demo: Reference button-first Inkade Lua app

local COLS = 8
local ROWS = 8
local board = {}
local cx, cy = 1, 1
local penShade = 0
local player = "PLAYER"
local needsRedraw = true
local flushMode = "fast"

local function saveBoard()
  local chars = {}
  for r = 1, ROWS do
    for c = 1, COLS do
      local v = board[r][c]
      chars[#chars + 1] = string.format("%x", v)
    end
  end
  ink.storage.kvSet("board", table.concat(chars))
  ink.storage.kvSet("player", player)
  ink.storage.kvSet("cx", tostring(cx))
  ink.storage.kvSet("cy", tostring(cy))
end

local function loadBoard()
  for r = 1, ROWS do
    board[r] = {}
    for c = 1, COLS do
      board[r][c] = 15
    end
  end
  local saved = ink.storage.kvGet("board")
  if saved and #saved == COLS * ROWS then
    local idx = 1
    for r = 1, ROWS do
      for c = 1, COLS do
        local v = tonumber(saved:sub(idx, idx), 16)
        board[r][c] = v or 15
        idx = idx + 1
      end
    end
  end
  local p = ink.storage.kvGet("player")
  if p and #p > 0 then player = p end
  cx = tonumber(ink.storage.kvGet("cx")) or 1
  cy = tonumber(ink.storage.kvGet("cy")) or 1
  if cx < 1 or cx > COLS then cx = 1 end
  if cy < 1 or cy > ROWS then cy = 1 end
end

local function clearBoard()
  for r = 1, ROWS do
    for c = 1, COLS do
      board[r][c] = 15
    end
  end
  saveBoard()
  needsRedraw = true
end

local function openAppMenu()
  local choice = ink.ui.menu("Grid Demo Options", {
    "Pencil: Black",
    "Pencil: Dark Gray",
    "Pencil: Light Gray",
    "Set Artist Name",
    "Full Clean Refresh",
    "Clear Board",
    "Quit App"
  })
  if choice == 1 then
    penShade = 0
  elseif choice == 2 then
    penShade = 4
  elseif choice == 3 then
    penShade = 9
  elseif choice == 4 then
    local typed = ink.ui.promptText("Artist Name", player, 14)
    if typed and #typed > 0 then
      player = typed
      saveBoard()
    end
  elseif choice == 5 then
    flushMode = "full"
  elseif choice == 6 then
    if ink.ui.confirm("Clear Grid?", "Erase all painted tiles on the 8x8 board?") then
      clearBoard()
    end
  elseif choice == 7 then
    saveBoard()
    ink.sys.exit()
  end
  needsRedraw = true
end

function ink.init()
  ink.display.setAutoCleanInterval(30)
  loadBoard()
  print("Grid Demo initialized for " .. player)
end

function ink.buttonDown(btn, isRepeat)
  if btn == "up" then
    cy = ((cy - 2) % ROWS) + 1
    needsRedraw = true
  elseif btn == "down" then
    cy = (cy % ROWS) + 1
    needsRedraw = true
  elseif btn == "left" then
    cx = ((cx - 2) % COLS) + 1
    needsRedraw = true
  elseif btn == "right" then
    cx = (cx % COLS) + 1
    needsRedraw = true
  elseif btn == "confirm" and not isRepeat then
    if board[cy][cx] < 15 then
      board[cy][cx] = 15
    else
      board[cy][cx] = penShade
    end
    saveBoard()
    needsRedraw = true
    print(string.format("Toggled (%d,%d) -> %d", cx, cy, board[cy][cx]))
  elseif btn == "back" and not isRepeat then
    openAppMenu()
  end
end

function ink.touchTap(tx, ty)
  local w, h = ink.display.size()
  local gridSize = math.min(w - 48, h - 220)
  local ox = math.floor((w - gridSize) / 2)
  local oy = 110
  local cell = math.floor(gridSize / COLS)
  local col = math.floor((tx - ox) / cell) + 1
  local row = math.floor((ty - oy) / cell) + 1
  if col >= 1 and col <= COLS and row >= 1 and row <= ROWS then
    cx, cy = col, row
    board[cy][cx] = (board[cy][cx] < 15) and 15 or penShade
    saveBoard()
    needsRedraw = true
  end
end

function ink.update(dtMs)
  -- Idle until input mutates board state (zero SPI refreshes when static)
end

function ink.draw(gfx)
  if not needsRedraw then
    return
  end
  needsRedraw = false

  local w, h = ink.display.size()
  gfx.clear(15)

  gfx.text(24, 22, "INK GRID DEMO", "large", 0)
  gfx.text(24, 54, "Artist: " .. player .. "  |  Cursor: (" .. cx .. "," .. cy .. ")", "small", 4)
  gfx.line(24, 86, w - 24, 86, 0)

  local gridSize = math.min(w - 48, h - 220)
  local cell = math.floor(gridSize / COLS)
  local actualSize = cell * COLS
  local ox = math.floor((w - actualSize) / 2)
  local oy = 110

  for r = 1, ROWS do
    for c = 1, COLS do
      local x = ox + (c - 1) * cell
      local y = oy + (r - 1) * cell
      local shade = board[r][c]
      if shade < 15 then
        gfx.rect(x + 2, y + 2, cell - 4, cell - 4, shade, true)
      end
      gfx.rect(x, y, cell, cell, 8, false)
      if r == cy and c == cx then
        local boxColor = (shade < 6) and 15 or 0
        gfx.rect(x + 4, y + 4, cell - 8, cell - 8, boxColor, false)
        gfx.rect(x + 5, y + 5, cell - 10, cell - 10, boxColor, false)
      end
    end
  end

  local freeKb = math.floor((ink.sys.freeMemory()) / 1024)
  gfx.text(24, oy + actualSize + 24, "Hold Back 1.5s: Inkade Menu  |  Arena Free: " .. freeKb .. " KB", "small", 4)
  gfx.text(24, h - 46, "D-Pad: Move  |  Confirm: Paint  |  Back: Options", "small", 0)

  ink.display.flush(flushMode)
  flushMode = "fast"
end

function ink.exit()
  saveBoard()
  print("Grid Demo exiting cleanly")
end
