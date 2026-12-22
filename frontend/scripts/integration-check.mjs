// Phase 8: frontend <-> backend integration check.
//
// What it does:
//   1. Starts the real mini_redis_server on free ports with a temporary data file.
//   2. Imports the dashboard's own API client (src/api/client.js) and calls every
//      function it exports against the live server.
//   3. Cross-checks the same data over the raw TCP port.
//   4. Restarts the server on the same data file to verify persistence.
//   5. Confirms the client reports a clear "offline" error when the server is down.
//   6. Runs `npm run build` to confirm the frontend compiles.
//
// What it does NOT do: render the pages in a browser. Check the UI by hand.
//
// Usage (from the frontend folder, Node 18+; no extra packages):
//   node scripts/integration-check.mjs            full check
//   node scripts/integration-check.mjs --skip-build
// Optional: set MINI_REDIS_SERVER to the full path of the server executable.

import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const frontendDir = path.resolve(here, '..');
const repoRoot = path.resolve(frontendDir, '..');
const skipBuild = process.argv.includes('--skip-build');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

// ---------- tiny test runner ----------
const results = [];
async function check(name, fn) {
  try {
    await fn();
    results.push({ name, ok: true });
    console.log(`PASS ${name}`);
  } catch (error) {
    results.push({ name, ok: false });
    console.log(`FAIL ${name}\n     ${error.message}`);
  }
}
function assert(condition, message) {
  if (!condition) throw new Error(message);
}
function assertEqual(actual, expected, label = 'value') {
  if (actual !== expected) {
    throw new Error(`${label}: expected ${JSON.stringify(expected)}, got ${JSON.stringify(actual)}`);
  }
}
async function assertRejects(promise, pattern, label) {
  try {
    await promise;
  } catch (error) {
    assert(pattern.test(error.message), `${label}: unexpected error "${error.message}"`);
    return;
  }
  throw new Error(`${label}: expected an error but the call succeeded`);
}

// ---------- helpers ----------
function findServer() {
  const exe = process.platform === 'win32' ? 'mini_redis_server.exe' : 'mini_redis_server';
  const candidates = [
    process.env.MINI_REDIS_SERVER,
    path.join(repoRoot, 'backend', 'build', exe),
    path.join(repoRoot, 'backend', 'build', 'Release', exe),
  ].filter(Boolean);
  return candidates.find((candidate) => existsSync(candidate));
}

function freePort() {
  return new Promise((resolve, reject) => {
    const probe = net.createServer();
    probe.on('error', reject);
    probe.listen(0, '127.0.0.1', () => {
      const { port } = probe.address();
      probe.close(() => resolve(port));
    });
  });
}

// Send one command line over the raw TCP port and return the first reply line.
function tcpCommand(port, line) {
  return new Promise((resolve, reject) => {
    const socket = net.createConnection({ host: '127.0.0.1', port });
    let buffer = '';
    const timer = setTimeout(() => { socket.destroy(); reject(new Error('TCP reply timed out')); }, 3000);
    socket.on('error', (error) => { clearTimeout(timer); reject(error); });
    socket.on('connect', () => socket.write(`${line}\n`));
    socket.on('data', (chunk) => {
      buffer += chunk.toString('utf8');
      const newline = buffer.indexOf('\n');
      if (newline !== -1) {
        clearTimeout(timer);
        socket.end();
        resolve(buffer.slice(0, newline).replace(/\r$/, ''));
      }
    });
  });
}

// ---------- server lifecycle ----------
let child = null;
let serverLog = '';
let tcpPort;
let httpPort;
let dataDir;
let dataFile;
let base;

async function startServer(serverPath) {
  serverLog = '';
  child = spawn(
    serverPath,
    ['--tcp-port', String(tcpPort), '--http-port', String(httpPort), '--data-file', dataFile],
    { cwd: path.join(repoRoot, 'backend'), stdio: ['ignore', 'pipe', 'pipe'] },
  );
  child.stdout.on('data', (d) => { serverLog += d; });
  child.stderr.on('data', (d) => { serverLog += d; });
  for (let attempt = 0; attempt < 40; attempt += 1) {
    if (child.exitCode !== null) throw new Error(`Server exited early:\n${serverLog}`);
    try {
      const response = await fetch(`${base}/api/stats`);
      if (response.ok) return;
    } catch {
      // not listening yet
    }
    await sleep(250);
  }
  throw new Error(`Server did not become ready:\n${serverLog}`);
}

async function stopServer() {
  if (!child) return;
  const running = child;
  child = null;
  if (running.exitCode !== null) return;
  await new Promise((resolve) => {
    const timer = setTimeout(resolve, 3000);
    running.once('exit', () => { clearTimeout(timer); resolve(); });
    running.kill();
  });
}

// ---------- main ----------
async function main() {
  const serverPath = findServer();
  if (!serverPath) {
    console.log('Could not find mini_redis_server. Build the backend first, or set MINI_REDIS_SERVER.');
    process.exit(2);
  }

  tcpPort = await freePort();
  httpPort = await freePort();
  dataDir = mkdtempSync(path.join(os.tmpdir(), 'mini-redis-it-'));
  dataFile = path.join(dataDir, 'it.aof');
  base = `http://127.0.0.1:${httpPort}`;
  console.log(`Server: ${serverPath}\nTCP ${tcpPort}, HTTP ${httpPort}, data file ${dataFile}\n`);

  // The real client uses relative URLs (/api/...) that the Vite proxy resolves in the
  // browser. In Node we point those same paths at the test server instead.
  const realFetch = globalThis.fetch;
  globalThis.fetch = (url, options) => realFetch(typeof url === 'string' && url.startsWith('/') ? base + url : url, options);
  const api = await import(pathToFileURL(path.join(frontendDir, 'src', 'api', 'client.js')).href);

  try {
    await startServer(serverPath);

    // ----- stats -----
    await check('getStats returns the fields the dashboard needs', async () => {
      const stats = await api.getStats();
      assertEqual(stats.status, 'online', 'status');
      for (const field of ['keyCount', 'totalCommands', 'activeClients', 'uptimeSeconds', 'tcpPort', 'httpPort', 'latencyMs']) {
        assertEqual(typeof stats[field], 'number', field);
      }
      assertEqual(stats.tcpPort, tcpPort, 'tcpPort');
      assertEqual(stats.httpPort, httpPort, 'httpPort');
      assertEqual(typeof stats.dataFile, 'string', 'dataFile');
    });

    await check('polling /api/stats does not increase totalCommands', async () => {
      const first = await api.getStats();
      await api.getStats();
      await api.getStats();
      const last = await api.getStats();
      assertEqual(last.totalCommands, first.totalCommands, 'totalCommands');
    });

    // ----- key operations through the client -----
    await check('setKey + getKey round-trip, including spaces and quotes', async () => {
      await api.setKey('greeting', 'hello world');
      assertEqual(await api.getKey('greeting'), 'hello world', 'plain value');
      await api.setKey('quoted', 'say "hi" there');
      assertEqual(await api.getKey('quoted'), 'say "hi" there', 'quoted value');
    });

    await check('existsKey true for present key, false for missing key', async () => {
      assertEqual(await api.existsKey('greeting'), true, 'present');
      assertEqual(await api.existsKey('nope'), false, 'missing');
    });

    await check('getKey on a missing key gives a clear error', async () => {
      await assertRejects(api.getKey('nope'), /./, 'missing key');
    });

    await check('setKey with ttl, then getKeys shows value, type and remaining time', async () => {
      await api.setKey('session', 'abc', 60);
      const keys = await api.getKeys();
      const entry = keys.find((k) => k.key === 'session');
      assert(entry, 'session key missing from getKeys');
      assertEqual(entry.value, 'abc', 'value');
      assertEqual(entry.type, 'string', 'type');
      assert(typeof entry.remainingSeconds === 'number' && entry.remainingSeconds > 0 && entry.remainingSeconds <= 60,
        `remainingSeconds out of range: ${entry.remainingSeconds}`);
      const plain = keys.find((k) => k.key === 'greeting');
      assertEqual(plain.remainingSeconds, null, 'no-expiry key remainingSeconds');
    });

    await check('expireKey sets a TTL on an existing key', async () => {
      await api.expireKey('greeting', 90);
      const entry = (await api.getKeys()).find((k) => k.key === 'greeting');
      assert(entry.remainingSeconds > 0 && entry.remainingSeconds <= 90, `remainingSeconds: ${entry.remainingSeconds}`);
    });

    await check('a 1-second TTL key disappears by itself', async () => {
      await api.setKey('shortlived', 'x', 1);
      assertEqual(await api.existsKey('shortlived'), true, 'before expiry');
      await sleep(2500);
      assertEqual(await api.existsKey('shortlived'), false, 'after expiry');
      assert(!(await api.getKeys()).some((k) => k.key === 'shortlived'), 'still listed in getKeys');
    });

    await check('delKey removes a key', async () => {
      await api.delKey('quoted');
      assertEqual(await api.existsKey('quoted'), false, 'after delete');
    });

    await check('bad input is rejected with a clear error', async () => {
      await assertRejects(api.setKey('', 'v'), /./, 'empty key');
      await assertRejects(api.expireKey('greeting', -5), /./, 'negative seconds');
    });

    // ----- console command endpoint -----
    await check('runCommand returns PONG for PING', async () => {
      assertEqual(await api.runCommand('PING'), 'PONG', 'reply');
    });

    await check('runCommand handles quoted SET/GET', async () => {
      await api.runCommand('SET console "two words"');
      assertEqual(await api.runCommand('GET console'), 'two words', 'reply');
    });

    await check('runCommand reports an unknown command as an error', async () => {
      let message;
      try {
        message = String(await api.runCommand('FOOBAR'));
      } catch (error) {
        message = error.message;
      }
      assert(/err|unknown/i.test(message), `unexpected reply: ${message}`);
    });

    // ----- same data over TCP -----
    await check('data written over HTTP is visible over TCP', async () => {
      assertEqual(await tcpCommand(tcpPort, 'GET greeting'), 'hello world', 'TCP GET');
    });

    await check('data written over TCP is visible over HTTP', async () => {
      assertEqual(await tcpCommand(tcpPort, 'SET fromtcp "tcp value"'), 'OK', 'TCP SET');
      assertEqual(await api.getKey('fromtcp'), 'tcp value', 'HTTP GET');
    });

    // ----- persistence -----
    await check('data and remaining TTL survive a server restart', async () => {
      await api.setKey('persist:value', 'kept across restart');
      await api.setKey('persist:ttl', 'ttl value', 100);
      await sleep(2000); // so a "fresh" 100s TTL would be detectable after restart
      await stopServer();
      await startServer(serverPath);
      assertEqual(await api.getKey('persist:value'), 'kept across restart', 'value after restart');
      const entry = (await api.getKeys()).find((k) => k.key === 'persist:ttl');
      assert(entry, 'ttl key lost after restart');
      assert(entry.remainingSeconds > 0 && entry.remainingSeconds <= 99,
        `TTL was reset or lost: remainingSeconds=${entry.remainingSeconds}`);
      assertEqual(await api.existsKey('quoted'), false, 'deleted key must stay deleted');
      assertEqual(await api.existsKey('shortlived'), false, 'expired key must not return');
    });

    // ----- offline handling -----
    await stopServer();
    await check('client reports a clear offline error when the server is down', async () => {
      await assertRejects(api.getStats(), /offline|could not reach/i, 'getStats while offline');
    });
  } finally {
    await stopServer();
    rmSync(dataDir, { recursive: true, force: true });
  }

  // ----- frontend build -----
  if (skipBuild) {
    console.log('SKIP frontend build (--skip-build)');
  } else {
    await check('frontend builds with npm run build', async () => {
      const build = spawnSync('npm', ['run', 'build'], { cwd: frontendDir, shell: true, encoding: 'utf8' });
      assertEqual(build.status, 0, `npm run build exit code\n${build.stdout}\n${build.stderr}`);
    });
  }

  const failed = results.filter((r) => !r.ok).length;
  console.log(`\nIntegration summary: ${results.length - failed} passed, ${failed} failed.`);
  console.log('Not covered: browser rendering of the pages (verify visually).');
  process.exit(failed === 0 ? 0 : 1);
}

main().catch(async (error) => {
  console.log(`Integration check crashed: ${error.stack || error.message}`);
  await stopServer();
  if (dataDir) rmSync(dataDir, { recursive: true, force: true });
  process.exit(2);
});
