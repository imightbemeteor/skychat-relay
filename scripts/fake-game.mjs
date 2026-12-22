// Stands in for Skyrim so the chat connection can be tried with the game closed.
// Serves a pipe of its own (\\.\pipe\ClaudeChat.fake; CLAUDECHAT_PIPE overrides it), not the game's: a session
// checks that the game's pipe is served by Skyrim. Set CLAUDECHAT_PIPE to this pipe in the session. Prints what the
// session posts, and sends each line typed on stdin as a message.
//   [request] <name>   a session wants to connect; type /allow or /refuse (--no-confirm allows at once)
//   /choose N          picks the Nth option of the last assistant line (sent as a choice)
// Closing stdin exits.
import readline from 'node:readline';
import { startFakeGame } from '../claude-plugin/server/test/fake-game-pipe.js';

const PIPE = process.env.CLAUDECHAT_PIPE || '\\\\.\\pipe\\ClaudeChat.fake';
const SILENCE_MS = 10_000;
const confirm = !process.argv.includes('--no-confirm');

const out = (line) => process.stdout.write(`${line}\n`);

let fake;
try {
  fake = await startFakeGame({ path: PIPE, confirm });
} catch (e) {
  if (e.code === 'EADDRINUSE') {
    console.error(
      `The pipe ${PIPE} is already in use. Another fake game may be running; stop it, or whatever holds the pipe.`,
    );
  } else {
    console.error(`Cannot start the fake game: ${e.message}`);
  }
  process.exit(1);
}
out(`[fake-game] pipe ${PIPE}`);
out('[fake-game] listening');

let lastStatus = null;
let connected = false;
let lastBeat = 0;
let seen = 0;
let announcedRequest = null;
let options = [];

function poll() {
  const request = fake.pending();
  const key = request ? `${request.name}|${request.replaces}` : null;
  if (key !== announcedRequest) {
    announcedRequest = key;
    if (request) {
      out(`[request] ${request.name}`);
      if (request.replaces) out(`[request] replaces ${request.replaces}`);
      out('[fake-game] type /allow or /refuse');
    }
  }
  while (seen < fake.posts.length) {
    const post = fake.posts[seen++];
    lastBeat = Date.now();
    if (!connected) {
      connected = true;
      out('[session] connected');
    }
    if (post.role === 'status') {
      if (post.text !== lastStatus) {
        lastStatus = post.text;
        out(`[status] ${post.text}`);
      }
    } else if (post.role === 'assistant') {
      out(`[assistant] ${post.text}`);
      options = Array.isArray(post.options) ? post.options : [];
      if (options.length) out(`[options] ${options.map((o, i) => `${i + 1}) ${o}`).join(' | ')}`);
    }
    if (post.ackId !== undefined) out(`[ack] ${post.ackId}`);
  }
  if (connected && Date.now() - lastBeat > SILENCE_MS) {
    connected = false;
    lastStatus = null;
    out('[no session] no heartbeat for 10 s');
  }
}
const timer = setInterval(poll, 100);

const rl = readline.createInterface({ input: process.stdin });
rl.on('line', (line) => {
  const text = line.trim();
  if (!text) return;
  if (text === '/allow' || text === '/refuse') {
    if (!fake.pending()) out('[fake-game] no request is waiting');
    else if (text === '/allow') {
      fake.allow();
      out('[fake-game] allowed');
    } else {
      fake.refuse();
      out('[fake-game] refused');
    }
    return;
  }
  const choose = /^\/choose\s+(\S+)$/.exec(text);
  if (choose) {
    const n = Number(choose[1]);
    if (!Number.isInteger(n) || n < 1 || n > options.length) {
      out(`[fake-game] no option ${choose[1]}`);
    } else {
      fake.emit(options[n - 1], { choice: true });
    }
    return;
  }
  fake.emit(line);
});
rl.on('close', async () => {
  clearInterval(timer);
  await fake.close();
  process.exit(0);
});
