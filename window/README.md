# window

A window for games, drawings and emulators in [Kurz](https://kurz-lang.github.io/kurz/), on Windows, macOS and Linux.

```
kurz install window
```

```
use window

window := open_window("Hello", 200, 150, scale = 3)
x := 100.0
while window.next():
    if window.is_held("left"): x -= 100 * window.seconds()
    if window.is_held("right"): x += 100 * window.seconds()
    window.clear("#14141f")
    window.circle(x, 75, 10, "orange")
    window.write(4, 4, "use the arrows")
```

[Build a small game](https://kurz-lang.github.io/kurz/game.html) goes through a whole game step by step. [example.kurz](example.kurz) and [catch.kurz](catch.kurz) are two to play.

| Function | Does |
|---|---|
| `open_window(title, width, height, scale = 1, pictures_a_second = 60, fills = false)` | Opens a window; with `scale = 3`, each pixel is 3 wide and high. With `fills = true`, it has the shape of the page in a browser |
| `window.next()` | Shows what was drawn and waits for the next picture; false when the window is closed |
| `window.seconds()` | How long the last picture took, so that things move as fast on every computer |
| `window.clear(color)`, `.dot(x, y, color)`, `.box(x, y, width, height, color)`, `.line(x1, y1, x2, y2, color)`, `.circle(x, y, radius, color)` | Draws |
| `window.write(x, y, text, color, size = 1)` | Letters of 8 by 8 pixels, times `size` |
| `window.draw(pixels, width, x, y, size = 1)` | A picture as a list with red, green, blue and how solid it is for each pixel, such as `image.pixels` of the package [images](../images) or the screen of an emulator |
| `window.is_held("left")`, `window.was_pressed("space")` | Keys, by the names of the terminal library; the mouse is `"click"` and `"right_click"` |
| `window.mouse_x()`, `window.mouse_y()` | Where the mouse is |
| `window.hold_mouse()`, `window.mouse_moved_x()`, `window.mouse_moved_y()` | Hides the mouse and keeps it in the window, to look around in 3D: how far it went since the last picture. `window.hold_mouse(false)` lets it go |
| `window.is_held("pad_a")` | A button of a gamepad: `pad_a pad_b pad_x pad_y pad_up pad_down pad_left pad_right pad_l1 pad_l2 pad_l3 pad_r1 pad_r2 pad_r3 pad_start pad_select` |
| `window.stick_x()`, `window.stick_y()` | A stick of a gamepad, from -1 (left, up) to 1 (right, down); `window.stick_x("right")` is the other one |
| `window.close()` | Closes it |

Gamepads work without anything to install. The first one that is connected is used. On Windows, those that work like an Xbox gamepad are found; one for PlayStation needs a program such as Steam or DS4Windows. On a PlayStation gamepad `pad_a` is the cross, `pad_b` the circle, `pad_x` the square and `pad_y` the triangle.

A color is `"#ff8800"`, `"#f80"` or a name such as `"orange"`.

## Large and busy pictures

The processor draws, which is enough for most programs. When a game draws a lot for each picture, on Windows and Linux the graphics card takes over by itself, and nothing in the program changes. That is up to 3 times faster on a laptop with a small graphics chip: at 1920 by 1080 pixels, 300 see-through pictures of 128 by 128 take 4.5 ms, and 12.6 ms with the processor. Scenes that are just large enough for it gain little. Good to know:

- The change takes about 60 ms, once, and 30 MB of memory.
- `window.color(x, y)` gives the picture back to the processor, as do large pictures that are different each time, such as the screen of an emulator: sending those to the card would be slower.
- On a Mac, the processor always draws.

## What it needs

- **Windows:** nothing.
- **macOS:** nothing for `kurz run`; for `kurz build`, the command line tools of Apple (`xcode-select --install`).
- **Linux:** the headers of X11, such as `sudo apt install libx11-dev`.

## Tests

After `test_window()`, windows are not shown. `press("left")`, `release("left")`, `move_mouse(x, y)` and `move_stick(x, y)` play, and `window.color(x, y)` looks at the picture.

The letters are those of English and the other languages of Europe with their accents, Cyrillic and Greek. The English ones are from [font8x8](https://github.com/dhepper/font8x8) by Daniel Hepper (public domain). The idea of the C side is from [fenster](https://github.com/zserge/fenster) by Serge Zaitsev (MIT).
