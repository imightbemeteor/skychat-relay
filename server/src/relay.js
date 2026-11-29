// Relay decisions: what to deliver to Claude, what to acknowledge, what status to show in the game.
// No I/O of its own: devbench access and the channel are injected.

export const HANDSHAKE_TEXT = 'gamechat handshake: call the ready tool and nothing else.';
const STALE_MS = 15_000;
const NO_REPLY_MS = 5 * 60_000;
// Re-sent until answered: Claude Code can register its channel listener late, and a resumed
// session (--resume) misses every handshake sent while its session picker is open.
const HANDSHAKE_EVERY_MS = 15_000;
const HANDSHAKE_FAST_SENDS = 5;
const HANDSHAKE_SLOW_EVERY_MS = 60_000;
const EXPECTED = new Set(['GAME_UNREACHABLE', 'TOOL_ERROR']);

export function createRelay({ instanceId, now, devbench, sendChannel, onError = () => {} }) {
  let baseUrl = null;
  let cursor = 0;
  let lastPid = null;
  let highestId = 0;
  let isReady = false;
  let inert = false;
  let workingSince = null;
  let permissionTool = null;
  let handshakeSends = 0;
  let handshakeAt = 0;
  let lastErrorKey = null; // the previous tick's error, so a repeating one is reported once

  function status() {
    if (!isReady) return 'channel not confirmed';
    // The channel sends no "resolved" signal, so this stays until the next reply or delivered message.
    if (permissionTool !== null) return `may need approval in the terminal: ${permissionTool}`;
    if (workingSince !== null) {
      return now() - workingSince >= NO_REPLY_MS ? 'no reply yet; check the terminal' : 'Claude is working';
    }
    return 'ready';
  }

  function noteAccepted(result) {
    inert = result?.accepted !== instanceId;
  }

  function sendHandshake() {
    handshakeSends += 1;
    handshakeAt = now();
    try {
      Promise.resolve(sendChannel(HANDSHAKE_TEXT, { kind: 'handshake' })).catch(() => {});
    } catch {
      // a failed send is retried on the next resend
    }
  }

  function resendHandshakeIfDue() {
    if (isReady || handshakeSends === 0) return;
    const every = handshakeSends < HANDSHAKE_FAST_SENDS ? HANDSHAKE_EVERY_MS : HANDSHAKE_SLOW_EVERY_MS;
    if (now() - handshakeAt >= every) sendHandshake();
  }

  async function ensureBaseUrl() {
    if (!baseUrl) baseUrl = await devbench.findDevbench();
    return baseUrl;
  }

  async function checkPid() {
    const { pid } = await devbench.health(baseUrl);
    if (lastPid !== null && pid !== lastPid) {
      // A new game: its ids start again, and a turn the old game was waiting on is gone with it.
      highestId = 0;
      cursor = 0;
      workingSince = null;
      permissionTool = null;
    }
    lastPid = pid;
  }

  async function deliver(event) {
    if (now() - event.sentAt > STALE_MS) return;
    if (event.id <= highestId) return;
    await sendChannel(event.text, { id: String(event.id) });
    highestId = event.id;
    workingSince = now();
    permissionTool = null;
    try {
      noteAccepted(await devbench.post(baseUrl, { role: 'status', text: status(), ackId: event.id, server: instanceId }));
    } catch (e) {
      if (!EXPECTED.has(e?.code)) throw e; // delivered; the plugin shows its own ack timeout
    }
  }

  // An inert relay still heartbeats: the game plugin hands over to us once the accepted server goes silent.
  async function tick() {
    resendHandshakeIfDue();
    let errorKey = null;
    try {
      if (!(await ensureBaseUrl())) return;
      await checkPid();
      noteAccepted(await devbench.post(baseUrl, { role: 'status', text: status(), server: instanceId }));
      if (inert || !isReady) return;
      const read = await devbench.readEvents(baseUrl, cursor);
      for (const event of read.events) {
        if (inert) break;
        await deliver(event);
      }
      cursor = read.cursor;
    } catch (e) {
      errorKey = `${e?.code ?? ''}|${e?.status ?? ''}|${e?.message ?? e}`;
      if (e?.code === 'GAME_UNREACHABLE') baseUrl = null;
      else if (errorKey !== lastErrorKey) onError(e);
    } finally {
      lastErrorKey = errorKey;
    }
  }

  async function reply(text) {
    if (inert) return { ok: false, error: 'another gamechat server is connected to the game; this one is inactive' };
    try {
      if (!(await ensureBaseUrl())) return { ok: false, error: 'the game is not running (devbench not found)' };
      noteAccepted(await devbench.post(baseUrl, { role: 'assistant', text, server: instanceId }));
    } catch (e) {
      if (e?.code === 'GAME_UNREACHABLE') {
        baseUrl = null;
        return { ok: false, error: 'the game is not running (devbench unreachable)' };
      }
      if (e?.code === 'TOOL_ERROR') {
        return { ok: false, error: `the game rejected the reply${e.status ? ` (HTTP ${e.status})` : ''}: ${e.message}` };
      }
      onError(e);
      return { ok: false, error: `reply failed: ${e?.message ?? e}` };
    }
    if (inert) return { ok: false, error: 'another gamechat server is connected to the game; this one is inactive' };
    workingSince = null;
    permissionTool = null;
    return { ok: true };
  }

  return {
    start() {
      if (handshakeSends === 0) sendHandshake();
    },
    tick,
    ready() { isReady = true; },
    reply,
    permissionRequested(toolName) { permissionTool = toolName; },
    status,
  };
}
