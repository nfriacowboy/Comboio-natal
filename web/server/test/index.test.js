import test from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import net from 'node:net';
import { fileURLToPath } from 'node:url';

const INDEX = fileURLToPath(new URL('../src/index.js', import.meta.url));
const CWD = fileURLToPath(new URL('..', import.meta.url));

function startRelay(env) {
  return spawn(process.execPath, [INDEX], {
    cwd: CWD,
    env: { ...process.env, ESP_ALLOWED_CIDR: '', ESP_IP: '', ALLOWED_ORIGINS: '', ...env },
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}

async function runToExit(env) {
  const child = startRelay(env);
  let stderr = '';
  child.stderr.on('data', (chunk) => {
    stderr += chunk;
  });
  const timer = setTimeout(() => child.kill('SIGKILL'), 10000);
  timer.unref();
  const [code, signal] = await once(child, 'exit');
  clearTimeout(timer);
  return { code, signal, stderr };
}

async function stop(child) {
  if (child.exitCode === null && child.signalCode === null) {
    child.kill('SIGKILL');
    await once(child, 'exit');
  }
}

async function freePort() {
  const server = net.createServer();
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  const { port } = server.address();
  await new Promise((resolve) => server.close(resolve));
  return port;
}

function multipart({ ip, data, size }) {
  const boundary = `----indextest${Math.random().toString(16).slice(2)}`;
  const body = Buffer.concat([
    Buffer.from(`--${boundary}\r\nContent-Disposition: form-data; name="ip"\r\n\r\n${ip}\r\n`),
    Buffer.from(
      `--${boundary}\r\nContent-Disposition: form-data; name="id"\r\n\r\nupload-1234\r\n`,
    ),
    Buffer.from(`--${boundary}\r\nContent-Disposition: form-data; name="size"\r\n\r\n${size}\r\n`),
    Buffer.from(
      `--${boundary}\r\nContent-Disposition: form-data; name="file"; filename="Song.mp3"\r\n` +
        'Content-Type: audio/mpeg\r\n\r\n',
    ),
    Buffer.from(data),
    Buffer.from(`\r\n--${boundary}--\r\n`),
  ]);
  return { boundary, body };
}

test('refuses to start without ESP_ALLOWED_CIDR', { timeout: 10000 }, async () => {
  const { code, signal, stderr } = await runToExit({ PORT: '1' });
  assert.equal(signal, null);
  assert.equal(code, 1);
  assert.match(stderr, /^comboio-natal relay: ESP_ALLOWED_CIDR is required/m);
});

test('refuses to start with a public CIDR', { timeout: 10000 }, async () => {
  const { code, stderr } = await runToExit({ ESP_ALLOWED_CIDR: '8.8.8.0/24' });
  assert.equal(code, 1);
  assert.match(stderr, /^comboio-natal relay: ESP_ALLOWED_CIDR '8\.8\.8\.0\/24' is invalid: not an RFC 1918/m);
});

test('refuses to start with a prefix shorter than /16', { timeout: 10000 }, async () => {
  const { code, stderr } = await runToExit({ ESP_ALLOWED_CIDR: '192.168.0.0/15' });
  assert.equal(code, 1);
  assert.match(stderr, /prefix \/15 is outside \/16\.\.\/32/);
});

test('refuses to start when ESP_IP is outside ESP_ALLOWED_CIDR', { timeout: 10000 }, async () => {
  const { code, stderr } = await runToExit({
    ESP_ALLOWED_CIDR: '192.168.1.0/24',
    ESP_IP: '192.168.2.10',
  });
  assert.equal(code, 1);
  assert.match(
    stderr,
    /^comboio-natal relay: ESP_IP '192\.168\.2\.10' is outside ESP_ALLOWED_CIDR 192\.168\.1\.0\/24/m,
  );
});

test('refuses to start with an invalid ALLOWED_ORIGINS entry', { timeout: 10000 }, async () => {
  const { code, stderr } = await runToExit({
    ESP_ALLOWED_CIDR: '192.168.1.0/24',
    ALLOWED_ORIGINS: 'https://host.example/app',
  });
  assert.equal(code, 1);
  assert.match(
    stderr,
    /^comboio-natal relay: ALLOWED_ORIGINS is invalid: 'https:\/\/host\.example\/app' must be an origin without path/m,
  );
});

test('ESP_IP pins one address: another address inside the CIDR is rejected', { timeout: 15000 }, async () => {
  const port = await freePort();
  const child = startRelay({
    ESP_ALLOWED_CIDR: '192.168.1.0/24',
    ESP_IP: '192.168.1.50',
    PORT: String(port),
    UPLOAD_TOKEN: 'test-token',
  });
  let stdout = '';
  let stderr = '';
  child.stdout.on('data', (chunk) => {
    stdout += chunk;
  });
  child.stderr.on('data', (chunk) => {
    stderr += chunk;
  });
  try {
    const deadline = Date.now() + 10000;
    while (!/listening on port \d+/.test(stdout)) {
      if (child.exitCode !== null || Date.now() > deadline) {
        throw new Error(`relay did not start: ${stdout}${stderr}`);
      }
      await new Promise((resolve) => setTimeout(resolve, 20));
    }
    assert.match(stdout, new RegExp(`listening on port ${port}`));

    const data = Buffer.alloc(64, 7);
    const { boundary, body } = multipart({ ip: '192.168.1.60', data, size: data.length });
    const response = await fetch(`http://127.0.0.1:${port}/api/upload`, {
      method: 'POST',
      headers: {
        'Content-Type': `multipart/form-data; boundary=${boundary}`,
        'Sec-Fetch-Site': 'same-origin',
      },
      body,
    });
    assert.equal(response.status, 400);
    const payload = await response.json();
    assert.equal(payload.ok, false);
    assert.equal(payload.code, 'ip');
    assert.match(payload.message, /IP/);
  } finally {
    await stop(child);
  }
});
