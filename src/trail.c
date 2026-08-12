#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../include/beetle.h"

void run_trail(const char *file_path) {
    printf("[*] 🪲 Beetle File Origin Tracker\n");
    printf("[*] Inspecting target source path: %s\n\n", file_path);

    struct stat st;
    if (stat(file_path, &st) != 0) {
        perror("[!] Error accessing target file or path for source tracking");
        return;
    }

    printf("\n--------------------------------------------------------------------------------\n");
    printf("%-30s | %s\n", "PROPERTY", "SOURCE / ORIGIN DETAILS");
    printf("--------------------------------------------------------------------------------\n");
    printf("%-30s | %s\n", "Target Path", file_path);

    if (S_ISDIR(st.st_mode)) {
        printf("%-30s | Directory Node\n", "Target Type");
    } else {
        printf("%-30s | %lld bytes\n", "File Size", (long long)st.st_size);
    }

    // Inspect path string to determine where the file came from
    printf("%-30s | ", "Detected Source Origin");

    if (strstr(file_path, "recovered_files") != NULL) {
        printf("Carved Evidence (Extracted by crawl engine)\n");
    } else if (strncmp(file_path, "/Volumes/", 9) == 0 || strncmp(file_path, "/media/", 7) == 0) {
        printf("External Storage Drive / Removable Media\n");
    } else if (strstr(file_path, "Downloads") != NULL || strstr(file_path, "download") != NULL) {
        printf("Network Download Stream (Web / Browser / Remote)\n");
    } else if (strstr(file_path, "Bluetooth") != NULL || strstr(file_path, "bluetooth") != NULL) {
        printf("Bluetooth Transfer Protocol\n");
    } else if (strncmp(file_path, "/dev/", 5) == 0) {
        printf("Raw Block Device Hardware Node\n");
    } else {
        printf("Local System File Hierarchy\n");
    }

    printf("================================================================================\n");
}