local page = require("paper")
local cities = {
  {"New York", "40.71", "-74.01"},
  {"London", "51.51", "-0.13"},
  {"Tokyo", "35.68", "139.69"},
  {"Sydney", "-33.87", "151.21"}
}
local index, status, reading, fetching = 1, "Press Confirm to fetch using Wi-Fi.", nil, false

function ink.init() print("Weather Desk ready") end

local function request()
  if not ink.net.hasPermission() then return "Network permission required." end
  if not ink.net.connect() then return "Check saved Wi-Fi networks and retry." end
  local city = cities[index]
  local url = "https://api.open-meteo.com/v1/forecast?latitude=" .. city[2] ..
              "&longitude=" .. city[3] .. "&current=temperature_2m,wind_speed_10m"
  local code, body = ink.net.httpGet(url)
  if code ~= 200 then return "Request failed. Try again." end
  local current = body:match('"current"%s*:%s*(%b{})') or ""
  local temp = tonumber(current:match('"temperature_2m"%s*:%s*([%d.-]+)'))
  local wind = tonumber(current:match('"wind_speed_10m"%s*:%s*([%d.]+)'))
  local time = current:match('"time"%s*:%s*"([%dT:-]+)"')
  if not temp or not wind or not time then return "Unexpected weather data." end
  reading = {temp, wind}
  return time:gsub("T", " ") .. " UTC"
end

function ink.update()
  if not fetching or page.dirty then return end
  fetching = false
  local ok, message = pcall(request)
  ink.net.disconnect()
  status = ok and message or "Weather unavailable."
  print(reading and "Weather received" or "Weather unavailable")
  page.dirty = true
end

function ink.buttonDown(key, repeated)
  if fetching or repeated then return end
  if key == "confirm" then
    status, fetching = "Connecting...", true
  elseif key == "left" or key == "right" then
    index = (index - 1 + (key == "left" and -1 or 1)) % #cities + 1
    status = "Press Confirm to fetch using Wi-Fi."
  else return end
  reading, page.dirty = nil, true
end

function ink.touchTap(x)
  ink.buttonDown(x < page.width // 2 and "right" or "confirm", false)
end

function ink.draw(g)
  if not page.dirty then return end
  page.start("Weather Desk", cities[index][1])
  page.paragraph(status, 155, "ui")
  if reading then
    g.text(26, 290, reading[1] .. " C", "large", 0)
    g.text(26, 362, "Wind " .. reading[2] .. " km/h", "ui", 0)
  end
  g.text(22, page.height - 157, "Weather data by Open-Meteo.com", "ui", 0)
  page.finish("Left / Right   City       Confirm   Fetch", "Back   Exit")
end
