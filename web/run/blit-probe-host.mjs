// Runs blit-probe/index.html in the installed Google Chrome (background, own profile) and prints, per
// variant, the pixel that WebGL reads back and the colour that the page shows (element screenshot).
//   PLAYWRIGHT_DIR=<dir above node_modules/playwright>/ node blit-probe-host.mjs [chrome args...]
import { createRequire } from 'node:module';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { serve } from './serve.mjs';

const { chromium } = createRequire(process.env.PLAYWRIGHT_DIR || '/opt/pw/')('playwright');
const here = path.dirname(new URL(import.meta.url).pathname);
const { server, origin } = await serve({ '/': path.join(here, 'blit-probe') }, Number(process.env.PAGE_PORT || 38792));
const port = Number(process.env.CDP_PORT || 39292);
const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'blit-probe-'));
execFileSync('open', ['-g', '-n', '-a', 'Google Chrome', '--args', `--remote-debugging-port=${port}`, `--user-data-dir=${profile}`,
  '--no-first-run', '--no-default-browser-check', '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding',
  ...process.argv.slice(2), 'about:blank']);
let browser;
for (let i = 0; i < 100 && !browser; i++) {
  try { browser = await chromium.connectOverCDP(`http://127.0.0.1:${port}`); } catch { await new Promise((r) => setTimeout(r, 200)); }
}
const cdp = await browser.newBrowserCDPSession();
// The finally closes this Chrome also after a timeout.
try {
  const page = browser.contexts()[0].pages()[0];
  page.on('console', (m) => console.log(`page: ${m.text()}`));
  await page.goto(`${origin}/index.html`);
  await page.waitForFunction(() => document.title.endsWith('(done)'), null, { timeout: 30000 });
  await page.waitForTimeout(500);
  console.log(`chrome: ${(await cdp.send('Browser.getVersion')).product}`);
  const gpu = await cdp.send('SystemInfo.getInfo');
  console.log(`gpu: ${gpu.gpu.devices.map((d) => d.deviceString).join(' | ')}; ${(gpu.gpu.auxAttributes?.glRenderer) ?? ''}`);
  const results = await page.evaluate(() => window.blitProbe);
  for (const name of Object.keys(results)) {
    const png = path.join(profile, `${name}.png`), bmp = path.join(profile, `${name}.bmp`);
    await page.locator(`#${name}`).screenshot({ path: png });
    execFileSync('sips', ['-s', 'format', 'bmp', png, '--out', bmp], { stdio: 'ignore' });
    const b = fs.readFileSync(bmp);
    const off = b.readUInt32LE(10), w = b.readInt32LE(18), h = Math.abs(b.readInt32LE(22)), px = b.readUInt16LE(28) / 8;
    const stride = Math.ceil((w * px) / 4) * 4, i = off + Math.floor(h / 2) * stride + Math.floor(w / 2) * px;
    const shown = [b[i + 2], b[i + 1], b[i]];
    console.log(`${name.padEnd(24)} read back ${results[name].px.slice(0, 3).join(',').padEnd(11)} shown ${shown.join(',')}  ${shown[0] > 200 && shown[1] < 50 ? 'red (expected)' : 'NOT red'}`);
  }
} finally {
  await cdp.send('Browser.close').catch(() => {});
}
server.close();
fs.rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 300 });
