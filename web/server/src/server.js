import { randomBytes } from 'node:crypto';
import http from 'node:http';
import { Transform } from 'node:stream';
import Busboy from 'busboy';
import { WebSocketServer } from 'ws';
import { isValidUploadName } from './name.js';
import { isSameOriginRequest } from './origin.js';

// The ESP32 endpoint is fixed: the browser cannot choose host path or port.
const UPLOAD_PATH = '/upload';
const UPLOAD_ID_RE = /^[A-Za-z0-9-]{8,64}$/;
const PROGRESS_BYTES = 64 * 1024;
const PROGRESS_MS = 250;
const MAX_ESP_REPLY_BYTES = 64 * 1024;

// European Portuguese messages for the firmware's upload error codes (SPEC).
const ESP_MESSAGES = {
  name: 'Nome de ficheiro inválido no comboio.',
  body: 'O comboio não encontrou o ficheiro no envio.',
  token: 'O comboio recusou o token de upload. Verifique UPLOAD_TOKEN no servidor.',
  exists: 'Já existe um ficheiro com esse nome no cartão.',
  busy: 'O comboio está ocupado com outro envio.',
  length: 'O comboio recusou o envio sem tamanho.',
  space: 'Não há espaço suficiente no cartão SD.',
  open: 'O comboio não conseguiu criar o ficheiro no cartão SD.',
  write: 'Falha ao escrever no cartão SD.',
  rename: 'Falha ao finalizar o ficheiro no cartão SD.',
  notfound: 'O comboio não tem o endpoint de upload.',
};

// ESP32 statuses forwarded as-is; every other device status becomes 502.
const PASSTHROUGH_STATUSES = new Set([400, 401, 409, 411, 500, 507]);

export const MESSAGES = {
  busy: 'Já está um envio em curso. Tente novamente.',
  ip: 'Endereço IP inválido. Use um IP privado da rede local.',
  name: 'Nome de ficheiro inválido. Use letras, números, ponto, hífen ou underscore e termine em .mp3.',
  id: 'Identificador de envio inválido.',
  size: 'Tamanho do ficheiro inválido.',
  body: 'O pedido não tem nenhum ficheiro.',
  multipart: 'O pedido não é multipart/form-data.',
  aborted: 'O envio foi interrompido.',
  stream: 'Falha ao ler o ficheiro enviado.',
  mismatch: 'O ficheiro recebido não corresponde ao tamanho declarado.',
  timeout: 'O comboio não respondeu a tempo.',
  unreachable: 'Não foi possível contactar o comboio.',
  unexpected: 'O comboio respondeu com um erro inesperado.',
  redirect: 'O comboio respondeu com um redireccionamento inesperado.',
  origin: 'Pedido recusado: o envio tem de vir da página do comboio.',
  notfound: 'Recurso não encontrado.',
};

function sendJson(res, status, payload, extraHeaders = {}) {
  if (res.headersSent || res.writableEnded) return;
  const body = JSON.stringify(payload);
  res.writeHead(status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': Buffer.byteLength(body),
    'Cache-Control': 'no-store',
    ...extraHeaders,
  });
  res.end(body);
}

function fail(res, status, code, message, extraHeaders = {}) {
  sendJson(res, status, { ok: false, code, message }, extraHeaders);
}

/**
 * Create the upload relay without starting it.
 *
 * options:
 *   port          default 0 (tests pick a free port)
 *   uploadToken   X-Upload-Token sent to the ESP32 (never taken from the client)
 *   maxUploadMb   upload size limit, default 50
 *   espPort       ESP32 HTTP port, default 80
 *   espTimeoutMs  connect + idle timeout for the ESP32 request, default 30000
 *   allowIp       predicate for the ESP32 target address. index.js passes the one
 *                 resolved from ESP_ALLOWED_CIDR/ESP_IP; when omitted it rejects
 *                 everything (fail closed). Tests may inject a predicate to target
 *                 127.0.0.1; that is test-only and must not be used in production.
 *   allowedOrigins  Set of browser origins allowed to upload or open /api/ws
 *                 (index.js parses ALLOWED_ORIGINS). Default is empty: only
 *                 Sec-Fetch-Site: same-origin requests pass; everything else 403.
 *   wsWaitMs      how long an unknown upload id keeps its WebSocket open (default 30000)
 */
export function createServer(options = {}) {
  const uploadToken = options.uploadToken ?? '';
  const maxUploadMb = options.maxUploadMb ?? 50;
  const maxBytes = Math.max(1, Math.floor(maxUploadMb * 1024 * 1024));
  const espPort = options.espPort ?? 80;
  const espTimeoutMs = options.espTimeoutMs ?? 30_000;
  const allowIp = options.allowIp ?? (() => false);
  const allowedOrigins = options.allowedOrigins ?? new Set();
  const wsWaitMs = options.wsWaitMs ?? 30_000;

  let busy = false;
  let active = null; // { id, total, sent, sockets, lastSent, lastAt }
  const socketsById = new Map(); // upload id -> Set<WebSocket>

  const server = http.createServer((req, res) => route(req, res));
  const wss = new WebSocketServer({ noServer: true });

  function route(req, res) {
    let url;
    try {
      url = new URL(req.url, 'http://relay');
    } catch {
      fail(res, 400, 'body', MESSAGES.body);
      return;
    }
    if (req.method === 'GET' && url.pathname === '/api/health') {
      sendJson(res, 200, { ok: true });
      return;
    }
    if (req.method === 'POST' && url.pathname === '/api/upload') {
      // Same-origin gate: decided before handleUpload reads a byte of the body.
      // The body is never drained: the 403 asks for a closed connection and the
      // socket is destroyed once the response is flushed, so a cross-site caller
      // cannot stream up to maxUploadMb into the relay.
      if (!isSameOriginRequest(req.headers, allowedOrigins)) {
        fail(res, 403, 'origin', MESSAGES.origin, { Connection: 'close' });
        res.once('finish', () => req.destroy());
        return;
      }
      handleUpload(req, res);
      return;
    }
    fail(res, 404, 'notfound', MESSAGES.notfound);
  }

  function wsSend(ws, payload) {
    if (ws.readyState === 1) {
      try {
        ws.send(JSON.stringify(payload));
      } catch {
        // socket went away; the close handler cleans up
      }
    }
  }

  function emitProgress(force = false) {
    if (!active) return;
    const now = Date.now();
    const bytesSince = active.sent - active.lastSent;
    const timeSince = now - active.lastAt;
    if (!force && bytesSince < PROGRESS_BYTES && timeSince < PROGRESS_MS) return;
    active.lastSent = active.sent;
    active.lastAt = now;
    for (const ws of active.sockets) {
      wsSend(ws, { type: 'progress', sent: active.sent, total: active.total });
    }
  }

  function finishActive(payload) {
    if (!active) return;
    const sockets = [...active.sockets];
    active = null;
    for (const ws of sockets) {
      wsSend(ws, payload);
      try {
        ws.close(1000, payload.type);
      } catch {
        // already closing
      }
    }
  }

  function registerSocket(id, ws) {
    let set = socketsById.get(id);
    if (!set) {
      set = new Set();
      socketsById.set(id, set);
    }
    set.add(ws);

    ws.on('error', () => {});
    ws.on('close', () => {
      set.delete(ws);
      if (set.size === 0 && socketsById.get(id) === set) socketsById.delete(id);
      if (active) active.sockets.delete(ws);
    });

    if (active && active.id === id) {
      active.sockets.add(ws);
      wsSend(ws, { type: 'progress', sent: active.sent, total: active.total });
      return;
    }

    // Unknown id: wait for the upload to start, but not forever.
    const timer = setTimeout(() => {
      set.delete(ws);
      if (set.size === 0 && socketsById.get(id) === set) socketsById.delete(id);
      try {
        ws.close(1000, 'no upload');
      } catch {
        // already closing
      }
    }, wsWaitMs);
    if (typeof timer.unref === 'function') timer.unref();
    ws.relayWaitTimer = timer;
    ws.on('close', () => clearTimeout(timer));
  }

  function activateUpload(id, total) {
    active = { id, total, sent: 0, sockets: new Set(), lastSent: 0, lastAt: Date.now() };
    const set = socketsById.get(id);
    if (set) {
      for (const ws of set) {
        clearTimeout(ws.relayWaitTimer);
        active.sockets.add(ws);
      }
    }
    emitProgress(true);
  }

  function handleUpload(req, res) {
    if (busy) {
      fail(res, 409, 'busy', MESSAGES.busy);
      req.resume();
      return;
    }
    busy = true;
    let released = false;
    const release = () => {
      if (released) return;
      released = true;
      busy = false;
    };

    const fields = { ip: '', id: '', size: '' };
    let state = 'idle'; // idle -> streaming -> done
    let espReq = null;
    let counter = null;
    let fileStream = null;
    let name = '';
    let uploadId = '';
    let declaredSize = 0;
    let received = 0;

    function abortEsp() {
      const request = espReq;
      espReq = null;
      if (!request) return;
      const destroy = () => {
        try {
          request.destroy();
        } catch {
          // already gone
        }
      };
      // The request may not be sent yet: give the connection a chance so the
      // device sees the upload it has to abort, bounded by the ESP timeout.
      const timer = setTimeout(destroy, espTimeoutMs);
      if (typeof timer.unref === 'function') timer.unref();
      request.once('error', () => clearTimeout(timer));
      const onSocket = (socket) => {
        if (socket.connecting) {
          socket.once('connect', () => {
            clearTimeout(timer);
            // Let the client flush the headers and any buffered body first.
            setImmediate(destroy);
          });
        } else {
          clearTimeout(timer);
          setImmediate(destroy);
        }
      };
      if (request.socket) onSocket(request.socket);
      else request.once('socket', onSocket);
    }

    function stopFile() {
      if (counter) {
        counter.unpipe();
        counter.destroy();
      }
      if (fileStream) {
        fileStream.unpipe();
        fileStream.resume();
      }
    }

    function drainRequest() {
      req.unpipe();
      req.resume();
    }

    function failUpload(status, code, message) {
      if (state === 'done') return;
      state = 'done';
      abortEsp();
      stopFile();
      if (uploadId) finishActive({ type: 'error', code, message });
      fail(res, status, code, message);
      drainRequest();
    }

    function succeed(finalName, bytes) {
      if (state === 'done') return;
      state = 'done';
      stopFile();
      drainRequest();
      if (active) {
        active.sent = Math.min(bytes, active.total);
        emitProgress(true);
      }
      finishActive({ type: 'done', name: finalName, bytes });
      sendJson(res, 200, { ok: true, name: finalName, bytes });
    }

    function handleEspResponse(espRes) {
      const chunks = [];
      let length = 0;
      espRes.on('data', (chunk) => {
        if (length < MAX_ESP_REPLY_BYTES) {
          chunks.push(chunk);
          length += chunk.length;
        }
      });
      espRes.on('error', () => failUpload(502, 'unreachable', MESSAGES.unreachable));
      espRes.on('end', () => {
        if (state === 'done') return;
        const status = espRes.statusCode ?? 0;
        let parsed = null;
        try {
          parsed = JSON.parse(Buffer.concat(chunks).toString('utf8'));
        } catch {
          parsed = null;
        }
        if (status === 200 && parsed && parsed.ok === true) {
          const bytes =
            Number.isSafeInteger(parsed.bytes) && parsed.bytes >= 0 ? parsed.bytes : declaredSize;
          const finalName =
            typeof parsed.name === 'string' && isValidUploadName(parsed.name) ? parsed.name : name;
          succeed(finalName, bytes);
          return;
        }
        if (status >= 300 && status < 400) {
          failUpload(502, 'redirect', MESSAGES.redirect);
          return;
        }
        const espCode = parsed && typeof parsed.error === 'string' ? parsed.error : '';
        const message = ESP_MESSAGES[espCode] ?? MESSAGES.unexpected;
        const clientStatus = PASSTHROUGH_STATUSES.has(status) ? status : 502;
        failUpload(clientStatus, espCode || 'esp', message);
      });
    }

    function startForward(stream) {
      state = 'streaming';
      activateUpload(uploadId, declaredSize);

      const boundary = `----comboio${randomBytes(12).toString('hex')}`;
      const preamble = Buffer.from(
        `--${boundary}\r\n` +
          `Content-Disposition: form-data; name="file"; filename="${name}"\r\n` +
          'Content-Type: audio/mpeg\r\n\r\n',
        'utf8',
      );
      const epilogue = Buffer.from(`\r\n--${boundary}--\r\n`, 'utf8');
      const headers = {
        'Content-Type': `multipart/form-data; boundary=${boundary}`,
        'Content-Length': preamble.length + declaredSize + epilogue.length,
      };
      if (uploadToken) headers['X-Upload-Token'] = uploadToken;

      const request = http.request({
        host: fields.ip,
        port: espPort,
        path: UPLOAD_PATH,
        method: 'POST',
        headers,
        timeout: espTimeoutMs,
      });
      espReq = request;
      request.on('timeout', () => failUpload(504, 'timeout', MESSAGES.timeout));
      request.on('error', () => failUpload(502, 'unreachable', MESSAGES.unreachable));
      request.on('response', (espRes) => handleEspResponse(espRes));

      counter = new Transform({
        transform(chunk, _encoding, callback) {
          if (state !== 'streaming') {
            callback();
            return;
          }
          received += chunk.length;
          if (received > declaredSize) {
            callback();
            failUpload(400, 'size', MESSAGES.mismatch);
            return;
          }
          if (active) {
            active.sent = received;
            emitProgress(false);
          }
          callback(null, chunk);
        },
      });
      counter.on('error', () => {});
      counter.on('end', () => {
        if (state !== 'streaming') return;
        if (received !== declaredSize) {
          failUpload(400, 'size', MESSAGES.mismatch);
          return;
        }
        request.write(epilogue);
        request.end();
      });

      request.write(preamble);
      stream.pipe(counter).pipe(request, { end: false });
    }

    function beginFile(stream, info) {
      fileStream = stream;
      name = typeof info.filename === 'string' ? info.filename : '';
      fileStream.on('limit', () => {
        failUpload(413, 'size', `O ficheiro excede o limite de ${maxUploadMb} MB.`);
      });
      fileStream.on('error', () => failUpload(400, 'stream', MESSAGES.stream));

      if (state !== 'idle') return;
      if (!UPLOAD_ID_RE.test(fields.id)) return failUpload(400, 'id', MESSAGES.id);
      // Target guard: must pass before startForward opens the connection and before
      // X-Upload-Token is attached, so a rejected address never sees either.
      if (!fields.ip || !allowIp(fields.ip)) return failUpload(400, 'ip', MESSAGES.ip);
      if (!isValidUploadName(name)) return failUpload(400, 'name', MESSAGES.name);
      if (!/^\d{1,15}$/.test(fields.size)) return failUpload(400, 'size', MESSAGES.size);
      const declared = Number(fields.size);
      if (!Number.isSafeInteger(declared) || declared < 1) {
        return failUpload(400, 'size', MESSAGES.size);
      }
      if (declared > maxBytes) {
        return failUpload(413, 'size', `O ficheiro excede o limite de ${maxUploadMb} MB.`);
      }
      declaredSize = declared;
      uploadId = fields.id;
      startForward(stream);
    }

    res.on('close', () => {
      if (state !== 'done') {
        state = 'done';
        abortEsp();
        if (uploadId) {
          finishActive({ type: 'error', code: 'aborted', message: MESSAGES.aborted });
        }
      }
      release();
    });
    req.on('error', () => {});

    let busboy;
    try {
      busboy = Busboy({
        headers: req.headers,
        limits: { fileSize: maxBytes, files: 1, fields: 3, parts: 5 },
      });
    } catch {
      failUpload(400, 'body', MESSAGES.multipart);
      return;
    }

    busboy.on('field', (field, value) => {
      if (field === 'ip' || field === 'id' || field === 'size') fields[field] = value;
    });
    busboy.on('file', (field, stream, info) => {
      if (field !== 'file') {
        stream.resume();
        failUpload(400, 'body', MESSAGES.body);
        return;
      }
      if (state !== 'idle') {
        stream.resume();
        return;
      }
      beginFile(stream, info);
    });
    busboy.on('error', () => failUpload(400, 'body', MESSAGES.body));
    busboy.on('close', () => {
      if (state === 'idle') failUpload(400, 'body', MESSAGES.body);
    });

    req.pipe(busboy);
  }

  function onUpgrade(req, socket, head) {
    if (!isSameOriginRequest(req.headers, allowedOrigins)) {
      socket.write('HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n');
      socket.destroy();
      return;
    }
    let url;
    try {
      url = new URL(req.url, 'http://relay');
    } catch {
      socket.destroy();
      return;
    }
    const id = url.searchParams.get('id') ?? '';
    if (url.pathname !== '/api/ws' || !UPLOAD_ID_RE.test(id)) {
      socket.write('HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\n\r\n');
      socket.destroy();
      return;
    }
    wss.handleUpgrade(req, socket, head, (ws) => registerSocket(id, ws));
  }

  server.on('upgrade', onUpgrade);

  let fallbackPort = options.port ?? 0;

  return {
    server,
    get port() {
      const address = server.address();
      return address && typeof address === 'object' ? address.port : fallbackPort;
    },
    listen(port = options.port ?? 0) {
      return new Promise((resolve, reject) => {
        const onError = (error) => reject(error);
        server.once('error', onError);
        server.listen(port, () => {
          server.removeListener('error', onError);
          const address = server.address();
          fallbackPort = address && typeof address === 'object' ? address.port : port;
          resolve(fallbackPort);
        });
      });
    },
    async close() {
      for (const ws of wss.clients) {
        try {
          ws.terminate();
        } catch {
          // already gone
        }
      }
      await new Promise((resolve) => {
        server.close(() => resolve());
        if (typeof server.closeAllConnections === 'function') server.closeAllConnections();
      });
    },
  };
}
