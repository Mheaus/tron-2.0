// Static server for the browser boot. It sends the headers that give crossOriginIsolated
// (SharedArrayBuffer): Cross-Origin-Opener-Policy and Cross-Origin-Embedder-Policy.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const TYPES = {
  '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript',
  '.json': 'application/json', '.wasm': 'application/wasm',
};

// mounts: { '/url-prefix/': '/directory/' }
export function serve(mounts, port = 0, host = '127.0.0.1') {
  const server = http.createServer((req, res) => {
    // A listener added before this one answered the request.
    if (req.dontServe) return;
    const url = new URL(req.url, 'http://x');
    const pathname = decodeURIComponent(url.pathname);
    const prefix = Object.keys(mounts).find((p) => pathname.startsWith(p));
    if (!prefix) { res.writeHead(404).end(); return; }
    const root = path.resolve(mounts[prefix]);
    let file = path.resolve(root, pathname.slice(prefix.length));
    if (file !== root && !file.startsWith(root + path.sep)) { res.writeHead(403).end(); return; }
    if (fs.existsSync(file) && fs.statSync(file).isDirectory()) file = path.join(file, 'index.html');
    if (!fs.existsSync(file)) { res.writeHead(404).end(); return; }
    res.writeHead(200, {
      'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream',
      'Cross-Origin-Opener-Policy': 'same-origin',
      'Cross-Origin-Embedder-Policy': 'require-corp',
      'Cross-Origin-Resource-Policy': 'same-origin',
      'Cache-Control': 'no-store',
    });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(port, host, () =>
    resolve({ server, origin: `http://${host}:${server.address().port}` })));
}
