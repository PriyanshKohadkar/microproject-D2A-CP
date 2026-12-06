#include <stdio.h>
#include "sqlite3.h"

int callback(void *NotUsed, int argc, char **argv, char **azColName) {
    for (int i = 0; i < argc; i++) {
        printf("%s: %s  ", azColName[i], argv[i] ? argv[i] : "NULL");
    }
    printf("\n");
    return 0;
}

int main() {
    sqlite3 *db;
    char *err_msg = 0;
    char new_book[200];

    // 1. Open/Create database file in the current folder
    if (sqlite3_open("library.db", &db) != SQLITE_OK) {
        printf("Cannot open database: %s\n", sqlite3_errmsg(db));
        return 1;
    }
    printf("enter new book name: ");
    // 2. Create table & insert sample book
    const char *sql_setup = 
        "CREATE TABLE IF NOT EXISTS Books (ID INT, Title TEXT, Author TEXT);"
        "INSERT INTO Books VALUES (101, 'The C Programming Language', 'Dennis Ritchie');";

    if (sqlite3_exec(db, sql_setup, 0, 0, &err_msg) != SQLITE_OK) {
        printf("SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
    } else {
        printf("Table created and book added!\n\n--- Library Records ---\n");
    }

    // 3. Fetch and display records
    const char *sql_select = "SELECT * FROM Books;";
    sqlite3_exec(db, sql_select, callback, 0, &err_msg);

    sqlite3_close(db);
    return 0;
}
