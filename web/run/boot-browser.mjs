// Boots the engine in headless Chromium, in a Worker, and checks the log.
//   node boot-browser.mjs <build dir> <retail dir> <seconds> <log file>
import { createRequire } from 'node:module';
import fs from 'node:fs';
import path from 'node:path';
import { serve } from './serve.mjs';

const { chromium } = createRequire('/opt/pw/')('playwright');
const [buildDir, gameDir, seconds, logFile] = process.argv.slice(2);
const here = path.dirname(new URL(import.meta.url).pathname);

const { server, origin } = await serve({ '/build/': buildDir, '/run/': here, '/': path.join(here, 'browser') });
const browser = await chromium.launch({ headless: true });
const page = await browser.newPage();
const lines = [];
const record = (s) => { lines.push(s); console.log(s); };
page.on('console', (m) => record(m.text()));
page.on('pageerror', (e) => record(`pageerror: ${e.message}`));
page.on('crash', () => record('page crashed'));

record(`chromium ${browser.version()}, ${origin}`);
await page.goto(`${origin}/index.html`);
await page.setInputFiles('#dir', gameDir);
await page.waitForTimeout(Number(seconds) * 1000);

fs.writeFileSync(logFile, `${lines.join('\n')}\n`);
await browser.close();
server.close();

const text = lines.join('\n');
const frameLines = [...text.matchAll(/frame loop: (\d+) frames, ([\d.]+) fps over the last [\d.]+ s, ([\d.]+) s since start/g)];
const lastFrame = frameLines.at(-1);
const checks = {
  crossOriginIsolated: text.includes('crossOriginIsolated=true'),
  rezMounted: text.includes('run dir ready'),
  gameInitialized: /Game initialized in/.test(text),
  mainMenu: text.includes('screen: ScreenMain'),
  frameLoop60s: !!lastFrame && Number(lastFrame[3]) >= 60,
  noCrash: !/engine aborted|engine failed|pageerror|page crashed|worker error/.test(text),
};
console.log(JSON.stringify({ checks, frames: lastFrame?.[1], seconds: lastFrame?.[3] }));
process.exit(Object.values(checks).every(Boolean) ? 0 : 1);
