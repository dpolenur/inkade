-- Change the coordinates in dashboard.json and the city below together.
local demo = true
local city = "New York"
local unit = " C"

function dashboard_feeds()
  if not demo then return "outside", "low", "high", "precip" end
end

local function temp(value)
  if not value or #value > 8 then return "--" end
  return value .. unit
end

-- The sandbox has no tonumber. Accept only whole percentages from the feed.
local function percent(value)
  if value then
    for n = 0, 100 do
      if value == n .. "" then return n end
    end
  end
end

function on_dashboard(ctx)
  local f = demo and { outside = "18.5", low = "12", high = "21", precip = "65" } or ctx.feeds
  local function line(text, y) screen.text_center(text, ctx.height * y // 100) end
  screen.clear(WHITE)
  if ctx.width == 480 and ctx.height == 800 then
    screen.image("header.bmp")
  else
    line("WEATHER", 13)
  end
  line(city .. " now", 29)
  line(temp(f.outside), 36)
  line("Today", 49)
  line("Low " .. temp(f.low) .. "    /    High " .. temp(f.high), 56)
  line("Peak precipitation chance", 69)
  local p = percent(f.precip)
  if p then
    screen.progress(p, ctx.height * 76 // 100)
  else
    line("--", 76)
  end
  line(demo and "DEMO   /   Open-Meteo" or "Open-Meteo   /   " .. (ctx.time or "Today"), 91)
end
