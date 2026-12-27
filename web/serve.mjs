import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';

// Serve this self-contained static edition only, never the parent checkout.
const files = {
  '/index.html':'text/html; charset=utf-8',
  '/physics.mjs':'text/javascript; charset=utf-8',
  '/vendor/three.module.min.js':'text/javascript; charset=utf-8',
  '/vendor/LICENSE':'text/plain; charset=utf-8',
  '/art/backglass.jpg':'image/jpeg',
  '/art/playfield.jpg':'image/jpeg',
  '/art/side.jpg':'image/jpeg',
  '/sfx/bumper.wav':'audio/wav',
  '/sfx/cheshire.wav':'audio/wav',
  '/sfx/drain.wav':'audio/wav',
  '/sfx/flipper.wav':'audio/wav',
  '/sfx/gameover.wav':'audio/wav',
  '/sfx/plunger.wav':'audio/wav',
};
const server = createServer(async (req, res) => {
  if (req.method !== 'GET' && req.method !== 'HEAD') {
    res.writeHead(405, { Allow: 'GET, HEAD' }).end(); return;
  }
  let path;
  try { path = new URL(req.url, 'http://127.0.0.1').pathname; }
  catch { res.writeHead(400).end(); return; }
  if (path === '/') path = '/index.html';
  if (!Object.hasOwn(files, path)) { res.writeHead(404).end(); return; }
  try {
    const content = await readFile(new URL('.' + path, import.meta.url));
    res.writeHead(200, {'Content-Type':files[path], 'Content-Length':content.length});
    res.end(req.method === 'HEAD' ? undefined : content);
  } catch { res.writeHead(500).end(); }
});
server.on('error', error => {
  console.error('Could not start Wonderland: ' + error.message);
  process.exitCode = 1;
});
server.listen(4173, '127.0.0.1', () => console.log('Wonderland Royal Pinball: http://127.0.0.1:4173/ (Ctrl+C to stop)'));
