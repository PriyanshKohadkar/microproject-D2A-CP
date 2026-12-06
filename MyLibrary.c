#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
typedef struct {
    int id;
    char bookname[50];
    char author[50];
    int AVcopies;
    int Tcopies;
} Book;

int IDexists(int id){
          FILE *fp = fopen("books.dat", "rb"); // Read binary mode
    if (!fp) {
        printf("Error opening file!\n");
        return 0;
    }
Book b;
    while (fread(&b, sizeof(Book), 1, fp) == 1) {
        if (b.id == id) {
            fclose(fp);
            return 1;
        }
    }
    fclose(fp);
    return 0;
}


void addBook() {
    FILE *fp = fopen("books.dat", "ab"); // Append binary mode
    if (!fp) {
        printf("Error opening file!\n");
        return;
    }

    Book b;
    printf("Enter Book ID: ");
    scanf("%d", &b.id);
    
    while (b.id <= 0|| b.id > 1000000 || (b.id > 0 && b.id < 1) || IDexists(b.id)) {
       if ((b.id <= 0 || b.id > 1000000) || (b.id > 0 && b.id < 1)) {
          printf("Book ID must be a positive integer and < 1000000.\n");
       }
       // fclose(fp);
       if(IDexists(b.id)){
          printf("Book ID %d already exists.\n", b.id);
       }
        printf("Enter Book ID: ");
        scanf("%d", &b.id);
    }
//     while () {
        
//        // fclose(fp);
//           printf("Enter Book ID: ");
//           scanf("%d", &b.id);
//     }
    
    getchar(); // Clear newline from buffer

    printf("Enter Book Name: ");
    fgets(b.bookname, sizeof(b.bookname), stdin);
    b.bookname[strcspn(b.bookname, "\n")] = 0; // Remove trailing newline

    printf("Enter Author: ");
    fgets(b.author, sizeof(b.author), stdin);
    b.author[strcspn(b.author, "\n")] = 0; // Remove trailing newline

    printf("Enter Total Copies: ");
    scanf("%d", &b.Tcopies);

    printf("Enter Available Copies: ");
    scanf("%d", &b.AVcopies);
    if (b.AVcopies > b.Tcopies) {
        printf("Available copies cannot exceed total copies.\n");
        printf("Enter Available Copies: ");
        scanf("%d", &b.AVcopies);
    }

    fwrite(&b, sizeof(Book), 1, fp); // Dump raw struct to disk
    fclose(fp);
    printf("Saved successfully!\n");

    printf("Want to ADD another book? (y/n): ");
    char addAgain;
    scanf(" %c", &addAgain);

    if (addAgain == 'y' || addAgain == 'Y') {
        addBook();
    }
}

void viewBooks() {
    FILE *fp = fopen("books.dat", "rb"); // Read binary mode
    if (!fp) {
        printf("No database file found yet.\n");
        return;
    }

    Book b;
    printf("\n--- Stored Books ---\n");
    while (fread(&b, sizeof(Book), 1, fp) == 1) {
        printf("Book ID: %d | Book Name: %s | Author: %s | Copies: %d/%d\n", b.id, b.bookname, b.author, b.AVcopies, b.Tcopies);
    }
    

     printf("Main MENU? (y/n): ");
    char menuAgain;
    scanf(" %c", &menuAgain);

    if (menuAgain == 'y' || menuAgain == 'Y') {
        fclose(fp);
    }
}



void deleteBook() {
    char deleteAgain;
    do {
        int id;
        printf("\nEnter Book ID to delete: ");
        scanf("%d", &id);

        FILE *fp = fopen("books.dat", "rb");
        if (!fp) {
            printf("No database file found yet.\n");
            return;
        }

        Book list[500];
        int count = 0, found = 0;
        Book b;

        // 1. Load all books except the one to delete into RAM
        while (fread(&b, sizeof(Book), 1, fp) == 1) {
            if (b.id == id) {
                found = 1;
            } else if (count < 500) {
                list[count++] = b;
            }
        }
        fclose(fp);

        // 2. Overwrite books.dat directly (works even inside OneDrive!)
        if (found) {
            fp = fopen("books.dat", "wb");
            if (!fp) {
                perror("Error updating books.dat");
                return;
            }
            fwrite(list, sizeof(Book), count, fp);
            fclose(fp);
            printf("Book ID %d deleted successfully.\n", id);
        } else {
            printf("Book ID %d not found.\n", id);
        }

        printf("Want to DELETE another book? (y/n): ");
        scanf(" %c", &deleteAgain);
    } while (deleteAgain == 'y' || deleteAgain == 'Y');
}



// Helper function to convert a string to lowercase
    void toLowerStr(char *dest, const char *src) {
        int i = 0;
        while (src[i] != '\0') {
            dest[i] = tolower((unsigned char)src[i]);
            i++;
        }
        dest[i] = '\0';
    }
void searchBook() {
    // int id;
    // printf("Enter Book ID to search: ");
    // scanf("%d", &id);

    // FILE *fp = fopen("books.dat", "rb"); // Read binary mode
    // if (!fp) {
    //     printf("No database file found yet.\n");
    //     return;
    // }

    // Book b;
    // int found = 0;
    // while (fread(&b, sizeof(Book), 1, fp) == 1) {
    //     if (b.id == id) {
    //         printf("Book ID: %d | Book Name: %s | Author: %s | Copies: %d/%d\n", b.id, b.bookname, b.author, b.AVcopies, b.Tcopies);
    //         found = 1;
    //         break;
    //     }
    // }
    // fclose(fp);

    // if (!found) {
    //     printf("Book ID %d not found.\n", id);
    // }

    // printf("Want to search for another book? (y/n): ");
    // char searchAgain;
    // scanf(" %c", &searchAgain);

    // if (searchAgain == 'y' || searchAgain == 'Y') {
    //     searchBook();
    // }

    FILE *fp = fopen("books.dat", "rb");
    if (fp == NULL) {
        printf("No records found! File does not exist.\n");
        return;
    }
    char targetName[100];
    int found = 0;
    Book b;
    char LowerBookName[100];
    char LowerTargetName[100];
    
    
    // Clear leftover '\n' from previous scanf before using fgets
    getchar(); 
    printf("Enter Book Title (or keyword) to search: ");
    fgets(targetName, sizeof(targetName), stdin);
    targetName[strcspn(targetName, "\n")] = '\0'; // Strip trailing newline
    toLowerStr(LowerTargetName, targetName);

    printf("\n--- Search Results ---\n");
    while (fread(&b, sizeof(Book), 1, fp) == 1) {
        // Use strstr() for partial match, or strcmp(b.bookname, targetName) == 0 for exact match
        toLowerStr(LowerBookName, b.bookname);
        if (strstr(LowerBookName, LowerTargetName) != NULL) {
            printf("ID: %d | Title: %s | Author: %s | Copies: %d/%d\n", 
                   b.id, b.bookname, b.author, b.AVcopies, b.Tcopies);
            found = 1;
            // Notice: No 'break' here so all matching titles get printed
        }
    }

    if (!found) {
        printf("No books matching \"%s\" found.\n", targetName);
    }

    fclose(fp);

    printf("Want to search for another book? (y/n): ");
    char searchAgain;
    scanf(" %c", &searchAgain);

    if (searchAgain == 'y' || searchAgain == 'Y') {
        searchBook();
    }
}


int main() {
    int choice;
    while (1) {
        printf("\n1. Add Book\n2. View All\n3. Delete Book\n4. Search Book\n5. Exit\nChoice: ");
        scanf("%d", &choice);
        if (choice == 1) addBook();
        else if (choice == 2) viewBooks();
          else if (choice == 3) deleteBook();
          else if (choice == 4) searchBook();
          else if (choice == 5) break;
        else printf("Invalid choice. Please try again.\n");
    }
    return 0;
}