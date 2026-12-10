import { createServer } from './server.js';
import { parseCidr } from './cidr.js';
import { parseAllowedOrigins } from './origin.js';

function envNumber(name, fallback) {
  const raw = process.env[name];
  if (raw === undefined || raw === '') return fallback;
  const value = Number(raw);
  return Number.isFinite(value) && value > 0 ? value : fallback;
}

function failStart(message) {
  console.error(`comboio-natal relay: ${message}`);
  process.exit(1);
}

// The ESP32 target is pinned from the environment: an RFC 1918 network
// (ESP_ALLOWED_CIDR, required) and optionally one exact address inside it
// (ESP_IP). Anything else is refused before a connection or a token exists.
function resolveAllowIp() {
  const cidrText = process.env.ESP_ALLOWED_CIDR;
  if (cidrText === undefined || cidrText === '') {
    failStart('ESP_ALLOWED_CIDR is required (e.g. 192.168.1.0/24)');
  }
  let allowed;
  try {
    allowed = parseCidr(cidrText);
  } catch (error) {
    failStart(`ESP_ALLOWED_CIDR '${cidrText}' is invalid: ${error.message}`);
  }
  const espIp = process.env.ESP_IP ?? '';
  if (espIp !== '' && !allowed.contains(espIp)) {
    failStart(`ESP_IP '${espIp}' is outside ESP_ALLOWED_CIDR ${allowed.text}`);
  }
  return (ip) => allowed.contains(ip) && (espIp === '' || ip === espIp);
}

const allowIp = resolveAllowIp();

// Browser origins allowed to upload or open the progress WebSocket. Optional:
// an empty list still accepts Sec-Fetch-Site: same-origin requests.
function resolveAllowedOrigins() {
  try {
    return parseAllowedOrigins(process.env.ALLOWED_ORIGINS ?? '');
  } catch (error) {
    failStart(`ALLOWED_ORIGINS is invalid: ${error.message}`);
  }
}

const allowedOrigins = resolveAllowedOrigins();
const port = envNumber('PORT', 3000);
const relay = createServer({
  uploadToken: process.env.UPLOAD_TOKEN ?? '',
  maxUploadMb: envNumber('MAX_UPLOAD_MB', 50),
  espTimeoutMs: envNumber('ESP_TIMEOUT_MS', 30_000),
  allowIp,
  allowedOrigins,
});

const listening = await relay.listen(port);
console.log(`comboio-natal relay listening on port ${listening}`);
