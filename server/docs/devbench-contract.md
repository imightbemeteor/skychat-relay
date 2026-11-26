# devbench REST contract (as read from source)

Source: https://github.com/alandtse/devbench, tag `v1.39.0`, commit
`294f40e5b24ff5e75cd77ebb74da0fc4e7d35262` (installed devbench is 1.39.0). Read from source only;
the game was not running.

Files read (all under `src/` at that commit):
- [RestAdapter.cpp](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/RestAdapter.cpp): the three endpoints.
- [EventBus.h](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/EventBus.h): event ring and `seq`.
- [ToolRegistry.h](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/ToolRegistry.h) and [ToolRegistry.cpp](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/ToolRegistry.cpp): invoke, error folding, annotator.
- [Server.cpp](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/Server.cpp) (`InstanceIdentity`, `ExecutableName`): health identity fields.
- [HostApi.cpp](https://github.com/alandtse/devbench/blob/294f40e5b24ff5e75cd77ebb74da0fc4e7d35262/src/HostApi.cpp) (`EmitEvent`) and the README ("Connect an MCP client", "Built-in tools", "Events", "Use devbench from your mod").

All responses are `application/json`, written by `WriteJson`. Bind address is 127.0.0.1. Default
port is 8920 for SE/AE and 8921 for VR; if taken, devbench iterates to the next free port, so
probing 8920..8929 is correct.

## GET /api/health

Answered off the main thread (keeps replying while the game's main thread is busy). Status 200.

```json
{ "ok": true, "lastLifecycle": "<string>|null", "frame": <int>, "lastTaskFrame": <int>,
  "pendingTasks": <int>, "pid": <int>, "port": <int>, "exe": "SkyrimSE.exe", "vr": false }
```

- `exe` is the **file name only** (`ExecutableName()` returns `path.filename()`), not a full path.
  The client therefore takes the file name of whatever it is given (either `\` or `/` separators)
  so a full path would also match; the fake in `test/fake-devbench.js` defaults to a full path
  to exercise that.
- `pid` is `GetCurrentProcessId()`, constant for the process lifetime. A changed pid on the same
  port means the game restarted.

## GET /api/events?since=N

Status 200. `since` is parsed with `stoull`; missing or unparseable means 0. Returns events with
`seq` strictly greater than `since`:

```json
{ "headSeq": <int>, "events": [ { "seq": <int>, "frame": <int>, "topic": "<string>", "data": <json> } ] }
```

- `data` is the payload given to `EmitEvent` (parsed JSON object; `{}` if the payload did not parse).
  A `claudechat.message` event therefore reads `{ "seq": 7, "frame": 123, "topic": "claudechat.message",
  "data": { "id": 1, "text": "...", "sentAt": 1700000000000 } }`.
- `seq` is monotonic from 1 per devbench process (game launch); it is **not** our `id`.
- The ring holds the last 256 events of all topics (oldest dropped first). Cursor to pass next time:
  `headSeq`. If `headSeq` is lower than the cursor we hold, the game restarted (seq reset).
- Topics are shared with devbench's own (`menu`, `lifecycle`, ...), so filter by `topic`.

## POST /api/tool/<name>

- Body: the tool's arguments as a JSON object. An empty body means `{}`. Non-JSON body: status
  400, `{ "error": "invalid JSON body: ..." }`.
- Success: status 200, and the body **is the handler's returned JSON, unwrapped** (`r.value`).
  There is no `{ result: ... }` envelope. For our tool `claudechat.post` that is `{ "accepted": "<instance id>" }`.
- Annotator: after every call (unless `noNotices: true` is passed), if the result is a JSON
  object, devbench merges extra top-level fields into it, without overwriting handler keys: a
  `notices` array when a notice is active, and a `warnings` array when the call carried a key the
  schema does not declare. A client must read the keys it wants and ignore the rest.
- Failure: status = the handler's `ToolError.code` (400 bad args, 404 not found, 409 conflict,
  422 unprocessable, 500 internal; 0 becomes 500), body `{ "error": "<message>", "code": <int> }`.
  Unknown tool: 404. A wrong-typed argument (`json::type_error`) is a 400. Other exceptions are 500
  (not fully read; see Unconfirmed).
- Handlers run on the server's listener thread.

## Unconfirmed (Task 9 checks against the live game)

1. The exact `exe` string the running game reports (expected `SkyrimSE.exe`; source says file name only).
2. Whether MO2's VFS or the Steam/GOG launch changes `exe` (it should not; `GetModuleFileNameA(nullptr)`).
3. The status/body when a handler throws a non-`ToolError`, non-`json::type_error` exception (read
   only up to the `type_error` catch in `InvokeCore`; likely 500 with `{error, code}`).
4. Whether a tool registered via `RegisterTool` with an `inputSchema` declaring `required` keys
   gets schema validation from devbench (source shows only unknown-key warnings and string-to-type
   coercion, no required-key check; strict mode is off by default).
5. Behaviour when `claudechat.post` is called before the plugin registered it (expected 404 `unknown tool`).
6. Real `sentAt`/`id` values: those are our plugin's payload, not devbench's.
