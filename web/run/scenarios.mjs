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
