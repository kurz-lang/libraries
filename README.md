# Libraries for Kurz

The libraries that `kurz install` knows by name.

| Package | What it does |
|---|---|
| [images](https://github.com/kurz-lang/kurz-images) | Open, change, draw and save pictures: png, jpg, bmp and gif |
| [sound](https://github.com/kurz-lang/kurz-sound) | Play sound files, tones and samples that the program makes itself |
| [statistics](https://github.com/kurz-lang/kurz-statistics) | Median, percentiles, deviation, correlation and trends for lists of numbers |
| [window](https://github.com/kurz-lang/kurz-window) | A window with pixels, shapes, text, keys and the mouse, for games and emulators |

```
kurz search numbers        # searches this list
kurz install statistics    # gets a package; then write: use statistics
```

Any other library on GitHub works too, with `kurz install owner/name`.

## Where libraries live

- The **standard library**, such as dates, JSON, tables, the web and the terminal, comes with Kurz and needs no `use` line. It is in [`lib/`](https://github.com/kurz-lang/kurz/tree/main/lib) of the compiler's repository, because each compiler needs the library of its own version.
- **Everything else** is a package. Each has a repository of its own, so it can change at its own speed, and this list says where it is.

## Add yours

1. Make a repository with a file of the same name as the package: `money` has `money.kurz`. The repository can also be called `kurz-money`. The quickest way is to copy [kurz-statistics](https://github.com/kurz-lang/kurz-statistics) with **Use this template**.
2. Put tests in the file (`test "name":`) and say in the README what it does.
3. Add one line to [list.txt](list.txt) and one to the table above, in alphabetical order, with a pull request.

GitHub then checks that the package can be installed and used, and that its tests pass. `bash check.sh` does the same on your computer. The [documentation](https://kurz-lang.github.io/kurz/#packages) explains packages.
