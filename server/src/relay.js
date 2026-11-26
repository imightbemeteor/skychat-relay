// Relay decisions: what to deliver to Claude, what to acknowledge, what status to show in the game.
// No I/O of its own: devbench access and the channel are injected.

export const HANDSHAKE_TEXT = 'gamechat handshake: call the ready tool and nothing else.';
const STALE_MS = 15_000;
const NO_REPLY_MS = 5 * 60_000;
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

  function status() {
    if (!isReady) return 'channel not confirmed';
    if (permissionTool !== null) return `needs approval in the terminal: ${permissionTool}`;
    if (workingSince !== null) {
      return now() - workingSince >= NO_REPLY_MS ? 'no reply yet; check the terminal' : 'Claude is working';
    }
    return 'ready';
  }

  function noteAccepted(result) {
    inert = result?.accepted !== instanceId;
  }

  async function ensureBaseUrl() {
    if (!baseUrl) baseUrl = await devbench.findDevbench();
    return baseUrl;
  }

  async function checkPid() {
    const { pid } = await devbench.health(baseUrl);
    if (lastPid !== null && pid !== lastPid) {
      highestId = 0;
      cursor = 0;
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
      if (e?.code === 'GAME_UNREACHABLE') baseUrl = null;
      else onError(e);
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
      Promise.resolve(sendChannel(HANDSHAKE_TEXT, { kind: 'handshake' })).catch(() => {});
    },
    tick,
    ready() { isReady = true; },
    reply,
    permissionRequested(toolName) { permissionTool = toolName; },
    status,
  };
}
