/* ---------- agent/langhint.c: causa provavel de um erro de compilador ou interpretador, para a dica do Bash (diagnose.c) ----------
 * Uma linha por erro que os modelos resolvem mal: a causa e o proximo passo. O texto procurado e o da ferramenta (mensagens em ingles).
 * all: segundo trecho que tambem precisa aparecer (ou ""). A primeira linha que casa vale. */
static const struct { const char *pat, *all, *hint; } LH[] = {
    {"error[E0382]", "", "a value was used after it moved. Borrow it (&x) in the first use, or clone it only if both places must own it"},
    {"error[E0502]", "", "a shared and a mutable borrow overlap. Copy the needed value out, or end the first borrow before the change"},
    {"error[E0499]", "", "two mutable borrows overlap. End the first in an inner scope, or borrow different fields"},
    {"error[E0505]", "", "a value was moved while borrowed. Finish using the reference first"},
    {"error[E0597]", "", "a reference outlives the value it points to. Return or store the owned value"},
    {"error[E0515]", "", "a reference to a local value is returned. Return the owned value (String, Vec<T>)"},
    {"error[E0432]", "", "unresolved import: a missing mod line in the parent file, or a crate that is not in Cargo.toml (cargo add NAME)"},
    {"error[E0433]", "", "unresolved name: a missing use, a missing mod line, or a crate that is not in Cargo.toml (cargo add NAME)"},
    {"error[E0277]", "cannot be sent between threads", "a value that is not Send (Rc, or a lock guard) crosses a thread or an .await: use Arc, or drop the guard before the .await"},
    {"could not find `Cargo.toml`", "", "this folder is not inside a Cargo project: cd to the folder with Cargo.toml, or create one with cargo init"},
    {"undefined reference to", "main", "the linker found no main: the file with main() is missing from the command, or this is a library (compile with -c)"},
    {"undefined reference to", "", "this is a linker error: add the .c/.cpp file or the library that defines the name, with -l options after the sources (-lm for math, -pthread for threads)"},
    {"multiple definition of", "", "a function or variable is defined in a header or in two files: keep extern/prototype in the header and one definition in one source file"},
    {"implicit declaration of function", "", "the header that declares the function is missing, or it is a POSIX function hidden by -std=c17 (use -std=gnu17)"},
    {"fatal error: ", "No such file or directory", "the compiler did not find an included header: add its folder with -I, fix the include, or install the -dev package that has it"},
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
        if (!strcmp(LH[i].all, "main") && !strstr(body, "undefined reference to `main'")) continue;
        snprintf(out, cap, "\n[hint: %s]", LH[i].hint);
        return 1;
    }
    return 0;
}
