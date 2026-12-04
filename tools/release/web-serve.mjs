#!/usr/bin/env node
// Serves the browser version of Tron 2.0 on this computer (serve.mjs at the top of the web release archive).
//   node serve.mjs [port]     default port 8080; open the address that it prints
// The server listens on 127.0.0.1 only. The page needs that address (or localhost): the browser gives
// SharedArrayBuffer only to a secure context.
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { serve } from './run/serve.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const port = Number(process.argv[2] ?? 8080);
const { origin } = await serve({
  '/build/': path.join(here, 'build'),
  '/run/': path.join(here, 'run'),
  '/': path.join(here, 'site'),
}, port);
console.log(`Tron 2.0: open ${origin}/index.html in Chrome, Firefox or Safari. Ctrl+C stops the server.`);
