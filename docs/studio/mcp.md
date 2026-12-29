# The studio from other assistants (`katana mcp serve --studio`)

The whole studio (objects, cars, people, cities, sound, games, FiveM export) as an MCP server, for Claude, ChatGPT, Codex, Grok, Gemini or any other MCP client. The katana desktop does not have to be open and no language model is loaded: the other assistant decides, katana makes. Some tools do load their own image and 3D networks (`StudioMake` for an object it has no code for, `Render`); those need the files in `models/` and, in practice, the graphics card.

```
katana mcp serve --studio --cwd /path/to/my-game                  # stdio: the client starts it
katana mcp serve --studio --cwd /path/to/my-game --http 8765      # HTTP on this machine: http://127.0.0.1:8765/mcp
```

| Option | Meaning |
|---|---|
| `--studio` | only the studio tools: `Studio*`, `Game*`, `Render`, the guide (`StudioGuide`) and the three task tools. Without it, the file and search tools are there too (`Read`, `Write`, `Edit`, `Grep`, `Find`, `Symbols`, `NotebookEdit`) |
| `--cwd DIR` | the working folder. Give it always: a desktop client may start the server in any folder. `/` and the home folder are refused |
| `--root DIR` | allow this folder instead of the working folder (repeat for more) |
| `--wait N` | seconds a call may take before the answer becomes a task id. Default 50; `0` waits for the end |
| `--http PORT` | HTTP instead of stdio. `0` picks a free port |
| `--token-file FILE`, `--origin URL` | HTTP only, below |

The tools are those of the modules that are on ([tools.md](tools.md), `katana module list`), with the same descriptions the katana model reads.

## How the other assistant learns to use it

The server carries a guide ([guide.md](guide.md)): short `instructions`, the tool `StudioGuide(topic)` (recipes, one page per tool, or the request in words), the same pages as resources (`katana://guide`, `katana://guide/<topic>`) and one prompt per recipe. Modules that are off are left out.

## Long work

A client gives up on a call after a time of its own (table below), and an object can take half an hour. So a call and its work are separate things:

- A call that ends within `--wait` seconds answers with the result.
- One that needs longer answers `task t3 (StudioMake): running, 50 s`, with the last line of progress. The work goes on. `StudioTaskStatus(task="t3")` waits up to `--wait` seconds more and gives the progress or the complete result; the result can be asked for again.
- `StudioTaskStart(tool, arguments)` starts any tool and returns at once. `StudioTaskCancel(task)` stops it. `StudioTaskStatus()` lists the tasks.
- A client that sends a `progressToken` gets `notifications/progress` meanwhile.

One heavy task runs at a time (`StudioMake`, `StudioCharacter`, `StudioCity`, `StudioGenerate`, `StudioSplats`, `StudioVolume`, `Render`, `Game*`), three in all; the others wait for their turn. Tasks live in the server process: when the client closes a stdio server, or the HTTP server ends, its work stops and the ids are forgotten. `StudioMake` and `GameProject` go on from where they stopped when the same call is made again.

## Pictures

A result brings up to three of the pictures the tool made, as MCP image content: JPEG, at most 1024 pixels on the longest side. The full files stay in the working folder, and so do the `.glb` files, which no client receives through MCP.

## What it can touch

- Every text in the arguments is checked as if it were a path, also inside objects and lists. Absolute paths elsewhere, `..`, `~` and links that lead out are refused before the tool runs. This is a check of the arguments, not a sandbox of the process.
- Outside the folder it writes to temporary files, the caches and logs in `~/.katana`, and, with `fivem=true`, the FiveM server folder that you configured yourself.
- `StudioCity` and `GameProject` download maps and photos.
- `StudioTest` and `GameProject` run the game that is in the folder.
- There is no confirmation on the katana side. Whether a call needs your approval is up to the client.

## HTTP

- It listens on `127.0.0.1` only. No option changes that.
- Every request needs `Authorization: Bearer TOKEN`. The token is created at the first start in `~/.katana/mcp-token`, readable by your user only. `KATANA_MCP_TOKEN` or `--token-file` give another one, of at least 24 characters.
- A request with an `Origin` that is not this machine gets 403. `--origin https://...` allows one.
- `--allow-shell` is refused together with `--http`.
- Protocol: Streamable HTTP, one endpoint `/mcp`, `POST` only. Revisions 2026-07-28, 2025-11-25, 2025-06-18 and 2025-03-26. The old HTTP+SSE transport, OAuth and the Tasks extension of MCP are not implemented.
- Linux only. On Windows only stdio works, and there each call answers at its end: no task tools and no progress.

## Clients

Read in the official documentation on 2026-12-29. **None of these clients was run against katana**: only the client of `tools/tooltest/mcp_studio.sh` was. Replace `/usr/local/bin/katana` and the folder with yours; both must be absolute. `katana setup --mcp` writes these entries for you in the assistants it finds ([setup.md](../setup.md)).

| Client | Runs a local command (stdio) | Local HTTP with a token | Its limit for one call |
|---|---|---|---|
| Claude Code | yes | yes | about 28 h by default; 25,000 tokens per result |
| Claude Desktop, local server | yes | no, remote servers are connectors | 240 s |
| claude.ai connector | no | no, it needs a public HTTPS address; a fixed `Authorization` header is accepted | 240 s |
| Codex CLI, IDE extension, ChatGPT desktop app | yes | yes | 60 s, `tool_timeout_sec` |
| ChatGPT on the web | through OpenAI's Secure MCP Tunnel | no: OAuth or no authentication, a fixed token is not mentioned | 120 s through the tunnel |
| Grok Build (terminal) | yes | yes | 6000 s, `tool_timeout_sec` |
| grok.com connector | no | no, it needs a public address; local ones are refused | not stated |
| xAI API, remote MCP tool | no | no, it needs an address xAI can reach; the token goes in `authorization` | not stated |
| Gemini CLI | yes | yes | `timeout` |

**Claude Code** ([docs](https://code.claude.com/docs/en/mcp))

```
claude mcp add --transport stdio katana-studio -- /usr/local/bin/katana mcp serve --studio --cwd /home/me/my-game
claude mcp add --transport http katana-studio http://127.0.0.1:8765/mcp --header "Authorization: Bearer $(cat ~/.katana/mcp-token)"
```

**Claude Desktop** ([docs](https://modelcontextprotocol.io/docs/develop/connect-local-servers)): Settings, Developer, Edit Config; then restart it. The file is `claude_desktop_config.json` in `~/.config/Claude/` (Linux), `~/Library/Application Support/Claude/` (macOS) or `%APPDATA%\Claude\` (Windows).

```json
{"mcpServers": {"katana-studio": {"command": "/usr/local/bin/katana", "args": ["mcp", "serve", "--studio", "--cwd", "/home/me/my-game"]}}}
```

**claude.ai** ([docs](https://claude.com/docs/connectors/custom/remote-mcp), [limits](https://claude.com/docs/connectors/building)): Customize, Connectors, Add custom connector, with the public `https://.../mcp` address of your tunnel or proxy. Choose the API key sign-in, sent as `Authorization: Bearer`, or add the request header `authorization` with the value `Bearer TOKEN`. Anthropic's servers make the connection, not your computer.

**Codex CLI, the Codex IDE extension and the ChatGPT desktop app** share `~/.codex/config.toml` ([docs](https://learn.chatgpt.com/docs/extend/mcp)). In the app: Settings, MCP servers, Add server, STDIO.

```toml
[mcp_servers.katana-studio]
command = "/usr/local/bin/katana"
args = ["mcp", "serve", "--studio", "--cwd", "/home/me/my-game"]
tool_timeout_sec = 120

# or, with the HTTP server already running:
# url = "http://127.0.0.1:8765/mcp"
# bearer_token_env_var = "KATANA_MCP_TOKEN"
```

**ChatGPT on the web** ([custom servers](https://developers.openai.com/api/docs/guides/developer-mode), [tunnel](https://developers.openai.com/api/docs/guides/secure-mcp-tunnels)) does not connect to a local server directly. OpenAI's own way is the Secure MCP Tunnel: a program of theirs, `tunnel-client`, runs on your machine, starts katana by stdio and makes only outgoing connections, so no port is opened. It needs a tunnel created in the OpenAI Platform settings, an API key, and permission to add custom servers in your workspace.

```
export CONTROL_PLANE_API_KEY="sk-..."
tunnel-client init --sample sample_mcp_stdio_local --profile katana --tunnel-id tunnel_... \
  --mcp-command "/usr/local/bin/katana mcp serve --studio --cwd /home/me/my-game"
tunnel-client run --profile katana
```

Then in ChatGPT: Plugins, the plus button, Add custom MCP server, Connection: Tunnel. Its 120 s limit is absolute and progress does not extend it; the default `--wait` fits.

**Grok Build** ([docs](https://docs.grok.com/build/features/mcp-servers))

```
grok mcp add katana-studio -- /usr/local/bin/katana mcp serve --studio --cwd /home/me/my-game
grok mcp add --transport http katana-studio http://127.0.0.1:8765/mcp --header "Authorization: Bearer ${KATANA_MCP_TOKEN}"
```

**grok.com** ([docs](https://docs.grok.com/grok/connectors), [tunnels](https://docs.grok.com/grok/connectors/custom-mcp-tunneling)): Connectors, New Connector, Custom, with a public address. The page says to "complete any required authentication" and does not say whether a fixed token can be typed in. If it cannot, this server will refuse the connection, and that is intended. For the **xAI API** the token goes in `authorization` of the MCP tool ([docs](https://docs.grok.com/developers/tools/remote-mcp)).

**Gemini CLI** ([docs](https://github.com/google-gemini/gemini-cli/blob/main/docs/tools/mcp-server.md)), in `~/.gemini/settings.json`:

```json
{"mcpServers": {"katana-studio": {"command": "/usr/local/bin/katana", "args": ["mcp", "serve", "--studio", "--cwd", "/home/me/my-game"], "timeout": 120000}}}
```

For HTTP use `"httpUrl": "http://127.0.0.1:8765/mcp"` with `"headers": {"Authorization": "Bearer ..."}`.

## Reaching it from the internet

katana does not do this, and it is not needed for any client that runs on the same machine. A web client that only takes an address (claude.ai, grok.com, the xAI API) needs a public HTTPS name in front of `127.0.0.1:8765`: a tunnel service, or a reverse proxy with TLS on a server of yours. You would install it, start it, and give the client the address and the token.

What you accept by doing it:

- Anyone with the address and the token can use your processor, graphics card and disk, read models and pictures of the working folder through the tools, overwrite what is in it, and install resources in the configured FiveM server.
- `StudioTest` and `GameProject` run the code of a game in the folder, so the token is close to the right to run programs as your user.
- The tunnel company can see the traffic, token included. So can the assistant's company, which also keeps the conversation and the pictures.
- Text that reaches the assistant from elsewhere (a web page, a shared document) can try to make it call these tools.

If you still want it: a folder only for this, never a home or source folder; a separate user account or a virtual machine; the tunnel running only while you use it; a new token afterwards (delete `~/.katana/mcp-token` and restart). Do not remove the token to please a client; use a proxy with OAuth in front instead. One trap: xAI's page says that Cloudflare quick tunnels do not carry server-sent events, and katana answers a studio call with them when the client accepts them.

To use it from another computer of yours, `ssh -L 8765:127.0.0.1:8765 this-machine` is enough and publishes nothing.

## Code and checks

`src/agent/mcp_serve.c` (protocol, tool list, path check), `mcp_work.c` (tasks, progress, pictures), `mcp_http.c` (HTTP), `src/vision/jpegenc.c` (the JPEG of the pictures). `tools/heavy.sh tools/tooltest/mcp_studio.sh ./katana` runs a client in Python over both transports: the bat from the sentence to the picture, tasks, cancellation, and the refusals (no token, wrong origin, paths outside the folder). It needs no model.
