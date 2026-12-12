local page = require("paper")
local draft, status

function ink.init()
  draft = ink.storage.kvGet("draft") or ""
  status = draft == "" and "Ready for a new note" or "Draft restored"
  print("Quick-Jot ready")
end

function ink.buttonDown(key, repeated)
  if repeated then return end
  if key == "confirm" then
    local text = ink.ui.promptText("Quick-Jot", draft, 160)
    if not text then return end
    draft = text
    status = ink.storage.kvSet("draft", draft) and "Draft saved" or "Draft in memory only"
  elseif key == "right" and draft:find("%S") then
    if not ink.storage.exportMarkdown then
      status = "Update Inkade to export"
    else
      local path, err = ink.storage.exportMarkdown("# Quick-Jot\n\n" .. draft .. "\n")
      if path then
        status = "Saved to " .. path
        draft = ""
        if not ink.storage.kvDelete("draft") then status = "Exported. Draft retained." end
        print("Markdown exported")
      elseif err == "cancelled" then
        status = "Export cancelled"
      else
        status = "Export failed. Draft kept."
      end
    end
  else return end
  page.dirty = true
end

function ink.touchTap(x)
  ink.buttonDown(x >= page.width // 2 and draft ~= "" and "right" or "confirm", false)
end

function ink.draw(g)
  if not page.dirty then return end
  page.start("Quick-Jot", "Markdown notebook")
  page.paragraph(draft == "" and "Press Confirm to type a note." or draft, 148, "ui")
  g.text(22, page.height - 146, status, "ui", 0)
  page.finish("Confirm   Edit       Right   Save .md", "Back   Exit       Browse Files > notes")
end
