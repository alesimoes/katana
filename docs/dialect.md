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
  - the result envelope (`res_close`, `res_after`);
  - the stop tokens (`stop_answer`, `stop_call`);
  - whether the template trims the user text (`trim_user`). When it does, every later user turn, and the history
    re-rendered after a session load, an import or a compaction, is trimmed the same way, so the live prompt and the
    re-rendered one stay byte-identical.

The rest of katana builds conversations only through the `dl_*` functions (`dl_sys`, `dl_first`, `dl_turn`,
`dl_first_off`, `dl_user_span`, `dl_after_think`). A model whose template is missing or does not render the probes is not
usable for conversation (`g_dlf.ok = 0`, with the reason). When a render fails at run time (`dl_turn`, `dl_sys`), the
caller stops with the reason on stderr instead of sending an empty prompt.

`KATANA_THINK` sets `enable_thinking` for the template (`0` off, `1` on; unset: the template's default).

## Commands

- `katana dialect <gguf>`: prints the pieces found in the model's template (diagnostic). Honors `KATANA_THINK`.
- `katana dialecttest [models dir]`: renders the cases of `tools/dialect/cases.json` with the templates of the models
  present and compares byte by byte with `tools/dialect/expected/`, produced by an independent implementation of the
  template language (`tools/dialect/golden.py`, test material only). Missing models are skipped.
- `katana calltest` includes model-free dialect checks with small templates shaped like the working models: later user
  turns trimmed when (and only when) the template trims, Unicode spaces, the history re-render, and the GLM answer marks
  with reasoning off and on.
- `katana toktest <gguf> <cases> --chat`: shows the conversation text built turn by turn for hex-encoded cases.

The tiny test models (`tools/tinymodel/make_tiny_gguf.py`) carry templates with the same details the dialect has to find
in the real ones: `|trim` on system and user text (Qwen3.6, Gemma 4 shapes; the GLM shape does not trim) and the Gemma 4
thought channel opened after tool results when reasoning is on.
