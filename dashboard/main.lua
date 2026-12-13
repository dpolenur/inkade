-- Install this folder at /dashboard. Define the two names in /.crosspoint/dashboard.json.
function dashboard_feeds()
  return "temperature", "quote"
end

function on_dashboard(ctx)
  screen.clear(WHITE)
  local h = ctx.height
  screen.text_center("HOME", h * 16 // 100)
  screen.text_center("Living room", h * 25 // 100)
  screen.text_center(ctx.feeds.temperature and ctx.feeds.temperature .. " C" or "--", h * 31 // 100)
  screen.text_center("WATCHLIST", h * 53 // 100)
  screen.text_center(ctx.feeds.quote or "--", h * 62 // 100)
  screen.text_center(ctx.time and "Checked " .. ctx.time or "USB dashboard", h * 88 // 100)
end
