// Same-origin gate for the upload relay.
// Pure module: no sockets, no environment access.
//
// A request is accepted when the browser's fetch metadata says same-origin, or
// when its Origin header names one of the configured origins. Origins are kept
// in URL.origin form (lowercase host, default port dropped), so
// https://host:443 and https://host are the same origin. "null", malformed
// values and values carrying a path, query or userinfo never match.

function parseOriginEntry(entry) {
  let url;
  try {
    url = new URL(entry);
  } catch {
    throw new Error(`'${entry}' is not a valid URL`);
  }
  if (url.protocol !== 'http:' && url.protocol !== 'https:') {
    throw new Error(`'${entry}' is not http(s)`);
  }
  if (url.username !== '' || url.password !== '') {
    throw new Error(`'${entry}' must not carry credentials`);
  }
  if (url.pathname !== '/' || url.search !== '' || url.hash !== '') {
    throw new Error(`'${entry}' must be an origin without path, query or fragment`);
  }
  return url.origin;
}

/**
 * Parse a comma-separated ALLOWED_ORIGINS value into a normalised Set.
 * An empty or blank value is an empty set (only same-origin fetch metadata passes).
 * Throws Error with a one-line reason on an unusable entry.
 *
 * @param {string} text
 * @returns {Set<string>}
 */
export function parseAllowedOrigins(text) {
  if (text === undefined || text === null) return new Set();
  if (typeof text !== 'string') throw new Error('expected a comma-separated origin list');
  const origins = new Set();
  for (const raw of text.split(',')) {
    const entry = raw.trim();
    if (entry === '') continue;
    origins.add(parseOriginEntry(entry));
  }
  return origins;
}

/**
 * True when the request may reach the upload or the WebSocket upgrade.
 * Sec-Fetch-Site same-origin wins; otherwise the Origin header must name a
 * configured origin (a listed Origin wins over a cross-site fetch metadata value).
 *
 * @param {Record<string, string | string[] | undefined>} headers node's req.headers
 * @param {Set<string>} allowedOrigins
 * @returns {boolean}
 */
export function isSameOriginRequest(headers, allowedOrigins) {
  if (headers['sec-fetch-site'] === 'same-origin') return true;
  const origin = headers.origin;
  if (typeof origin !== 'string' || origin === '' || origin === 'null') return false;
  let url;
  try {
    url = new URL(origin);
  } catch {
    return false;
  }
  if (url.protocol !== 'http:' && url.protocol !== 'https:') return false;
  if (url.username !== '' || url.password !== '') return false;
  if (url.pathname !== '/' || url.search !== '' || url.hash !== '') return false;
  return allowedOrigins.has(url.origin);
}
