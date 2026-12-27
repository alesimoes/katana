/* ---------- ferramenta CodeGen (ver docs/tools.md e docs/codegen.md) ----------
 * O modelo descreve o programa numa especificacao curta (code spec); o motor confere, gera o codigo em Python, JavaScript, TypeScript, C ou Go, roda os
 * `test` isolado e so entao grava. O trabalho esta em src/coder/codegentool.c; aqui fica o protocolo: a gramatica e os exemplos que o ToolSearch
 * entrega. No prompt de sistema vai so a assinatura (ct_sigs), como a das outras ferramentas fora da lista curta. */
static const char CT_CODEGEN_DESC[] =
    "Generate code from a short code spec that you write: the engine checks it, writes the code in Python, JavaScript, TypeScript, C or Go, runs your `test` lines in isolation, and only then writes the file. "
    "Good for functions and classes with clear logic, above all when the same logic is needed in more than one language or must come with tests. "
    "Not for code that is mostly libraries, UI or I/O: use Write and Edit.\n"
    "\n"
    "The spec is indented text, 2 spaces per level, one statement per line, no braces and no `:` at the end of a line:\n"
    "  fn NAME(a: int, xs: list[str], k: int = 3) -> int     a function; every path must return or throw\n"
    "  class NAME                                            then `field total: float = 0.0`, `fn init(...)`, other `fn`; `self.total` inside; no inheritance\n"
    "  const NAME = 10                                       module constant\n"
    "  test f(1, [\"a\"]) == 2    test g(0.1) ~= 0.3    test f(-1) raises\n"
    "Statements:\n"
    "  let x = 0  (declare first, once)    x = x + 1    x += 1    xs[i] = v    self.total = 1.0\n"
    "  return x    throw \"message\"    break    continue    doc one line of documentation    # comment\n"
    "  if a > b / elif a == b / else       while cond\n"
    "  for i in 0..n  (n excluded)         for i in 10..0 step -1    for x in xs    for k, v in m\n"
    "  try / catch e / finally             errmsg(e) is the text of the error\n"
    "Types: int float str bool any void list[T] map[str,T] or a class of the spec.\n"
    "Expressions: + - * / (float) // (floor) % (floor)  == != < <= > >=  and or not  in  cond ? a : b  [1, 2]  {\"k\": 1}  xs[i]  obj.field  obj.method(x)  Class(x)\n"
    "  A condition must be a bool: write len(xs) > 0, not xs. Join text with +, after str(x) for a number.\n"
    "Built-ins are functions, never methods: len abs min max sqrt floor pow sum sort reverse push(xs, v) pop(xs) keys(m) contains(xs, v) slice(s, a, b) indexof(s, t) upper lower trim split join(xs, sep) replace startswith endswith words matches(s, regex) str int float print.\n"
    "What the spec cannot say (imports, files, libraries) goes in a raw block, copied as it is and not checked:\n"
    "  raw python defines data\n"
    "    import json\n"
    "    data = json.load(open(path))\n"
    "\n"
    "Example 1, spec:\n"
    "  fn clamp(x: int, lo: int, hi: int) -> int\n"
    "    if lo > hi\n"
    "      throw \"empty range\"\n"
    "    return max(lo, min(x, hi))\n"
    "  test clamp(15, 0, 10) == 10\n"
    "  test clamp(1, 5, 2) raises\n"
    "Example 2, spec:\n"
    "  class Account\n"
    "    field balance: int = 0\n"
    "    fn deposit(amount: int) -> int\n"
    "      if amount <= 0\n"
    "        throw \"amount must be positive\"\n"
    "      self.balance += amount\n"
    "      return self.balance\n"
    "  test Account().deposit(5) == 5\n"
    "  test Account().deposit(0) raises\n"
    "\n"
    "Without file_path the code comes back in the answer. With a new file_path the file is created. In a .py, .js or .ts file that exists, each fn, class and const of the spec "
    "replaces the one with the same name or is added, and nothing else in the file changes; the spec may call functions the file already has. "
    "To change one definition say symbol (name or Class.method) and where. "
    "For a .py file the spec may instead be a list of changes, each with its payload indented by 2 spaces (Example 3):\n"
    "  add-param area unit: str = \"cm\"\n"
    "  rename area surface\n"
    "  add-method Shape after __init__\n"
    "    fn name() -> str\n"
    "      return \"shape\"\n"
    "  insert surface start\n"
    "    if width < 0\n"
    "      throw \"negative width\"\n"
    "(also replace-function NAME, replace-body NAME, delete-function NAME, add-function after NAME, insert NAME before N, insert-py NAME end).\n"
    "On an error you get only the lines to fix: correct the spec and call again; nothing was written. The report grades each claim: [structural] checked in the text, [tested] your test lines passed, "
    "[derived] from analysis, [untrusted] raw code, [not tested] with the reason.";
static const char CT_CODEGEN_PROPS[] =
    "\"spec\": {\"type\": \"string\", \"description\": \"The code spec: fn, class, const and test lines, indented by 2 spaces\"}, "
    "\"target\": {\"type\": \"string\", \"enum\": [\"python\", \"javascript\", \"typescript\", \"c\", \"go\"], \"description\": \"The language (default: from the extension of file_path, else python)\"}, "
    "\"file_path\": {\"type\": \"string\", \"description\": \"File to create or change; leave out to only get the code\"}, "
    "\"symbol\": {\"type\": \"string\", \"description\": \"The function, class or Class.method of the file that where refers to\"}, "
    "\"where\": {\"type\": \"string\", \"enum\": [\"replace\", \"body\", \"before\", \"after\"], \"description\": \"With symbol: replace it (default), only its body (.py), or insert before or after it\"}, "
    "\"run\": {\"type\": \"boolean\", \"description\": \"Run the test lines, isolated (default true; a spec with raw code only runs with true)\"}, "
    "\"comments\": {\"type\": \"boolean\", \"description\": \"Keep comments and doc lines in the code (default true)\"}";
static const char CT_CODEGEN_REQ[] = "\"spec\"";

static void codegen_tool(const char *js, const char *end, char *out, size_t cap);      /* src/coder/codegentool.c */
static int cgt_off(void);
static void ct_codegen(const char *js, const char *end, char *out, size_t cap) {
    if (cap < 300) { if (cap) out[0] = 0; return; }
    codegen_tool(js, end, out, cap);
}
