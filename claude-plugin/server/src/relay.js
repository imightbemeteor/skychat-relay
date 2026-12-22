// Relay decisions for the game pipe: connection state, statuses shown in the game, the held-message
// queue and the delivery rules. No I/O of its own: the pipe is opened through the injected openGame,
// and time comes from now() and tick().
import { MAX_LINE } from './lines.js';

const NO_REPLY_MS = 5 * 60_000;
const NOT_LISTENING_MS = 10_000;
const SEARCH_MS = 60_000;
const HELLO_MS = 10_000;
const STATE_EVENTS = new Set([
  'waiting',
  'allowed',
  'refused',
  'replaced',
  'game-closed',
  'game-not-found',
  'not-the-game',
]);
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
  let connecting = null; // the promise connect() returned, until it settles or disconnect() abandons it
  let opening = null; // the attempt behind it
  let firstHello = null; // resolves connect() with the state of the game's first hello
  let searchSince = null;
  let openedAt = null; // when the pipe opened, until the game's first hello
  let highestId = 0;
  let workingSince = null;
  let watcher = null;
  let watcherOnce = false; // the watcher takes one event, then is detached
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

  // True only if the line was handed to the pipe.
  function post(object) {
    try {
      return conn?.send(object) === true;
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

  function detachWatcher(write) {
    if (watcher !== write) return;
    watcher = null;
    if (state === 'allowed') noWatcherSince = now();
  }

  // Hands one event to the watcher. False if its write threw: the caller keeps the event.
  function deliver(write, event) {
    startWork(event);
    try {
      write(event);
    } catch {
      watcherFailed(write);
      return false;
    }
    if (watcherOnce) detachWatcher(write);
    return true;
  }

  function emit(event) {
    if (watcher && deliver(watcher, event)) return;
    if (STATE_EVENTS.has(event.event)) {
      for (let i = queue.length - 1; i >= 0; i--) if (STATE_EVENTS.has(queue[i].event)) queue.splice(i, 1);
    }
    queue.push(event);
  }

  function drop() {
    token += 1; // late lines and the close of this pipe are ignored from here on
    const old = conn;
    conn = null;
    try {
      old?.close();
    } catch {
      /* already gone */
    }
  }

  function setState(next) {
    if (next === state) return;
    state = next;
    if (next === 'allowed') noWatcherSince = watcher ? null : now();
    if (HELLO_STATES.has(next)) emit({ event: next });
    if (next === 'allowed') post({ type: 'post', role: 'status', text: status() }); // the window shows it at once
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
      if (firstHello) {
        firstHello(state);
        firstHello = null;
      }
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
    if (firstHello) {
      firstHello(state);
      firstHello = null;
    }
    emit({ event: 'game-closed', how });
  }

  // Settles once the pipe is open and our hello is sent, or could not be. Its `hello` is the state, or a
  // promise of it while the game has not answered; wrapped, so awaiting the attempt does not await that.
  async function attempt() {
    const mine = ++token;
    let opened;
    try {
      opened = await openGame({
        onLine: (line) => {
          try {
            onLine(mine, line);
          } catch {
            /* never throw into the socket */
          }
        },
        onClose: () => {
          try {
            end(mine, 'lost');
          } catch {
            /* never throw into the socket */
          }
        },
      });
    } catch (e) {
      if (mine !== token) return { hello: state };
      if (e?.code === 'NOT_THE_GAME') {
        // the pipe is not Skyrim's: say so once and do not try again
        state = 'none';
        searchSince = null;
        emit({ event: 'not-the-game', text: String(e.message) });
        return { hello: 'not-the-game' };
      }
      if (e?.code !== 'GAME_NOT_FOUND') emit({ event: 'error', text: String(e?.message ?? e) });
      state = 'searching';
      return { hello: state };
    }
    if (mine !== token) {
      try {
        opened.close();
      } catch {
        /* ignore */
      }
      return { hello: state };
    }
    conn = opened;
    searchSince = null;
    openedAt = now();
    highestId = 0;
    workingSince = null;
    state = 'opening'; // the game's hello sets the state, and emits its event
    const hello = new Promise((resolve) => {
      firstHello = resolve;
    });
    if (!post({ type: 'hello', protocol: 1, name })) {
      end(mine, 'lost');
      return { hello: state };
    }
    return { hello };
  }

  // Resolves { state }: 'waiting' | 'allowed' | 'searching' (game not found, retrying), 'not-the-game', or 'refused' |
  // 'replaced' | 'closed' when the game's first answer says so, the pipe breaks first, or disconnect() intervenes.
  // A non-empty `nextName` is the name for this and later hellos.
  function connect(nextName) {
    if (typeof nextName === 'string' && nextName !== '') name = nextName;
    if (connecting) return connecting;
    if (conn) return Promise.resolve({ state });
    if (state !== 'searching') searchSince = now();
    opening = attempt();
    const mine = opening
      .then(async ({ hello }) => ({ state: await hello }))
      .finally(() => {
        if (connecting === mine) connecting = null;
      });
    connecting = mine;
    return mine;
  }

  function disconnect() {
    if (conn) post({ type: 'bye' });
    drop();
    connecting = null; // a connect from here on starts its own attempt
    openedAt = null;
    state = 'none';
    searchSince = null;
    workingSince = null;
    for (let i = queue.length - 1; i >= 0; i--) if (queue[i].event === 'message') queue.splice(i, 1);
    if (firstHello) {
      firstHello('closed');
      firstHello = null;
    }
  }

  async function reply(text, { done = true, options } = {}) {
    if (state !== 'allowed' || !conn) return { ok: false, error: REPLY_ERRORS[state] };
    const object = { type: 'post', role: 'assistant', text };
    if (options !== undefined) object.options = options;
    const bytes = Buffer.byteLength(JSON.stringify(object));
    if (bytes > MAX_LINE) {
      return {
        ok: false,
        error: `the reply is too long (${bytes} bytes; the limit for one reply is about 60000 bytes)`,
      };
    }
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
        const connected = connect();
        await opening;
        if (state !== 'opening') await connected; // not for the hello: the next ticks time that out
      }
    }
  }

  // A once watcher gets exactly one event, the first held one or the next new one, and is then
  // detached here, so everything else stays held for the next watcher.
  function attachWatcher(write, { once = false } = {}) {
    watcher = write;
    watcherOnce = once;
    noWatcherSince = null;
    while (queue.length > 0 && watcher === write) {
      const event = queue.shift();
      if (!deliver(write, event)) {
        queue.unshift(event);
        break;
      }
    }
    return () => detachWatcher(write);
  }

  return { connect, disconnect, reply, tick, attachWatcher, status };
}
