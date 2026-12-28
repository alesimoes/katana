# Modules

Every capability of katana (image generation, physics, cryptography, game making, ...) is a module: it can be turned on and
off at any time, without recompiling, and the choice is kept. The core (inference, the agent loop, files, shell, search, web,
sessions, server) does not depend on any module and works with all of them off or left out of the build.

A module that is off is not in the prompt, in `ToolSearch`, in the help or in the skill list; its tools, commands and routes
refuse to run; and it holds no memory.

## Using them

```
katana module                      # the list: name, on or off, what it does
katana module show render          # its tools, commands, routes, skills and data
katana module off render game      # several at once; "all" is accepted
katana module on game              # also turns on what game needs
```

- In a conversation: `/module`, `/module off render`, `/module on render`.
- In the server: `GET /v1/modules`, and `POST /v1/modules` with `{"name": "render", "on": false}` (same key and origin rules as
  the rest of `/v1`). The browser page has the same at `/web/modules`.
- For one process and its children: `KATANA_MODULES="-render,+physics" katana ...`; `-all` turns everything off and later
  entries win (`KATANA_MODULES="-all,+calc"`).

The choice is in `~/.katana/modules`, one `name on|off` per line. Every katana process checks the file at each request and each
tool call, so a change made in one terminal reaches the conversations and servers that are already open. In an open
conversation the system prompt is rebuilt and the conversation is read again before the next answer (the tool list is at the
start of the context), so a change in the middle of a long conversation costs that reading once.

Turning a module off also stops the ones that need it, for as long as it is off. Turning a module on turns on what it needs.

## Writing a module

One file, `src/modules/<name>.c`. Nothing else has to be edited: `tools/genmodules.sh` (called by `build.sh`) finds the files
and writes the list. The name has lower-case letters, digits and `_` only. The code can live wherever it makes sense
(`src/<area>/`); the module file includes it and ends with the declaration:

```c
/* ---------- modulo poker: ... (docs/poker.md) ---------- */
#include "poker/cards.c"
#include "poker/equity.c"

static const CtTool MOD_POKER_TOOLS[] = {
    /* nome, funcao, so le (1 = roda no modo plano), descricao, propriedades, obrigatorios, marcas, textos longos,
       argumentos aceitos fora do esquema; os tres ultimos podem faltar */
    {"Poker", ct_poker, 1, CT_POKER_DESC, CT_POKER_PROPS, CT_POKER_REQ, CTF_PURE, "history"},
};
static const ModCmd MOD_POKER_CMDS[] = {
    {"poker", poker_main, "  katana poker <mao> [mesa]   chance de ganhar\n"},     /* argv[0] = o que vem depois de "poker" */
};
static const Module MOD_poker = {
    .name = "poker",
    .desc = "poker hand odds and hand history review",
    MOD_LIST(tools, MOD_POKER_TOOLS),
    MOD_LIST(cmds, MOD_POKER_CMDS),
    .close = poker_close,
};
```

`MOD_<name>` must match the file name. Leave out every field that is not used. All of them are in `src/module/registry.c`:

| Field | What it is |
|---|---|
| `name`, `desc` | the name (same as the file) and one line in English for the list |
| `needs` | `"a,b"`: modules whose code or service this one uses, on one line; they are included first and must be on |
| `off` | `1` = starts turned off (use it for anything that sends data off the machine) |
| `tools` | tools for the model, same type as the core table: `void fn(const char *js, const char *end, char *out, size_t cap)`, arguments read with `ct_str`, `ct_int`, ...; an error starts with `error:` |
| `cmds` | `katana <cmd>`: `int fn(int argc, char **argv)`; `help` goes into the general help, `NULL` hides it |
| `routes` | server paths (`/v1/<name>` and everything under it): fill `r->out` with JSON; set `r->status` when it is not 200 |
| `skills` | built-in skills: the `SKILL.md` text, or a function that returns a fresh copy of it |
| `plugs` | what it offers to another module: `{"studio.part", &PART}`. The one that owns the plug defines the type and finds the offers of the modules that are on with `mod_plug("studio.part", k)` |
| `data` | folders and files it reads or writes, as text for `module show` |
| `prompt` | adds `- ...` lines to the rules of the system prompt; every byte costs context in every conversation |
| `request` | a new user request: adds facts to its context block |
| `before_write`, `after_write` | around a file written by `Write`, `Edit` or `CodeGen` |
| `reset` | a new conversation (`MODR_NEW`) or a compacted context (`MODR_CONTEXT`) |
| `idle` | the session is waiting at the prompt: show due notices; 1 = `line` holds a request for the model |
| `close` | the module was turned off: free all memory, stop its processes and threads |

Tool flags: `CTF_PURE` (same arguments, same answer: a repeated call is not run again), `CTF_STEP` (the result is a step of the
work, not just a fact), `CTF_WRITE` (writes code, so a check is expected next). The next field names the arguments that hold long
text (`"history"`; add `!` for very long ones, `"code!"`), and the last one the arguments accepted besides the schema (`"a,b"`, or
`"*"` when the tool checks them itself).

Rules:

1. The core never calls a module function. If the core needs to tell modules something new, add a field to `Module` and a
   `mod_*` function to the registry. A module calls another one only if it is in `needs`, or through a plug.
   One exception: image input (`vision`) has its decoders and encoder in the core, because documents, `render` and `game` use them, and
   the core asks `mod_on("vision")` before it accepts an image.
2. Allocate on first use, never at program start. Large tables that are filled at run time are `malloc`ed, not `static`
   arrays, so that `close` can give them back. `close` runs when no call of the module is in progress, may run when nothing was
   allocated, and must leave the module ready to be used again. It must not call `mod_*` functions.
3. No `KATANA_<NAME>=0` switch: the registry is the only one.
4. The tool, command and route names must be unique. All parts share one compilation unit, so `static` names need a prefix.
5. A module that runs an external program keeps that program outside katana and says in the tool's error what is missing.

Check it: `sh build.sh`, then `tools/tooltest/modules.sh ./katana` (no model), which tries every module on and off. The registry itself has `tools/tooltest/modreg.sh`.

## Leaving a module out of the build

`KATANA_WITHOUT="render game" sh build.sh` compiles without those modules (and without the ones that need them); `katana module`
lists them as left out. Use it for a smaller binary or a shorter build; for everything else, turning the module off is enough.

External programs (`plugins/`) and MCP servers are not modules: they are configured in `mcp.json` (`docs/mcp.md`).
