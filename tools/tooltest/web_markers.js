// Marcadores do agente na pagina do katana web (web/js/model.js e backend.js) sem navegador: os eventos que o servidor
// mandaria entram direto e as mensagens que a pagina mostraria sao conferidas. Uso: node tools/tooltest/web_markers.js
const fs = require("fs"), path = require("path"), vm = require("vm");
const root = path.join(__dirname, "..", "..");
const listeners = {};
const ctx = { console, setTimeout, clearTimeout, setInterval: () => 0, location: { reload() {} } };
ctx.window = ctx;
ctx.document = { documentElement: { style: { setProperty() {} }, setAttribute() {}, classList: { add() {}, remove() {}, toggle() {} }, dataset: {} }, getElementById: () => null, querySelector: () => null };
ctx.localStorage = { getItem: () => null, setItem() {} };
ctx.EventSource = function () { this.addEventListener = (n, f) => { listeners[n] = f; }; };
vm.createContext(ctx);
const load = f => vm.runInContext(fs.readFileSync(path.join(root, f), "utf8"), ctx, { filename: f });
load("web/js/theme.js");
const K = ctx.K;
load("web/js/util.js");
K.redraw = () => {};
K.post = K.get = K.api = () => Promise.resolve({});
load("web/js/model.js");
load("web/js/backend.js");
const B = K.be;
B.refreshSessions = () => {};
B.connect(0);
const ev = (n, o) => listeners[n]({ data: JSON.stringify(o) });
const m = l => ev("m", { l });
let n = 0, fail = 0;
const check = (ok, what) => { n++; if (!ok) fail++; console.log((ok ? "ok   " : "FAIL ") + what); };
const kinds = k => B.msgs.items.filter(x => x.kind === k);

B.running = true; B.setState(true, false, false);
B.setState(true, false, true);
m('TOOL Bash\t{"command":"ls","description":"Listar"}\tListar');
m("TODO [ ] Ler o projeto\\n[ ] Corrigir");
m("TOOLOUT Bash\ta.c");
m("NOTIFY Tarefa concluida\tO relatorio ficou pronto");
m("FILE auto\t/tmp/x/relatorio.txt\tRelatorio");
m("FINDING src/a.c\t42\tbug\tIndice fora do limite");
ev("t", { t: "Pronto." });
m("READY");
check(kinds("notify").length === 1 && kinds("file").length === 1 && kinds("finding").length === 1, "NOTIFY, FILE e FINDING viram mensagens");
check(kinds("plan").length === 1 && kinds("tool").length === 1, "plano e atividade");
check(!B.answering && B.ready && !kinds("stopped").length, "READY encerra o pedido sem linha de parada");

m("WAKE cron 1a2b\tbeber agua");
check(B.answering, "WAKE: a pagina volta a ficar respondendo");
m('TOOL Bash\t{"command":"date"}');
ev("t", { t: "Lembrete." });
m("READY");
check(!B.answering && kinds("notice").some(x => x.text.includes("Tarefa agendada (cron 1a2b): beber agua")), "WAKE: aviso com a origem; READY encerra");

B.setState(true, false, true);
m("WAKE wakeup\tx");
m("READY");
check(B.answering, "WAKE junto de um pedido do usuario: o primeiro READY e do turno agendado");
m("READY");
check(!B.answering, "o segundo READY encerra o pedido do usuario");

const errs = kinds("error").length;
m("END o usuario pediu");
ev("x", { code: 0, signal: 0 });
check(kinds("error").length === errs && kinds("notice").some(x => x.text === "O agente encerrou a conversa: o usuario pediu"), "END: aviso, nao erro");
ev("x", { code: 3, signal: 0 });
check(kinds("error").length === errs + 1, "fim com erro continua sendo erro");
console.log(fail ? "FAILED " + fail + " of " + n : "OK " + n + " checks");
process.exit(fail ? 1 : 0);
