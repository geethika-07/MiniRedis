const REQUEST_TIMEOUT_MS = 5000;

// Decode the shared API envelope and give network, status, and JSON errors useful messages.
async function request(path, options = {}) {
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), REQUEST_TIMEOUT_MS);
  let response;
  try {
    response = await fetch(path, { ...options, signal: controller.signal });
  } catch (error) {
    clearTimeout(timer);
    if (error.name === 'AbortError') throw new Error(`Request timed out after ${REQUEST_TIMEOUT_MS} ms`);
    throw new Error('Backend offline: could not reach the Mini Redis API');
  }
  clearTimeout(timer);

  let payload;
  try {
    payload = await response.json();
  } catch {
    throw new Error(`Invalid JSON response from backend (HTTP ${response.status})`);
  }
  if (!response.ok || payload.ok !== true) {
    const detail = payload.error || `HTTP ${response.status}`;
    throw new Error(`Backend request failed: ${detail}`);
  }
  if (!Object.prototype.hasOwnProperty.call(payload, 'result')) {
    throw new Error('Invalid backend response: missing result');
  }
  return payload.result;
}

function post(path, body) {
  return request(path, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(body),
  });
}

function query(path, key) {
  return `${path}?key=${encodeURIComponent(key)}`;
}

export async function getStats() {
  const started = performance.now();
  const result = await request('/api/stats');
  return { ...result, latencyMs: Math.round(performance.now() - started) };
}

export const getKeys = () => request('/api/keys');
export const runCommand = (command) => post('/api/command', { command });
export const setKey = (key, value, ttlSeconds) => post('/api/set', {
  key,
  value,
  ...(ttlSeconds === undefined || ttlSeconds === '' ? {} : { ttlSeconds: Number(ttlSeconds) }),
});
export const getKey = (key) => request(query('/api/get', key));
export const delKey = (key) => post('/api/del', { key });
export const existsKey = (key) => request(query('/api/exists', key));
export const expireKey = (key, seconds) => post('/api/expire', { key, seconds: Number(seconds) });
