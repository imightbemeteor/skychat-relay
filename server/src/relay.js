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
// Game state events (announceGame): the game counts as stopped only after this long without an
// answer, so a hitch or a slow loading screen does not flap the state.
const STOPPED_AFTER_MS = 10_000;

function gameText(state, pid, restarted) {
  if (state === 'running') {
    return restarted
      ? `gamechat: Skyrim restarted (game pid ${pid}). The game is running; nothing may be written to the game instance.`
      : `gamechat: Skyrim is running (devbench answers, game pid ${pid}). Nothing may be written to the game instance.`;
  }
  return `gamechat: Skyrim's devbench has not answered for ${STOPPED_AFTER_MS / 1000} s, so the game has probably closed (or hung). `
    + 'Check that SkyrimSE.exe and skse64_loader.exe are gone before writing to the game instance.';
}

export function createRelay({ instanceId, now, devbench, sendChannel, onError = () => {}, announceGame = false }) {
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
  let gameState = null; // 'running' | 'stopped' | null (not known yet)
  let announced = null; // the state last sent to Claude
  let restartPending = false; // a new pid while running, not yet sent
  let unansweredSince = null; // first tick of the current stretch without devbench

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
    if (lastPid !== null && pid !== lastPid && gameState === 'running') restartPending = true;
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
    await sendChannel(event.text, event.choice ? { id: String(event.id), choice: 'true' } : { id: String(event.id) });
    highestId = event.id;
    workingSince = now();
    permissionTool = null;
    try {
      noteAccepted(await devbench.post(baseUrl, { role: 'status', text: status(), ackId: event.id, server: instanceId }));
    } catch (e) {
      if (!EXPECTED.has(e?.code)) throw e; // delivered; the plugin shows its own ack timeout
    }
  }

  function noteGame(answered) {
    if (answered) {
      unansweredSince = null;
      gameState = 'running';
      return;
    }
    if (unansweredSince === null) unansweredSince = now();
    if (now() - unansweredSince >= STOPPED_AFTER_MS) gameState = 'stopped';
  }

  // Sent only once the channel is confirmed: an event before that is lost, so the state waits.
  function announceGameIfChanged() {
    if (!announceGame || !isReady || gameState === null) return;
    const restarted = restartPending && gameState === 'running' && announced === 'running';
    restartPending = false;
    if (gameState === announced && !restarted) return;
    announced = gameState;
    try {
      Promise.resolve(sendChannel(gameText(gameState, lastPid, restarted), { kind: 'game', state: gameState })).catch(() => {});
    } catch {
      // a lost state event is not retried; the next change sends the state again
    }
  }

  // An inert relay still heartbeats: the game plugin hands over to us once the accepted server goes silent.
  async function tick() {
    resendHandshakeIfDue();
    let errorKey = null;
    let answered = false;
    try {
      if (!(await ensureBaseUrl())) return;
      await checkPid();
      answered = true;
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
      noteGame(answered);
      announceGameIfChanged();
    }
  }

  // done:false is a progress reply with more work to follow, so the game keeps showing that Claude
  // is working (its 5-minute clock restarts); a reply without it ends the turn.
  async function reply(text, { done = true, options } = {}) {
    if (inert) return { ok: false, error: 'another gamechat server is connected to the game; this one is inactive' };
    try {
      if (!(await ensureBaseUrl())) return { ok: false, error: 'the game is not running (devbench not found)' };
      noteAccepted(await devbench.post(baseUrl, { role: 'assistant', text, server: instanceId, ...(options === undefined ? {} : { options }) }));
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
    workingSince = done ? null : now();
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
