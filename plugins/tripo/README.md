# tripo: a katana plugin for the Tripo 3D service

A local MCP server (Python 3, standard library only) that asks the external service Tripo for a 3D model, from a text or a
picture, and saves the GLB. Nothing from it is compiled into katana.

**This plugin sends data out of your machine and spends money.** The prompt or the picture goes to `openapi.tripo3d.ai`,
under that service's terms, and each model consumes credits of your account. Before every paid request katana asks you, showing
the balance, the list price when it is known and what will be sent. The model cannot answer that question.

| Tool | What it does | Cost |
|---|---|---|
| `tripo__text_to_model` | model from a text | paid |
| `tripo__image_to_model` | uploads a PNG or JPEG of an object, vehicle, animal or drawing, model from it | paid |
| `tripo__task` | waits for a task and downloads it; without an id, lists the tasks | free |
| `tripo__balance` | credits left | free |

List price read in the documentation on 2026-12-27: 40 credits (US$ 0.40) for a textured `detailed` model, 30 without texture.
The price of the `lowpoly` model was not found there, and the question says so. Failed tasks are not charged.

## Photos of people

They are not sent. `image_to_model` asks what the picture shows (`subject`) and refuses `person` before anything leaves the
machine. The plugin cannot see the picture: it trusts the answer, and the question you confirm names the file. To use a photo as a
reference of style (hair, colors, clothes, accessories) for an invented character, see `docs/studio-import.md`.

## Install

Create a key at <https://developers.tripo3d.ai/en/keys>. The plugin reads it only from the environment variable
`TRIPO_API_KEY`; it never prints it or writes it to a file. Run from the katana repository root:

```sh
katana mcp add tripo -- python3 "$PWD/plugins/tripo/server.py"
mkdir -p ~/.katana/mcp ~/.katana/skills
cp plugins/tripo/card.md ~/.katana/mcp/tripo.md
ln -s "$PWD/plugins/tripo/skill/tripo-model" ~/.katana/skills/tripo-model
export TRIPO_API_KEY=...        # in the shell that starts katana
```

Do not pass the key with `--env`: that would write it to `~/.katana/mcp.json`. Keep the folder `plugins/common` beside this one.

## Settings

| Variable | Meaning | Default |
|---|---|---|
| `TRIPO_API_KEY` | your key | none |
| `KATANA_TRIPO_APPROVED=1` | do not ask before spending. Needed when there is nobody to answer (headless runs) | ask |
| `KATANA_TRIPO_MODEL_DETAILED` | model for `style=detailed` | `v3.5-20261108` |
| `KATANA_TRIPO_MODEL_LOWPOLY` | model for `style=lowpoly` | `P2-20260801` |
| `KATANA_TRIPO_URL` | API base URL; must be https | `https://openapi.tripo3d.ai/v3` |
| `KATANA_TRIPO_STATE` | list of the tasks made (prompt, output path, task id) | `~/.katana/tripo/tasks.jsonl` |

## Protection against paying twice

- A creation request is never repeated automatically.
- Each request is written to the task list before it is sent. The same request within 24 hours returns the task that already
  exists; `again=true` makes a new one.
- If the answer is lost on the way, the agent is told that the request may have been charged and that you should look at the
  Tripo console.
- Files stay on the server for 7 days; until then `tripo__task` downloads them again for free.

## API

Version 3, from the public documentation (<https://developers.tripo3d.ai/en/docs/introduction>, read on 2026-12-27):
`POST /generation/text-to-model`, `POST /generation/image-to-model`, `POST /files`, `GET /tasks/{id}`, `GET /account/balance`.

## Test

`python3 plugins/tripo/test/test.py` runs the server against a stand-in for the API on 127.0.0.1. Not tested: the real service.
