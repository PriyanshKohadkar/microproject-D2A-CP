#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sqlite3.h"

#define DB_NAME "library.db"

// Helper to safely escape strings for JSON output
void print_json_str(const char *str) {
    putchar('"');
    if (str) {
        for (const char *p = str; *p; p++) {
            switch (*p) {
                case '"':  printf("\\\""); break;
                case '\\': printf("\\\\"); break;
                case '\n': printf("\\n"); break;
                case '\r': printf("\\r"); break;
                case '\t': printf("\\t"); break;
                default:   putchar(*p); break;
            }
        }
    }
    putchar('"');
}

// Initialize database tables and seed default VESIT catalog if empty
void init_db(sqlite3 *db) {
    const char *sql =
        "CREATE TABLE IF NOT EXISTS books ("
        "  id INTEGER PRIMARY KEY,"
        "  name TEXT NOT NULL,"
        "  author TEXT NOT NULL,"
        "  location TEXT NOT NULL,"
        "  total INTEGER NOT NULL,"
        "  available INTEGER NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS issues ("
        "  issue_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  student_id TEXT NOT NULL,"
        "  book_id INTEGER NOT NULL,"
        "  issue_date TEXT NOT NULL,"
        "  due_date TEXT NOT NULL,"
        "  returned INTEGER DEFAULT 0,"
        "  FOREIGN KEY(book_id) REFERENCES books(id)"
        ");";

    char *err = NULL;
    if (sqlite3_exec(db, sql, 0, 0, &err) != SQLITE_OK) {
        fprintf(stderr, "SQL Init Error: %s\n", err);
        sqlite3_free(err);
        exit(1);
    }

    // Seed sample engineering books if catalog is empty
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM books;", -1, &stmt, NULL);
    int count = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        count = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);

    if (count == 0) {
        const char *seed =
            "INSERT INTO books (id, name, author, location, total, available) VALUES "
            "(101, 'Let Us C', 'Yashavant Kanetkar', 'A/1', 10, 8),"
            "(102, 'The C Programming Language', 'Kernighan & Ritchie', 'A/2', 6, 6),"
            "(103, 'Higher Engineering Mathematics', 'B.S. Grewal', 'B/4', 12, 10),"
            "(104, 'Basic Electrical Engineering', 'V.K. Mehta', 'C/2', 8, 7),"
            "(105, 'Engineering Drawing', 'N.D. Bhatt', 'D/1', 9, 9),"
            "(106, 'Data Structures Using C', 'Reema Thareja', 'A/3', 7, 5);";
        sqlite3_exec(db, seed, 0, 0, NULL);
    }
}

// Command: stats
void cmd_stats(sqlite3 *db) {
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT COUNT(*), COALESCE(SUM(total), 0) FROM books;", -1, &stmt, NULL);
    int titles = 0, copies = 0;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        titles = sqlite3_column_int(stmt, 0);
        copies = sqlite3_column_int(stmt, 1);
    }
    sqlite3_finalize(stmt);
    printf("{\"titles\":%d,\"copies\":%d}\n", titles, copies);
}

// Command: search <query>
void cmd_search(sqlite3 *db, const char *query) {
    sqlite3_stmt *stmt;
    const char *sql =
        "SELECT id, name, author, location, total, available FROM books "
        "WHERE name LIKE ? OR author LIKE ? OR location LIKE ? ORDER BY id ASC;";
    sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

    char pattern[256];
    snprintf(pattern, sizeof(pattern), "%%%s%%", query);
    sqlite3_bind_text(stmt, 1, pattern, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, pattern, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, pattern, -1, SQLITE_STATIC);

    printf("[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) printf(",");
        first = 0;
        printf("{\"id\":%d,\"name\":", sqlite3_column_int(stmt, 0));
        print_json_str((const char *)sqlite3_column_text(stmt, 1));
        printf(",\"author\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 2));
        printf(",\"location\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 3));
        printf(",\"total\":%d,\"available\":%d}",
               sqlite3_column_int(stmt, 4),
               sqlite3_column_int(stmt, 5));
    }
    printf("]\n");
    sqlite3_finalize(stmt);
}

// Command: get_book <id>
void cmd_get_book(sqlite3 *db, int id) {
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT id, name, author, location, total, available FROM books WHERE id = ?;", -1, &stmt, NULL);
    sqlite3_bind_int(stmt, 1, id);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        printf("{\"found\":true,\"id\":%d,\"name\":", sqlite3_column_int(stmt, 0));
        print_json_str((const char *)sqlite3_column_text(stmt, 1));
        printf(",\"author\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 2));
        printf(",\"location\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 3));
        printf(",\"total\":%d,\"available\":%d}\n",
               sqlite3_column_int(stmt, 4),
               sqlite3_column_int(stmt, 5));
    } else {
        printf("{\"found\":false}\n");
    }
    sqlite3_finalize(stmt);
}

// Command: add <id> <name> <author> <location> <units>
void cmd_add(sqlite3 *db, int id, const char *name, const char *author, const char *location, int units) {
    if (units <= 0) {
        printf("{\"ok\":false,\"message\":\"Units must be greater than 0.\"}\n");
        return;
    }

    sqlite3_stmt *check;
    sqlite3_prepare_v2(db, "SELECT total, available FROM books WHERE id = ?;", -1, &check, NULL);
    sqlite3_bind_int(check, 1, id);

    if (sqlite3_step(check) == SQLITE_ROW) {
        sqlite3_finalize(check);
        sqlite3_stmt *upd;
        sqlite3_prepare_v2(db, "UPDATE books SET total = total + ?, available = available + ?, location = ? WHERE id = ?;", -1, &upd, NULL);
        sqlite3_bind_int(upd, 1, units);
        sqlite3_bind_int(upd, 2, units);
        sqlite3_bind_text(upd, 3, location, -1, SQLITE_STATIC);
        sqlite3_bind_int(upd, 4, id);
        sqlite3_step(upd);
        sqlite3_finalize(upd);
        printf("{\"ok\":true,\"message\":\"Added %d copies to existing Book ID %d.\"}\n", units, id);
    } else {
        sqlite3_finalize(check);
        sqlite3_stmt *ins;
        sqlite3_prepare_v2(db, "INSERT INTO books (id, name, author, location, total, available) VALUES (?, ?, ?, ?, ?, ?);", -1, &ins, NULL);
        sqlite3_bind_int(ins, 1, id);
        sqlite3_bind_text(ins, 2, name, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 3, author, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 4, location, -1, SQLITE_STATIC);
        sqlite3_bind_int(ins, 5, units);
        sqlite3_bind_int(ins, 6, units);
        sqlite3_step(ins);
        sqlite3_finalize(ins);
        printf("{\"ok\":true,\"message\":\"Listed new book '%s' at Rack %s.\"}\n", name, location);
    }
}

// Command: delete <id> <copies>
void cmd_delete(sqlite3 *db, int id, int copies) {
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT total, available FROM books WHERE id = ?;", -1, &stmt, NULL);
    sqlite3_bind_int(stmt, 1, id);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        printf("{\"ok\":false,\"message\":\"Book ID not found.\"}\n");
        return;
    }
    int total = sqlite3_column_int(stmt, 0);
    int avail = sqlite3_column_int(stmt, 1);
    sqlite3_finalize(stmt);

    if (copies <= 0 || copies > avail) {
        printf("{\"ok\":false,\"message\":\"Cannot delete %d copies (Only %d unissued copies available).\"}\n", copies, avail);
        return;
    }

    if (total - copies == 0) {
        sqlite3_stmt *del;
        sqlite3_prepare_v2(db, "DELETE FROM books WHERE id = ?;", -1, &del, NULL);
        sqlite3_bind_int(del, 1, id);
        sqlite3_step(del);
        sqlite3_finalize(del);
        printf("{\"ok\":true,\"message\":\"All copies removed. Book ID %d deleted from catalog.\"}\n", id);
    } else {
        sqlite3_stmt *upd;
        sqlite3_prepare_v2(db, "UPDATE books SET total = total - ?, available = available - ? WHERE id = ?;", -1, &upd, NULL);
        sqlite3_bind_int(upd, 1, copies);
        sqlite3_bind_int(upd, 2, copies);
        sqlite3_bind_int(upd, 3, id);
        sqlite3_step(upd);
        sqlite3_finalize(upd);
        printf("{\"ok\":true,\"message\":\"Removed %d copies from Book ID %d.\"}\n", copies, id);
    }
}

// Command: issue <student_id> <book_id>
void cmd_issue(sqlite3 *db, const char *student_id, int book_id) {
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT name, available FROM books WHERE id = ?;", -1, &stmt, NULL);
    sqlite3_bind_int(stmt, 1, book_id);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        printf("{\"ok\":false,\"message\":\"Book ID %d does not exist.\"}\n", book_id);
        return;
    }
    char book_name[200];
    snprintf(book_name, sizeof(book_name), "%s", (const char *)sqlite3_column_text(stmt, 0));
    int avail = sqlite3_column_int(stmt, 1);
    sqlite3_finalize(stmt);

    if (avail <= 0) {
        printf("{\"ok\":false,\"message\":\"No copies available for '%s'.\"}\n", book_name);
        return;
    }

    sqlite3_stmt *ins;
    const char *sql =
        "INSERT INTO issues (student_id, book_id, issue_date, due_date, returned) "
        "VALUES (?, ?, date('now', 'localtime'), date('now', 'localtime', '+14 days'), 0);";
    sqlite3_prepare_v2(db, sql, -1, &ins, NULL);
    sqlite3_bind_text(ins, 1, student_id, -1, SQLITE_STATIC);
    sqlite3_bind_int(ins, 2, book_id);
    sqlite3_step(ins);
    sqlite3_finalize(ins);

    sqlite3_stmt *upd;
    sqlite3_prepare_v2(db, "UPDATE books SET available = available - 1 WHERE id = ?;", -1, &upd, NULL);
    sqlite3_bind_int(upd, 1, book_id);
    sqlite3_step(upd);
    sqlite3_finalize(upd);

    printf("{\"ok\":true,\"message\":\"Issued '%s' to %s (Due in 14 days).\"}\n", book_name, student_id);
}

// Command: student_books <student_id>
void cmd_student_books(sqlite3 *db, const char *student_id) {
    sqlite3_stmt *stmt;
    const char *sql =
        "SELECT i.issue_id, b.id, b.name, b.location, i.issue_date, i.due_date "
        "FROM issues i JOIN books b ON i.book_id = b.id "
        "WHERE i.student_id = ? AND i.returned = 0 ORDER BY i.issue_id DESC;";
    sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    sqlite3_bind_text(stmt, 1, student_id, -1, SQLITE_STATIC);

    printf("[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) printf(",");
        first = 0;
        printf("{\"issue_id\":%d,\"book_id\":%d,\"book_name\":",
               sqlite3_column_int(stmt, 0),
               sqlite3_column_int(stmt, 1));
        print_json_str((const char *)sqlite3_column_text(stmt, 2));
        printf(",\"location\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 3));
        printf(",\"issue_date\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 4));
        printf(",\"due_date\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 5));
        printf("}");
    }
    printf("]\n");
    sqlite3_finalize(stmt);
}

// Command: renew <issue_id>
void cmd_renew(sqlite3 *db, int issue_id) {
    sqlite3_stmt *upd;
    sqlite3_prepare_v2(db, "UPDATE issues SET due_date = date(due_date, '+7 days') WHERE issue_id = ? AND returned = 0;", -1, &upd, NULL);
    sqlite3_bind_int(upd, 1, issue_id);
    sqlite3_step(upd);
    int changed = sqlite3_changes(db);
    sqlite3_finalize(upd);

    if (changed > 0) {
        printf("{\"ok\":true,\"message\":\"Due date extended by 7 days.\"}\n");
    } else {
        printf("{\"ok\":false,\"message\":\"Active issue record not found.\"}\n");
    }
}

// Command: return <issue_id>
void cmd_return(sqlite3 *db, int issue_id) {
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(db, "SELECT book_id FROM issues WHERE issue_id = ? AND returned = 0;", -1, &stmt, NULL);
    sqlite3_bind_int(stmt, 1, issue_id);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        printf("{\"ok\":false,\"message\":\"Active issue record not found.\"}\n");
        return;
    }
    int book_id = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);

    sqlite3_stmt *upd1;
    sqlite3_prepare_v2(db, "UPDATE issues SET returned = 1 WHERE issue_id = ?;", -1, &upd1, NULL);
    sqlite3_bind_int(upd1, 1, issue_id);
    sqlite3_step(upd1);
    sqlite3_finalize(upd1);

    sqlite3_stmt *upd2;
    sqlite3_prepare_v2(db, "UPDATE books SET available = available + 1 WHERE id = ?;", -1, &upd2, NULL);
    sqlite3_bind_int(upd2, 1, book_id);
    sqlite3_step(upd2);
    sqlite3_finalize(upd2);

    printf("{\"ok\":true,\"message\":\"Book returned successfully and stock updated.\"}\n");
}

// Command: overdue
void cmd_overdue(sqlite3 *db) {
    sqlite3_stmt *stmt;
    const char *sql =
        "SELECT i.student_id, b.name, b.location, "
        "CAST(julianday('now', 'localtime') - julianday(i.issue_date) AS INTEGER) AS days_held "
        "FROM issues i JOIN books b ON i.book_id = b.id "
        "WHERE i.returned = 0 AND days_held > 14 "
        "ORDER BY days_held DESC;";
    sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

    printf("[");
    int first = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (!first) printf(",");
        first = 0;
        printf("{\"student_id\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 0));
        printf(",\"book_name\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 1));
        printf(",\"location\":");
        print_json_str((const char *)sqlite3_column_text(stmt, 2));
        printf(",\"days\":%d}", sqlite3_column_int(stmt, 3));
    }
    printf("]\n");
    sqlite3_finalize(stmt);
}

int main(int argc, char *argv[]) {
    sqlite3 *db;
    if (sqlite3_open(DB_NAME, &db) != SQLITE_OK) {
        fprintf(stderr, "Cannot open database: %s\n", sqlite3_errmsg(db));
        return 1;
    }
    init_db(db);

    if (argc < 2) {
        printf("{\"error\":\"No command specified\"}\n");
        sqlite3_close(db);
        return 1;
    }

    const char *cmd = argv[1];

    if (strcmp(cmd, "stats") == 0) {
        cmd_stats(db);
    } else if (strcmp(cmd, "search") == 0) {
        cmd_search(db, argc >= 3 ? argv[2] : "");
    } else if (strcmp(cmd, "get_book") == 0 && argc >= 3) {
        cmd_get_book(db, atoi(argv[2]));
    } else if (strcmp(cmd, "add") == 0 && argc >= 7) {
        cmd_add(db, atoi(argv[2]), argv[3], argv[4], argv[5], atoi(argv[6]));
    } else if (strcmp(cmd, "delete") == 0 && argc >= 4) {
        cmd_delete(db, atoi(argv[2]), atoi(argv[3]));
    } else if (strcmp(cmd, "issue") == 0 && argc >= 4) {
        cmd_issue(db, argv[2], atoi(argv[3]));
    } else if (strcmp(cmd, "student_books") == 0 && argc >= 3) {
        cmd_student_books(db, argv[2]);
    } else if (strcmp(cmd, "renew") == 0 && argc >= 3) {
        cmd_renew(db, atoi(argv[2]));
    } else if (strcmp(cmd, "return") == 0 && argc >= 3) {
        cmd_return(db, atoi(argv[2]));
    } else if (strcmp(cmd, "overdue") == 0) {
        cmd_overdue(db);
    } else {
        printf("{\"error\":\"Invalid arguments\"}\n");
    }

    sqlite3_close(db);
    return 0;
}