# katana network API

`katana serve` speaks an OpenAI-compatible HTTP API, so client applications that already talk to a hosted assistant
through that API shape can point at katana instead. It has two modes:

| Mode | Command | What it offers |
|---|---|---|
| Model | `katana serve <model.gguf> [port]` | `GET /v1/models`, `POST /v1/chat/completions` (text, streaming, JSON mode, client-side tools), the legacy `POST /api/chat` and the built-in page at `/` |
| Agent | `katana serve <model.gguf> [port] --agent` | `GET /v1/models` and `/v1/agent/sessions`: a remote client holds conversations with katana's own agent, which runs its tools **on the machine where the server runs** |

Default port 8080. Code: `src/app/server.c` (HTTP, queue, network rules), `src/app/netguard.c` (limits), `src/app/openai.c` (chat completions),
`src/app/agentapi.c` (agent sessions). Tests: `tools/servertest/oa_unit.c` and `tools/servertest/test_server.py --all ./katana`.

## Network and keys

- The server listens on `127.0.0.1` unless `KATANA_HOST` says otherwise (for example `KATANA_HOST=0.0.0.0`).
- Reachable from the network, it refuses to start without `KATANA_API_KEY` (16 characters or more). Remote clients
  send `Authorization: Bearer <key>` on every path except `/health`.
- When `KATANA_API_KEY` is set, `/v1/...` asks for the key even from the same machine.
- Local requests without a key are refused when their `Host` is missing or not local, or when their `Origin` is not this same address and port (a web page from another site
  cannot drive the server).
- A request forwarded by a proxy or tunnel on the same machine (`X-Forwarded-*`, `Forwarded`, `Via`, `X-Real-IP`, `CF-*`...) counts as remote: it needs
  the key, and gets 403 when the server has none.
- After 10 wrong keys from one address the server answers 429 with `Retry-After` (seconds) to any key from it, right or wrong; wrong keys are logged on stderr.
- The headers must arrive within 10 s and the body within 30 s plus its size at 32 KB/s.
- There is no TLS: open to the network, the key travels in clear (the server warns at start). Use a tunnel or a proxy with TLS.
- Errors on `/v1` come as `{"error": {"message": "...", "type": "invalid_request_error", "code": null}}` with the HTTP
  status: 400 bad request (the message says why), 401 key, 404 unknown path or session, 405 method, 408 too slow, 409 conflict
  (agent busy or already active), 413 body too large (8 MB), 429 too many wrong keys, 503 busy server or wrong mode.

## Model mode

### `GET /v1/models`

```json
{"object": "list", "data": [{"id": "Qwen3.6-35B-A3B-Q4_K_M", "object": "model", "created": 1795299985, "owned_by": "katana"}]}
```

The id is the model file name without `.gguf`. The `model` field of a request is echoed back and otherwise ignored:
the server has one model.

### `POST /v1/chat/completions`

One generation at a time; other requests wait in arrival order. The KV cache of the previous request is reused when
the new prompt starts with the same tokens (a client that resends the whole conversation each turn only pays for the
new part).

Request fields:

| Field | Supported |
|---|---|
| `messages` | roles `system`, `developer` (same as system), `user`, `assistant` (with optional `tool_calls`), `tool` (`tool_call_id`, `content`); `content` as a string or a list of `{"type": "text"}` parts. The last message must be `user` or `tool` |
| `stream`, `stream_options.include_usage` | yes (server-sent events, `data: [DONE]` at the end) |
| `max_tokens`, `max_completion_tokens` | yes (default: the rest of the context) |
| `temperature` (0 to 2), `top_p`, `seed` | yes |
| `stop` | string or list, up to 4; held back across token boundaries, never sent |
| `response_format` | `{"type": "json_object"}` and `{"type": "json_schema", "json_schema": {"schema": {...}}}`, enforced by a grammar |
| `tools`, `tool_choice`, `parallel_tool_calls` | yes, see below |
| `n` | only 1 (anything else is 400) |
| images in `content` | yes, as `image_url` with a `data:` URL, when a vision projector is loaded (`docs/vision.md`) |
| audio, files in `content` | no (400) |
| `presence_penalty`, `frequency_penalty`, `logit_bias`, `top_k`, `min_p`, `typical_p`, `repeat_penalty`, `repeat_last_n`, `mirostat*`, `dry_*` | yes, see "Sampling parameters" below |
| `logprobs`, `top_logprobs`, `user`, `metadata` | ignored |

Plain answer:

```json
{"model": "katana", "messages": [{"role": "user", "content": "What is 2+2?"}], "max_tokens": 200}
```

```json
{"id": "chatcmpl-1a2b3c4d5e6f7a8b", "object": "chat.completion", "created": 1795299985, "model": "katana",
 "choices": [{"index": 0, "message": {"role": "assistant", "content": "4.", "reasoning_content": "Simple sum."},
              "finish_reason": "stop"}],
 "usage": {"prompt_tokens": 14, "completion_tokens": 9, "total_tokens": 23}}
```

`finish_reason` is `stop` (end of turn or a stop string), `length` (token limit) or `tool_calls`.

**Reasoning.** Models that think before answering get their reasoning in `reasoning_content`, apart from `content`:
the `<think> ... </think>` block of ChatML and GLM models, and the thinking channel of Gemma 4
(`<|channel>thought ... <channel|>`, on with `KATANA_THINK=1`). In streaming it comes as `delta.reasoning_content`.
Earlier assistant turns in the history are sent to the model with an empty reasoning block, as the models expect.

Streaming chunks:

```
data: {"id":"chatcmpl-...","object":"chat.completion.chunk","created":1795299985,"model":"katana","choices":[{"index":0,"delta":{"role":"assistant"},"finish_reason":null}]}
data: {"id":"chatcmpl-...", ... "choices":[{"index":0,"delta":{"reasoning_content":"Simple"},"finish_reason":null}]}
data: {"id":"chatcmpl-...", ... "choices":[{"index":0,"delta":{"content":"4."},"finish_reason":null}]}
data: {"id":"chatcmpl-...", ... "choices":[{"index":0,"delta":{},"finish_reason":"stop"}]}
data: [DONE]
```

### Client-side tools

The client declares functions, the model asks for calls, the client runs them and sends the results back. The whole
conversation (declarations, earlier calls and results) is written by the model's **own** chat template
(`dialect.md`), so the format is the native one of each model; the calls are read with the agent's readers:

| Model chat format | Call the model writes | Result in the next prompt |
|---|---|---|
| Qwen4 | `<tool_call><function=name><parameter=k>v</parameter></function></tool_call>` | one `<|im_start|>tool` turn per result |
| Qwen3.6 (ChatML with XML calls) | the same | `<tool_response>` blocks in a user turn |
| ChatML with JSON calls | `<tool_call>{"name": ..., "arguments": {...}}</tool_call>` | the same |
| Gemma 4 | `<|tool_call>call:name{k:<|"|>v<|"|>}<tool_call|>` | `<|tool_response>` inside the model turn |
| GLM 4.5+ | `<tool_call>name<arg_key>k</arg_key><arg_value>v</arg_value></tool_call>` | `<|observation|>` turn |

A model whose template has no tool call form answers 400 when the request carries tools or tool history.

The result text is marked as external data with the tool name (the same marks katana's agent uses) and special marks
inside it are broken, so a result cannot close its turn or forge a call. The envelope around it is the template's.
The agent writes the same envelope (`src/agent/turns.c`, cut from the template).

Request:

```json
{"model": "katana",
 "messages": [
   {"role": "user", "content": "Weather in Rio?"},
   {"role": "assistant", "content": null, "tool_calls": [{"id": "call_1", "type": "function",
     "function": {"name": "get_weather", "arguments": "{\"city\": \"Rio\"}"}}]},
   {"role": "tool", "tool_call_id": "call_1", "content": "sunny, 30 C"},
   {"role": "user", "content": "And in 3 days?"}],
 "tools": [{"type": "function", "function": {"name": "get_weather", "description": "Weather now",
   "parameters": {"type": "object", "properties": {"city": {"type": "string"}, "days": {"type": "integer"}}, "required": ["city"]}}}]}
```

Response:

```json
{"id": "chatcmpl-...", "object": "chat.completion", "created": 1795299985, "model": "katana",
 "choices": [{"index": 0, "message": {"role": "assistant", "content": "I'll check.",
   "tool_calls": [{"id": "call_6b8b4567327b23c6643c9869", "type": "function",
                   "function": {"name": "get_weather", "arguments": "{\"city\": \"Rio\", \"days\": 3}"}}]},
   "finish_reason": "tool_calls"}],
 "usage": {"prompt_tokens": 412, "completion_tokens": 48, "total_tokens": 460}}
```

- Text the model writes before the first call stays in `content` (`null` when there is none); reasoning stays in
  `reasoning_content`.
- `arguments` is a JSON **string**. The XML and GLM formats write every value as text; katana converts a value to the
  type its schema declares (`integer`, `number`, `boolean`, `null`, `array`, `object`) when the text parses as that
  type, and leaves it a string otherwise (also when the schema allows `string`).
- Streaming: content deltas first; then, for each call, one delta with `index`, `id`, `type` and `function.name`
  (with `arguments: ""`) as soon as the model has written the name, and one delta with the whole
  `function.arguments` text as soon as the call is closed (arguments are parsed whole, to type them); then
  `finish_reason: "tool_calls"`.
- `tool_choice`: `auto` (default); `none` (the tools are not declared to the model and no `tool_calls` come back);
  `required` and `{"type": "function", "function": {"name": "..."}}` are enforced as far as possible without a
  grammar: the assistant turn already starts with the call opener (and the function name), with reasoning closed.
  The arguments are not constrained by the schema.
- `parallel_tool_calls: false` returns only the first call.
- 400 with the reason: unknown role, a `tool` message whose `tool_call_id` matches no earlier call (or has none),
  `tool_calls` on a non-assistant message, malformed `tools` (not a list, not `type: function`, no or bad
  `function.name`, `parameters` not an object, duplicate names), `tool_choice` naming a function not in `tools`.

## Agent mode: `/v1/agent/sessions`

> The web page for this mode is now `katana web` (docs/web.md), which uses its own `/web/*` endpoints and the desktop protocol, not `/v1/agent/sessions`. It was checked against stand-in engines, not yet with a real model.

> **Security warning.** This endpoint gives whoever can reach it, or holds the key, the power to run commands, read
> and write files and use the network on the machine where the server runs, with the rights of the user who started
> `katana serve`. The agent does not ask for confirmation (the owner's decision for katana's agent; `KATANA_CONFIRM=1`
> brings confirmations back, and they then arrive as `permission` events). The server refuses to start in this mode
> when it is reachable from the network without `KATANA_API_KEY`. Treat the key like an SSH key.

The built-in web page (`GET /`) uses this endpoint by itself: on load it calls `GET /v1/agent/sessions`; if it answers,
the page drives the agent (tool cards, plan, questions, permissions, context meter), otherwise it stays a plain chat.
A 401 makes it ask for the key (kept in `sessionStorage` only, sent as `Authorization: Bearer`). `tools/web-mock/`
has a stand-in server to look at it without a model.

Server-side tools: the client sends messages; katana's own agent (the loop the desktop app drives) works on the
server machine with its tools and streams what it does.

**How it runs.** The agent is a child process of the server: the same binary, `katana agent <model>` with
`KATANA_UI=1`. The server translates the line protocol the desktop reads on its pipe into server-sent events. In agent
mode the server process does **not** load the model (only the child does), so `/v1/chat/completions` and `/api/chat`
answer 503 "agent mode". Linux only (501 on Windows).

**Several sessions.** One model in memory means one agent process, so **one session is live** at a time and any number
are saved. Asking for another session (creating it, or sending it a message) switches the live process to it without
loading the model again (the agent saves the current one, changes folder and resumes the other). While the live session
is working, anything that would need a switch answers 409.

**Surviving restarts and changing device.** Sessions live on the server, in `~/.katana/api-sessions/`:
`<id>.ksess` (the agent's own resumable session file), `<id>.json` (folder and creation date), `<id>.events` (what
happened, one JSON per line) and `<id>.log` (stderr of the agent process that was started for it). After a server
restart they are listed as `saved` and a message to one of them resumes it. Another device with the key lists the
sessions, reads the history with `GET .../events` and continues the same conversation. Saved folders are reused; a
folder that no longer exists answers 400. The session list and files are not shared between servers.

### `POST /v1/agent/sessions`

```json
{"cwd": "/home/me/project", "session_id": "work-1"}
```

Both optional: `cwd` defaults to the folder saved for the session, else the server's folder; `session_id` (letters,
digits, `_`, `-`, up to 64) to a new random id. The id of the live session returns it as it is (a second device joining
it); the id of a saved one resumes it. The call returns when the agent is ready (model loaded; minutes for a large
model the first time):

```json
{"id": "work-1", "object": "agent.session", "state": "ready", "cwd": "/home/me/project",
 "session_file": "/home/me/.katana/api-sessions/work-1.ksess", "resumed": false, "created": 1795299985,
 "tokens": {"used": 0, "context": 0}, "question": null, "todo": [], "last_seq": 0}
```

### `POST /v1/agent/sessions/<id>/messages`

```json
{"content": "Write notes.txt with today's tasks and show it"}
```

The text is sent as one line (line breaks become spaces, as the desktop does). Text starting with `/` is refused
(those are agent commands). The response is a stream of server-sent events until the request ends:

| Event | Data |
|---|---|
| `text` | `{"text": "..."}`: a piece of the agent's answer |
| `tool_call` | `{"name": "Write", "arguments": "{...}", "description": "..."}`: a tool started (arguments cut at 160 characters, as the desktop shows them) |
| `tool_output` | `{"text": "..."}`: live output of a running command |
| `tool_result` | `{"name": "Write", "output": "..."}`: what the tool returned (long output keeps its start and end) |
| `todo` | `{"items": ["[x] step 1", "[ ] step 2"]}`: the agent's task list |
| `question` | `{"question": "...", "options": ["a", "b"]}`: the agent asks the user; answer with `/answer` |
| `permission` | `{"kind": "...", "what": "...", "detail": "..."}`: only with `KATANA_CONFIRM=1`; answer `yes` or `no` |
| `password_refused` | a sudo password was requested: not supported over the API, the command is refused at once |
| `tokens` | `{"used": 5120, "context": 131072}` |
| `cwd`, `mode`, `notify`, `file` | working folder changes, plan mode, `PushNotification`, `SendUserFile` |
| `status` | `{"marker": "PREP", "args": "..."}`: any other marker of the agent (preparing, reading long input, compacting, teacher) |
| `exit` | `{"exit_code": N}`: the agent process ended (create a new session) |
| `done` | `{}`: the request is over; the session is ready for the next message |

```
event: tool_call
data: {"name":"Write","arguments":"\"arguments\": {\"file_path\": \"notes.txt\", ...","description":""}

event: tool_result
data: {"name":"Write","output":"File created successfully at: notes.txt"}

event: text
data: {"text":"Done: notes.txt has three tasks.\n"}

event: done
data: {}
```

If the client disconnects, the request still runs to its end (use `/interrupt` to stop it); read what happened with
`GET .../events`. While nothing happens the stream carries a `: ping` comment every 15 seconds.

A message to a saved session opens it first, so the response headers arrive only after the switch (or after the model
load when no agent was running).

### `POST /v1/agent/sessions/<id>/answer`

```json
{"answer": "b"}
```

Answers the pending `question` (free text or one of the options) or `permission` (`yes`/`no`, or `true`/`false`).
409 when nothing is waiting. **Passwords cannot be answered remotely**: the server refuses sudo prompts itself.

### `POST /v1/agent/sessions/<id>/interrupt`

Stops the current request, like Ctrl+C in the terminal or Stop in the desktop. 409 when the session is idle.

### `GET /v1/agent/sessions/<id>` and `GET /v1/agent/sessions`

The session object above, with `state` one of `ready`, `busy`, `waiting_answer`, `exited` (the live session) or `saved`.
The list has the live session first and then the saved ones, most recently used first, up to 200. `last_seq` is the
number of the last recorded event.

### `GET /v1/agent/sessions/<id>/events?after=N`

The recorded history of the session after event `N` (0 or absent: from the start):

```json
{"object": "list", "data": [{"seq": 1, "time": 1795299985, "event": "user", "data": {"content": "..."}},
  {"seq": 2, "time": 1795299990, "event": "tool_call", "data": {"name": "Write", "arguments": "..."}}],
 "last_seq": 2, "has_more": false}
```

The events are the ones of the stream, plus `user` (each message sent). Differences from the live stream: the answer
text is recorded in whole pieces (one event when something else happens or the request ends, so text still being written
is not there yet) and `tool_output` is not recorded (`tool_result` has the outcome). A response stops near 4 MB with
`has_more: true`; ask again with the returned `last_seq`. A device that is watching can poll with it.

### `DELETE /v1/agent/sessions/<id>`

Ends the agent process if this session is live (`/exit`, then a kill after 30 s); the files stay and the session can be
resumed. `?purge=1` also deletes its files. 409 while busy.

## Not supported

- `n` > 1, audio, images by http URL, logprobs, penalties, `logit_bias`; the Responses and Assistants style endpoints;
  embeddings; several models in one server.
- True parallel generation: one request generates at a time, and one agent session works at a time.
- Tool arguments constrained by the schema (no grammar for calls yet).
- Passwords over the API; the agent endpoint on Windows.

## Status (2026-12-27)

Checked with tiny random-weight models only (`tools/tinymodel/make_tiny_gguf.py`), unit tests
(`tools/servertest/oa_unit.c`) and `tools/servertest/test_server.py --all`; the tool tests use
`KATANA_TEST_RAW_OUTPUT` (a fixed raw model output, since a random model cannot call a tool) and the agent test uses
the scripted stand-in teacher. The Qwen4 cases use a tiny template of the same shape, not the model's own. Not yet run
with a real model: a client library against it, a tool round trip with the model choosing the call, the reasoning split
with thinking on, and the agent endpoint driving and switching real sessions.


## Sampling parameters

All sampling beyond temperature, top-k and top-p lives in one module (`src/engine/sampler.c`) and is wired into every
generation point: the console, the agent, `/api/chat` and `/v1/chat/completions`. Defaults are neutral: with none of
these set, the sampler is off and generation is unchanged (top-k/top-p keep their per-model presets, `KATANA_TOP_K`,
`KATANA_TOP_P`). The request body fields apply to that request only; environment variables set the default for the
console, the agent and requests that do not send the field (`/api/chat` accepts the same body fields as the OpenAI
endpoint, plus `seed`).

| Body field | Environment variable | Default | Meaning |
|---|---|---|---|
| `top_k` | `KATANA_TOP_K` | model preset | candidates kept before sampling (max 64) |
| `min_p` | `KATANA_MIN_P` | 0 (off) | drop tokens whose probability is below `min_p` times the best one |
| `typical_p` | `KATANA_TYPICAL_P` | 1 (off) | locally typical sampling: keep the smallest set closest to the distribution entropy that sums to `typical_p` |
| `repeat_penalty` | `KATANA_REPEAT_PENALTY` | 1 (off) | positive logits are divided, negative ones multiplied, once per distinct token in the window (prompt included) |
| `repeat_last_n` | `KATANA_REPEAT_LAST_N` | 64 | window of the repeat penalty; -1 = whole history, 0 = off |
| `presence_penalty` | `KATANA_PRESENCE_PENALTY` | 0 | OpenAI semantics: logit -= 1 for any token already generated (range -2 to 2) |
| `frequency_penalty` | `KATANA_FREQUENCY_PENALTY` | 0 | OpenAI semantics: logit -= count * value over the generated tokens (range -2 to 2) |
| `mirostat` | `KATANA_MIROSTAT` | 0 | 2 = Mirostat v2 (replaces top-k/top-p; needs temperature > 0) |
| `mirostat_tau`, `mirostat_eta` | `KATANA_MIROSTAT_TAU`, `KATANA_MIROSTAT_ETA` | 5, 0.1 | target surprise and learning rate |
| `dry_multiplier` | `KATANA_DRY_MULTIPLIER` | 0 (off) | DRY penalty strength |
| `dry_base`, `dry_allowed_length` | `KATANA_DRY_BASE`, `KATANA_DRY_ALLOWED_LENGTH` | 1.75, 2 | a token that would extend a repeated sequence of length L >= allowed gets `multiplier * base^(L - allowed)` subtracted |
| `dry_range` | `KATANA_DRY_RANGE` | 0 (4096 tokens) | how far back DRY looks |
| `dry_sequence_breakers` | `KATANA_DRY_BREAKERS` (`a\|b\|\n`) | `\n`, `:`, `"`, `*` | a token containing a breaker ends any repeated sequence |
| `logit_bias` | `KATANA_LOGIT_BIAS` (`id:value,id:value`) | none | added to the token logit, clamped to -100..100 (-100 effectively bans a token) |
| `seed` | `KATANA_SEED` | none | own generator: the same seed and prompt give the same sequence (without a seed, the process generator is used) |
| `loop_guard` | `KATANA_LOOP_GUARD` | 0 (off) in the API, `run` and `chat`; **128 in the agent** | periodic loop guard: when the tokens of this generation repeat a block of P tokens back to back (at least 3 copies and at least this many repeated tokens), the one token that would continue the loop gets `0.5 * (L - max(limit, 2P) + 1)` subtracted (L = repeated tokens so far), growing while the loop insists; each new episode halves the limit for the rest of the generation (floor 16). Without a loop the logits are unchanged bit for bit. `true` = 128, 0 = off. This is the only default that differs between the agent and the API |
| `stop` | - | none | already supported by the OpenAI endpoint, see the table above |

Order of the pipeline: logit_bias, repeat penalty, presence/frequency, DRY, loop guard, typical-p, min-p, Mirostat, then
temperature, top-k and top-p. It works on a copy of the logits and only lowers logits or sets them to a very
negative value; cut tokens are never restored. The call grammar and the flow bias run on those same processed
logits: when the sampled token is not valid for the tool-call grammar, the re-draw happens over the already
filtered logits, so a token the sampler cut or the grammar forbids is never rescued. Internal greedy steps (context
compaction, sub-agents, result notes) use only the loop guard, with a history of their own; the history of the
conversation is saved and restored around them.

Check without a model: `katana samplertest` (synthetic distributions: each filter keeps the expected set, the
probabilities sum to 1, same seed gives the same sequence, penalties lower the right mass, no logit ever rises), plus the
environment variables, history overflow, request scope and internal generations. `tools/tooltest/sampler.sh` checks on the
tiny random model that the parameters reach `run` and both chat endpoints.
