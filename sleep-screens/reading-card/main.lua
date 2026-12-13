-- Install as /sleep-screens/reading-card/main.lua on the SD card.
function on_sleep(ctx)
  screen.clear(WHITE)
  local middle = ctx.height // 2
  if ctx.book then
    screen.text_center(ctx.book.title, middle - 80)
    screen.text_center(ctx.book.author, middle - 36)
    if ctx.book.progress then
      screen.progress(ctx.book.progress, middle + 16)
    end
  else
    screen.text_center("A little pause.", middle - 32)
  end
  if ctx.message ~= "" then
    screen.text_center(ctx.message, ctx.height - 128)
  end
  screen.text_center("Battery " .. ctx.battery .. "%", ctx.height - 72)
end
