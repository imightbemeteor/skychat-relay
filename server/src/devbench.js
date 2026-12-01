// REST client for devbench (the HTTP server inside the running game). Shapes: docs/devbench-contract.md.

const DEFAULT_PORTS = [8920, 8921, 8922, 8923, 8924, 8925, 8926, 8927, 8928, 8929];
const EVENT_TOPIC = 'claudechat.message';
const TOOL = 'claudechat.post';

function unreachable(cause) {
  const err = new Error(`devbench unreachable: ${cause?.message ?? cause}`, { cause });
  err.code = 'GAME_UNREACHABLE';
  return err;
}

async function getJson(url, timeoutMs) {
  let res;
  try {
    res = await fetch(url, { headers: { connection: 'close' }, signal: AbortSignal.timeout(timeoutMs) });
  } catch (e) {
    throw unreachable(e);
  }
  if (!res.ok) throw unreachable(new Error(`HTTP ${res.status} from ${url}`));
  try {
    return await res.json();
  } catch (e) {
    throw unreachable(e);
  }
}

function isSkyrimSE(exe) {
  if (typeof exe !== 'string') return false;
  return exe.split(/[\\/]/).pop().toLowerCase() === 'skyrimse.exe';
}

export async function health(baseUrl, { timeoutMs = 2000 } = {}) {
  const body = await getJson(`${baseUrl}/api/health`, timeoutMs);
  return { pid: body.pid, exe: body.exe };
}

export async function findDevbench({ ports = DEFAULT_PORTS, timeoutMs = 500 } = {}) {
  for (const port of ports) {
    const baseUrl = `http://127.0.0.1:${port}`;
    try {
      const h = await health(baseUrl, { timeoutMs });
      if (isSkyrimSE(h.exe)) return baseUrl;
    } catch {
      // refused, timed out, non-JSON: not devbench for Skyrim SE; try the next port
    }
  }
  return null;
}

function isMessage(d) {
  return d && typeof d === 'object' && Number.isInteger(d.id) && typeof d.text === 'string' && Number.isFinite(d.sentAt);
}

// cursor is devbench's event seq (headSeq of the last read). A headSeq below the cursor means the
// game restarted and seq began again at 1, so those events are re-read from 0.
export async function readEvents(baseUrl, cursor, { timeoutMs = 2000 } = {}) {
  let body = await getJson(`${baseUrl}/api/events?since=${cursor}`, timeoutMs);
  if (body?.headSeq < cursor) body = await getJson(`${baseUrl}/api/events?since=0`, timeoutMs);
  if (!Array.isArray(body?.events) || !Number.isFinite(body.headSeq)) {
    throw unreachable(new Error('malformed /api/events body'));
  }
  const events = body.events
    .filter((e) => e?.topic === EVENT_TOPIC && isMessage(e.data))
    .map((e) => ({ id: e.data.id, text: e.data.text, sentAt: e.data.sentAt, choice: e.data.choice === true }));
  return { events, cursor: body.headSeq };
}

export async function post(baseUrl, args, { timeoutMs = 2000 } = {}) {
  let res;
  try {
    res = await fetch(`${baseUrl}/api/tool/${TOOL}`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', connection: 'close' },
      body: JSON.stringify(args),
      signal: AbortSignal.timeout(timeoutMs),
    });
  } catch (e) {
    throw unreachable(e);
  }
  let body;
  try {
    body = await res.json();
  } catch (e) {
    throw unreachable(e);
  }
  if (!res.ok) {
    const err = new Error(`${TOOL} failed: HTTP ${res.status}: ${body?.error ?? 'unknown'}`);
    err.code = 'TOOL_ERROR';
    err.status = res.status;
    throw err;
  }
  if (typeof body?.accepted !== 'string') {
    const err = new Error(`${TOOL} returned no accepted instance id`);
    err.code = 'TOOL_ERROR';
    err.status = res.status;
    throw err;
  }
  return { accepted: body.accepted };
}
