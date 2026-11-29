// Builds the engine's working directory in the Emscripten file system, like docker/linux/tron-rundir.sh.
// The retail files stay on their own mount (read-only); /run holds symbolic links and writable copies.

export const REZ_ARGS = ['-rez', 'GameDLL.rez', '-rez', 'Gamep3.rez', '-rez', 'Gamep4.rez', '-rez', 'gamep5.rez', '-rez', 'gamep6.rez'];

// Name in the run dir -> name in the retail install. The client opens the first four in lower case.
const REZ_LINKS = {
  'engine.rez': 'Engine.REZ',
  'game.rez': 'Game.rez',
  'game2.rez': 'Game2.rez',
  'sound.rez': 'Sound.rez',
  'GameDLL.rez': 'GameDLL.rez',
  'Gamep3.rez': 'Gamep3.rez',
  'Gamep4.rez': 'Gamep4.rez',
  'gamep5.rez': 'gamep5.rez',
  'gamep6.rez': 'gamep6.rez',
};

// Run dir path -> key of the modules object.
const MODULE_FILES = {
  'libCShell.so': 'cshell',
  'libCRes.so': 'cres',
  'Game/libObject.lto': 'object',
  'Game/libClientFx.fxd': 'clientfx',
  'libObject.lto': 'object',
  'libClientFx.fxd': 'clientfx',
};

function copyTree(FS, from, to) {
  FS.mkdir(to);
  for (const name of FS.readdir(from)) {
    if (name === '.' || name === '..') continue;
    const src = `${from}/${name}`;
    const dst = `${to}/${name}`;
    if (FS.isDir(FS.stat(src).mode)) copyTree(FS, src, dst);
    else FS.writeFile(dst, FS.readFile(src));
  }
}

// FS: the Emscripten FS object. dataDir: where the retail files are mounted.
// modules: { cshell, cres, object, clientfx } as Uint8Array.
export function makeRunDir(FS, dataDir, modules, log) {
  FS.mkdir('/run');
  FS.mkdir('/run/Game');
  for (const [link, target] of Object.entries(REZ_LINKS)) FS.symlink(`${dataDir}/${target}`, `/run/${link}`);
  for (const [path, key] of Object.entries(MODULE_FILES)) FS.writeFile(`/run/${path}`, modules[key]);
  FS.writeFile('/run/autoexec.cfg', FS.readFile(`${dataDir}/autoexec.cfg`));
  copyTree(FS, `${dataDir}/Profiles`, '/run/Profiles');
  FS.chdir('/run');
  log(`run dir ready: ${FS.readdir('/run').filter((n) => n[0] !== '.').join(' ')}`);
}
