# Libraries for Kurz

The official libraries for [Kurz](https://github.com/kurz-lang/kurz), each in a folder here, and the [list](list.txt) of all libraries that `kurz install` knows by name.

| Library | What it does |
|---|---|
| [accounts](accounts) | Accounts for a website: signing up, logging in, roles, and a stop for those who guess passwords |
| [crypto](https://github.com/krazybaboon17/kurz-crypto) | Hashing (MD5, SHA-1, SHA-256, SHA-512), HMAC, CRC32, Adler-32, UUID v4 and secure randomness |
| [csv](https://github.com/krazybaboon17/kurz-csv) | RFC 4180 CSV and TSV parser and writer with quoted fields, custom delimiters and file helpers |
| [game](game) | What 2D games need: sprites with animations, levels with walls, platforms and slopes, a camera, menus, sparks and a level editor |
| [images](images) | Open, change, draw and save pictures: png, jpg, bmp and gif |
| [live](live) | Web pages that change without loading again, and without JavaScript of your own: live updates, forms, search, drag and drop |
| [online](online) | Multiplayer games and other programs that talk over a network: hosts, players and messages |
| [pages](pages) | The look and the parts of web pages: a menu, cards, forms, tables and charts |
| [reflex](https://github.com/krazybaboon17/kurz-reflex) | Declarative, reactive web UI components and themes inspired by Python's Reflex |
| [requests](https://github.com/krazybaboon17/kurz-requests) | HTTP and HTTPS client modeled after Python's requests, with sessions, cookies, auth, redirects, downloads and uploads |
| [sound](sound) | Play sound files, tones and samples that the program makes itself |
| [space](space) | 3D games: shapes, light, fog, pictures on walls, an eye that walks around, and bodies that stop at walls |
| [statistics](statistics) | Median, percentiles, deviation, correlation and trends for lists of numbers |
| [window](window) | A window with pixels, shapes, text, keys and the mouse, for games and emulators |

```
kurz search numbers        # searches this list
kurz install statistics    # gets this library, and none of the others; then write: use statistics
```

Any other library on GitHub works too, with `kurz install owner/name`, also when it is not in the list.

## Where libraries live

- The **standard library**, such as dates, JSON, tables, the web and the terminal, comes with Kurz and needs no `use` line. It is in [`lib/`](https://github.com/kurz-lang/kurz/tree/main/lib) of the compiler's repository, because each compiler needs the library of its own version.
- The **official libraries** are the folders of this repository. `kurz install sound` downloads only the folder `sound`.
- **Libraries by other people** stay in repositories of their own, so that their authors decide about them. The list says where they are.

## Add yours

1. Make a repository with a file of the same name as the package: `money` has `money.kurz`. The repository can also be called `kurz-money`. The quickest way is to copy the files of the folder [statistics](statistics), including `.github`, into a new repository.
2. Put tests in the file (`test "name":`) and say in the README what it does.
3. Add one line to [list.txt](list.txt) and one to the table above, in alphabetical order, with a pull request.

A repository with several libraries works too: each is a folder with the name of the library, and its address is `https://github.com/ana/tools//money`, with two slashes before the folder. That needs a Kurz newer than 0.0.21.

GitHub then checks that the package can be installed and used, and that its tests pass. `bash check.sh` does the same on your computer, and also tests the official libraries as they are in this folder. The [documentation](https://kurz-lang.github.io/kurz/#packages) explains packages.
