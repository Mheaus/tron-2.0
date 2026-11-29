// Boots the engine in headless Chromium, in a Worker, runs a scenario and checks the log.
//   node boot-browser.mjs <build dir> <retail dir> <seconds> <log file> [scenario] [shots dir]
// A scenario (scenarios.mjs) is a list of steps: wait for a log line, press keys, click, take a screenshot.
import { createRequire } from 'node:module';
import fs from 'node:fs';
import path from 'node:path';
import { serve } from './serve.mjs';
import { SCENARIOS } from './scenarios.mjs';

const { chromium } = createRequire('/opt/pw/')('playwright');
const [buildDir, gameDir, seconds, logFile, scenarioName = 'boot', shotsDir = path.dirname(logFile)] = process.argv.slice(2);
const here = path.dirname(new URL(import.meta.url).pathname);
const scenario = SCENARIOS[scenarioName];
if (!scenario) throw new Error(`unknown scenario ${scenarioName}: ${Object.keys(SCENARIOS).join(', ')}`);

const { server, origin } = await serve({ '/build/': buildDir, '/run/': here, '/': path.join(here, 'browser') }, Number(process.env.PAGE_PORT || 0));
const userDataDir = process.env.BROWSER_PROFILE || '';
const launchArgs = ['--autoplay-policy=no-user-gesture-required', ...(process.env.CHROMIUM_ARGS || '').split(' ').filter(Boolean)];
const context = userDataDir
  ? await chromium.launchPersistentContext(userDataDir, { headless: true, args: launchArgs, viewport: { width: 1100, height: 900 } })
  : await (await chromium.launch({ headless: true, args: launchArgs })).newContext({ viewport: { width: 1100, height: 900 } });
const page = context.pages()[0] ?? await context.newPage();
const lines = [];
const waiters = [];
const record = (s) => {
  lines.push(s);
  console.log(s);
  for (const w of [...waiters]) if (w.re.test(s)) { waiters.splice(waiters.indexOf(w), 1); w.resolve(s); }
};
page.on('console', (m) => record(m.text()));
page.on('pageerror', (e) => record(`pageerror: ${e.message}`));
page.on('crash', () => record('page crashed'));

// Resolves with the first log line (already seen after `from`, or future) that matches re.
function waitFor(re, timeoutMs, from = 0) {
  const seen = lines.slice(from).find((l) => re.test(l));
  if (seen) return Promise.resolve(seen);
  return new Promise((resolve, reject) => {
    const w = { re, resolve };
    waiters.push(w);
    setTimeout(() => {
      const i = waiters.indexOf(w);
      if (i >= 0) { waiters.splice(i, 1); reject(new Error(`timeout waiting for ${re}`)); }
    }, timeoutMs);
  });
}

record(`chromium ${context.browser()?.version() ?? 'persistent'}, ${origin}, scenario ${scenarioName}`);
await page.goto(`${origin}/index.html${scenario.query ?? ''}`);
if (!scenario.noPick) await page.setInputFiles('#dir', gameDir);

const results = [];
const t0 = Date.now();
const canvasPoint = async (fx, fy) => {
  const box = await page.locator('#screen').boundingBox();
  return [box.x + fx * box.width, box.y + fy * box.height];
};
let mark = 0;
for (const step of scenario.steps) {
  const label = JSON.stringify(step, (k, v) => (v instanceof RegExp ? v.toString() : v));
  try {
    if (step.mark) mark = lines.length;
    if (step.waitFor) await waitFor(step.waitFor, step.timeout ?? 60000, step.since === 'mark' ? mark : 0);
    if (step.wait) await page.waitForTimeout(step.wait);
    if (lines.includes('page crashed')) throw new Error('page crashed');
    if (step.press) for (const key of [].concat(step.press)) { await page.keyboard.press(key); await page.waitForTimeout(step.gap ?? 150); }
    if (step.type) await page.keyboard.type(step.type, { delay: 80 });
    if (step.down) await page.keyboard.down(step.down);
    if (step.up) await page.keyboard.up(step.up);
    if (step.move) { const [x, y] = await canvasPoint(...step.move); await page.mouse.move(x, y, { steps: 5 }); }
    if (step.click) {
      const [x, y] = await canvasPoint(...step.click);
      await page.mouse.move(x, y, { steps: 5 });
      await page.waitForTimeout(100);
      await page.mouse.down();
      await page.waitForTimeout(80);
      await page.mouse.up();
    }
    if (step.clickOverlay) await page.click('#overlay');
    if (step.eval) await page.evaluate(step.eval);
    if (step.shot) {
      fs.mkdirSync(shotsDir, { recursive: true });
      await page.locator('#stage').screenshot({ path: path.join(shotsDir, `${step.shot}.png`) });
      record(`harness: screenshot ${step.shot}.png`);
    }
    results.push({ step: label, ok: true });
  } catch (e) {
    record(`harness: step failed ${label}: ${e.message}`);
    results.push({ step: label, ok: false, error: e.message });
    if (!step.optional) break;
  }
}
const remaining = Number(seconds) * 1000 - (Date.now() - t0);
if (remaining > 0 && scenario.runFull) await page.waitForTimeout(remaining).catch((e) => record(`harness: ${e.message}`));

fs.writeFileSync(logFile, `${lines.join('\n')}\n`);
await context.close();
server.close();

const text = lines.join('\n');
const frameLines = [...text.matchAll(/frame loop: (\d+) frames, ([\d.]+) fps over the last [\d.]+ s, ([\d.]+) s since start/g)];
const lastFrame = frameLines.at(-1);
const checks = {
  crossOriginIsolated: text.includes('crossOriginIsolated=true'),
  steps: results.every((r) => r.ok),
  noCrash: !/engine aborted|engine failed|pageerror|page crashed|worker error/.test(text),
  ...(scenario.checks ? scenario.checks(text, lastFrame) : {}),
};
console.log(JSON.stringify({ scenario: scenarioName, checks, frames: lastFrame?.[1], fps: lastFrame?.[2], seconds: lastFrame?.[3] }));
process.exit(Object.values(checks).every(Boolean) ? 0 : 1);
