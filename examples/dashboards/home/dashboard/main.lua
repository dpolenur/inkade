-- Use a door contact sensor, not a lock. Change the unit to match your sensor.
local demo = true
local unit = " C"

function dashboard_feeds()
  if not demo then return "room", "humidity", "door", "porch" end
end

local function reading(value, suffix)
  if not value or #value > 8 or value == "unknown" then return "--" end
  return value .. suffix
end

function on_dashboard(ctx)
  local f = demo and { room = "21.5", humidity = "46", door = "off", porch = "on" } or ctx.feeds
  local function line(text, y) screen.text_center(text, ctx.height * y // 100) end
  screen.clear(WHITE)
  if ctx.width == 480 and ctx.height == 800 then
    screen.image("header.bmp")
  else
    line("HOME", 13)
  end
  line("Living room", 29)
  line(reading(f.room, unit) .. "    /    " .. reading(f.humidity, "% RH"), 36)
  line("Front door", 49)
  line(f.door == "on" and "OPEN" or f.door == "off" and "Closed" or "Unknown", 56)
  line("Porch light", 69)
  line(f.porch == "on" and "On" or f.porch == "off" and "Off" or "Unknown", 76)
  local checked = ctx.time and "Checked " .. ctx.time or "Live mode"
  line(demo and "DEMO   /   Home Assistant" or checked, 91)
end
