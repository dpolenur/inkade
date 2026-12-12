---
title: Inkade reader and app guide
author: Inkade Contributors
lang: en
---

# Welcome to Inkade Markdown

Inkade renders **rich Markdown** natively with custom fonts, hyphenation, and crisp e-ink typography.

> "Books and small games should coexist naturally on an e-ink screen without glare or distraction."

## Core Formatting Checklist

- [x] YAML frontmatter (`title`, `author`, `lang`, `cover`)
- [x] GitHub Flavored Markdown (GFM) tables and ~~strikethrough~~
- [x] Lua and WebAssembly cartridges under **Apps & Games**

### Feature Support Matrix

| Format | Extension | Highlights |
|:-------|:---------:|-----------:|
| Markdown | `.md`, `.markdown` | Tables, code blocks |
| FictionBook2 | `.fb2`, `.fb2.zip` | Covers, notes, Cyrillic |
| EPUB | `.epub` | Native reader |

## Try the starter pack

Copy a starter `.ikd` file into `/apps/` on the SD card, or run an editable app folder directly. For example, put `app.json` and `main.lua` in `/apps/my_game/`. The launcher needs the manifest. Packaging is optional. Open **Apps & Games** and choose a cartridge. Hold Back for 1.5 seconds to open the system menu.

In Quick-Jot, press Confirm to type, accept the keyboard, then press Right to export. Approve the save and open the result in **Browse Files → notes**.

## Code Example

```cpp
#include <Markdown.h>

// Headings inside fenced code blocks stay inside the code frame!
int main() {
  return 0;
}
```

# Chapter 2: Navigation & Footnotes

Look at inline `code` and internal chapter links like [Jump to Core Checklist](#core-formatting-checklist).

---

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/USER_GUIDE.md)
