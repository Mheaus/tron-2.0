// Scenarios for boot-browser.mjs. Each step can: mark (remember the log position), waitFor a log line
// (since: 'mark' looks only after the mark), wait, press keys, type text, move or click at a point of
// the canvas (0..1), click the overlay, eval in the page, and take a screenshot (shot).

const bootChecks = (text, lastFrame) => ({
  rezMounted: text.includes('run dir ready'),
  gameInitialized: /Game initialized in/.test(text),
  mainMenu: text.includes('screen: ScreenMain'),
  frameLoop60s: !!lastFrame && Number(lastFrame[3]) >= 60,
});

export const SCENARIOS = {
  boot: {
    runFull: true,
    steps: [{ waitFor: /screen: ScreenMain/ }],
    checks: bootChecks,
  },

  // Sound in the main menu: music and the menu sounds must reach the output.
  'menu-sound': {
    query: '?audiotrace',
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/ },
      { waitFor: /audio: .*output rms max 0\.0*[1-9]/, timeout: 30000 },
      { mark: true, press: ['ArrowDown', 'ArrowDown', 'ArrowUp'] },
      { waitFor: /audio: /, since: 'mark', timeout: 15000 },
    ],
    checks: (text) => ({
      noSoundStop: !/sound: the 3D listener did not open|no sound buffer, the sound manager is not initialized/.test(text),
    }),
  },

  // Persistence, run 1: pick the folder (copy into OPFS), quit from the main menu so that the engine
  // writes its config and registry, then let IDBFS sync.
  'persist-1': {
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 180000 },
      { wait: 2000 },
      { press: ['ArrowUp', 'Enter'], gap: 400 },
      { wait: 1000, press: ['Enter'] },
      { waitFor: /engine exited/, timeout: 15000 },
      { wait: 3000 },
    ],
    checks: (text) => ({
      opfsCopy: /opfs: copy done|opfs: the copy matches/.test(text),
      handles: /opfs: \d+ sync access handles open/.test(text),
      synced: /persist: sync \d+ done/.test(text),
    }),
  },

  // Persistence, run 2, same browser profile: start without a pick, from OPFS and IDBFS.
  'persist-2': {
    noPick: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { eval: () => document.getElementById('resume').click() },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 12000 },
    ],
    checks: (text) => ({
      fromOpfs: /opfs: \d+ sync access handles open/.test(text) && !/FileReaderSync/.test(text),
      persisted: /persist: loaded .*LithTech\.reg\.json/.test(text),
      notSeededAgain: !/run dir: seeded/.test(text),
    }),
  },

  // Object reload: new game, back to the menu, new game again. The first screen change is a mouse click.
  reload: {
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, mark: true, click: [0.40, 0.337] },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 2000, shot: 'reload-0-single' },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter'] },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 40000, shot: 'reload-1-game' },
      { clickOverlay: true, optional: true },
      { wait: 3000, shot: 'reload-1b-locked' },
      { mark: true, press: 'Escape' },
      { wait: 4000, shot: 'reload-1c-escape' },
      { click: [0.5875, 0.34] },
      { wait: 3000, shot: 'reload-1d-leave' },
      { click: [0.459, 0.538] },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 20000 },
      { wait: 2000, shot: 'reload-2-menu' },
      { mark: true, click: [0.40, 0.337] },
      { waitFor: /screen: ScreenSingle/, since: 'mark', timeout: 10000 },
      { wait: 1000, mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter'] },
      { waitFor: /input: the engine wants the pointer/, since: 'mark', timeout: 90000 },
      { wait: 40000, shot: 'reload-3-game' },
    ],
  },

  // A level loaded from the command line, with GL errors traced.
  m0101: {
    query: '?arg=%2Brunworld&arg=worlds/retailsingleplayer/m01-01&env=LT_DEBUG_GL=1',
    runFull: true,
    steps: [
      { waitFor: /input: the engine wants the pointer/, timeout: 120000 },
      { wait: 20000, shot: 'm0101-1' },
      { clickOverlay: true, optional: true },
      { eval: () => self.lithtechInput.move(300, 0) },
      { down: 'KeyW' },
      { wait: 4000 },
      { up: 'KeyW', shot: 'm0101-2-moved' },
    ],
    checks: (text) => ({ noGLError: !/d3dgl: GL error/.test(text) }),
  },

  // Main menu on the WebGL 2 renderer, with GL errors traced.
  'menu-gl': {
    query: '?env=LT_DEBUG_GL=1',
    runFull: true,
    steps: [
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 6000, shot: 'menu-gl-1-main' },
      { move: [0.5, 0.5] },
      { wait: 1000, shot: 'menu-gl-2-cursor' },
    ],
    checks: (text) => ({ noGLError: !/d3dgl: GL error/.test(text) }),
  },

  // The start screen: the first visit (or a copy that matches), the copy, the loading steps, the game.
  'start-ui': {
    before: [{ wait: 1500, pageShot: 'start-0-setup' }],
    steps: [
      { waitFor: /page: phase (copy|open)/, timeout: 20000 },
      { wait: 1500, pageShot: 'start-1-copy' },
      { waitFor: /page: phase world/, timeout: 180000 },
      { wait: 200, pageShot: 'start-2-world' },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, pageShot: 'start-3-menu' },
    ],
  },

  // A second visit: the Play button starts from the OPFS copy, with no folder pick.
  'start-resume': {
    noPick: true,
    before: [{ wait: 1500, pageShot: 'resume-0-setup' }],
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { clickSelector: '#resume' },
      { waitFor: /screen: ScreenMain/, timeout: 60000 },
      { wait: 3000, pageShot: 'resume-1-menu' },
    ],
    checks: (text) => ({ fromOpfs: /opfs: \d+ sync access handles open/.test(text) }),
  },

  // Eviction: the browser removed one archive of the copy. The page must see it and ask for the folder.
  'evict-check': {
    noPick: true,
    steps: [
      { waitFor: /an OPFS copy of the game files exists/, timeout: 10000 },
      { eval: async () => (await (await navigator.storage.getDirectory()).getDirectoryHandle('tron2')).removeEntry('Sound.rez') },
      { mark: true, reload: true },
      { waitFor: /the OPFS copy is incomplete/, since: 'mark', timeout: 10000 },
      { wait: 500, pageShot: 'evict-1-damaged' },
      { mark: true, pick: true },
      { waitFor: /opfs: 1 files of the copy are missing or cut, copying them again: Sound\.rez/, since: 'mark', timeout: 10000 },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 120000 },
    ],
    checks: (text) => ({ copiedAgain: /opfs: copy done/.test(text) }),
  },

  // Keyboard only: open a screen from the main menu and come back with Escape.
  'menu-keys': {
    steps: [
      { waitFor: /screen: ScreenMain/ },
      { wait: 3000, shot: 'menu-keys-1-main' },
      { mark: true, press: ['ArrowDown', 'ArrowUp', 'Enter'] },
      { waitFor: /screen: Screen(?!Main)\w+/, since: 'mark', timeout: 10000 },
      { wait: 1500, shot: 'menu-keys-2-sub' },
      { mark: true, press: 'Escape' },
      { waitFor: /screen: ScreenMain/, since: 'mark', timeout: 10000 },
      { wait: 1500, shot: 'menu-keys-3-back' },
    ],
    checks: (text) => ({ inputLines: !/web input: the ring was full/.test(text) }),
  },
};
