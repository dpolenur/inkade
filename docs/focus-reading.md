# Focus reading in Inkade

This reader setting affects book text. A [cartridge](inkade/APP_SDK.md) draws its own screen using the app graphics API.

Focus Reading is a reading aid that bolds the first portion of each word, guiding your eyes to natural fixation points and helping you read faster with less effort. Some readers — particularly those with ADHD — find it helps them stay engaged with the text and reduces mind-wandering. It is inspired by the Bionic Reading technique.

<img src="./images/focus-reading/focus-reading.jpg" height="500" alt="Comparison of the same page with and without Focus Reading enabled" />

*Left: Focus Reading off. Right: Focus Reading on. Both using Literata.*

## Enabling Focus Reading

1. Open **Settings > Reader**
2. Toggle **Focus Reading** on

Toggling the setting invalidates affected EPUB section caches for the current layout, the same as changing font settings. Sections are rebuilt on demand, then page turns proceed as normal. No changes are made to your EPUB files.

## Examples

<img src="./images/focus-reading/focus-reading-notoserif.jpg" height="500" alt="Focus Reading with Noto Serif font" />

*Focus Reading with Noto Serif font*

<img src="./images/focus-reading/focus-reading-merriweather.jpg" height="500" alt="Focus Reading with Merriweather font" />

*Focus Reading with Merriweather font*

<img src="./images/focus-reading/focus-reading-atkinson.jpg" height="500" alt="Focus Reading with Atkinson Hyperlegible Next font" />

*Focus Reading with Atkinson Hyperlegible Next font*

## Notes

- Focus Reading only applies to regular body text. Already-bold text (headings, emphasis) is left unchanged.
- The setting is per-device, not per-book — it applies to all books while enabled.

---

[Inkade docs](README.md) · [User guide](../USER_GUIDE.md) · [Maintainer handoff](inkade/HANDOFF.md)

[CrossPoint Reader upstream reference](https://github.com/crosspoint-reader/crosspoint-reader/blob/83e76c766e6f2faa4f5eb0fd328d79ff790f6a23/docs/focus-reading.md)
