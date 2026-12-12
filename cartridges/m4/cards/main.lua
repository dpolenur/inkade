local page = require("paper")
local cards, current, turn, revealed, warning = {}, nil, 0, false, nil

-- Two UTF-8 fields per record, including CSV doubled quotes and quoted commas.
local function parseRow(line)
  local fields, pos = {}, 1
  for index = 1, 2 do
    local value = ""
    if line:sub(pos, pos) == '"' then
      pos = pos + 1
      while true do
        local quote = line:find('"', pos, true)
        if not quote then return end
        value = value .. line:sub(pos, quote - 1)
        pos = quote + 1
        if line:sub(pos, pos) ~= '"' then break end
        value, pos = value .. '"', pos + 1
      end
    else
      local stop = line:find(",", pos, true) or #line + 1
      value, pos = line:sub(pos, stop - 1), stop
      if value:find('"') then return end
    end
    if not value:find("%S") or not utf8.len(value) or #value > 128 then return end
    fields[index] = value
    if index == 1 then
      if line:sub(pos, pos) ~= "," then return end
      pos = pos + 1
    end
  end
  if pos == #line + 1 then return fields end
end

local function selectDue()
  current = cards[1]
  for _, card in ipairs(cards) do
    if card.due < current.due then current = card end
  end
  turn = math.max(turn, current.due)
  revealed = false
end

function ink.init()
  local csv = ink.storage.readAsset("deck.csv") or ""
  local hash = 0
  for line in csv:gmatch("[^\r\n]+") do
    if line ~= "front,back" then
      local card = #line <= 520 and parseRow(line)
      if not card or #cards == 64 then
        warning = "Check deck.csv. Use up to 64 pairs."
        return
      end
      for i = 1, #line do hash = (hash * 31 + line:byte(i)) % 2147483647 end
      hash = (hash * 31 + 10) % 2147483647  -- include the record boundary
      card.due, card.gap = 0, 1
      cards[#cards + 1] = card
    end
  end
  if #cards == 0 then
    warning = "Add questions to deck.csv."
    return
  end
  local state = ink.storage.kvGet("reviews") or ""
  local savedHash, savedTurn = state:match("^(%d+):(%d+)")
  if tonumber(savedHash) == hash then
    turn = tonumber(savedTurn)
    local index = 1
    for due, gap in state:gmatch("|(%d+),(%d+)") do
      if not cards[index] then break end
      cards[index].due, cards[index].gap = tonumber(due), tonumber(gap)
      index = index + 1
    end
  end
  cards.hash = hash
  selectDue()
  print("Flashcards ready")
end

local function grade(known)
  turn = turn + 1
  current.gap = known and math.min(current.gap * 2, 128) or 1
  current.due = turn + current.gap - 1
  local state = {cards.hash .. ":" .. turn}
  for _, card in ipairs(cards) do
    state[#state + 1] = card.due .. "," .. card.gap
  end
  warning = nil
  if not ink.storage.kvSet("reviews", table.concat(state, "|")) then
    warning = "Progress in memory only"
  end
  selectDue()
  print("Review graded")
end

function ink.buttonDown(key, repeated)
  if not current or repeated then return end
  if key == "confirm" then
    revealed = not revealed
  elseif revealed and (key == "left" or key == "right") then
    grade(key == "right")
  else return end
  page.dirty = true
end

function ink.touchTap(x)
  ink.buttonDown(not revealed and "confirm" or x < page.width // 2 and "left" or "right", false)
end

function ink.draw(g)
  if not page.dirty then return end
  page.start("Flashcards", #cards .. " cards     Review " .. (turn + 1))
  if current then
    g.text(26, 155, revealed and "ANSWER" or "QUESTION", "ui", 0)
    local text = current[revealed and 2 or 1]
    page.paragraph(text, 210, #text > 80 and "ui" or "large")
  end
  if warning then page.paragraph(warning, 580, "small") end
  page.finish(revealed and "Left   Again       Right   Known" or "Confirm   Reveal", "Back   Exit")
end
