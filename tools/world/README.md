# World file tools (test sandbox)

Node.js tools for LithTech Jupiter world files (version 85), for the test sandbox (`docs/sandbox.md`). They hold no
retail data.

- `ltworld-read.mjs <world.dat> [--objects] [--class <name>]` reads a world as the engine loader does and prints
  its sections. It checks that each section ends where the header says that the next one starts.
- `ltworld-build.mjs <description.json> <out.dat>` writes a world of one box room seen from inside, with optional solid
  blocks inside it (`blocks`, in the main world or as world models): the physics BSP,
  render data with vertex colors (no lightmap), a light grid of one cell, and the objects of the description
  (for example `WorldProperties`, `GameStartPoint`, `AIVolume`). Texture names are retail names: the game loads the
  textures from the player's data.
- `ltworld-derive.mjs <world.dat | retail name> <filter.json> <out.dat>` rewrites the object section of a retail
  world with a filter and keeps the other sections byte for byte. `--roundtrip <world>...` is its test.
- `rez.mjs` finds a resource in the `.rez` files of the game data, in the mount order of the game.
- `scenario.mjs` reads the header of a scenario file for `tools/test/testbot.mjs`.
- `sandbox-box.json` is the smallest description that the game loads.

Put the world in a folder and mount the folder as a resource tree. The world path is relative to the folder:

```sh
mkdir -p /tmp/sandboxrez/worlds/sandbox
node tools/world/ltworld-build.mjs tools/world/sandbox-box.json /tmp/sandboxrez/worlds/sandbox/box.dat
node tools/test/testbot.mjs --rundir <run dir> --rez /tmp/sandboxrez --world worlds/sandbox/box script.txt
```

A scenario file does these steps for you (`docs/sandbox.md`). Do not put a world made from retail data in the
repository.
