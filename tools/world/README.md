# World file tools (test sandbox)

Node.js tools for LithTech Jupiter world files (version 85), for a test sandbox. They hold no retail data.

- `ltworld-read.mjs <world.dat> [--objects] [--class <name>]` reads a world as the engine loader does and prints
  its sections. It checks that each section ends where the header says that the next one starts.
- `ltworld-build.mjs <description.json> <out.dat>` writes a world of one box room seen from inside: the physics BSP,
  render data with vertex colors (no lightmap), a light grid of one cell, and the objects of the description
  (for example `WorldProperties`, `GameStartPoint`, `AIVolume`). Texture names are retail names: the game loads the
  textures from the player's data.
- `sandbox-box.json` is the smallest description that the game loads.

Put the world in a folder and mount the folder as a resource tree. The world path is relative to the folder:

```sh
mkdir -p /tmp/sandboxrez/Worlds/Sandbox
node tools/world/ltworld-build.mjs tools/world/sandbox-box.json /tmp/sandboxrez/Worlds/Sandbox/box.dat
node tools/test/testbot.mjs --rundir <run dir> --rez /tmp/sandboxrez --world worlds/sandbox/box script.txt
```

Do not put a world made from retail data in the repository.
