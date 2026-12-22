// Small pure helpers shared by several pages. No data is invented here:
// every function only reformats values that came from the backend.

// 3725 -> "1h 2m 5s"
export function formatUptime(totalSeconds) {
  if (typeof totalSeconds !== 'number' || totalSeconds < 0) return '—';
  const s = Math.floor(totalSeconds);
  const days = Math.floor(s / 86400);
  const hours = Math.floor((s % 86400) / 3600);
  const minutes = Math.floor((s % 3600) / 60);
  const seconds = s % 60;
  if (days > 0) return `${days}d ${hours}h ${minutes}m`;
  if (hours > 0) return `${hours}h ${minutes}m ${seconds}s`;
  if (minutes > 0) return `${minutes}m ${seconds}s`;
  return `${seconds}s`;
}

// remainingSeconds is null when the key never expires.
export function formatTtl(remainingSeconds) {
  if (remainingSeconds === null || remainingSeconds === undefined) return 'No expiry';
  return `${Math.ceil(remainingSeconds)}s`;
}

// The API client prefixes errors with "Backend request failed: ". Strip it for display.
export function cleanError(error) {
  const message = error instanceof Error ? error.message : String(error);
  return message.replace(/^Backend request failed:\s*/, '');
}

// Interpret a 1/0 or true/false reply. Returns null when the reply is something else,
// so callers can fall back to showing the raw server reply instead of guessing.
export function asFlag(result) {
  if (result === true || result === 1 || result === '1' || result === 'true') return true;
  if (result === false || result === 0 || result === '0' || result === 'false') return false;
  return null;
}

// Render any reply value as text for the console and message banners.
export function displayValue(result) {
  if (result === null || result === undefined) return '(nil)';
  if (typeof result === 'string') return result;
  return JSON.stringify(result);
}

// Keep only the newest `limit` items of a rolling sample list.
export function pushSample(list, value, limit) {
  const next = [...list, value];
  return next.length > limit ? next.slice(next.length - limit) : next;
}
