/*
 * Library Management System (terminal, no SQL, no HTML)
 * Data is stored in structs/arrays and saved with fread/fwrite to:
 *   books.dat, users.dat, issues.dat
 *
 * Follows the flowchart:
 *   Main menu: 1 Check Book | 2 Manage Book | 3 Add Account | 4 Exit
 *   Check Book  -> search -> check availability -> issue request -> account layer (login)
 *   Manage Book -> account name -> password check (re-enter if wrong)
 *                  -> show issued books + menu:
 *                     Quantity change, Add book, Delete book,
 *                     Approve/manage requests, Overdue books, Sign out
 *
 * Default admin on first run:  username: admin   password: admin123
 *
 * Compile: gcc library.c -o library
 * Run:     ./library
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#define MAX_BOOKS  500
#define MAX_USERS  200
#define MAX_ISSUES 2000
#define LOAN_DAYS  14
#define STR_LEN    100

#define ROLE_STUDENT 0
#define ROLE_ADMIN   1

#define ST_PENDING  0
#define ST_ISSUED   1
#define ST_RETURNED 2
#define ST_REJECTED 3

#define BOOKS_FILE  "books.dat"
#define USERS_FILE  "users.dat"
#define ISSUES_FILE "issues.dat"

struct Book {
    int  id;
    char name[STR_LEN];
    char author[STR_LEN];
    int  total;      /* total copies owned by the library */
    int  available;  /* copies currently on the shelf     */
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
    time_t issue_date;   /* set on approval */
    time_t due_date;     /* set on approval */
    time_t return_date;  /* set on return   */
};

static struct Book  books[MAX_BOOKS];
static struct User  users[MAX_USERS];
static struct Issue issues[MAX_ISSUES];
static int book_count = 0, user_count = 0, issue_count = 0;

/* ---------- helpers ---------- */

static void read_line(const char *prompt, char *buf, int size) {
    printf("%s", prompt);
    if (!fgets(buf, size, stdin)) { buf[0] = '\0'; return; }
    buf[strcspn(buf, "\n")] = '\0';
}

static int read_int(const char *prompt) {
    char buf[64];
    char *end;
    for (;;) {
        read_line(prompt, buf, sizeof buf);
        long v = strtol(buf, &end, 10);
        if (end != buf && *end == '\0') return (int)v;
        printf("Please enter a valid number.\n");
    }
}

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
    if (t == 0) { snprintf(out, n, "-"); return; }
    struct tm *tm = localtime(&t);
    strftime(out, n, "%d-%m-%Y", tm);
}

/* ---------- file handling ---------- */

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

/* ---------- lookups ---------- */

static int find_book_index(int id) {
    for (int i = 0; i < book_count; i++) if (books[i].id == id) return i;
    return -1;
}

static int find_user_index_by_id(int id) {
    for (int i = 0; i < user_count; i++) if (users[i].id == id) return i;
    return -1;
}

static int find_user_index_by_name(const char *name) {
    for (int i = 0; i < user_count; i++)
        if (strcmp(users[i].username, name) == 0) return i;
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

/* ---------- account layer ---------- */

/* Asks for account name + password; re-enter on failure (3 tries).
 * Returns user index, or -1 on failure.
 * need_admin = 1 -> only admin accounts accepted. */
static int login(int need_admin) {
    char name[STR_LEN], pass[STR_LEN];
    for (int attempt = 1; attempt <= 3; attempt++) {
        read_line("Account name: ", name, sizeof name);
        read_line("Password: ", pass, sizeof pass);
        int idx = find_user_index_by_name(name);
        if (idx >= 0 && users[idx].password_hash == hash_password(pass)) {
            if (need_admin && users[idx].role != ROLE_ADMIN) {
                printf("This account is not an admin account.\n");
            } else {
                printf("Login successful. Welcome, %s!\n", users[idx].username);
                return idx;
            }
        } else {
            printf("Wrong account name or password. ");
        }
        if (attempt < 3) printf("Re-enter (%d/3).\n", attempt + 1);
    }
    printf("Too many failed attempts.\n");
    return -1;
}

static void add_account(void) {
    char name[STR_LEN], pass[STR_LEN];
    int role = ROLE_STUDENT;

    printf("\n--- Add Account ---\n");
    if (user_count >= MAX_USERS) { printf("User limit reached.\n"); return; }

    int choice = read_int("1. Student account\n2. Admin account (needs admin login)\nChoice: ");
    if (choice == 2) {
        printf("Admin login required to create an admin account.\n");
        if (login(1) < 0) return;
        role = ROLE_ADMIN;
    } else if (choice != 1) {
        printf("Invalid choice.\n");
        return;
    }

    read_line("New account name: ", name, sizeof name);
    if (name[0] == '\0') { printf("Name cannot be empty.\n"); return; }
    if (find_user_index_by_name(name) >= 0) { printf("That account name already exists.\n"); return; }
    read_line("New password: ", pass, sizeof pass);
    if (pass[0] == '\0') { printf("Password cannot be empty.\n"); return; }

    struct User u;
    memset(&u, 0, sizeof u);
    u.id = next_user_id();
    strncpy(u.username, name, STR_LEN - 1);
    u.password_hash = hash_password(pass);
    u.role = role;
    users[user_count++] = u;
    save_all();
    printf("%s account '%s' created.\n", role == ROLE_ADMIN ? "Admin" : "Student", name);
}

/* ---------- books: display / search ---------- */

static void print_book_header(void) {
    printf("%-5s %-30s %-25s %-6s %-9s\n", "ID", "Title", "Author", "Total", "Available");
    printf("------------------------------------------------------------------------------\n");
}

static void print_book_row(const struct Book *b) {
    printf("%-5d %-30.30s %-25.25s %-6d %-9d\n", b->id, b->name, b->author, b->total, b->available);
}

static void show_library_totals(void) {
    int total = 0, avail = 0;
    for (int i = 0; i < book_count; i++) { total += books[i].total; avail += books[i].available; }
    printf("\nBook titles: %d | Total copies: %d | Available: %d | Issued out: %d\n",
           book_count, total, avail, total - avail);
}

/* Issue request goes through the account layer (login) */
static void request_issue(int bi) {
    printf("\nLogin is required to request a book.\n");
    int ui = login(0);
    if (ui < 0) return;

    for (int i = 0; i < issue_count; i++) {
        if (issues[i].user_id == users[ui].id && issues[i].book_id == books[bi].id &&
            (issues[i].status == ST_PENDING || issues[i].status == ST_ISSUED)) {
            printf("You already have a pending/issued record for this book.\n");
            return;
        }
    }
    if (issue_count >= MAX_ISSUES) { printf("Issue record limit reached.\n"); return; }

    struct Issue is;
    memset(&is, 0, sizeof is);
    is.id = next_issue_id();
    is.user_id = users[ui].id;
    is.book_id = books[bi].id;
    is.status = ST_PENDING;
    is.request_date = time(NULL);
    issues[issue_count++] = is;
    save_all();
    printf("Request submitted. An admin must approve it before the book is issued.\n");
}

/* Case 1: Check book -> search -> check availability -> issue request */
static void check_book(void) {
    char query[STR_LEN];
    int matches[MAX_BOOKS], n = 0;

    printf("\n--- Check Book ---\n");
    if (book_count == 0) { printf("The library has no books yet.\n"); return; }
    read_line("Search by book name or author (Enter = list all): ", query, sizeof query);

    for (int i = 0; i < book_count; i++)
        if (query[0] == '\0' || contains_ci(books[i].name, query) || contains_ci(books[i].author, query))
            matches[n++] = i;

    if (n == 0) { printf("No books found matching \"%s\".\n", query); return; }

    printf("\n%d result(s):\n", n);
    print_book_header();
    for (int i = 0; i < n; i++) print_book_row(&books[matches[i]]);
    show_library_totals();

    int id = read_int("\nEnter Book ID to check availability (0 to go back): ");
    if (id == 0) return;
    int bi = find_book_index(id);
    if (bi < 0) { printf("No book with that ID.\n"); return; }

    if (books[bi].available > 0) {
        printf("'%s' is AVAILABLE (%d of %d copies on the shelf).\n",
               books[bi].name, books[bi].available, books[bi].total);
        char ans[8];
        read_line("Send an issue request? (y/n): ", ans, sizeof ans);
        if (tolower((unsigned char)ans[0]) == 'y') request_issue(bi);
    } else {
        printf("'%s' is currently NOT available (all %d copies are issued).\n",
               books[bi].name, books[bi].total);
    }
}

/* ---------- issue display ---------- */

static const char *status_text(int s) {
    switch (s) {
        case ST_PENDING:  return "Pending";
        case ST_ISSUED:   return "Issued";
        case ST_RETURNED: return "Returned";
        case ST_REJECTED: return "Rejected";
    }
    return "?";
}

static void print_issue_header(void) {
    printf("%-5s %-18s %-24s %-9s %-12s %-12s\n", "ID", "User", "Book", "Status", "Requested", "Due");
    printf("-------------------------------------------------------------------------------------\n");
}

static void print_issue_row(const struct Issue *is) {
    char req[16], due[16];
    int bi = find_book_index(is->book_id);
    int ui = find_user_index_by_id(is->user_id);
    fmt_date(is->request_date, req, sizeof req);
    fmt_date(is->due_date, due, sizeof due);
    printf("%-5d %-18.18s %-24.24s %-9s %-12s %-12s\n",
           is->id,
           ui >= 0 ? users[ui].username : "(deleted)",
           bi >= 0 ? books[bi].name : "(deleted)",
           status_text(is->status), req, due);
}

static void show_issued_books(void) {
    int n = 0;
    printf("\n--- Currently Issued Books ---\n");
    for (int i = 0; i < issue_count; i++) {
        if (issues[i].status == ST_ISSUED) {
            if (n == 0) print_issue_header();
            print_issue_row(&issues[i]);
            n++;
        }
    }
    if (n == 0) printf("No books are currently issued.\n");
}

/* ---------- admin: manage book menu ---------- */

static void add_book(void) {
    char name[STR_LEN], author[STR_LEN];
    printf("\n--- Add Book ---\n");

    read_line("Book name: ", name, sizeof name);
    read_line("Author name: ", author, sizeof author);
    if (name[0] == '\0' || author[0] == '\0') { printf("Name and author cannot be empty.\n"); return; }

    int copies = read_int("Number of copies: ");
    if (copies <= 0) { printf("Copies must be at least 1.\n"); return; }

    /* same title + author already exists -> just add copies */
    for (int i = 0; i < book_count; i++) {
        if (equals_ci(books[i].name, name) && equals_ci(books[i].author, author)) {
            books[i].total += copies;
            books[i].available += copies;
            save_all();
            printf("Book already exists (ID %d). Added %d copies. Total copies now %d.\n",
                   books[i].id, copies, books[i].total);
            return;
        }
    }

    if (book_count >= MAX_BOOKS) { printf("Book limit reached.\n"); return; }

    struct Book b;
    memset(&b, 0, sizeof b);
    b.id = next_book_id();
    strncpy(b.name, name, STR_LEN - 1);
    strncpy(b.author, author, STR_LEN - 1);
    b.total = copies;
    b.available = copies;
    books[book_count++] = b;
    save_all();
    printf("Book added with ID %d.\n", b.id);
}

static void delete_book(void) {
    printf("\n--- Delete Book ---\n");
    if (book_count == 0) { printf("No books to delete.\n"); return; }
    print_book_header();
    for (int i = 0; i < book_count; i++) print_book_row(&books[i]);

    int id = read_int("\nEnter Book ID to delete (0 to cancel): ");
    if (id == 0) return;
    int bi = find_book_index(id);
    if (bi < 0) { printf("No book with that ID.\n"); return; }

    for (int i = 0; i < issue_count; i++) {
        if (issues[i].book_id == id &&
            (issues[i].status == ST_PENDING || issues[i].status == ST_ISSUED)) {
            printf("Cannot delete: this book has pending or issued records.\n");
            return;
        }
    }

    char ans[8];
    printf("Delete '%s'? ", books[bi].name);
    read_line("(y/n): ", ans, sizeof ans);
    if (tolower((unsigned char)ans[0]) != 'y') { printf("Cancelled.\n"); return; }

    for (int i = bi; i < book_count - 1; i++) books[i] = books[i + 1];
    book_count--;
    save_all();
    printf("Book deleted.\n");
}

static void change_quantity(void) {
    printf("\n--- Quantity Change ---\n");
    if (book_count == 0) { printf("No books yet.\n"); return; }
    print_book_header();
    for (int i = 0; i < book_count; i++) print_book_row(&books[i]);

    int id = read_int("\nEnter Book ID (0 to cancel): ");
    if (id == 0) return;
    int bi = find_book_index(id);
    if (bi < 0) { printf("No book with that ID.\n"); return; }

    int out = books[bi].total - books[bi].available;   /* copies currently issued */
    printf("'%s' has %d total copies, %d currently issued.\n", books[bi].name, books[bi].total, out);
    int newtotal = read_int("New total number of copies: ");
    if (newtotal < out) {
        printf("Total cannot be less than the %d copies currently issued.\n", out);
        return;
    }
    books[bi].total = newtotal;
    books[bi].available = newtotal - out;
    save_all();
    printf("Updated. Total: %d, Available: %d.\n", books[bi].total, books[bi].available);
}

/* Approve/manage: approve or reject pending requests, and process returns */
static void manage_requests(void) {
    for (;;) {
        printf("\n--- Approve / Manage Requests ---\n");
        int n = 0;
        for (int i = 0; i < issue_count; i++) {
            if (issues[i].status == ST_PENDING) {
                if (n == 0) print_issue_header();
                print_issue_row(&issues[i]);
                n++;
            }
        }
        if (n == 0) printf("No pending requests.\n");

        printf("\n1. Approve a request\n2. Reject a request\n3. Return a book\n4. View all records\n0. Back\n");
        int c = read_int("Choice: ");
        if (c == 0) return;

        if (c == 1 || c == 2) {
            int id = read_int("Request ID: ");
            int idx = -1;
            for (int i = 0; i < issue_count; i++) if (issues[i].id == id) idx = i;
            if (idx < 0 || issues[idx].status != ST_PENDING) { printf("No pending request with that ID.\n"); continue; }

            if (c == 2) {
                issues[idx].status = ST_REJECTED;
                save_all();
                printf("Request rejected.\n");
                continue;
            }
            int bi = find_book_index(issues[idx].book_id);
            if (bi < 0) { printf("Book no longer exists.\n"); continue; }
            if (books[bi].available <= 0) { printf("No copies available right now.\n"); continue; }

            books[bi].available--;
            issues[idx].status = ST_ISSUED;
            issues[idx].issue_date = time(NULL);
            issues[idx].due_date = issues[idx].issue_date + (time_t)LOAN_DAYS * 24 * 60 * 60;
            save_all();
            char due[16];
            fmt_date(issues[idx].due_date, due, sizeof due);
            printf("Approved. Book issued, due on %s.\n", due);

        } else if (c == 3) {
            show_issued_books();
            int id = read_int("Issue ID to mark as returned (0 to cancel): ");
            if (id == 0) continue;
            int idx = -1;
            for (int i = 0; i < issue_count; i++) if (issues[i].id == id) idx = i;
            if (idx < 0 || issues[idx].status != ST_ISSUED) { printf("No issued record with that ID.\n"); continue; }

            int bi = find_book_index(issues[idx].book_id);
            if (bi >= 0 && books[bi].available < books[bi].total) books[bi].available++;
            issues[idx].status = ST_RETURNED;
            issues[idx].return_date = time(NULL);
            save_all();
            printf("Book returned.");
            if (issues[idx].return_date > issues[idx].due_date) printf(" (It was returned late.)");
            printf("\n");

        } else if (c == 4) {
            if (issue_count == 0) { printf("No records yet.\n"); continue; }
            print_issue_header();
            for (int i = 0; i < issue_count; i++) print_issue_row(&issues[i]);
        } else {
            printf("Invalid choice.\n");
        }
    }
}

static void overdue_books(void) {
    time_t now = time(NULL);
    int n = 0;
    printf("\n--- Overdue Books ---\n");
    for (int i = 0; i < issue_count; i++) {
        if (issues[i].status == ST_ISSUED && issues[i].due_date < now) {
            if (n == 0) print_issue_header();
            print_issue_row(&issues[i]);
            printf("      -> %ld day(s) overdue\n", (long)((now - issues[i].due_date) / 86400));
            n++;
        }
    }
    if (n == 0) printf("No overdue books.\n");
}

/* Case 2: Manage book -> login -> show issued books + menu */
static void manage_book(void) {
    printf("\n--- Manage Book (Admin Login) ---\n");
    int ui = login(1);
    if (ui < 0) return;

    show_issued_books();

    for (;;) {
        printf("\n===== ADMIN MENU =====\n");
        printf("1. Quantity change\n");
        printf("2. Add book\n");
        printf("3. Delete book\n");
        printf("4. Approve / manage requests\n");
        printf("5. Overdue books\n");
        printf("6. Sign out\n");
        int c = read_int("Choice: ");
        switch (c) {
            case 1: change_quantity();  break;
            case 2: add_book();         break;
            case 3: delete_book();      break;
            case 4: manage_requests();  break;
            case 5: overdue_books();    break;
            case 6: printf("Signed out.\n"); return;
            default: printf("Invalid choice.\n");
        }
    }
}

/* ---------- main ---------- */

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

int main(void) {
    load_all();
    ensure_default_admin();

    for (;;) {
        printf("\n===== LIBRARY MANAGEMENT SYSTEM =====\n");
        printf("1. Check book\n");
        printf("2. Manage book (admin)\n");
        printf("3. Add account\n");
        printf("4. Exit\n");
        int c = read_int("Choice: ");
        switch (c) {
            case 1: check_book();   break;
            case 2: manage_book();  break;
            case 3: add_account();  break;
            case 4: save_all(); printf("Goodbye!\n"); return 0;
            default: printf("Invalid choice.\n");
        }
    }
}
