import { createServer } from './server.js';

function envNumber(name, fallback) {
  const raw = process.env[name];
  if (raw === undefined || raw === '') return fallback;
  const value = Number(raw);
  return Number.isFinite(value) && value > 0 ? value : fallback;
}

const port = envNumber('PORT', 3000);
const relay = createServer({
  uploadToken: process.env.UPLOAD_TOKEN ?? '',
  maxUploadMb: envNumber('MAX_UPLOAD_MB', 50),
  espTimeoutMs: envNumber('ESP_TIMEOUT_MS', 30_000),
});

const listening = await relay.listen(port);
console.log(`comboio-natal relay listening on port ${listening}`);
