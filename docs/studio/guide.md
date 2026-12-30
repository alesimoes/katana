# The guide of the studio tools (`data/guide`)

One source teaches any agent (Claude, ChatGPT, Grok, the local model, a person) which studio tool serves which request and how to call it. It is a folder of short Markdown files, embedded in the binary by `tools/genguide.sh` and served by `src/studio/guide/guide.c`.

| Where it comes out | How |
|---|---|
| MCP server (`katana mcp serve`, [mcp.md](mcp.md)) | the `instructions` (`about.md`); resources `katana://guide` and `katana://guide/<topic>`; one prompt per recipe, with the argument `request`; the tool `StudioGuide(topic)`, for clients that only read tools |
| Local model | the skill `studio-guide`: a short index, and one topic at a time with `args`. Nothing is added to the system prompt |
| Local model, by itself | the tool that a request needs is declared with that request (below, Which tool a request needs) |
| Terminal | `katana studio guide [topic]`; `all` prints everything; `--write [FOLDER]` also puts it in `FOLDER/AGENTS.md`, inside a marked block, and leaves the rest of that file alone |

A topic is a recipe (`object`, `car`, `person`, `city`, `medieval`, `game`, `fivem`, `engines`), the name of a tool, or the request in words, which is answered with the nearest topics.

## Files

```
data/guide/about.md             what the studio is and the rules; also the MCP instructions, so it stays short
data/guide/index.md             the index: {{about}}, {{recipes}} and {{tools}} are filled in; `groups` is the order of the tools
data/guide/recipes/<topic>.md   from the request to the finished thing
data/guide/tools/<Tool>.md      one page per tool
```

## Adding a tool

A tool registered in a module needs `data/guide/tools/<Tool>.md`; nothing else has to be edited, the index is made from the headers. The test fails until the page exists.

```
---
for: what it makes, in one line (goes to the index)
ask: "requests as users write them, in Portuguese"
words: nouns that name the thing, in Portuguese and English, without accents (optional)
acts: exporta|export+fivem|gta (optional)
group: one of the groups of index.md
---
When: ...
Not: what looks like it and is another tool (one line for each)
>> StudioSound {"kind": "sound_step", "type": "gravel", "out": "sounds/step.wav"}
> StudioSound {"kind": "music", "type": "combat", "out": "sounds/boss.wav"}
- `kind`: only the parameters that decide something
Back: ...
Time: ...
Error: ...
Limit: ...
```

- `> Tool {json}` is a call. Each reader gets it in its own notation: JSON for MCP, `Tool(key=value)` for the local model, `katana tool Tool '{json}'` in the terminal.
- `>> ` marks a call that takes seconds: the test runs it. It may use files that other `>>` calls write.
- A line that names a tool that is off, or that does not exist for that reader (the task tools outside MCP), is left out with its calls. A numbered step goes whole and the others are renumbered. So name one optional tool per line. A recipe disappears when a tool of its `needs` is off.
- A line that begins with `[mcp]`, `[agent]` or `[shell]` (or `[mcp|shell]`) is only for that reader.

## Which tool a request needs

The local model only treats as a function what is declared to it, and the system prompt declares the main tools only. So the program reads the request and puts a short declaration of the right tool, one or two at most, at the end of the message of the user (`src/agent/reqtools.c`), once per conversation. Two keys of the page header decide:

- `words`: names of things (`carro picape pickup`). They count when the request has a verb of making and the first of them comes soon after it. The one said first is the main tool.
- `acts`: words that together say an action on something that exists. `+` joins groups that must all appear, `|` separates alternatives, a comma starts another combination. They count only when no `words` did.
- `alone: yes`: the page is never the second tool, and nothing comes after it.

A plural in s or es matches too. A request about code, a page or a text picks nothing. `tools/heavy.sh bash tools/tooltest/studio_pick.sh ./katana` checks a list of requests, without a model; add a line there for a new tool.

Write what the tool does today, with its real times and limits, not what is planned.

## Check

`tools/heavy.sh tools/tooltest/studio_guide.sh ./katana` (no model; `--static` skips the examples). It fails when a registered tool has no page; when the guide, a tool description or a studio skill names a tool, parameter or value that does not exist; when a tool that is off is still named anywhere; when one of the outputs above is wrong; and when a `>>` example does not run.
