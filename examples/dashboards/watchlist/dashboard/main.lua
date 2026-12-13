-- Match each label to its symbol in dashboard.json. These examples trade in USD.
local demo = true
local names = { "AAPL   /   Apple", "MSFT   /   Microsoft", "NVDA   /   NVIDIA" }

function dashboard_feeds()
  if not demo then return "first", "second", "third" end
end

function on_dashboard(ctx)
  local f = demo and { first = "213.49", second = "424.10", third = "132.65" } or ctx.feeds
  local function line(text, y) screen.text_center(text, ctx.height * y // 100) end
  local function quote(name, price, y)
    line(name, y)
    line(price and #price <= 16 and "$" .. price or "--", y + 7)
  end
  screen.clear(WHITE)
  if ctx.width == 480 and ctx.height == 800 then
    screen.image("header.bmp")
  else
    line("WATCHLIST", 13)
  end
  quote(names[1], f.first, 29)
  quote(names[2], f.second, 49)
  quote(names[3], f.third, 69)
  local checked = ctx.time and "Checked " .. ctx.time or "Live mode"
  line(demo and "DEMO   /   USD" or "USD   /   " .. checked, 91)
end
