/* ---------- modulo organizer: assistente pessoal (tarefas, agenda, notas, contatos, rotinas; docs/organizer.md) ---------- */
#include "organizer/store.c"             /* o arquivo de tarefas, agenda, notas, contatos e rotinas */
#include "organizer/when.c"              /* datas, fusos e repeticoes (RRULE) */
#include "organizer/ics.c"               /* importar e exportar iCalendar */
#include "organizer/organizer.c"         /* a ferramenta, os avisos e katana organizer */

static const CtTool MOD_ORGANIZER_TOOLS[] = {
    {"Organizer", ct_organizer, 0, CT_ORGANIZER_DESC, CT_ORGANIZER_PROPS, CT_ORGANIZER_REQ, 0, "text", "name,start,due,prompt"},
};
static const ModCmd MOD_ORGANIZER_CMDS[] = {
    {"organizer", organizer_main, "  katana organizer [acao] [chave=valor]       tarefas, agenda, notas, contatos, rotinas; sem acao: o dia de hoje\n"},
};
static const Module MOD_organizer = {
    .name = "organizer",
    .desc = "personal assistant: tasks, reminders, calendar, notes, contacts, routines",
    MOD_LIST(tools, MOD_ORGANIZER_TOOLS),
    MOD_LIST(cmds, MOD_ORGANIZER_CMDS),
    .data = "~/.katana/organizer/",
    .idle = og_idle,
};
