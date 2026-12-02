import test from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';
import { once } from 'node:events';
import WebSocket from 'ws';
import { createServer } from '../src/server.js';

const TOKEN = 'relay-secret-token';

async function waitFor(predicate, timeoutMs = 5000) {
  const started = Date.now();
  while (!predicate()) {
    if (Date.now() - started > timeoutMs) throw new Error('condition not met in time');
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
}

function extractFile(record) {
  const contentType = record.headers['content-type'] ?? '';
  const boundary = /boundary=([^;]+)/.exec(contentType)?.[1];
  if (!boundary || !record.body) return null;
  const headerEnd = record.body.indexOf('\r\n\r\n');
  if (headerEnd === -1) return null;
  const start = headerEnd + 4;
  const end = record.body.indexOf(`\r\n--${boundary}--`, start);
  if (end === -1) return null;
  return record.body.subarray(start, end);
}

function respondOk(_req, res, record) {
  const body = JSON.stringify({
    ok: true,
    name: 'Song.mp3',
    bytes: record.file ? record.file.length : 0,
  });
  res.writeHead(200, { 'Content-Type': 'application/json' });
  res.end(body);
}

async function startFakeEsp(onFile) {
  const state = { requests: [], aborted: 0 };
  const server = http.createServer((req, res) => {
    const record = {
      method: req.method,
      url: req.url,
      headers: req.headers,
      body: null,
      file: null,
      complete: false,
      aborted: false,
    };
    state.requests.push(record);
    const chunks = [];
    const markAborted = () => {
      if (record.aborted) return;
      record.aborted = true;
      state.aborted += 1;
    };
    req.on('data', (chunk) => chunks.push(chunk));
    req.on('aborted', markAborted);
    req.on('close', () => {
      if (!record.complete) markAborted();
    });
    req.on('error', () => {});
    req.on('end', () => {
      record.complete = true;
      record.body = Buffer.concat(chunks);
      record.file = extractFile(record);
      onFile(req, res, record);
    });
  });
  server.on('clientError', (_error, socket) => socket.destroy());
  server.listen(0, '127.0.0.1');
  await once(server, 'listening');
  return {
    port: server.address().port,
    state,
    close() {
      if (typeof server.closeAllConnections === 'function') server.closeAllConnections();
      return new Promise((resolve) => server.close(() => resolve()));
    },
  };
}

async function startRelay(options = {}) {
  const relay = createServer({ uploadToken: TOKEN, ...options });
  const port = await relay.listen(0);
  return { relay, port };
}

function multipartBody({ name, data, ip, id, size, omit = [] }) {
  const boundary = `----relaytest${Math.random().toString(16).slice(2)}`;
  const parts = [];
  const field = (fieldName, value) => {
    if (omit.includes(fieldName)) return;
    parts.push(
      Buffer.from(
        `--${boundary}\r\nContent-Disposition: form-data; name="${fieldName}"\r\n\r\n${value}\r\n`,
      ),
    );
  };
  field('ip', ip);
  field('id', id);
  field('size', String(size));
  parts.push(
    Buffer.from(
      `--${boundary}\r\nContent-Disposition: form-data; name="file"; filename="${name}"\r\n` +
        'Content-Type: audio/mpeg\r\n\r\n',
    ),
  );
  parts.push(Buffer.from(data));
  parts.push(Buffer.from(`\r\n--${boundary}--\r\n`));
  return { boundary, body: Buffer.concat(parts) };
}

async function postUpload(port, options) {
  const { boundary, body } = multipartBody(options);
  const headers = { 'Content-Type': `multipart/form-data; boundary=${boundary}` };
  if (options.token !== undefined) headers['X-Upload-Token'] = options.token;
  return fetch(`http://127.0.0.1:${port}/api/upload`, { method: 'POST', headers, body });
}

function connectWs(port, id) {
  const ws = new WebSocket(`ws://127.0.0.1:${port}/api/ws?id=${encodeURIComponent(id)}`);
  const messages = [];
  ws.on('message', (data) => {
    try {
      messages.push(JSON.parse(data.toString()));
    } catch {
      // ignore malformed frames
    }
  });
  ws.on('error', () => {});
  return {
    ws,
    messages,
    async waitForType(type, timeoutMs = 5000) {
      await waitFor(() => messages.some((message) => message.type === type), timeoutMs);
      return messages.find((message) => message.type === type);
    },
    close() {
      try {
        ws.terminate();
      } catch {
        // already closed
      }
    },
  };
}

function testPayload(size) {
  const data = Buffer.alloc(size);
  for (let i = 0; i < size; i += 1) data[i] = i % 251;
  return data;
}

test(
  'streams the file to the ESP32 and reports progress and done over the WebSocket',
  { timeout: 15000 },
  async () => {
    const fake = await startFakeEsp(respondOk);
    const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
    const client = connectWs(port, 'upload-1234');
    try {
      await once(client.ws, 'open');
      const data = testPayload(300 * 1024);
      const response = await postUpload(port, {
        name: 'Song.mp3',
        data,
        ip: '127.0.0.1',
        id: 'upload-1234',
        size: data.length,
        // A browser-supplied token must never reach the device.
        token: 'from-browser-must-be-ignored',
      });
      assert.equal(response.status, 200);
      assert.deepEqual(await response.json(), { ok: true, name: 'Song.mp3', bytes: data.length });

      const done = await client.waitForType('done');
      assert.deepEqual(done, { type: 'done', name: 'Song.mp3', bytes: data.length });

      const progress = client.messages.filter((message) => message.type === 'progress');
      assert.ok(progress.length >= 1, 'expected at least one progress event');
      for (const event of progress) {
        assert.equal(event.total, data.length);
        assert.ok(event.sent >= 0 && event.sent <= data.length);
      }

      assert.equal(fake.state.requests.length, 1);
      const record = fake.state.requests[0];
      assert.equal(record.method, 'POST');
      assert.equal(record.url, '/upload');
      assert.equal(record.headers['x-upload-token'], TOKEN);
      assert.equal(record.headers['content-length'], String(record.body.length));
      assert.ok(record.file, 'the fake ESP32 should have received a file part');
      assert.ok(record.file.equals(data), 'the fake ESP32 should receive the exact bytes');
    } finally {
      client.close();
      await relay.close();
      await fake.close();
    }
  },
);

test('rejects a non-private ip with 400 without contacting the device', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp(respondOk);
  const { relay, port } = await startRelay({ espPort: fake.port });
  try {
    const data = testPayload(1024);
    const response = await postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '8.8.8.8',
      id: 'upload-1234',
      size: data.length,
    });
    assert.equal(response.status, 400);
    const body = await response.json();
    assert.equal(body.ok, false);
    assert.equal(body.code, 'ip');
    assert.match(body.message, /IP/);
    await new Promise((resolve) => setTimeout(resolve, 50));
    assert.equal(fake.state.requests.length, 0);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('rejects a file name without the mp3 extension', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp(respondOk);
  const { relay, port } = await startRelay({ espPort: fake.port });
  try {
    const data = testPayload(1024);
    const response = await postUpload(port, {
      name: 'song.wav',
      data,
      ip: '10.0.0.1',
      id: 'upload-1234',
      size: data.length,
    });
    assert.equal(response.status, 400);
    const body = await response.json();
    assert.equal(body.code, 'name');
    assert.match(body.message, /\.mp3/);
    assert.equal(fake.state.requests.length, 0);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('maps an ESP32 507 to a Portuguese space message', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp((_req, res) => {
    res.writeHead(507, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: false, error: 'space' }));
  });
  const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
  const client = connectWs(port, 'upload-1234');
  try {
    await once(client.ws, 'open');
    const data = testPayload(1024);
    const response = await postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-1234',
      size: data.length,
    });
    assert.equal(response.status, 507);
    const body = await response.json();
    assert.deepEqual(body.ok, false);
    assert.equal(body.code, 'space');
    assert.match(body.message, /espaço/i);

    const event = await client.waitForType('error');
    assert.equal(event.code, 'space');
    assert.match(event.message, /espaço/i);
    assert.equal(event.type, 'error');
  } finally {
    client.close();
    await relay.close();
    await fake.close();
  }
});

test('maps an ESP32 409 exists to a Portuguese message', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp((_req, res) => {
    res.writeHead(409, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify({ ok: false, error: 'exists' }));
  });
  const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
  try {
    const data = testPayload(1024);
    const response = await postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-1234',
      size: data.length,
    });
    assert.equal(response.status, 409);
    const body = await response.json();
    assert.equal(body.code, 'exists');
    assert.match(body.message, /Já existe/);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('rejects a second concurrent upload with 409', { timeout: 15000 }, async () => {
  let seenResolve;
  const seen = new Promise((resolve) => {
    seenResolve = resolve;
  });
  const fake = await startFakeEsp((req, res, record) => {
    seenResolve();
    setTimeout(() => respondOk(req, res, record), 400);
  });
  const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
  try {
    const data = testPayload(4096);
    const first = postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-1234',
      size: data.length,
    });
    await seen;
    const second = await postUpload(port, {
      name: 'Other.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-5678',
      size: data.length,
    });
    assert.equal(second.status, 409);
    const body = await second.json();
    assert.equal(body.code, 'busy');
    assert.match(body.message, /envio em curso/);

    const firstResponse = await first;
    assert.equal(firstResponse.status, 200);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test(
  'rejects an oversize stream with 413 and aborts the device request',
  { timeout: 15000 },
  async () => {
    const maxUploadMb = 0.001; // 1048 bytes
    const maxBytes = Math.floor(maxUploadMb * 1024 * 1024);
    const fake = await startFakeEsp(respondOk);
    const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port, maxUploadMb });
    try {
      const data = testPayload(maxBytes + 4000);
      const response = await postUpload(port, {
        name: 'Song.mp3',
        data,
        ip: '127.0.0.1',
        id: 'upload-1234',
        size: maxBytes,
      });
      assert.equal(response.status, 413);
      const body = await response.json();
      assert.equal(body.ok, false);
      assert.equal(body.code, 'size');
      assert.match(body.message, /limite/);

      await waitFor(() => fake.state.aborted > 0, 5000);
      const record = fake.state.requests[0];
      assert.equal(record.headers['x-upload-token'], TOKEN);
      assert.equal(record.aborted, true, 'the device request should have been aborted');
      assert.ok(
        record.body === null || record.body.length < Number(record.headers['content-length']),
        'the device should not receive the whole declared body',
      );
    } finally {
      await relay.close();
      await fake.close();
    }
  },
);

test('rejects a file longer than the declared size', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp(respondOk);
  const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
  try {
    const data = testPayload(4096);
    const response = await postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-1234',
      size: 1024,
    });
    assert.equal(response.status, 400);
    const body = await response.json();
    assert.equal(body.code, 'size');
    await waitFor(() => fake.state.aborted > 0, 5000);
    assert.equal(fake.state.requests[0].aborted, true);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('maps a silent ESP32 to 504 after the timeout', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp(() => {
    // never respond: the relay's ESP_TIMEOUT_MS must fire
  });
  const { relay, port } = await startRelay({
    allowIp: () => true,
    espPort: fake.port,
    espTimeoutMs: 100,
  });
  try {
    const data = testPayload(1024);
    const response = await postUpload(port, {
      name: 'Song.mp3',
      data,
      ip: '127.0.0.1',
      id: 'upload-1234',
      size: data.length,
    });
    assert.equal(response.status, 504);
    const body = await response.json();
    assert.equal(body.code, 'timeout');
    assert.match(body.message, /tempo/);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('requires the ip, id and size fields before the file part', { timeout: 10000 }, async () => {
  const fake = await startFakeEsp(respondOk);
  const { relay, port } = await startRelay({ allowIp: () => true, espPort: fake.port });
  try {
    const boundary = '----filefirst';
    const body = Buffer.concat([
      Buffer.from(
        `--${boundary}\r\nContent-Disposition: form-data; name="file"; filename="Song.mp3"\r\n\r\n`,
      ),
      testPayload(64),
      Buffer.from(
        `\r\n--${boundary}\r\nContent-Disposition: form-data; name="ip"\r\n\r\n127.0.0.1\r\n` +
          `--${boundary}\r\nContent-Disposition: form-data; name="id"\r\n\r\nupload-1234\r\n` +
          `--${boundary}\r\nContent-Disposition: form-data; name="size"\r\n\r\n64\r\n` +
          `--${boundary}--\r\n`,
      ),
    ]);
    const response = await fetch(`http://127.0.0.1:${port}/api/upload`, {
      method: 'POST',
      headers: { 'Content-Type': `multipart/form-data; boundary=${boundary}` },
      body,
    });
    assert.equal(response.status, 400);
    const parsed = await response.json();
    assert.equal(parsed.ok, false);
    assert.equal(fake.state.requests.length, 0);
  } finally {
    await relay.close();
    await fake.close();
  }
});

test('serves /api/health and 404s everything else', { timeout: 10000 }, async () => {
  const { relay, port } = await startRelay();
  try {
    const health = await fetch(`http://127.0.0.1:${port}/api/health`);
    assert.equal(health.status, 200);
    assert.deepEqual(await health.json(), { ok: true });

    const missing = await fetch(`http://127.0.0.1:${port}/nope`);
    assert.equal(missing.status, 404);
    const body = await missing.json();
    assert.equal(body.ok, false);
    assert.equal(body.code, 'notfound');
  } finally {
    await relay.close();
  }
});

test('keeps an unknown upload id open only for the wait window', { timeout: 5000 }, async () => {
  const { relay, port } = await startRelay({ wsWaitMs: 100 });
  const client = connectWs(port, 'unknown-1234');
  try {
    await once(client.ws, 'open');
    const started = Date.now();
    const [code] = await once(client.ws, 'close');
    assert.equal(code, 1000);
    assert.ok(Date.now() - started >= 80, 'the socket should stay open for the wait window');
  } finally {
    client.close();
    await relay.close();
  }
});
