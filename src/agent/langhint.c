/* ---------- agent/langhint.c: causa provavel de um erro de compilador ou interpretador, para a dica do Bash (diagnose.c) ----------
 * Uma linha por erro que os modelos resolvem mal: a causa e o proximo passo. O texto procurado e o da ferramenta (mensagens em ingles).
 * C, C++ (gcc, clang, ligador) e Rust ficam em diagcc.c, que diagnose.c chama antes.
 * all: segundo trecho que tambem precisa aparecer (ou ""). A primeira linha que casa vale. */
static const struct { const char *pat, *all, *hint; } LH[] = {
    {"declared and not used", "", "Go refuses unused variables: use it or remove it"},
    {"imported and not used", "", "Go refuses unused imports: remove the import line"},
    {"no required module provides package", "", "the module is not in go.mod: go get PATH, or go mod tidy"},
    {"go.mod file not found", "", "this folder has no Go module: cd to the module, or go mod init NAME"},
    {"all goroutines are asleep", "", "deadlock: a channel is never read, never written or never closed. The sender must close it"},
    {"has been compiled by a more recent version of the Java Runtime", "", "compile and run with the same JDK, or pass --release N to javac"},
    {"Could not find or load main class", "", "run from the root of the classpath with the full class name: java -cp out package.Main"},
    {"Cannot use import statement outside a module", "", "the file is loaded as CommonJS: add \"type\": \"module\" to package.json or name it .mjs"},
    {"require is not defined in ES module scope", "", "the file is an ES module: use import, or name it .cjs"},
    {"ERR_MODULE_NOT_FOUND", "", "in ES modules a relative import needs the file extension (./x.js); a package needs npm install"},
    {"ERR_UNKNOWN_FILE_EXTENSION", ".ts", "this Node.js does not run TypeScript: compile with npx tsc, or use Node.js 22.18 or newer"},
    {"partially initialized module", "", "circular import: move the shared part to a third module, or a file here has the name of a library"},
    {"attempted relative import with no known parent package", "", "run the package from its parent folder: python3 -m package.module"},
    {"bad interpreter", "", "the first line of the script names a program that does not exist; with ^M in the message the file has Windows line ends: sed -i 's/\\r$//' FILE"},
    {"NETSDK1045", "", "the installed .NET SDK is older than the TargetFramework of the project: install that SDK, do not lower the target without asking"},
    {"SQLSTATE[HY000] [2002]", "", "the database server is not reachable: check that it runs and the host and port"},
};
/* dica em out no formato das outras; 0 = nada reconhecido */
static int lang_err_hint(const char *body, char *out, size_t cap) {
    const char *e = getenv("KATANA_LANG");
    if (e && !strcmp(e, "0")) return 0;
    for (size_t i = 0; i < sizeof LH / sizeof LH[0]; i++) {
        const char *p = strstr(body, LH[i].pat);
        if (!p || (LH[i].all[0] && !strstr(p, LH[i].all))) continue;
        snprintf(out, cap, "\n[hint: %s]", LH[i].hint);
        return 1;
    }
    return 0;
}
