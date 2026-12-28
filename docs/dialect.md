# Model dialect

Every piece of text katana sends to a model goes through the model's own chat template (`tokenizer.chat_template` in
the GGUF). There are no hand-written per-format conversation builders in the engine: the template is interpreted at
load time and the pieces the agent needs are cut out of it.

## Two parts

- `src/engine/dialect.c`: an interpreter for the template language used by chat templates (the subset real templates
  use: statements, filters, tests, macros, namespaces, slicing, `tojson`, with `trim_blocks` and `lstrip_blocks` on).
  `|trim` and `strip()` without arguments remove the same whitespace as the original language (ASCII, `\x1c`-`\x1f` and
  the Unicode spaces), not only ASCII.
- `src/engine/dialect_parts.c`: at model load (`dl_form_init`, called from `model.c`), renders probe conversations
  (marker strings in place of the content) and cuts out:
  - the open and close of each role (`user_open`, `user_gen`, `asst_close`, `tf_end`, `tf_user`, `tf_asst`, `tf_tool`);
  - the start of the answer the template writes, with and without reasoning (`answer_pre`, `answer_off`); for a template
    whose generation prompt with reasoning off is only the reasoning close (GLM: `<|assistant|></think>`), the answer
    mark is `<|assistant|>` and the answer start is `</think>`;
  - the reasoning marks (`think_open`, `think_close`) and whether the answer opens a reasoning block (`think`);
  - the tool call shape (`call_kind`: xml, json, gemma4, glm) and marks (`call_open`, `call_close`);
  - the result envelope: `res_open` (and `res_name`, what follows the tool name when the mark carries it, as in Gemma 4),
    `res_close`, `res_join` (between two results of the same round), `res_after` (from the last result to the answer) and
    `res_turn` (1: results live in their own turn; 0: inside the model turn);
  - what surrounds the reasoning in a finished answer, line breaks included (`think_head`, `think_tail`), and what goes
    before a call (`call_sep0` after text, `call_sep` between two calls);
  - the stop tokens (`stop_answer`, `stop_call`) and their text;
  - whether the template trims the user text (`trim_user`). When it does, every later user turn, and the history
    re-rendered after a session load, an import or a compaction, is trimmed the same way, so the live prompt and the
    re-rendered one stay byte-identical.

The rest of katana builds conversations only through the `dl_*` functions (`dl_sys`, `dl_first`, `dl_turn`,
`dl_first_off`, `dl_user_span`, `dl_after_think`). A model whose template is missing or does not render the probes is not
usable for conversation (`g_dlf.ok = 0`, with the reason). When a render fails at run time (`dl_turn`, `dl_sys`), the
caller stops with the reason on stderr instead of sending an empty prompt.

## Tool results and calls in the agent and the API

`src/agent/turns.c` is the only writer and the only splitter of tool-result messages (role `t` of the history). The agent
loop, the sub-agent, compaction, the teacher, the importer (curriculum included) and `snaptest` all go through it. The
OpenAI-style API renders the whole request with `dl_render`, so there the template writes the envelope; it takes from
`turns.c` the label of the result text and the marks used to read calls. The text inside the envelope is katana's own label (`[resultado da ferramenta NAME, ...]` ... `[fim do
resultado da ferramenta NAME]`); the envelope is the template's:

| Model | Two results in one round |
|---|---|
| Qwen4 | `<\|im_start\|>tool\nR1\n<\|im_end\|>\n<\|im_start\|>tool\nR2\n<\|im_end\|>\n` (one turn per result, no `<tool_response>`) |
| Qwen3.6 | `<\|im_start\|>user\n<tool_response>\nR1\n</tool_response>\n<tool_response>\nR2\n</tool_response><\|im_end\|>\n` |
| GLM | `<\|observation\|><tool_response>R1</tool_response><tool_response>R2</tool_response>` |
| Gemma 4 | `<\|tool_response>response:NAME{value:<\|"\|>R1<\|"\|>}<tool_response\|>...` inside the model turn |

When the results have a role of their own (Qwen4, GLM), an engine message that follows them (the closing request of a
sub-agent, the compaction request) goes in a user turn, never inside the tool turn. With no model loaded (curriculum
generator, tests) results use a neutral internal form that no model reads.

Past answers that are imported or come from the teacher are written with `think_head`/`think_tail`, `call_sep0`/`call_sep` and the
template's call marks. The inside of a call follows `call_kind`, with values as the call grammar accepts them, not as the
template prints them (Qwen3.6 prints the boolean `True`; the agent writes and accepts `true`).

What still knows marks by name, on purpose: readers of text that may come from any model with no model loaded
(`sessfail.c`, `learn.c`, the console and desktop filters that hide calls) and the call grammar, whose syntax is the
`call_kind` itself. A generic `<tool_call>{json}</tool_call>` is still read when a model answers with it instead of its
native form. The tool declarations in the system prompt are the agent's own text (`prompt.c`), not the template's.

`KATANA_THINK` sets `enable_thinking` for the template (`0` off, `1` on; unset: the template's default).

## Commands

- `katana dialect <gguf>`: prints the pieces found in the model's template (diagnostic). Honors `KATANA_THINK`.
- `katana dialecttest [models dir]`: renders the cases of `tools/dialect/cases.json` with the templates of the models
  present and compares byte by byte with `tools/dialect/expected/`, produced by an independent implementation of the
  template language (`tools/dialect/golden.py`, test material only). Missing models are skipped.
- `katana calltest` includes model-free dialect checks with small templates shaped like the working models: later user
  turns trimmed when (and only when) the template trims, Unicode spaces, the history re-render, and the GLM answer marks
  with reasoning off and on; and one conversation (reasoning, text, two calls, two results) in the shapes of Qwen3.6,
  Qwen4, GLM and Gemma 4, rendered by the template and by the agent's writers and compared byte by byte (for Gemma 4 only
  the calls and the results).
- `katana compacttest` runs its checks in the neutral, Qwen3.6 and Qwen4 shapes.
- `katana toktest <gguf> <cases> --chat`: shows the conversation text built turn by turn for hex-encoded cases.

The tiny test models (`tools/tinymodel/make_tiny_gguf.py`) carry templates with the same details the dialect has to find
in the real ones: `|trim` on system and user text (Qwen3.6, Gemma 4 shapes; the GLM shape does not trim) and the Gemma 4
thought channel opened after tool results when reasoning is on.
