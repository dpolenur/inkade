local page = require("paper")
local board, score, nextTile, previous, outcome
local directions = {left = {1, 5, 1}, right = {5, 5, -1}, up = {1, 1, 5}, down = {16, 1, -5}}

local function spawn()
  local empty = {}
  for i = 1, 20 do
    if board[i] == 0 then empty[#empty + 1] = i end
  end
  board[empty[math.random(#empty)]] = nextTile
  nextTile = math.random(8) == 1 and 4 or 2
end

function ink.init()
  board, score, nextTile, previous, outcome = {}, 0, 2, nil, nil
  math.randomseed(ink.sys.millis(), os.time())
  for i = 1, 20 do board[i] = 0 end
  spawn()
  spawn()
  print("Fold ready")
end

local function canMove()
  for i = 1, 20 do
    if board[i] == 0 or board[i] == board[i + 5] then return true end
    if i % 5 ~= 0 and board[i] == board[i + 1] then return true end
  end
  return false
end

local function slide(direction)
  local start, across, step = table.unpack(direction)
  local length = across == 5 and 5 or 4
  local moved, gain = false, 0
  local copy = {table.unpack(board)}
  for line = 0, 20 // length - 1 do
    local origin = start + line * across
    local tiles = {}
    for offset = 0, length - 1 do
      local n = board[origin + offset * step]
      if n > 0 then tiles[#tiles + 1] = n end
    end
    local read = 1
    for offset = 0, length - 1 do
      local value = tiles[read] or 0
      if value == tiles[read + 1] then
        value = value * 2
        gain = gain + value
        read = read + 1
        if value == 2048 then outcome = "Goal reached" end
      end
      read = read + 1
      local i = origin + offset * step
      if board[i] ~= value then moved = true end
      board[i] = value
    end
  end
  if not moved then return end
  previous = {copy, score, nextTile}
  score = score + gain
  spawn()
  if not outcome and not canMove() then outcome = "No moves left" end
  page.dirty = true
end

function ink.buttonDown(key, repeated)
  if repeated then return end
  if key == "confirm" then
    if outcome then
      ink.init()
    elseif previous then
      board, score, nextTile = table.unpack(previous)
      previous = nil
    end
    page.dirty = true
  elseif not outcome and directions[key] then
    slide(directions[key])
  end
end

function ink.swipe(direction) ink.buttonDown(direction, false) end
function ink.touchTap() ink.buttonDown("confirm", false) end

function ink.draw(g)
  if not page.dirty then return end
  page.start("Fold 2048", outcome or ("Score " .. score .. "      Next tile " .. nextTile))
  local size = math.min(88, (page.width - 40) // 5)
  for i, n in ipairs(board) do
    local x = 20 + ((i - 1) % 5) * size
    local y = 188 + ((i - 1) // 5) * size
    g.rect(x + 2, y + 2, size - 4, size - 4, 0, n >= 16)
    if n > 0 then
      page.center(x + size // 2, y + size // 2, tostring(n), n >= 1000 and "ui" or "large", n >= 16 and 15 or 0)
    end
  end
  page.paragraph("Slide equal tiles together to make 2048.", 590, "ui")
  page.finish("Arrows   Slide       Back   Exit", outcome and "Confirm   New board" or "Confirm   Undo last slide")
end
