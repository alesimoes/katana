/* ---------- audit/rules.c: origens, destinos e limpezas conhecidas ----------
 * Um nome comeca com "." quando e um metodo de qualquer objeto (".execute"); senao casa o nome inteiro ou o fim depois de um ponto
 * ("child_process.exec" casa em "x.child_process.exec"). Nos nomes "->" e "::" viram ".". */
#define L_C (1 << CL_C | 1 << CL_CPP)
#define L_JS (1 << CL_JS | 1 << CL_TS)
#define L_PY (1 << CL_PY)
#define L_PHP (1 << CL_PHP)
#define L_JAVA (1 << CL_JAVA | 1 << CL_KT)
#define L_GO (1 << CL_GO)
#define L_CS (1 << CL_CS)
static int sx_lbit(int L) { return L == CL_HTML ? 1 << CL_JS : L < 31 ? 1 << L : 0; }

typedef struct { int langs; const char *names; uint16_t cls; uint8_t fl; const char *what; } SxSrc;
/* leitura de um campo (sem chamada) ou chamada que devolve dado de fora */
static const SxSrc g_sx_src[] = {
    {L_JS, "req.query req.params req.body req.headers req.cookies req.url req.originalUrl req.path req.hostname req.files req.rawBody request.query request.params request.body request.headers request.cookies request.url request.payload ctx.query ctx.params ctx.request.body ctx.request.query ctx.request.headers event.queryStringParameters event.pathParameters event.body req.nextUrl.searchParams request.nextUrl.searchParams", TC_ALL, VF_OBJ, "HTTP request"},
    {L_JS, "req.param req.get req.header req.json request.json request.formData req.formData request.text", TC_ALL, 0, "HTTP request"},
    {L_JS, "location.search location.hash location.href window.location document.location document.URL document.referrer window.name document.cookie", TC_DOM, 0, "page address"},
    {L_JS, "process.argv", TC_LOCAL, VF_LOCAL, "command line"},
    {L_PY, "request.args request.form request.values request.json request.data request.cookies request.headers request.files request.get_json request.get_data request.GET request.POST request.COOKIES request.META request.FILES request.body request.query_params request.path_params request.query_string request.url request.full_path request.query request.match_info self.request.arguments", TC_ALL, 0, "HTTP request"},
    {L_PY, ".get_argument .get_query_argument .get_body_argument", TC_ALL, 0, "HTTP request"},
    {L_PY, "sys.argv", TC_LOCAL, VF_LOCAL, "command line"}, {L_PY, "input raw_input sys.stdin.read sys.stdin.readline", TC_LOCAL, VF_LOCAL, "standard input"},
    {L_PY, "sock.recv socket.recv conn.recv client.recv connection.recv sock.recvfrom conn.recvfrom self.sock.recv self.conn.recv self.request.recv", TC_ALL, 0, "network"},
    {L_PHP, "$_GET $_POST $_REQUEST $_COOKIE $_FILES", TC_ALL, 0, "HTTP request"}, {L_PHP, "$argv", TC_LOCAL, VF_LOCAL, "command line"},
    {L_PHP, ".getQueryParams .getParsedBody", TC_ALL, 0, "HTTP request"},
    {L_JAVA, ".getParameter .getParameterValues .getParameterMap .getHeader .getQueryString .getRequestURI .getPathInfo .getCookies request.getInputStream request.getReader req.getInputStream req.getReader", TC_ALL, 0, "HTTP request"},
    {L_GO, ".FormValue .PostFormValue .URL.Query .URL.Path .URL.RawQuery .Header.Get r.Body req.Body r.Form r.PostForm r.Host mux.Vars chi.URLParam .PathValue", TC_ALL, 0, "HTTP request"},
    {L_GO, "c.Query c.Param c.PostForm c.DefaultQuery c.GetHeader c.QueryParam c.FormValue ctx.Query ctx.Param ctx.PostForm", TC_ALL, 0, "HTTP request"},
    {L_GO, "os.Args flag.Arg", TC_LOCAL, VF_LOCAL, "command line"},
    {L_CS, "Request.Query Request.Form Request.QueryString Request.Params Request.Headers Request.Cookies Request.Path Request.Body Request.RouteValues", TC_ALL, 0, "HTTP request"},
    {L_C, "getenv", TC_CMD | TC_FMT | TC_MEM, VF_LOCAL | VF_STR, "environment"}, {L_C, "argv", TC_LOCAL, VF_LOCAL | VF_STR, "command line"},
    {L_C, "ntohl ntohs be32toh be16toh le32toh ntohll", TC_MEM, 0, "value in network order"},
};
/* funcao de C que escreve dado de fora num argumento: nome, argumento, classes */
static const struct { const char *names; int arg; uint16_t cls; uint8_t fl; const char *what; } g_sx_out[] = {
    {"recv recvfrom SSL_read", 1, TC_ALL, 0, "network"}, {"read", 1, TC_LOCAL, VF_LOCAL, "read"}, {"fgets gets", 0, TC_LOCAL, VF_LOCAL, "input"},
    {"fread", 0, TC_LOCAL, VF_LOCAL, "file"}, {"getline getdelim", 0, TC_LOCAL, VF_LOCAL, "input"}, {"scanf", -1, TC_LOCAL, VF_LOCAL, "input"}, {"fscanf", -2, TC_LOCAL, VF_LOCAL, "file"},
};
enum { SF_SQLISH = 1, SF_HTMLISH = 2, SF_SHELLKW = 4, SF_CP = 8, SF_MONGO = 16, SF_CTX = 32, SF_YAML = 64, SF_NOMETH = 128, SF_ALLARGS = 256, SF_SHELLARG = 512, SF_RESP = 1024 };
typedef struct { int langs; const char *names; int args, rule, fl; } SxSnk;      /* args: bits dos argumentos que chegam ao destino */
static const SxSnk g_sx_snk[] = {
    {L_PY, ".execute .executemany .executescript .raw .read_sql .read_sql_query", 1, SR_SQL, SF_SQLISH}, {L_PY, "text sqlalchemy.text RawSQL", 1, SR_SQL, SF_SQLISH},
    {L_JS, ".query .execute .raw .$queryRawUnsafe .$executeRawUnsafe .unsafe .whereRaw .prepare .exec", 1, SR_SQL, SF_SQLISH},
    {L_PHP, ".query .exec .prepare .multi_query .whereRaw .selectRaw", 1, SR_SQL, SF_SQLISH}, {L_PHP, "mysqli_query pg_query sqlite_query mysqli_multi_query", 3, SR_SQL, 0}, {L_PHP, "mysql_query DB.select DB.statement DB.raw", 1, SR_SQL, 0},
    {L_JAVA, ".executeQuery .executeUpdate .execute .addBatch .prepareStatement .createQuery .createNativeQuery .createSQLQuery .queryForObject .queryForList .query .update .rawQuery .execSQL", 1, SR_SQL, SF_SQLISH},
    {L_GO, ".Query .Exec .QueryRow .Prepare .Raw", 1, SR_SQL, SF_SQLISH}, {L_GO, ".QueryContext .ExecContext .QueryRowContext", 2, SR_SQL, SF_SQLISH},
    {L_CS, "SqlCommand MySqlCommand NpgsqlCommand SqliteCommand OracleCommand .ExecuteSqlRaw .FromSqlRaw .Query .Execute .QueryAsync .ExecuteAsync", 1, SR_SQL, SF_SQLISH},
    {L_C, "mysql_query sqlite3_exec sqlite3_prepare_v2 PQexec sqlite3_prepare mysql_real_query", 2, SR_SQL, 0},
    {L_PY, "os.system os.popen subprocess.getoutput subprocess.getstatusoutput commands.getoutput asyncio.create_subprocess_shell", 1, SR_CMD, 0},
    {L_PY, "subprocess.run subprocess.call subprocess.Popen subprocess.check_output subprocess.check_call Popen check_output check_call", 1, SR_CMD, SF_SHELLKW},
    {L_JS, "exec execSync child_process.exec child_process.execSync cp.exec cp.execSync execAsync", 1, SR_CMD, SF_CP}, {L_JS, "spawn spawnSync child_process.spawn execFile execFileSync cp.spawn child_process.execFile", 3, SR_CMD, SF_SHELLKW},
    {L_PHP, "system exec shell_exec passthru popen proc_open pcntl_exec", 1, SR_CMD, SF_NOMETH},
    {L_JAVA, "Runtime.getRuntime().exec runtime.exec rt.exec", 1, SR_CMD, 0}, {L_JAVA, "ProcessBuilder", 7, SR_CMD, SF_SHELLARG},
    {L_GO, "exec.Command", 7, SR_CMD, SF_SHELLARG}, {L_GO, "exec.CommandContext", 15, SR_CMD, SF_SHELLARG}, {L_CS, "Process.Start", 3, SR_CMD, 0},
    {L_C, "system popen", 1, SR_CMD, SF_NOMETH}, {L_C, "execl execlp execle", 15, SR_CMD, SF_SHELLARG},
    {L_PY, "eval exec", 1, SR_CODE, SF_NOMETH}, {L_JS, "eval Function vm.runInNewContext vm.runInThisContext vm.runInContext", 255, SR_CODE, SF_NOMETH},
    {L_PHP, "eval assert create_function include include_once require require_once", 1, SR_CODE, SF_NOMETH}, {L_JAVA, "engine.eval .parseExpression scriptEngine.eval", 1, SR_CODE, 0},
    {L_PY, "render_template_string Template jinja2.Template .from_string", 1, SR_TMPL, 0},
    {L_JS, "ejs.render Handlebars.compile handlebars.compile pug.compile pug.render _.template nunjucks.renderString", 1, SR_TMPL, 0},
    {L_PY, "mark_safe Markup", 1, SR_XSS, 0}, {L_PY, "HttpResponse HTMLResponse make_response", 1, SR_XSS, SF_HTMLISH},
    {L_JS, "document.write document.writeln", 1, SR_XSS, 0}, {L_JS, ".insertAdjacentHTML", 2, SR_XSS, 0}, {L_JS, ".html", 1, SR_XSS, 0}, {L_JS, "res.send res.write res.end response.send response.write response.end", 1, SR_XSS, SF_HTMLISH},
    {L_PHP, "echo print printf print_r", 7, SR_XSS, SF_NOMETH}, {L_CS, "Html.Raw Response.Write", 1, SR_XSS, 0},
    {L_JAVA, "out.println out.print out.write writer.println writer.print writer.write .getWriter().println .getWriter().write .getWriter().print", 1, SR_XSS, SF_HTMLISH | SF_RESP},
    {L_GO, "template.HTML template.JS", 1, SR_XSS, 0}, {L_GO, "fmt.Fprintf fmt.Fprint fmt.Fprintln io.WriteString", 254, SR_XSS, SF_HTMLISH | SF_RESP},
    {L_PY, "open io.open os.remove os.unlink os.rmdir os.listdir os.scandir shutil.rmtree shutil.copy shutil.move send_file FileResponse", 1, SR_PATH, SF_NOMETH}, {L_PY, ".read_text .read_bytes .write_text .write_bytes .unlink .open", 256, SR_PATH, 0},
    {L_JS, "fs.readFile fs.readFileSync fs.writeFile fs.writeFileSync fs.createReadStream fs.createWriteStream fs.unlink fs.unlinkSync fs.readdir fs.readdirSync fs.rm fs.rmSync fs.appendFile fsp.readFile fs.promises.readFile readFileSync createReadStream", 1, SR_PATH, 0}, {L_JS, ".sendFile .download", 1, SR_PATH, 0},
    {L_PHP, "file_get_contents fopen readfile file unlink file_put_contents rmdir scandir copy", 1, SR_PATH, SF_NOMETH}, {L_PHP, "move_uploaded_file rename", 2, SR_PATH, SF_NOMETH},
    {L_JAVA, "File FileInputStream FileOutputStream FileReader FileWriter RandomAccessFile Files.newInputStream Files.readAllBytes Files.readString Files.delete Files.lines", 3, SR_PATH, SF_NOMETH},
    {L_GO, "os.Open os.OpenFile os.ReadFile os.WriteFile os.Create os.Remove os.RemoveAll ioutil.ReadFile ioutil.WriteFile", 1, SR_PATH, 0}, {L_GO, "http.ServeFile", 4, SR_PATH, 0}, {L_GO, "c.File c.FileAttachment", 1, SR_PATH, 0},
    {L_CS, "File.ReadAllText File.ReadAllBytes File.OpenRead File.WriteAllText File.Delete File.Open FileStream StreamReader PhysicalFile Directory.Delete", 1, SR_PATH, 0},
    {L_C, "fopen open unlink remove opendir freopen", 1, SR_PATH, SF_NOMETH}, {L_C, "openat", 2, SR_PATH, SF_NOMETH},
    {L_PY, "requests.get requests.post requests.put requests.delete requests.head requests.patch urllib.request.urlopen urlopen httpx.get httpx.post urllib.request.Request urllib.request.urlretrieve session.get aiohttp.request", 1, SR_URL, 0}, {L_PY, "requests.request httpx.request", 2, SR_URL, 0},
    {L_JS, "fetch axios axios.get axios.post axios.put axios.request http.get https.get http.request https.request got got.get needle.get superagent.get", 1, SR_URL, SF_NOMETH}, {L_JS, "request request.get", 1, SR_URL, 0},
    {L_PHP, "curl_init file_get_contents", 1, SR_URL, SF_NOMETH}, {L_PHP, "curl_setopt", 4, SR_URL, 0}, {L_JAVA, "URL .getForObject .getForEntity Jsoup.connect", 1, SR_URL, 0},
    {L_GO, "http.Get http.Post http.Head http.PostForm", 1, SR_URL, 0}, {L_GO, "http.NewRequest", 2, SR_URL, 0}, {L_CS, ".GetAsync .GetStringAsync .PostAsync WebRequest.Create .DownloadString", 1, SR_URL, 0},
    {L_PY, "redirect HttpResponseRedirect RedirectResponse", 1, SR_REDIR, SF_NOMETH}, {L_JS, "res.redirect response.redirect reply.redirect location.assign location.replace", 3, SR_REDIR, 0}, {L_JAVA, ".sendRedirect", 1, SR_REDIR, 0},
    {L_GO, "http.Redirect", 4, SR_REDIR, 0}, {L_GO, "c.Redirect", 2, SR_REDIR, 0}, {L_PHP, "header", 1, SR_REDIR, SF_NOMETH}, {L_CS, "Redirect Response.Redirect", 1, SR_REDIR, 0},
    {L_PY, "pickle.loads pickle.load cPickle.loads marshal.loads jsonpickle.decode dill.loads shelve.open _pickle.loads", 1, SR_DESER, 0}, {L_PY, "yaml.load yaml.load_all", 1, SR_DESER, SF_YAML}, {L_PY, "yaml.unsafe_load yaml.full_load", 1, SR_DESER, 0},
    {L_JS, "serialize.unserialize nodeSerialize.unserialize unserialize", 1, SR_DESER, 0}, {L_PHP, "unserialize", 1, SR_DESER, SF_NOMETH}, {L_JAVA, "ObjectInputStream XMLDecoder", 1, SR_DESER, 0}, {L_CS, "BinaryFormatter().Deserialize formatter.Deserialize", 1, SR_DESER, 0},
    {L_JS, ".find .findOne .findOneAndUpdate .updateOne .updateMany .deleteOne .deleteMany .countDocuments", 1, SR_NOSQL, SF_MONGO},
    {L_PY, ".search_s .search_ext_s", 4, SR_LDAP, 0}, {L_PY, ".xpath", 1, SR_LDAP, 0}, {L_PHP, "ldap_search", 4, SR_LDAP, 0}, {L_JAVA, "xpath.evaluate xpath.compile xPath.evaluate xPath.compile ctx.search", 3, SR_LDAP, 0},
};
/* chamadas que devolvem o valor seguro para as classes dadas */
static const struct { int langs; const char *names; uint16_t cls; } g_sx_san[] = {
    {~0, "int float parseInt parseFloat Number Boolean bool Integer.parseInt Integer.valueOf Long.parseLong Long.valueOf Double.parseDouble UUID.fromString uuid.UUID UUID uuid.Parse strconv.Atoi strconv.ParseInt strconv.ParseUint strconv.ParseFloat strconv.ParseBool intval floatval int.Parse Guid.Parse Convert.ToInt32 long.Parse atoi atol strtol strtoul strtoll atoll BigInt Math.floor Math.min Math.max min max abs round Decimal decimal.Decimal ipaddress.ip_address isnan date.fromisoformat datetime.fromisoformat datetime.strptime strtotime ord", (uint16_t)(TC_ALL & ~TC_MEM)},
    {~0, "len strlen count sizeof hash md5 sha1 sha256 hashlib.sha256 hashlib.md5 hashlib.sha1 hashlib.sha512 hashlib.new hmac.new hash_hmac password_hash bcrypt.hash bcrypt.hashpw generate_password_hash createHash crypto.createHash secrets.compare_digest hmac.compare_digest type typeof isinstance is_array empty isset strcmp strncmp memcmp strcasecmp preg_match in_array array_key_exists file_exists os.path.exists fs.existsSync console.log logger.info bin2hex hex hexdigest base64_encode", TC_ALL},
    {L_PY, "shlex.quote pipes.quote", TC_CMD}, {L_PHP, "escapeshellarg escapeshellcmd", TC_CMD}, {L_JS, "shellescape quote shellQuote.quote", TC_CMD},
    {~0, "html.escape cgi.escape markupsafe.escape flask.escape escape conditional_escape htmlspecialchars htmlentities strip_tags escapeHtml escapeHTML _.escape he.encode DOMPurify.sanitize sanitizeHtml bleach.clean validator.escape html.EscapeString template.HTMLEscapeString StringEscapeUtils.escapeHtml4 HtmlUtils.htmlEscape Encode.forHtml HttpUtility.HtmlEncode WebUtility.HtmlEncode HtmlEncoder.Default.Encode esc_html esc_attr render_template render jsonify JsonResponse json_encode e", TC_XSS},
    {~0, "encodeURIComponent urllib.parse.quote urllib.parse.quote_plus quote_plus urlencode rawurlencode url.QueryEscape url.PathEscape URLEncoder.encode Uri.EscapeDataString urllib.parse.urlencode", TC_XSS | TC_URL | TC_REDIR | TC_PATH},
    {~0, "os.path.basename basename path.basename filepath.Base secure_filename werkzeug.utils.secure_filename Path.GetFileName FilenameUtils.getName sanitize_filename safe_join", TC_PATH},
    {~0, "mysqli_real_escape_string mysql_real_escape_string pg_escape_string pg_escape_literal pg_escape_identifier mysql.escape connection.escape db.escape pool.escape mysql.escapeId sqlstring.escape sql.Identifier sql.Literal psycopg2.sql.Identifier conn.quote pdo.quote $pdo.quote $db.quote $conn.real_escape_string $mysqli.real_escape_string $db.real_escape_string sqlite3_mprintf", TC_SQL},
    {~0, "ldap.filter.escape_filter_chars escape_filter_chars ldap_escape", TC_LDAP}, {~0, "url_for reverse", TC_REDIR | TC_URL}, {L_JS, "String", TC_NOSQL}, {L_JS, "mongoSanitize", TC_NOSQL}, {L_PY, "ast.literal_eval json.loads", TC_CODE}, {L_GO, "json.Marshal", TC_XSS},
};
/* metodos que devolvem numero ou sim/nao: o resultado nao carrega o texto */
static const char g_sx_scalar[] = "length size indexOf lastIndexOf count startswith endswith startsWith endsWith equals equalsIgnoreCase contains includes test exists isEmpty isdigit isalnum isalpha isnumeric hexdigest digest hashCode compareTo has isFile is_file is_dir matches some every search localeCompare charCodeAt close status hasOwnProperty isdecimal bit_length";
/* funcoes que devolvem o que receberam, com outra forma */
static const char g_sx_prop[] = "format join concat str bytes repr unicode String sprintf vsprintf strcat strdup strndup fmt.Sprintf fmt.Sprint fmt.Errorf String.format string.Format string.Concat String.valueOf String.join path.join path.resolve path.normalize os.path.join os.path.normpath os.path.realpath os.path.abspath os.path.expanduser posixpath.join filepath.Join filepath.Clean path.Join Path pathlib.Path PurePath File Paths.get Path.of Path.Combine Path.GetFullPath URL Uri URI urljoin urllib.parse.urljoin urllib.parse.unquote unquote decodeURIComponent decodeURI unescape json.loads json.dumps JSON.parse JSON.stringify base64.b64decode base64.b64encode b64decode atob btoa Buffer.from Object.assign Object.values Object.entries Object.keys Array.from list tuple dict set sorted reversed filter map zip enumerate next iter array_map array_merge implode explode trim ltrim rtrim strtolower strtoupper str_replace preg_replace substr ucfirst stripslashes urldecode base64_decode json_decode strings.TrimSpace strings.Join strings.Replace strings.ReplaceAll strings.ToLower strings.ToUpper strings.TrimPrefix strings.TrimSuffix strings.Split string byte ioutil.ReadAll io.ReadAll url.Parse url.QueryUnescape StringBuilder StringBuffer Arrays.asList List.of Optional.ofNullable new URLSearchParams URLSearchParams await append realpath nullslash Error Exception ByteArrayInputStream Encoding.UTF8.GetString Encoding.UTF8.GetBytes bytearray memoryview copy.copy copy.deepcopy deepcopy strchr strrchr strstr strtok basename_r util.format _.merge _.get";
/* metodos que guardam o argumento no objeto */
static const char g_sx_store[] = "append push add put set write concat extend insert unshift update addAll setdefault WriteString appendleft";
static const char g_sx_locks[] = "pthread_mutex_lock pthread_rwlock_wrlock pthread_rwlock_rdlock pthread_spin_lock mtx_lock EnterCriticalSection .Lock .RLock .acquire .lock";
static const char g_sx_unlocks[] = "pthread_mutex_unlock pthread_rwlock_unlock pthread_spin_unlock mtx_unlock LeaveCriticalSection .Unlock .RUnlock .release .unlock";

/* o nome (a cadeia inteira) casa com um da lista? meth: aceita so o fim depois de um ponto */
static int sx_match(const char *list, const char *nm, int nometh) {
    const size_t n = strlen(nm);
    for (const char *p = list; *p;) {
        while (*p == ' ') p++;
        const size_t l = strcspn(p, " "); if (!l) break;
        if (*p == '.') { if (n >= l && !memcmp(nm + n - l, p, l)) return 1; }
        else if (n == l ? !memcmp(nm, p, l) : (!nometh && n > l && nm[n - l - 1] == '.' && !memcmp(nm + n - l, p, l))) return 1;
        p += l;
    }
    return 0;
}
/* nome de funcao que diz conferir ou limpar o que recebe */
static int sx_isvalid(const char *nm) {
    const char *p = strrchr(nm, '.'); p = p ? p + 1 : nm; const size_t n = strlen(p);
    return sx_cistr(p, n, "valid") || sx_cistr(p, n, "allowed") || sx_cistr(p, n, "whitelist") || sx_cistr(p, n, "permitted") || sx_cistr(p, n, "issafe") || sx_cistr(p, n, "is_safe");
}
static int sx_issan(const char *nm) {
    const char *p = strrchr(nm, '.'); p = p ? p + 1 : nm; const size_t n = strlen(p);
    return sx_cistr(p, n, "sanitiz") || sx_cistr(p, n, "sanitis") || sx_cistr(p, n, "escape") == p || sx_cistr(p, n, "purify");
}
