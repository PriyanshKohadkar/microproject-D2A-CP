#include <stdio.h>
#include <string.h>

static const char *const books[] = {
        "to kill a mockingbird",
        "1984",
        "The Great Gatsby",
        "Pride and Prejudice",
        "The Catcher in the Rye"
};

void student_pov(void) {
    char name[100];

    printf("enter the student name: ");
    if (fgets(name, sizeof(name), stdin) != NULL) {
        name[strcspn(name, "\n")] = '\0';
        name[strcspn(name, "\r")] = '\0';
    }
}

void search_books(void) {
    char query[200];

    printf("enter the book name: ");
    if (fgets(query, sizeof(query), stdin) != NULL) {
        query[strcspn(query, "\n")] = '\0';
        query[strcspn(query, "\r")] = '\0';

        for (size_t i = 0; i < sizeof(books) / sizeof(books[0]); i++) {
            if (strcmp(query, books[i]) == 0) {
                printf("book found! %s\n", query);
                return;
            }
        }

        printf("book not available\n");
    }
}

int main() {
    int level = 0;
    char line[100];

    printf("Who are you? \n");
    printf("Student: 1\n");
    printf("admin: 2\n");
    if (fgets(line, sizeof(line), stdin) == NULL ||
        sscanf(line, "%d", &level) != 1) {
        return 1;
    }

    switch(level) {
        case 1: {
            search_books();
            break;
        }
        case 2: {
            break;
        }
        default: {
            printf("invalid selection\n");
        }
    }


}
