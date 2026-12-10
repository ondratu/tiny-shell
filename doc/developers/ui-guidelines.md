# User interface guidelines



tiny-shell does not copy the look of GNOME, but its
[Human Interface Guidelines](https://developer.gnome.org/hig/) are the
reference when we are not sure how something should behave. Take from them:

- **Room to breathe.** Controls are not squeezed together. An item of a menu
  is as high as the panel (`theme.wm_popup_item_height`), the text has a margin
  at both sides (`theme.wm_menu_padding`), a popup is as wide as its longest
  text and the margin, not a fixed width. Every size comes from the theme and
  scales with it.
- **Labels.** A command is a verb ("New Window", "Close Window"). Menu items
  and buttons use header capitalization ("Add to Favorites"), an ellipsis
  ("…") is only for an item that asks for more input before it acts. Menu text
  is aligned to the left.
- **Menus are short and ordered.** The most important item is first, the one
  that ends something (Close) is last. Related items are together. Do not nest
  submenus deeper than one level and keep them short. A context menu is shown
  only when it has something to offer.
- **A control looks like what it does.** A value that is changed in place is a
  box (typed text, or a choice between `‹` and `›`). What opens a page of its
  own is not drawn as a value: it is a summary in plain text and a button with a
  verb after it ("Edit…", "Choose…", "Show"). A section whose only content is a
  list shows the list itself.
- **Sizes of text.** Text has the font size that the user chose
  (`[theme] font_size`). The smaller text is a caption, 0.818 times that size
  (the caption of GNOME, 9 points of 11): the texts of the panel plugins and
  the names under the icons of the launcher (`caption_scale` in
  `lib/scaled_font.h`). A new text uses one of these two sizes, not a fixed
  number of points.
- **Do not rely on color alone** to tell a state: the focused window has a
  brighter dot and a lighter background, a window that wants attention has a
  bar.
- **Readable text.** Every text, also the weaker one (a hint, a subtitle, a
  value), keeps a contrast of at least 4.5:1 to its background in both
  variants (WCAG AA). Only a disabled text and the accents that are not text
  (the unfilled part of a symbol) may be weaker. `muted()` makes the weaker
  text of a popup and `AppColors::dim` that of the small programs; unit tests
  check both. A change of the colors must keep that.
- **Pointer behavior.** Everything that the pointer does must be undoable or
  harmless: a click outside of a popup only closes it, a drag shorter than a
  few pixels is a click, a dragged thing shows where it will land and what it
  leaves behind. Do not use the middle button, double clicks or chords for
  anything essential. A pointer action should also be possible from the
  keyboard (not everything is yet).
- **Quiet defaults.** No animation, no sounds, no popup that the user did not
  ask for.

The shell is a dock, a panel and a launcher, so where GNOME has an idea for
them (the dash of GNOME Shell: running applications with a dot per window,
a line between favorites and the others, drag to reorder), follow it unless it
costs a lot of code or memory (see the [goals](index.md#goals-that-decide-everything-else)).
