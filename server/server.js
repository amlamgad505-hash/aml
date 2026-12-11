// =====================================================================
//  server/server.js — the edge process for SOCIALY.
//
//  Responsibilities (deliberately thin):
//    1. start the native C++17 core as a child process
//    2. serve the built React bundle from client/dist
//    3. proxy /api/* straight through to the core
//
//  No business logic lives here: every rule (graph, heap, trie, BFS,
//  undo stack, auth) is enforced by the C++ process.
// =====================================================================
import { createServer, request as httpRequest } from 'node:http';
import { spawn } from 'node:child_process';
import { createReadStream, existsSync, statSync } from 'node:fs';
import { extname, join, normalize, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = fileURLToPath(new URL('.', import.meta.url));
const root = resolve(here, '..');

const PORT = Number(process.env.PORT || 3000);
const CORE_PORT = Number(process.env.CORE_PORT || 8081);
const CORE_HOST = '127.0.0.1';
const CORE_BIN = process.env.CORE_BIN || join(root, 'cpp', 'core', 'socialy_core');
const DIST = process.env.CLIENT_DIST || join(root, 'client', 'dist');
const INDEX = join(DIST, 'index.html');

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.mjs': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.jpeg': 'image/jpeg',
  '.gif': 'image/gif',
  '.webp': 'image/webp',
  '.ico': 'image/x-icon',
  '.woff': 'font/woff',
  '.woff2': 'font/woff2',
  '.ttf': 'font/ttf',
  '.txt': 'text/plain; charset=utf-8',
  '.map': 'application/json; charset=utf-8',
};

// ---------------------------------------------------------------------
// Native core lifecycle
// ---------------------------------------------------------------------
let core = null;
let coreReady = false;
let coreRestarts = 0;
let shuttingDown = false;

function startCore() {
  if (!existsSync(CORE_BIN)) {
    console.error(`[edge] core binary missing at ${CORE_BIN} — run "npm run build:core"`);
    return;
  }

  core = spawn(CORE_BIN, [], {
    cwd: join(root, 'cpp', 'core'),
    env: {
      ...process.env,
      CORE_PORT: String(CORE_PORT),
      // DATABASE_URL is optional; the core falls back to in-memory state.
    },
    stdio: ['ignore', 'pipe', 'pipe'],
  });

  core.stdout.on('data', (b) => process.stdout.write(`[core] ${b}`));
  core.stderr.on('data', (b) => process.stderr.write(`[core] ${b}`));

  core.on('exit', (code, signal) => {
    coreReady = false;
    if (shuttingDown) return;
    console.error(`[edge] core exited (code=${code} signal=${signal})`);
    if (coreRestarts < 5) {
      coreRestarts += 1;
      setTimeout(startCore, 500 * coreRestarts);
    }
  });
}

async function waitForCore(timeoutMs = 25000) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const ok = await new Promise((done) => {
      const req = httpRequest(
        { host: CORE_HOST, port: CORE_PORT, path: '/api/v1/meta', method: 'GET', timeout: 1200 },
        (res) => {
          res.resume();
          done(res.statusCode === 200);
        },
      );
      req.on('error', () => done(false));
      req.on('timeout', () => {
        req.destroy();
        done(false);
      });
      req.end();
    });
    if (ok) {
      coreReady = true;
      return true;
    }
    await new Promise((r) => setTimeout(r, 250));
  }
  return false;
}

// ---------------------------------------------------------------------
// Static files
// ---------------------------------------------------------------------
function sendFile(res, filePath, statusCode = 200) {
  const type = MIME[extname(filePath).toLowerCase()] || 'application/octet-stream';
  res.writeHead(statusCode, {
    'Content-Type': type,
    'Cache-Control': filePath === INDEX ? 'no-cache' : 'public, max-age=31536000, immutable',
  });
  createReadStream(filePath).pipe(res);
}

function serveStatic(req, res, pathname) {
  if (!existsSync(INDEX)) {
    res.writeHead(503, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end('Client bundle missing. Run "npm run build".');
    return;
  }

  const decoded = decodeURIComponent(pathname);
  const candidate = normalize(join(DIST, decoded));
  if (candidate.startsWith(DIST) && existsSync(candidate) && statSync(candidate).isFile()) {
    sendFile(res, candidate);
    return;
  }

  // Single-page app: unknown paths fall back to the shell.
  sendFile(res, INDEX);
}

// ---------------------------------------------------------------------
// API proxy
// ---------------------------------------------------------------------
function proxy(req, res, pathname) {
  if (!coreReady) {
    res.writeHead(503, { 'Content-Type': 'application/json; charset=utf-8' });
    res.end(JSON.stringify({ error: 'The SOCIALY core is still starting. Try again in a moment.' }));
    return;
  }

  const headers = { ...req.headers, host: `${CORE_HOST}:${CORE_PORT}` };
  delete headers.connection;

  const upstream = httpRequest(
    {
      host: CORE_HOST,
      port: CORE_PORT,
      method: req.method,
      path: pathname + (req.url.includes('?') ? req.url.slice(req.url.indexOf('?')) : ''),
      headers,
    },
    (up) => {
      const outHeaders = { ...up.headers };
      delete outHeaders.connection;
      delete outHeaders['keep-alive'];
      delete outHeaders['transfer-encoding'];
      res.writeHead(up.statusCode || 502, outHeaders);
      up.pipe(res);
    },
  );

  upstream.on('error', (err) => {
    console.error('[edge] proxy error:', err.message);
    if (!res.headersSent) {
      res.writeHead(502, { 'Content-Type': 'application/json; charset=utf-8' });
      res.end(JSON.stringify({ error: 'The SOCIALY core did not answer. Please retry.' }));
    } else {
      res.end();
    }
  });

  req.pipe(upstream);
}

// ---------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------
const server = createServer((req, res) => {
  const url = req.url || '/';
  const pathname = url.split('?')[0];

  if (pathname === '/healthz') {
    res.writeHead(coreReady ? 200 : 503, { 'Content-Type': 'application/json; charset=utf-8' });
    res.end(JSON.stringify({ ok: coreReady, core: coreReady ? 'ready' : 'starting' }));
    return;
  }

  if (pathname === '/api' || pathname.startsWith('/api/')) {
    proxy(req, res, pathname);
    return;
  }

  if (req.method !== 'GET' && req.method !== 'HEAD') {
    res.writeHead(405, { 'Content-Type': 'text/plain; charset=utf-8' });
    res.end('Method Not Allowed');
    return;
  }

  serveStatic(req, res, pathname);
});

function shutdown(signal) {
  shuttingDown = true;
  console.log(`[edge] ${signal} received — stopping`);
  server.close(() => {
    if (core && !core.killed) core.kill('SIGTERM');
    process.exit(0);
  });
  setTimeout(() => {
    if (core && !core.killed) core.kill('SIGKILL');
    process.exit(0);
  }, 4000).unref();
}

process.on('SIGTERM', () => shutdown('SIGTERM'));
process.on('SIGINT', () => shutdown('SIGINT'));

startCore();

server.listen(PORT, '0.0.0.0', async () => {
  console.log(`[edge] listening on 0.0.0.0:${PORT}`);
  const ok = await waitForCore();
  console.log(ok ? `[edge] core ready on ${CORE_HOST}:${CORE_PORT}` : '[edge] core did not report ready');
});
