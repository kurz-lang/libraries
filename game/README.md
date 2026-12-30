# game

What most 2D games need, for [Kurz](https://kurz-lang.github.io/kurz/): sprites with animations, levels made of blocks with walls, platforms and slopes, maps from the editor Tiled, controls that feel right, a camera that follows the player, enemies that find their way, hills far away, sparks, menus, and an editor for levels, moving platforms and ladders. It is built on [window](../window) and [images](../images), which come with it.

```
kurz install game
```

```
use game

window := open_window("Hop", 160, 96, scale = 5)
block := picture_of(new_image(16, 16, "green"))
level := new_level("""
          
     o    
    ---   
p       ##
##########
""", {"#" = block, "-" = block}, platforms = "-")

(x, y) := level.take("p")[0]
hero := new_sprite([picture_of(new_image(12, 14, "orange"))], x, y)
coins := level.take("o").map(place => new_sprite([picture_of(new_image(6, 6, "yellow"))], place[0], place[1]))
camera := Camera()

while window.next():
    hero.run_with_keys(window, level)
    coins = coins.where(not it.touches(hero))

    camera.follow(hero, level, window)
    window.clear("#101830")
    level.draw(window, camera)
    for coin in coins: coin.draw(window, camera)
    hero.draw(window, camera)
```

[example.kurz](example.kurz) is a whole game: a fox, coins, slimes to jump on, a level wider than the window, and a flag at the end. It needs no picture files. Two short ones are in the [example programs](https://github.com/kurz-lang/examples/tree/main/games): `hop.kurz`, a platform game, and `rocks.kurz`, a ship that turns to the mouse and shoots.

**Pictures**

| Function | Gives |
|---|---|
| `open_picture("tree.png")` | A picture from a file |
| `open_sheet("hero.png", 16, 16)` | All pictures of a file that holds several of this size, row by row: `sheet[4..7]` |
| `pixel_art("""...""", {r = "red"})` | A picture drawn with letters; each has a color, and others are see-through |
| `picture_of(image)` | A picture from an `Image` of the library images, such as `new_image(16, 16, "green")` |
| `picture.draw(window, x, y, mirrored = false, size = 1)` | Draws it |
| `picture.draw_behind(window, camera, 0.2, y)` | Draws it beside itself over the whole width, for hills and clouds. With 0.2 it passes at a fifth of the speed of the level, so it looks far away |
| `picture.at_angle(45)` | The same picture turned clockwise, to the nearest 5 degrees |

**Sprites**

| Function or field | Does |
|---|---|
| `new_sprite(pictures, x, y, pictures_a_second = 8)` | Something in the game; several pictures are shown one after the other |
| `sprite.x`, `.y`, `.speed_x`, `.speed_y` | Its upper left corner in pixels, and its speed in pixels a second; down is more |
| `sprite.width`, `.height` | The size of what can touch; make it less than the picture if that feels fairer |
| `sprite.move(seconds)` | Moves by its speed, through everything |
| `sprite.move_in(level, seconds)` | Moves and stops at walls; then `sprite.is_on_ground` and `sprite.is_at_wall` say what it met |
| `sprite.run_with_keys(window, level, speed = 100, jump = 50, gravity = 800)` | The whole movement of a hero, instead of `move_in`: the arrows, space or a gamepad. `jump` is how many pixels high; it is lower when the key is let go, and counts a little too early or too late. On a ladder, up and down climb, and space jumps off; `sprite.is_climbing` says so |
| `sprite.patrol(level, speed, seconds)` | For enemies, instead of `move_in`: walks, and turns around at walls and where the ground ends |
| `sprite.angle`, `sprite.turn_to(x, y)`, `sprite.fly(speed)` | For ships and arrows, with a picture that looks to the right: how far it is turned in degrees, turns it to a place such as the mouse, and sets its speed in that direction, which `move` then uses. What touches is still the upright box |
| `sprite.walk(way, speed, seconds)` | Goes along a way from `level.path`; whether it is still on its way |
| `sprite.touches(other)`, `sprite.has(x, y)` | Whether two sprites touch, and whether a place, such as the mouse, is in it |
| `sprite.add_animation("run", sheet[4..7], 10)`, `sprite.play("run")` | Animations by name; `play` can be called for every picture of the game. The one from `new_sprite` is `"normal"` |
| `sprite.add_animation("fall", pictures, loops = false)`, `sprite.is_over()` | An animation that stops at its last picture, and whether it has |
| `sprite.faces_left = true` | Draws it mirrored |
| `sprite.draw(window, camera)` | Draws it; without a camera, `x` and `y` are places in the window |

**Levels**

| Function | Does |
|---|---|
| `new_level(drawing, pictures, size = 16, solid = "#", platforms = "", slopes = "", ladders = "")` | A level drawn with letters. `solid` are the letters that stop sprites, `platforms` those that stop them only from above, and `slopes` two letters: up to the right, and down to the right, such as `"/\\"`. On `ladders`, `run_with_keys` climbs with up and down; one can stand on their top |
| `level.take("o")` | The places of a letter as `(x, y)`, and empties them: for coins, enemies and the start |
| `level.at(x, y)`, `level.change(x, y, "#")` | Reads and changes the block at a place in pixels, for doors, or a floor that breaks |
| `level.path(from_x, from_y, to_x, to_y)` | The shortest way around the solid blocks, for a world seen from above. Ask again when the goal has moved, a few times a second |
| `level.add_lift(picture, [(16, 80), (96, 80)], speed = 30, waits = 0)` | A platform that goes to and fro between places and takes along who stands on it, for sprites that use `move_in`, `run_with_keys` or `patrol`. It stops them only from above. `waits` is how many seconds it stays at both ends |
| `level.move_lifts(seconds)` | For each picture of the game, before the sprites move |
| `level.is_ladder(x, y)` | Whether there is a ladder at a place in pixels |
| `level.width`, `level.height`, `level.draw(window, camera)` | |

The left and right ends of a level are walls. Above and below there is nothing, so whoever falls into a gap has `sprite.y > level.height`.

**Maps from Tiled**

[Tiled](https://www.mapeditor.org) is a free editor for larger levels, with tiles from a picture and several layers. Save the map as `.tmj`, and open it with one line:

```
level := open_map("maps/meadow.tmj")
start := level.objects.where(it.name == "hero")[0]
hero := new_sprite(pictures, start.x, start.y)
```

It is a level like any other, for `move_in`, `run_with_keys`, `patrol`, `path` and the camera. The class of a tile (in the tileset) or of a whole layer says what it does:

| Class | |
|---|---|
| `solid` | Stops sprites |
| `platform` | Stops them only from above |
| `ladder` | Can be climbed |
| `slope_up`, `slope_down` | For tiles: a slope that goes up or down to the right |
| `front` | For layers: `level.draw_front(window, camera)` draws them, after the hero |

`level.objects` are the things that you put on the map: each has `name`, `kind` (its class), `x`, `y`, `width`, `height`, and `picture` if it is a tile. A polyline has its places in `way`, for lifts: `level.add_lift(plank, thing.way)`. Hidden layers and objects are left out. Animated and flipped tiles, layers with a picture, and the parallax factor of layers work. `level.change(x, y, " ")` takes a solid tile away.

These do not work, and `open_map` says so: infinite maps, maps that are not orthogonal, tiles that are not square, tilesets in `.tsx` files (embed them in the map, or export them as `.tsj`), and layer formats other than CSV. Opacity and tints are ignored.

[tiled_meadow.kurz](https://github.com/kurz-lang/examples/blob/main/games/tiled_meadow.kurz) is an example with its map.

**Camera**

`camera := Camera()`, then `camera.follow(hero, level, window)` for each picture keeps the hero in the middle and shows nothing outside of the level. `Camera(speed = 6)` comes after the hero softly, and `camera.shake(3, 0.3)` shakes the picture by up to 3 pixels for 0.3 seconds. Without `follow`, `camera.x` and `camera.y` are yours to set.

**Sparks and menus**

| Function | Does |
|---|---|
| `sparks := Particles()`, `sparks.burst(x, y, 20, "orange")` | Throws small boxes in every direction. For each picture: `sparks.move(seconds, gravity)` and `sparks.draw(window, camera)` |
| `menu := GameMenu("Fox", ["Play", "Quit"])` | A list to choose from with the arrows, a gamepad or the mouse |
| `menu.choose(window)`, `menu.draw(window)` | For each picture: the number of what was chosen, or -1 |
| `GameButton("Start", 10, 10, 60, 14)` | A button with `.is_clicked(window)` and `.draw(window)` |
| `write_middle(window, "Game over", 0, window.width, 40)` | Text in the middle |

**The level editor**

```
kurz run packages/game/editor.kurz level.txt
```

Click draws, a right click empties, and a click on the letters at the bottom takes another one. The arrows move over a large level, `z` takes the last change back, and `s` saves; closing the window saves too. In the game: `new_level(read("level.txt"), pictures)`.

For music and sounds, add [sound](../sound).
