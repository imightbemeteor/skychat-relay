// Relay decisions for the game pipe: connection state, statuses shown in the game, the held-message
// queue and the delivery rules. No I/O of its own: the pipe is opened through the injected openGame,
// and time comes from now() and tick().

const NO_REPLY_MS = 5 * 60_000;
const NOT_LISTENING_MS = 10_000;
const SEARCH_MS = 60_000;
const HELLO_MS = 10_000;
const STATE_EVENTS = new Set(['waiting', 'allowed', 'refused', 'replaced', 'game-closed', 'game-not-found']);
const HELLO_STATES = new Set(['waiting', 'allowed', 'refused', 'replaced']);

const REPLY_ERRORS = {
  none: 'not connected',
  opening: 'not connected',
  searching: 'not connected',
  waiting: 'waiting for Allow in the game',
  refused: 'refused in the game',
  replaced: 'replaced by another session',
  closed: 'the game is not running',
};

export function createRelay({ now, openGame, name }) {
  let state = 'none'; // none | searching | opening (before the game's hello) | waiting | allowed | refused | replaced | closed
  let conn = null; // { send, close } of the current pipe
  let token = 0; // identifies the current pipe, so a late line or close from an old one is ignored
  let connecting = null;
  let firstHello = null; // resolves connect() with the state of the game's first hello
  let searchSince = null;
  let openedAt = null; // when the pipe opened, until the game's first hello
  let highestId = 0;
  let workingSince = null;
  let watcher = null;
  let noWatcherSince = null;
  const queue = [];

  function status() {
    if (state !== 'allowed') return 'ready';
    if (watcher === null && noWatcherSince !== null && now() - noWatcherSince >= NOT_LISTENING_MS) {
      return 'session is not listening';
    }
    if (workingSince !== null) {
      return now() - workingSince >= NO_REPLY_MS ? 'no reply yet; check Claude Code' : 'Claude is working';
    }
    return 'ready';
  }

  function post(object) {
    try {
      conn?.send(object);
      return true;
    } catch {
      return false;
    }
  }

  function startWork(event) {
    if (event.event === 'message') workingSince = now();
  }

  // A watcher whose write throws is gone: forget it, so the event stays queued for the next one.
  function watcherFailed(write) {
    if (watcher !== write) return;
    watcher = null;
    if (state === 'allowed') noWatcherSince = now();
  }

  function emit(event) {
    if (watcher) {
      const write = watcher;
      startWork(event);
      try {
        write(event);
        return;
      } catch {
        watcherFailed(write);
      }
    }
    if (STATE_EVENTS.has(event.event)) {
      for (let i = queue.length - 1; i >= 0; i--) if (STATE_EVENTS.has(queue[i].event)) queue.splice(i, 1);
    }
    queue.push(event);
  }

  function drop() {
    token += 1; // late lines and the close of this pipe are ignored from here on
    const old = conn;
    conn = null;
    try { old?.close(); } catch { /* already gone */ }
  }

  function setState(next) {
    if (next === state) return;
    state = next;
    if (next === 'allowed') noWatcherSince = watcher ? null : now();
    if (HELLO_STATES.has(next)) emit({ event: next });
    if (next === 'refused' || next === 'replaced') {
      workingSince = null;
      drop();
    }
  }

  function onLine(mine, line) {
    if (mine !== token || line === null || typeof line !== 'object') return;
    if (line.type === 'hello') {
      if (!HELLO_STATES.has(line.state)) return;
      openedAt = null;
      setState(line.state);
      if (firstHello) { firstHello(state); firstHello = null; }
    } else if (line.type === 'message') {
      if (!Number.isInteger(line.id) || typeof line.text !== 'string' || line.id <= highestId) return;
      highestId = line.id;
      const event = { event: 'message', id: line.id, text: line.text };
      if (line.choice === true) event.choice = true;
      emit(event); // handed over now if a watcher is attached, which starts "Claude is working"
      if (state === 'allowed') post({ type: 'post', role: 'status', text: status(), ackId: line.id });
    } else if (line.type === 'closing') {
      end(mine, 'closing');
    }
  }

  function end(mine, how) {
    if (mine !== token) return;
    drop();
    openedAt = null;
    state = 'closed';
    workingSince = null;
    if (firstHello) { firstHello(state); firstHello = null; }
    emit({ event: 'game-closed', how });
  }

  async function attempt() {
    const mine = ++token;
    let opened;
    try {
      opened = await openGame({ onLine: (line) => { try { onLine(mine, line); } catch { /* never throw into the socket */ } }, onClose: () => { try { end(mine, 'lost'); } catch { /* never throw into the socket */ } } });
    } catch (e) {
      if (mine !== token) return state;
      if (e?.code !== 'GAME_NOT_FOUND') emit({ event: 'error', text: String(e?.message ?? e) });
      state = 'searching';
      return state;
    }
    if (mine !== token) { try { opened.close(); } catch { /* ignore */ } return state; }
    conn = opened;
    searchSince = null;
    openedAt = now();
    highestId = 0;
    workingSince = null;
    state = 'opening'; // the game's hello sets the state, and emits its event
    const hello = new Promise((resolve) => { firstHello = resolve; });
    if (!post({ type: 'hello', protocol: 1, name })) {
      end(mine, 'lost');
      return state;
    }
    return hello;
  }

  // Resolves { state }: 'waiting' | 'allowed' | 'searching' (game not found, retrying), or 'refused' |
  // 'replaced' | 'closed' when the game's first answer says so, the pipe breaks first, or disconnect() intervenes.
  function connect() {
    if (connecting) return connecting;
    if (conn) return Promise.resolve({ state });
    if (state !== 'searching') searchSince = now();
    connecting = attempt().then((s) => ({ state: s })).finally(() => { connecting = null; });
    return connecting;
  }

  function disconnect() {
    if (conn) post({ type: 'bye' });
    drop();
    openedAt = null;
    state = 'none';
    searchSince = null;
    workingSince = null;
    if (firstHello) { firstHello('closed'); firstHello = null; }
  }

  async function reply(text, { done = true, options } = {}) {
    if (state !== 'allowed' || !conn) return { ok: false, error: REPLY_ERRORS[state] };
    const object = { type: 'post', role: 'assistant', text };
    if (options !== undefined) object.options = options;
    if (!post(object)) return { ok: false, error: REPLY_ERRORS.closed };
    workingSince = done ? null : now();
    return { ok: true };
  }

  async function tick() {
    if (state === 'opening' && openedAt !== null && now() - openedAt >= HELLO_MS) end(token, 'lost'); // no hello: treat as a lost pipe
    if (state === 'allowed') post({ type: 'post', role: 'status', text: status() });
    if (state === 'searching' && searchSince !== null && !connecting) {
      if (now() - searchSince >= SEARCH_MS) {
        state = 'none';
        searchSince = null;
        emit({ event: 'game-not-found' });
      } else {
        await connect();
      }
    }
  }

  function attachWatcher(write) {
    watcher = write;
    noWatcherSince = null;
    while (queue.length > 0 && watcher === write) {
      const event = queue.shift();
      startWork(event);
      try {
        write(event);
      } catch {
        queue.unshift(event);
        watcherFailed(write);
        break;
      }
    }
    return function detach() {
      if (watcher !== write) return;
      watcher = null;
      if (state === 'allowed') noWatcherSince = now();
    };
  }

  return { connect, disconnect, reply, tick, attachWatcher, status };
}
