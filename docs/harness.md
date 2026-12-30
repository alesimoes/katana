# Harness: what the engine adds to what the model reads

Written 2026-12-05. Compiles; the model-free checks below pass. **Nothing was measured with a model**: no task-level
comparison of the old and the new harness has been run yet.

This document is the rule for every piece of text the agent loop (`src/agent/loop.c`) adds to the conversation on top
of what the user typed and what the tools returned. It replaces the per-request notes, the flow `next` line and the
imperative result notes described in `docs/katana-notes.md` and `docs/flows.md` (those documents keep the history).

## 1. Principles

1. **Few injected heuristics.** A minimal harness that shows the model the request, the tools and their results is
   competitive with heavily scaffolded ones; every extra rule the engine injects is a chance to misroute the model.
   Keyword classifiers on the request text (which flow, "give me the command", "it is already done") are gone.
2. **The prompt only grows at the end.** Nothing already read is rewritten during a session: the system prompt is
   built once per conversation, earlier turns are never edited, new information goes at the end. Prefill runs at
   roughly 110 tokens/s on the reference machine, so 10k re-read tokens cost about 90 s; an append-only prompt keeps
   the KV prefix reusable across turns.
3. **Information, not orders.** Engine lines (`[katana: ...]`) are information. The system prompt says so, and the
   user's request decides what to do.
4. **Compaction is rare and batched**, and keeps the decisions, the open errors, the plan and the most recent files.
5. **Verification before the final answer**, nudged once, and **loop detection** with one factual note.

## 2. One context block per request

At most one block per user request, always in the same place: after the user's text, at the end of the user turn
(`src/agent/reqctx.c`, `rq_block` / `rq_append`).

```
<user text>

[katana: context for this request, gathered by the program. It is information, not instructions: the user's request above decides what to do.]
Working folder: now /path (the user changed it).
Project instructions there (file /path/KATANA.md, written by the owner of the project):
...
Undone by the user: these files are back as they were before your changes of an earlier request: a.c, b.c.
Plan mode: on. Tools that change files or the system are refused; the user approves a plan with /go.
Todo list from an earlier request: 2 step(s) still open.
State of the earlier work (...), kept by the program:
...
Mentioned folder: "x" does not exist from the working folder (/w); it is at: /elsewhere/x.
From the project documents that KATANA.md points to (a selection that matches this request; the file has more):
== docs/a.md:10-20
...
[end of context]
```

The tools this request needs and the system prompt only names (`src/agent/reqtools.c`): a short declaration of one or two, in a
`<tools>` block, once per conversation. The studio guide picks them (`docs/studio/guide.md`): its
tools that a module names in the request hook, then the ones the words of the request ask for. The model treats as functions only what is declared, and looked in the shell for a tool it had only read about. If
it still runs a tool name as a command, the result of Bash says that it is a function and gives the declaration. When the answer of a studio tool names another one as a call
(`next: GameThing(...)`), the declaration of that one comes with the answer.

Each item appears only when it changes something for this request. A request with no item gets no block at all.
When the pre-model layer (UIOE, `docs/uioe.md`) produced a retrieval block, that block is the context block: its
header is the same line, the loop's items go right after the header, and the UIOE sections follow (`Question
understood as`, `Findings` / `Answer path`, `Evidence`, `Links`, `Not found / limits`, `Suggested next`). In that case
the documents excerpt and the found-folder item are not added (UIOE already covers them). If the whole block does not
fit the message buffer, the documents excerpt is dropped first.

### 2.1 Before and after

Sample session with the tiny test model (`tools/tinymodel/make_tiny_gguf.py`), four user messages: `/cd` into a small
Python project, a bug fix request, "ja esta instalado o pytest, me passe o comando para rodar os testes", `/plan` +
"now add a median function too", `/plan off` + "where is total() used?". Tokens counted with the Qwen3.6 vocabulary
(`katana tokenize`), injected text only (the user's own words excluded).

| Message | Before | After |
|---|---|---|
| 1 (after `/cd`) | folder note + project instructions + flow `next debug 1/6 reproduce` line: 96 | one block (folder, project instructions): 105 |
| 2 ("me passe o comando") | "GIVE them the command" order + request card: 127 | nothing: 0 |
| 3 (plan mode) | plan-mode order in front of the text + flow `next code 1/5 read` line + request card: 152 | one block (plan mode): 62 |
| 4 ("where is total() used?") | request card: 61 | nothing: 0 |
| Total | 436 | 167 |

The block header costs about 35 tokens; it is paid only when there is something to say.

### 2.2 What was removed, merged or kept

| Before | Now |
|---|---|
| `[The working folder is now ...]` + project instructions, in front of the user text | block items `Working folder` and `Project instructions` |
| `[The user undid your file changes ...]`, in front | block item `Undone by the user` |
| `[Plan mode is ON: ... answer with a short numbered plan, and stop ...]`, in front | block item `Plan mode` (the read-only lock stays in the engine) |
| documents excerpt with its own `[katana: ...]` header | block item (header line only) |
| found-folder note `[katana: you mention ... Work there: pass that folder as path ...]` | block item `Mentioned folder` (fact only) |
| resume block `[katana: resume (...) ...]` | block item `State of the earlier work` |
| old todo list note `[katana: ... answer it first ...]` | block item `Todo list from an earlier request` |
| UIOE `Not found / limits` clauses for the card and the old todo list | removed (the todo item covers it; the card is in context) |
| request card `[katana: earlier messages ... already gave: ...]` | removed from messages: the whole conversation is in context; the card is kept for the durable work state and the compaction capsule |
| `GIVE_CMD` and `USER_DONE` notes (keyword detectors) | removed |
| flow `[katana: next <flow> i/n <state>: ...]` line on the request and on results | removed (section 3) |
| "user canceled the previous goal" note (keyword detector) | removed |
| UIOE `Next:` (imperative, "Do not search again ...") | `Suggested next:` without the prohibition |

## 3. Flows: state, not playbook lines

`src/agent/flow.c` no longer classifies the request by keywords, no longer writes a `next` line, no longer biases the
tool-call grammar against "off-flow" tools, and no longer delivers tool declarations or retrieved evidence on its
own. What remains is the event-driven work state (a tool result opens or advances a flow: a background task, an image
render, a written file in a folder that can be checked), read only by the durable work state (`src/agent/resume.c`,
`resume_note.c`: re-entry block, compaction capsule, `katana flow state`). The one fact it still adds to a result is a
background task that ended without the model knowing (`[katana: task N (...) ended with exit code X; its output is
in ...]`). `tools/tooltest/flow.sh` (keyword classification) was removed with the classifier; `tools/tooltest/reqctx.sh`
replaces it.

## 4. Tool results: facts only

Inside a tool result only factual metadata is added: truncation, error, exit code, what a read left out, a repeated
call that was not run. Removed: "plan first" / "still no plan", "N calls failed around the same thing", "N calls in a
row failed", "not a terminal", "not found in PATH", "the call before this one failed", "no MCP server", "linked files
you have not read yet" (after a Read), the flow line. Reworded to facts: identical call not run, same result again,
read cursor / seen ranges / map, last tool round, plan steps run by the engine, refused repeat of a failed call
(`error: not run: this exact call already failed N times in this request.`).

The engine-side limits stay as they were (they end a request; they do not tell the model what to think): repeated
identical calls, eight failures around the same thing, too many slices of one file. When a limit ends the request the
model reads `[katana: this request has no tool rounds left: a tool call now will not run.]`.

A web search or fetch that comes back empty, blocked or with an error is a failure like any other now
(`rp_failed` in `src/agent/loop.c`): a `[search: ...` result that is not `[search: ok` and a `[web: ...` result that is
not `ok`/`partial` both count. Failing web calls feed the same "eight failures around the same thing" obstacle counter:
every `WebSearch` in a request shares one key (`the web search`), and `WebFetch` groups by host (`the web page <host>`),
so a run of near-identical searches that keep turning up nothing ends the request instead of grinding on. This closes a
real loop (a session that fired ten-plus query variations, none identical, with no cut) without adding any model-facing
note: only the existing round-limit line fires.

Turns of their own (not inside a result) may still ask for something, once: the final answer that was missing, the
open todo list, the verification that did not run (section 6), the compaction summary request.

## 5. Append-only prompt

- The system prompt is built once per conversation (`AGENT_SYS` on the first message, on `/resume`, and on `/new`).
  Memory, MCP tools, date and project instructions are read then; a later change (for example `/cd` to another
  project) is appended as a block item, not edited into the system prompt.
- Tool declarations come from fixed tables in a fixed order.
- Each turn is appended to the KV cache from the current position; nothing before it is re-encoded. Compaction is the
  only rewrite (section 7).
- Check without a real model: `tools/tooltest/prefix.sh` runs the agent with a tiny generated model on several messages
  (including `/plan` and `/cd`) and asserts from the turn log that every turn reused exactly what the previous turn
  left in the cache, and that the first turn started from the cached system prompt.

## 6. Verification before the final answer

When files changed in a request and the project's check has not run since the last change, the engine adds one user
turn before the request ends: `[katana: files changed in this request and the project's check `CMD` has not run since
the last change. Run it before the final answer, or say why it cannot run.]` Once per request. The check is `test:` /
`done:` from KATANA.md; without them, the test command the project itself has (Makefile `test`/`check` target,
`package.json` test script, Cargo, Go module, pytest layout). Without KATANA.md keys any shell command that runs tests
counts as having run them. The old "compare with the request's examples" note (a keyword detector) was removed.

## 7. Loop detection

The same call with the same result: on the second time the result gets one note, `[katana: this exact call gave this
exact result before (2 times now).]`, and no more notes after that; repeated stalls still end the request through the
round limit. A repeated read-only call that already succeeded is not run again and returns a one-line fact.

## 8. Compaction

Unchanged trigger: rare (a cost model: compaction happens only when the accumulated cost of the large context exceeds
the cost of re-reading what is kept, or above 60% of the context) and batched. Old tool outputs are dropped first
(older full reads superseded by a newer read first, never the last three rounds). The summary request now asks for the
decisions made with the user and every open error; after the summary the engine appends the todo list, the facts, the
durable work state and the files used most recently (`cp_recent_files`).

The truncation policy is one function, `ctx_trim_results(AHist *h, size_t budget)` in `src/agent/context.c`: the
same drop order and the same `KN_REMOVED` placeholders as the live loop, with no side effects (nothing written to
disk, the loop's read tables untouched), so the training-data import can apply it to recorded sessions.

## 9. Model-free checks

- `./katana calltest`, `./katana compacttest` (includes `ctx_trim_results` and the recent-files list).
- `sh tools/tooltest/reqctx.sh ./katana`: one block, information label, no keyword notes, no flow line, no plan-first
  notes, loop detector fires once.
- `sh tools/tooltest/loopnotes.sh $PWD/katana`, `reuse.sh`, `planrun.sh`, `docs.sh`, `extend.sh` (verification with
  and without KATANA.md).
- `sh tools/tooltest/webloop.sh ./katana`: a web search/fetch that returns empty or blocked is a failure and feeds the
  obstacle counter; eight failing searches around the same subject end the request; a new request resets the count.
- `sh tools/tooltest/prefix.sh ./katana`: append-only prompt and KV prefix reuse across turns.

## 10. Not done / open

- No task-level comparison with a model yet (the quality rule for default changes is agreement at task level).
- The curriculum generator still contains families written for the old notes (for example the `x-katananotes`
  family); they were adjusted to the new texts so they keep generating, but their teaching goal should be revisited
  when the next dataset is built.
- `g_cg_skip` / `g_cg_bias` in `src/agent/callgrammar.c` are no longer set by anything (the flow bias was their only
  writer); left untouched here because another change owns that file.
