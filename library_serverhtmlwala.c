/*
 * Library Management System - C backend + HTML frontend (localhost)
 *
 * This program is a tiny web server written in C. It:
 *   - serves index.html at http://localhost:8080
 *   - exposes a JSON API (/api/...) that the page calls with fetch()
 *   - stores everything in C structs/arrays and saves to books.dat,
 *     users.dat, issues.dat (same format as the terminal version)
 *
 * Build:
 *   Linux / macOS :  gcc library_server.c -o library_server
 *   Windows (MinGW): gcc library_server.c -o library_server.exe -lws2_32
 *
 * Run (from the folder containing index.html):
 *   ./library_server            (or library_server.exe on Windows)
 *   then open  http://localhost:8080  in your browser
 *   Optional: ./library_server 9000   to use another port
 *
 * Default admin on first run:  admin / admin123
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <stdarg.h>
#include <signal.h>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef int socklen_t;
  #define CLOSESOCK closesocket
#else
  #include <unistd.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  typedef int SOCKET;
  #define INVALID_SOCKET (-1)
  #define CLOSESOCK close
#endif

#define MAX_BOOKS    500
#define MAX_USERS    200
#define MAX_ISSUES   2000
#define MAX_SESSIONS 64
#define LOAN_DAYS    14
#define STR_LEN      100
#define REQ_MAX      16384
#define OUT_MAX      (1024 * 1024)

#define ROLE_STUDENT 0
#define ROLE_ADMIN   1

#define ST_PENDING  0
#define ST_ISSUED   1
#define ST_RETURNED 2
#define ST_REJECTED 3

#define BOOKS_FILE  "books.dat"
#define USERS_FILE  "users.dat"
#define ISSUES_FILE "issues.dat"

/* ================= data structures ================= */

struct Book {
    int  id;
    char name[STR_LEN];
    char author[STR_LEN];
    int  total;
    int  available;
};

struct User {
    int           id;
    char          username[STR_LEN];
    unsigned long password_hash;
    int           role;
};

struct Issue {
    int    id;
    int    user_id;
    int    book_id;
    int    status;
    time_t request_date;
    time_t issue_date;
    time_t due_date;
    time_t return_date;
};

struct Session {
    char token[33];
    int  user_id;
};

static struct Book    books[MAX_BOOKS];
static struct User    users[MAX_USERS];
static struct Issue   issues[MAX_ISSUES];
static struct Session sessions[MAX_SESSIONS];
static int book_count = 0, user_count = 0, issue_count = 0;
static int session_next = 0;

/* ================= helpers ================= */

static unsigned long hash_password(const char *s) {   /* djb2 */
    unsigned long h = 5381;
    int c;
    while ((c = (unsigned char)*s++)) h = ((h << 5) + h) + c;
    return h;
}

static void to_lower_str(const char *src, char *dst) {
    int i = 0;
    for (; src[i]; i++) dst[i] = (char)tolower((unsigned char)src[i]);
    dst[i] = '\0';
}

static int contains_ci(const char *text, const char *pattern) {
    char t[STR_LEN], p[STR_LEN];
    to_lower_str(text, t);
    to_lower_str(pattern, p);
    return strstr(t, p) != NULL;
}

static int equals_ci(const char *a, const char *b) {
    char x[STR_LEN], y[STR_LEN];
    to_lower_str(a, x);
    to_lower_str(b, y);
    return strcmp(x, y) == 0;
}

static void fmt_date(time_t t, char *out, size_t n) {
    if (t == 0) { out[0] = '\0'; return; }
    struct tm *tm = localtime(&t);
    strftime(out, n, "%d-%m-%Y", tm);
}

/* ================= file handling ================= */

static void save_all(void) {
    FILE *f;
    if ((f = fopen(BOOKS_FILE, "wb"))) {
        fwrite(&book_count, sizeof(int), 1, f);
        fwrite(books, sizeof(struct Book), book_count, f);
        fclose(f);
    }
    if ((f = fopen(USERS_FILE, "wb"))) {
        fwrite(&user_count, sizeof(int), 1, f);
        fwrite(users, sizeof(struct User), user_count, f);
        fclose(f);
    }
    if ((f = fopen(ISSUES_FILE, "wb"))) {
        fwrite(&issue_count, sizeof(int), 1, f);
        fwrite(issues, sizeof(struct Issue), issue_count, f);
        fclose(f);
    }
}

static void load_all(void) {
    FILE *f;
    if ((f = fopen(BOOKS_FILE, "rb"))) {
        if (fread(&book_count, sizeof(int), 1, f) != 1 || book_count < 0 || book_count > MAX_BOOKS) book_count = 0;
        else if (fread(books, sizeof(struct Book), book_count, f) != (size_t)book_count) book_count = 0;
        fclose(f);
    }
    if ((f = fopen(USERS_FILE, "rb"))) {
        if (fread(&user_count, sizeof(int), 1, f) != 1 || user_count < 0 || user_count > MAX_USERS) user_count = 0;
        else if (fread(users, sizeof(struct User), user_count, f) != (size_t)user_count) user_count = 0;
        fclose(f);
    }
    if ((f = fopen(ISSUES_FILE, "rb"))) {
        if (fread(&issue_count, sizeof(int), 1, f) != 1 || issue_count < 0 || issue_count > MAX_ISSUES) issue_count = 0;
        else if (fread(issues, sizeof(struct Issue), issue_count, f) != (size_t)issue_count) issue_count = 0;
        fclose(f);
    }
}

/* ================= lookups ================= */

static int find_book_index(int id) {
    for (int i = 0; i < book_count; i++) if (books[i].id == id) return i;
    return -1;
}
static int find_user_index_by_id(int id) {
    for (int i = 0; i < user_count; i++) if (users[i].id == id) return i;
    return -1;
}
static int find_user_index_by_name(const char *name) {
    for (int i = 0; i < user_count; i++) if (strcmp(users[i].username, name) == 0) return i;
    return -1;
}
static int find_issue_index(int id) {
    for (int i = 0; i < issue_count; i++) if (issues[i].id == id) return i;
    return -1;
}
static int next_book_id(void) {
    int m = 0;
    for (int i = 0; i < book_count; i++) if (books[i].id > m) m = books[i].id;
    return m + 1;
}
static int next_user_id(void) {
    int m = 0;
    for (int i = 0; i < user_count; i++) if (users[i].id > m) m = users[i].id;
    return m + 1;
}
static int next_issue_id(void) {
    int m = 0;
    for (int i = 0; i < issue_count; i++) if (issues[i].id > m) m = issues[i].id;
    return m + 1;
}

static void ensure_default_admin(void) {
    if (user_count == 0) {
        struct User u;
        memset(&u, 0, sizeof u);
        u.id = 1;
        strcpy(u.username, "admin");
        u.password_hash = hash_password("admin123");
        u.role = ROLE_ADMIN;
        users[user_count++] = u;
        save_all();
    }
}

/* ================= sessions ================= */

static void make_token(char *t) {
    const char *hex = "0123456789abcdef";
    for (int i = 0; i < 32; i++) t[i] = hex[rand() % 16];
    t[32] = '\0';
}

static const char *create_session(int user_id) {
    struct Session *s = &sessions[session_next];
    session_next = (session_next + 1) % MAX_SESSIONS;
    make_token(s->token);
    s->user_id = user_id;
    return s->token;
}

static int session_user_index(const char *token) {
    if (!token || strlen(token) != 32) return -1;
    for (int i = 0; i < MAX_SESSIONS; i++)
        if (sessions[i].token[0] && strcmp(sessions[i].token, token) == 0)
            return find_user_index_by_id(sessions[i].user_id);
    return -1;
}

static void end_session(const char *token) {
    for (int i = 0; i < MAX_SESSIONS; i++)
        if (sessions[i].token[0] && strcmp(sessions[i].token, token) == 0)
            sessions[i].token[0] = '\0';
}

/* ================= output buffer + JSON ================= */

static char   out[OUT_MAX];
static size_t out_len = 0;

static void out_reset(void) { out_len = 0; out[0] = '\0'; }

static void out_add(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (out_len < OUT_MAX - 1) {
        int n = vsnprintf(out + out_len, OUT_MAX - out_len, fmt, ap);
        if (n > 0) {
            out_len += (size_t)n;
            if (out_len > OUT_MAX - 1) out_len = OUT_MAX - 1;
        }
    }
    va_end(ap);
}

static void out_jstr(const char *s) {
    out_add("\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"')       out_add("\\\"");
        else if (c == '\\') out_add("\\\\");
        else if (c == '\n') out_add("\\n");
        else if (c == '\r') out_add("\\r");
        else if (c == '\t') out_add("\\t");
        else if (c < 0x20)  out_add("\\u%04x", c);
        else                out_add("%c", c);
    }
    out_add("\"");
}

/* ================= HTTP plumbing ================= */

static char g_query[2048];
static char g_body[8192];

static int get_param_from(const char *q, const char *key, char *dst, size_t n) {
    size_t kl = strlen(key);
    const char *p = q;
    while (p && *p) {
        if (strncmp(p, key, kl) == 0 && p[kl] == '=') {
            p += kl + 1;
            size_t i = 0;
            while (*p && *p != '&' && i < n - 1) {
                if (*p == '+') { dst[i++] = ' '; p++; }
                else if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
                    char h[3] = { p[1], p[2], 0 };
                    dst[i++] = (char)strtol(h, NULL, 16);
                    p += 3;
                } else dst[i++] = *p++;
            }
            dst[i] = '\0';
            return 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    dst[0] = '\0';
    return 0;
}

static int param(const char *key, char *dst, size_t n) {
    if (get_param_from(g_body, key, dst, n)) return 1;
    return get_param_from(g_query, key, dst, n);
}

static int param_int(const char *key) {
    char buf[32];
    param(key, buf, sizeof buf);
    return atoi(buf);
}

static void send_all(SOCKET c, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = (int)send(c, data + sent, (int)(len - sent), 0);
        if (n <= 0) return;
        sent += (size_t)n;
    }
}

static void send_response(SOCKET c, int code, const char *ctype, const char *body, size_t len) {
    const char *msg = code == 200 ? "OK" : code == 400 ? "Bad Request" :
                      code == 401 ? "Unauthorized" : code == 403 ? "Forbidden" :
                      code == 404 ? "Not Found" : "Error";
    char head[256];
    int hl = snprintf(head, sizeof head,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n", code, msg, ctype, len);
    send_all(c, head, (size_t)hl);
    send_all(c, body, len);
}

static void send_json(SOCKET c, int code) {
    send_response(c, code, "application/json; charset=utf-8", out, out_len);
}

static void send_error(SOCKET c, int code, const char *message) {
    out_reset();
    out_add("{\"ok\":false,\"error\":");
    out_jstr(message);
    out_add("}");
    send_json(c, code);
}

static void send_ok(SOCKET c, const char *message) {
    out_reset();
    out_add("{\"ok\":true,\"message\":");
    out_jstr(message);
    out_add("}");
    send_json(c, 200);
}

static void serve_index(SOCKET c) {
    FILE *f = fopen("index.html", "rb");
    if (!f) {
        const char *m = "index.html not found. Run the server from the folder that contains index.html.";
        send_response(c, 404, "text/plain", m, strlen(m));
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)size + 1);
    if (!buf) { fclose(f); send_error(c, 500, "Out of memory"); return; }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    send_response(c, 200, "text/html; charset=utf-8", buf, got);
    free(buf);
}

/* ================= JSON writers ================= */

static void out_issue(const struct Issue *is, time_t now) {
    int bi = find_book_index(is->book_id);
    int ui = find_user_index_by_id(is->user_id);
    char req[16], iss[16], due[16], ret[16];
    static const char *names[] = { "pending", "issued", "returned", "rejected" };
    fmt_date(is->request_date, req, sizeof req);
    fmt_date(is->issue_date,   iss, sizeof iss);
    fmt_date(is->due_date,     due, sizeof due);
    fmt_date(is->return_date,  ret, sizeof ret);
    int overdue = (is->status == ST_ISSUED && is->due_date < now);
    long days = overdue ? (long)((now - is->due_date) / 86400) : 0;

    out_add("{\"id\":%d,\"user\":", is->id);
    out_jstr(ui >= 0 ? users[ui].username : "(deleted)");
    out_add(",\"book\":");
    out_jstr(bi >= 0 ? books[bi].name : "(deleted)");
    out_add(",\"book_id\":%d,\"status\":\"%s\",\"requested\":\"%s\",\"issued\":\"%s\","
            "\"due\":\"%s\",\"returned\":\"%s\",\"overdue\":%s,\"days_overdue\":%ld}",
            is->book_id, names[is->status >= 0 && is->status <= 3 ? is->status : 0],
            req, iss, due, ret, overdue ? "true" : "false", days);
}

/* ================= API handlers ================= */

static int require_user(SOCKET c, int need_admin) {
    char token[64];
    param("token", token, sizeof token);
    int ui = session_user_index(token);
    if (ui < 0) { send_error(c, 401, "Please sign in first."); return -1; }
    if (need_admin && users[ui].role != ROLE_ADMIN) {
        send_error(c, 403, "Admin access required.");
        return -1;
    }
    return ui;
}

static void api_books(SOCKET c) {
    char q[STR_LEN];
    param("q", q, sizeof q);
    int total = 0, avail = 0, first = 1;
    for (int i = 0; i < book_count; i++) { total += books[i].total; avail += books[i].available; }

    out_reset();
    out_add("{\"ok\":true,\"titles\":%d,\"total\":%d,\"available\":%d,\"books\":[",
            book_count, total, avail);
    for (int i = 0; i < book_count; i++) {
        if (q[0] && !contains_ci(books[i].name, q) && !contains_ci(books[i].author, q)) continue;
        if (!first) out_add(",");
        first = 0;
        out_add("{\"id\":%d,\"name\":", books[i].id);
        out_jstr(books[i].name);
        out_add(",\"author\":");
        out_jstr(books[i].author);
        out_add(",\"total\":%d,\"available\":%d}", books[i].total, books[i].available);
    }
    out_add("]}");
    send_json(c, 200);
}

static void api_login(SOCKET c) {
    char name[STR_LEN], pass[STR_LEN];
    param("username", name, sizeof name);
    param("password", pass, sizeof pass);
    int ui = find_user_index_by_name(name);
    if (ui < 0 || users[ui].password_hash != hash_password(pass)) {
        send_error(c, 401, "Wrong account name or password.");
        return;
    }
    const char *tok = create_session(users[ui].id);
    out_reset();
    out_add("{\"ok\":true,\"token\":\"%s\",\"username\":", tok);
    out_jstr(users[ui].username);
    out_add(",\"role\":\"%s\"}", users[ui].role == ROLE_ADMIN ? "admin" : "student");
    send_json(c, 200);
}

static void api_logout(SOCKET c) {
    char token[64];
    param("token", token, sizeof token);
    end_session(token);
    send_ok(c, "Signed out.");
}

static void api_register(SOCKET c) {
    char name[STR_LEN], pass[STR_LEN], role[16];
    param("username", name, sizeof name);
    param("password", pass, sizeof pass);
    param("role", role, sizeof role);

    int r = ROLE_STUDENT;
    if (strcmp(role, "admin") == 0) {
        if (require_user(c, 1) < 0) return;   /* only an admin can create admins */
        r = ROLE_ADMIN;
    }
    if (name[0] == '\0') { send_error(c, 400, "Account name cannot be empty."); return; }
    if (pass[0] == '\0') { send_error(c, 400, "Password cannot be empty."); return; }
    if (find_user_index_by_name(name) >= 0) { send_error(c, 400, "That account name already exists."); return; }
    if (user_count >= MAX_USERS) { send_error(c, 400, "User limit reached."); return; }

    struct User u;
    memset(&u, 0, sizeof u);
    u.id = next_user_id();
    strncpy(u.username, name, STR_LEN - 1);
    u.password_hash = hash_password(pass);
    u.role = r;
    users[user_count++] = u;
    save_all();
    send_ok(c, r == ROLE_ADMIN ? "Admin account created." : "Account created. You can sign in now.");
}

static void api_request(SOCKET c) {
    int ui = require_user(c, 0);
    if (ui < 0) return;
    int bi = find_book_index(param_int("book_id"));
    if (bi < 0) { send_error(c, 404, "Book not found."); return; }
    if (books[bi].available <= 0) { send_error(c, 400, "No copies are available right now."); return; }

    for (int i = 0; i < issue_count; i++) {
        if (issues[i].user_id == users[ui].id && issues[i].book_id == books[bi].id &&
            (issues[i].status == ST_PENDING || issues[i].status == ST_ISSUED)) {
            send_error(c, 400, "You already have a pending or issued record for this book.");
            return;
        }
    }
    if (issue_count >= MAX_ISSUES) { send_error(c, 400, "Issue record limit reached."); return; }

    struct Issue is;
    memset(&is, 0, sizeof is);
    is.id = next_issue_id();
    is.user_id = users[ui].id;
    is.book_id = books[bi].id;
    is.status = ST_PENDING;
    is.request_date = time(NULL);
    issues[issue_count++] = is;
    save_all();
    send_ok(c, "Request sent. An admin needs to approve it.");
}

static void api_myissues(SOCKET c) {
    int ui = require_user(c, 0);
    if (ui < 0) return;
    time_t now = time(NULL);
    int first = 1;
    out_reset();
    out_add("{\"ok\":true,\"issues\":[");
    for (int i = 0; i < issue_count; i++) {
        if (issues[i].user_id != users[ui].id) continue;
        if (!first) out_add(",");
        first = 0;
        out_issue(&issues[i], now);
    }
    out_add("]}");
    send_json(c, 200);
}

static void api_issues(SOCKET c, int overdue_only) {
    if (require_user(c, 1) < 0) return;
    time_t now = time(NULL);
    int first = 1;
    out_reset();
    out_add("{\"ok\":true,\"issues\":[");
    for (int i = 0; i < issue_count; i++) {
        if (overdue_only && !(issues[i].status == ST_ISSUED && issues[i].due_date < now)) continue;
        if (!first) out_add(",");
        first = 0;
        out_issue(&issues[i], now);
    }
    out_add("]}");
    send_json(c, 200);
}

static void api_approve(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    int idx = find_issue_index(param_int("issue_id"));
    if (idx < 0 || issues[idx].status != ST_PENDING) { send_error(c, 400, "No pending request with that ID."); return; }
    int bi = find_book_index(issues[idx].book_id);
    if (bi < 0) { send_error(c, 400, "That book no longer exists."); return; }
    if (books[bi].available <= 0) { send_error(c, 400, "No copies are available to issue."); return; }

    books[bi].available--;
    issues[idx].status = ST_ISSUED;
    issues[idx].issue_date = time(NULL);
    issues[idx].due_date = issues[idx].issue_date + (time_t)LOAN_DAYS * 24 * 60 * 60;
    save_all();
    char due[16], msg[96];
    fmt_date(issues[idx].due_date, due, sizeof due);
    snprintf(msg, sizeof msg, "Approved. Book issued, due on %s.", due);
    send_ok(c, msg);
}

static void api_reject(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    int idx = find_issue_index(param_int("issue_id"));
    if (idx < 0 || issues[idx].status != ST_PENDING) { send_error(c, 400, "No pending request with that ID."); return; }
    issues[idx].status = ST_REJECTED;
    save_all();
    send_ok(c, "Request rejected.");
}

static void api_return(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    int idx = find_issue_index(param_int("issue_id"));
    if (idx < 0 || issues[idx].status != ST_ISSUED) { send_error(c, 400, "No issued record with that ID."); return; }
    int bi = find_book_index(issues[idx].book_id);
    if (bi >= 0 && books[bi].available < books[bi].total) books[bi].available++;
    issues[idx].status = ST_RETURNED;
    issues[idx].return_date = time(NULL);
    save_all();
    send_ok(c, issues[idx].return_date > issues[idx].due_date ? "Book returned (it was late)." : "Book returned.");
}

static void api_addbook(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    char name[STR_LEN], author[STR_LEN];
    param("name", name, sizeof name);
    param("author", author, sizeof author);
    int copies = param_int("copies");
    if (name[0] == '\0' || author[0] == '\0') { send_error(c, 400, "Book name and author are required."); return; }
    if (copies <= 0) { send_error(c, 400, "Copies must be at least 1."); return; }

    for (int i = 0; i < book_count; i++) {
        if (equals_ci(books[i].name, name) && equals_ci(books[i].author, author)) {
            books[i].total += copies;
            books[i].available += copies;
            save_all();
            send_ok(c, "That book already exists, so the copies were added to it.");
            return;
        }
    }
    if (book_count >= MAX_BOOKS) { send_error(c, 400, "Book limit reached."); return; }

    struct Book b;
    memset(&b, 0, sizeof b);
    b.id = next_book_id();
    strncpy(b.name, name, STR_LEN - 1);
    strncpy(b.author, author, STR_LEN - 1);
    b.total = copies;
    b.available = copies;
    books[book_count++] = b;
    save_all();
    send_ok(c, "Book added.");
}

static void api_deletebook(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    int id = param_int("book_id");
    int bi = find_book_index(id);
    if (bi < 0) { send_error(c, 404, "Book not found."); return; }
    for (int i = 0; i < issue_count; i++) {
        if (issues[i].book_id == id &&
            (issues[i].status == ST_PENDING || issues[i].status == ST_ISSUED)) {
            send_error(c, 400, "Cannot delete: this book has pending or issued records.");
            return;
        }
    }
    for (int i = bi; i < book_count - 1; i++) books[i] = books[i + 1];
    book_count--;
    save_all();
    send_ok(c, "Book deleted.");
}

static void api_setqty(SOCKET c) {
    if (require_user(c, 1) < 0) return;
    int bi = find_book_index(param_int("book_id"));
    if (bi < 0) { send_error(c, 404, "Book not found."); return; }
    int newtotal = param_int("total");
    int out_copies = books[bi].total - books[bi].available;
    if (newtotal < out_copies) {
        char msg[96];
        snprintf(msg, sizeof msg, "Total cannot be less than the %d copies currently issued.", out_copies);
        send_error(c, 400, msg);
        return;
    }
    books[bi].total = newtotal;
    books[bi].available = newtotal - out_copies;
    save_all();
    send_ok(c, "Quantity updated.");
}

/* ================= request routing ================= */

static void route(SOCKET c, const char *method, const char *path) {
    int is_post = strcmp(method, "POST") == 0;
    int is_get  = strcmp(method, "GET") == 0;

    if (is_get && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) { serve_index(c); return; }

    if (is_get  && strcmp(path, "/api/books") == 0)      { api_books(c); return; }
    if (is_get  && strcmp(path, "/api/myissues") == 0)   { api_myissues(c); return; }
    if (is_get  && strcmp(path, "/api/issues") == 0)     { api_issues(c, 0); return; }
    if (is_get  && strcmp(path, "/api/overdue") == 0)    { api_issues(c, 1); return; }

    if (is_post && strcmp(path, "/api/login") == 0)      { api_login(c); return; }
    if (is_post && strcmp(path, "/api/logout") == 0)     { api_logout(c); return; }
    if (is_post && strcmp(path, "/api/register") == 0)   { api_register(c); return; }
    if (is_post && strcmp(path, "/api/request") == 0)    { api_request(c); return; }
    if (is_post && strcmp(path, "/api/approve") == 0)    { api_approve(c); return; }
    if (is_post && strcmp(path, "/api/reject") == 0)     { api_reject(c); return; }
    if (is_post && strcmp(path, "/api/return") == 0)     { api_return(c); return; }
    if (is_post && strcmp(path, "/api/addbook") == 0)    { api_addbook(c); return; }
    if (is_post && strcmp(path, "/api/deletebook") == 0) { api_deletebook(c); return; }
    if (is_post && strcmp(path, "/api/setqty") == 0)     { api_setqty(c); return; }

    send_error(c, 404, "Not found.");
}

static void handle_client(SOCKET c) {
    static char buf[REQ_MAX + 1];
    int total = 0, hdr_end = -1, content_len = 0;

    while (total < REQ_MAX) {
        int r = (int)recv(c, buf + total, REQ_MAX - total, 0);
        if (r <= 0) break;
        total += r;
        buf[total] = '\0';
        if (hdr_end < 0) {
            char *e = strstr(buf, "\r\n\r\n");
            if (e) {
                hdr_end = (int)(e - buf) + 4;
                char lower[2048];
                size_t hl = (size_t)hdr_end < sizeof lower - 1 ? (size_t)hdr_end : sizeof lower - 1;
                for (size_t i = 0; i < hl; i++) lower[i] = (char)tolower((unsigned char)buf[i]);
                lower[hl] = '\0';
                char *cl = strstr(lower, "content-length:");
                if (cl) content_len = atoi(cl + 15);
            }
        }
        if (hdr_end >= 0 && total >= hdr_end + content_len) break;
    }
    if (hdr_end < 0) return;

    char method[8] = "", path[1024] = "";
    if (sscanf(buf, "%7s %1023s", method, path) != 2) return;

    g_query[0] = '\0';
    char *qm = strchr(path, '?');
    if (qm) {
        *qm = '\0';
        strncpy(g_query, qm + 1, sizeof g_query - 1);
        g_query[sizeof g_query - 1] = '\0';
    }

    int blen = total - hdr_end;
    if (blen < 0) blen = 0;
    if (blen > (int)sizeof g_body - 1) blen = (int)sizeof g_body - 1;
    memcpy(g_body, buf + hdr_end, (size_t)blen);
    g_body[blen] = '\0';

    route(c, method, path);
}

/* ================= main ================= */

int main(int argc, char **argv) {
    int port = 8080;
    if (argc > 1 && atoi(argv[1]) > 0) port = atoi(argv[1]);

    srand((unsigned)time(NULL) ^ (unsigned)clock());
    memset(sessions, 0, sizeof sessions);
    load_all();
    ensure_default_admin();

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { printf("WSAStartup failed.\n"); return 1; }
#else
    signal(SIGPIPE, SIG_IGN);
#endif

    SOCKET server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCKET) { printf("Could not create socket.\n"); return 1; }

    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");   /* this computer only */
    addr.sin_port = htons((unsigned short)port);

    if (bind(server, (struct sockaddr *)&addr, sizeof addr) < 0) {
        printf("Could not use port %d (is another copy already running?). Try: %s 9000\n", port, argv[0]);
        return 1;
    }
    if (listen(server, 16) < 0) { printf("listen() failed.\n"); return 1; }

    printf("Library server running.\nOpen  http://localhost:%d  in your browser.\n", port);
    printf("Default admin: admin / admin123      (press Ctrl+C to stop)\n");

    for (;;) {
        struct sockaddr_in ca;
        socklen_t cl = sizeof ca;
        SOCKET client = accept(server, (struct sockaddr *)&ca, &cl);
        if (client == INVALID_SOCKET) continue;
        handle_client(client);
        CLOSESOCK(client);
    }
    return 0;
}
