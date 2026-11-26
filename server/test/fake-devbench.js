// A stand-in for devbench's REST adapter, in the shapes recorded in docs/devbench-contract.md.
import http from 'node:http';

export function startFakeDevbench({ port, exe = 'C:\\Games\\SkyrimSE.exe', pid = 1000 }) {
  const events = [];
  let seq = 0;
  let currentPid = pid;
  let toolResult = (args) => ({ accepted: args.server });
  const toolCalls = [];
  let toolStatus = 200;
  let eventsOverride = null;

  const send = (res, status, body) => {
    res.writeHead(status, { 'content-type': 'application/json' });
    res.end(JSON.stringify(body));
  };

  const server = http.createServer((req, res) => {
    const url = new URL(req.url, 'http://127.0.0.1');
    if (req.method === 'GET' && url.pathname === '/api/health') {
      return send(res, 200, {
        ok: true, lastLifecycle: null, frame: 1, lastTaskFrame: 1, pendingTasks: 0,
        pid: currentPid, port, exe, vr: false,
      });
    }
    if (req.method === 'GET' && url.pathname === '/api/events') {
      const since = Number(url.searchParams.get('since')) || 0;
      if (eventsOverride) return send(res, 200, eventsOverride);
      return send(res, 200, { headSeq: seq, events: events.filter((e) => e.seq > since) });
    }
    if (req.method === 'POST' && url.pathname === '/api/tool/claudechat.post') {
      let body = '';
      req.on('data', (c) => (body += c));
      req.on('end', () => {
        let args;
        try {
          args = body ? JSON.parse(body) : {};
        } catch (e) {
          return send(res, 400, { error: `invalid JSON body: ${e.message}` });
        }
        toolCalls.push(args);
        send(res, toolStatus, toolResult(args));
      });
      return;
    }
    send(res, 404, { error: 'unknown tool', code: 404 });
  });

  return new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(port, '127.0.0.1', () => {
      resolve({
        url: `http://127.0.0.1:${port}`,
        emit(topic, payload) {
          events.push({ seq: ++seq, frame: 1, topic, data: payload });
        },
        toolCalls,
        setToolResult(fn) { toolResult = fn; },
        setToolStatus(n) { toolStatus = n; },
        setEventsBody(body) { eventsOverride = body; },
        setPid(n) { currentPid = n; },
        close() {
          return new Promise((r) => {
            server.close(() => r());
            server.closeAllConnections();
          });
        },
      });
    });
  });
}
