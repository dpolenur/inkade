---
title: Inkade M1 Markdown Showcase
author: Inkade Contributors
lang: en
---

# Welcome to Inkade Markdown

Inkade renders **rich Markdown** natively with custom fonts, hyphenation, and crisp e-ink typography.

> "Books and small games should coexist naturally on an e-ink screen without glare or distraction."

## Core Formatting Checklist

- [x] YAML frontmatter (`title`, `author`, `lang`, `cover`)
- [x] GitHub Flavored Markdown (GFM) tables and ~~strikethrough~~
- [ ] Optional user `.wasm` and `.lua` cartridges in M2–M4

### Feature Support Matrix

| Format | Extension | Highlights |
|:-------|:---------:|-----------:|
| Markdown | `.md`, `.markdown` | Tables, code blocks |
| FictionBook2 | `.fb2`, `.fb2.zip` | Covers, notes, Cyrillic |
| EPUB | `.epub` | Full CrossPoint engine |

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
