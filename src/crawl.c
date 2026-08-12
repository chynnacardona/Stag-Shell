#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h> //System FIle Status -- manages file attributes, metadata and security permissions
#include <dirent.h> //Allows to open and read folder components, Directory entries
#include <pwd.h>
#include <unistd.h>
#include "../include/beetle.h"
#include "../include/sha_helper.h"

#define MAX_ACTIVE_HASHES 1000

// acts like a database for hashes
typedef struct {
    char source_identifier[256]; // Stores filename (Mode 1) or Sector Map ID (Mode 2)
    char hash[65];
} ActiveInventoryFile;

ActiveInventoryFile active_db[MAX_ACTIVE_HASHES];
int active_count = 0;
typedef struct {
    const char *extension;
    const unsigned char *magic_bytes;
    size_t length;
    const unsigned char *footer_bytes;
    size_t footer_length;
    const char *description;
} FileSignature;

static void expand_path(const char *input_path, char *output_path, size_t max_len) {
    if (input_path[0] == '~') {
        struct passwd *pw = getpwuid(getuid());
        const char *home = pw ? pw->pw_dir : getenv("HOME");

        if(!home) {
            home = "/Users";
        }
        snprintf(output_path, max_len, "%s%s", home, input_path +1);
    } else {
        snprintf(output_path, max_len, "%s", input_path);
    }
}

// Filter Engine (Hashing)
static void populate_active_db(const char *target_path) {
    active_count = 0;

    DIR *dir = opendir(target_path);
    if (!dir)return;

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && active_count < MAX_ACTIVE_HASHES) {
        if (entry->d_name[0] == '.') continue;

        char full_path[1024];
        snprintf(full_path, sizeof(full_path), "%s/%s", target_path, entry->d_name);

        struct stat st;
        if (stat(full_path, &st) == 0 && !S_ISDIR(st.st_mode)) {
            char file_hash[65];

            if (file_sha256(full_path, file_hash) == 0) {
                strncpy(active_db[active_count].source_identifier, entry->d_name, 256);
                strncpy(active_db[active_count].hash, file_hash, 65);
                active_count++;
            }
        }
    }
    closedir(dir);
   
}

static void filter(const char *target_path) {

    if (strncmp(target_path, "/dev/", 5) != 0) {
        populate_active_db(target_path);
    } else {
        active_count = 0;
    }

    DIR *rec_dir = opendir("recovered_files");
    if (!rec_dir) {
        perror("[!] Cannot parse 'recovered_files/' sector destination map.");
        return;
    }

    struct dirent *rec_entry;
    int ghost_count = 0;
    int ignored_count = 0;

    printf("\n--------------------------------------------------------------------------------\n");
    printf("%-30s | %-15s | %s\n", "CARVED FILE INSTANCE", "IDENTIFICATION", "SHA256 HASH / STATUS");
    printf("--------------------------------------------------------------------------------\n");

    while ((rec_entry = readdir(rec_dir)) != NULL) {
        if (rec_entry->d_name[0] == '.') continue;
    
        char path[512];
        snprintf(path, sizeof(path), "recovered_files/%s", rec_entry->d_name);

        char crawl_hash[65];
        if (file_sha256(path, crawl_hash) != 0) continue;

        int matched = 0;
        for (int i = 0; i < active_count; i++) {
            if (strcmp(crawl_hash, active_db[i].hash) == 0) {
                matched = 1;
                break;
            }
        }
        if (matched) {
            ignored_count++;
            unlink(path); //delete active file duplicates
        } else {
            ghost_count++;
            printf("%-30s | \033[1;32m%-15s\033[0m | Unique Block Sig: %-.10s...\n", 
                    rec_entry->d_name, "GHOST FILE", crawl_hash);
        }
    }
    closedir(rec_dir);

    printf("--------------------------------------------------------------------------------\n");
    printf("[*] Ghost Isolation Complete:\n");
    printf("    [+] Ghost Evidence Isolated : %d\n", ghost_count);
    if (strncmp(target_path, "/dev/", 5) != 0) { //for regular directories only 
        printf("    [-] Active Duplicates Purged: %d\n", ignored_count);
    }
    printf("--------------------------------------------------------------------------------\n");
}

//Main crawl runner/command
void run_crawl(const char *device_path) {
    char path[1024];
    expand_path(device_path, path, sizeof(path));
    
    printf("[*] 🪲 Beetle crawling on %s\n", device_path);

    FileSignature signatures[] = {
        {".png", (unsigned char[]){0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}, 8, 
                (unsigned char[]){0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82}, 8,"PNG Image"},

        {".jpg", (unsigned char[]){0xFF, 0xD8, 0xFF}, 3, 
                (unsigned char[]){0xFF, 0xD9}, 2, "JPEG Image"},

        {".gif", (unsigned char[]){0x47, 0x49, 0x46, 0x38}, 4, 
            (unsigned char[]){0x00, 0x3B}, 2,"GIF Image"},

        {".pdf", (unsigned char[]){0x25, 0x50, 0x44, 0x46}, 4, 
                (unsigned char[]){0x25, 0x25, 0x45, 0x4F, 0x46}, 5, "PDF Document"},

        {".zip", (unsigned char[]){0x50, 0x4B, 0x03, 0x04}, 4,
                (unsigned char[]){0x50, 0x4B, 0x05, 0x06}, 4, "ZIP Archive"},

        {".mp3", (unsigned char[]){0x49, 0x44, 0x33}, 3, NULL, 0, "MP3 Audio"},
        {".wav", (unsigned char[]){0x52, 0x49, 0x46, 0x46}, 4, NULL, 0, "WAV Audio"},
        {".avi", (unsigned char[]){0x52, 0x49, 0x46, 0x46}, 4, NULL, 0, "AVI Video"},
        {".mp4", (unsigned char[]){0x00, 0x00, 0x00, 0x18}, 4, NULL, 0, "MP4 Video"},
        {".mkv", (unsigned char[]){0x1A, 0x45, 0xDF, 0xA3}, 4, NULL, 0, "MKV Video"},

        {".exe",  (unsigned char[]){0x4D, 0x5A}, 2, NULL, 0, "Windows Executable / DOS MZ"},
        {".elf",  (unsigned char[]){0x7F, 0x45, 0x4C, 0x46}, 4, NULL, 0, "Linux ELF Executable"},
        {".dmg",  (unsigned char[]){0x6B, 0x6F, 0x6C, 0x79}, 4, NULL, 0, "macOS Disk Image Trailer"}
    };
    size_t num_signatures = sizeof(signatures) / sizeof(signatures[0]);

       mkdir("recovered_files", 0755); // Create a directory to store recovered files

// ─── MODE 1: TARGET IS A RAW HARDWARE DISK NODE ─────────────────────────
    if (strncmp(device_path, "/dev/", 5) == 0) {

        FILE *disk = fopen(device_path, "rb");
        if (disk == NULL) {
            perror("[!] Error opening target device.");
            printf("[!] Please ensure you have the correct path to access the device.\n");
            return;
        }

        //sectors are the containers of each byte of a file
        unsigned char sector[512]; // Buffer to hold the sector data
        //512 is the fundamental hardware sector size for legacy hard drives, storage devices, and file systems
        unsigned long sectors_scraped = 0;
        unsigned long files_recovered = 0;

        /*
        Loops continuously, reading exactly 512 bytes from the raw storage disk into 
        memory during each cycle. The loop count increments (sectors_scraped++) to map out 
        exactly how deep down the disk geometry the carver has traveled.
        */
        while (fread(sector, 1, sizeof(sector), disk) == sizeof(sector)) {
            for (size_t i = 0; i < num_signatures; i++) {
                //Gets the sectors's (file) magic bytes and byte length (if file is either of the signatures)
                if (memcmp(sector, signatures[i].magic_bytes, signatures[i].length) == 0) {
                    //Ignore false-positive .exe hits on raw data noise
                    if (strcmp(signatures[i].extension, ".exe") == 0) {
                        continue; 
                    }

                    printf("[*] Found %s at sector %lu\n", signatures[i].description, sectors_scraped);
                    
                    long sector_map = sectors_scraped;
                    files_recovered++;
                    long cur_position = ftell(disk);

                    char staging_name[256]; //unique name for recovered file (the path is made here)
                    snprintf(staging_name, sizeof(staging_name), "recovered_files/staging_%lu.tmp", 
                            files_recovered);

                    FILE *recovered_file = fopen(staging_name, "wb"); //Creates a new file (ex. recovered_1.png is born) using Write binary
                    long total_blocks = 0;

                    //make sure for errors
                    if (recovered_file != NULL) {
                        if (signatures[i].footer_bytes != NULL && signatures[i].footer_length > 0 ) {
                            int footer_found = 0;

                            for (size_t b = 0; b <= sizeof(sector) - signatures[i].footer_length; b++) {
                                if (memcmp(&sector[b], signatures[i].footer_bytes, signatures[i].footer_length) == 0) {
                                    fwrite(sector, 1, b + signatures[i].footer_length, recovered_file);
                                    footer_found = 1;
                                    break;
                                }
                            }

                            if (!footer_found) {
                                fwrite(sector, 1, sizeof(sector), recovered_file);
                                total_blocks++;

                                unsigned char crawl_buffer[512];
                                while (fread(crawl_buffer, 1, sizeof(crawl_buffer), disk) == sizeof(crawl_buffer)) {
                                    total_blocks++;
                                    size_t write_size = sizeof(crawl_buffer);

                                    for (size_t b = 0; b <= sizeof(crawl_buffer) - signatures[i].footer_length; b++) {
                                        if (memcmp(&crawl_buffer[b], signatures[i].footer_bytes, signatures[i].footer_length) == 0) {
                                            write_size = b + signatures[i].footer_length;
                                            footer_found = 1;
                                            break;
                                        }
                                    }

                                    fwrite(crawl_buffer, 1, write_size, recovered_file);

                                    if (footer_found) break;
                                    // Safety cap: Stop after 50MB (100,000 blocks) to prevent infinite loops
                                    if (total_blocks >= 100000) {
                                        printf("[!] Warning: Cap reached for %s without footer match.\n", signatures[i].description);
                                        break;
                                    }
                                }
                            }
                        } else {
                            fwrite(sector, 1, sizeof(sector), recovered_file);
                            total_blocks++;
                            /*
                            You create a temporary 512-byte bucket (crawl_buffer). Then, we use ftell to drop a bookmark (cur_position) 
                            exactly where we are on the disk Because we are about to go on a detour to grab the rest of the file, 
                            and we need to remember how to get back to where we left off.
                            */
                            unsigned char crawl_buffer[512];
                            //Keep grabbing sectors untile file is done
                            for (int block = 0; block < 2000; block++) {
                                size_t read_bytes = fread(crawl_buffer, 1, sizeof(crawl_buffer), disk);
                                if (read_bytes > 0) {
                                    fwrite(crawl_buffer, 1, read_bytes, recovered_file);
                                    total_blocks++;
                                    if (read_bytes < sizeof(crawl_buffer)) break;
                                } else {
                                    break;
                                }
                            }
                        }

                        fclose(recovered_file);

                        char file_hash[65];
                        if (file_sha256(staging_name, file_hash) == 0) {
                            printf("[*] SHA256 of file: %s\n ", file_hash);
                        }

                        //FILTERING ENGINE:
                        int active_file = 0;
                        

                        char out_filename[256]; //unique name for recovered file (the path is made here)
                        snprintf(out_filename, sizeof(out_filename), "recovered_files/recovered_S%ld_B%ld%s", 
                            sector_map, total_blocks, signatures[i].extension);

                        rename(staging_name, out_filename);
                        printf("[*] Extracted -> %s\n", out_filename);
        
                    } else {
                        perror("[!] Error creating staging file extraction.");
                        files_recovered--;
                    }
                    fseek(disk, cur_position, SEEK_SET); // Return to the original position in the disk
                        break;
                }
            }
            sectors_scraped++;
        }

        printf("\n[*] Crawling complete. Total sectors scraped: %lu\n", sectors_scraped);
        printf("[*] Total files recovered: %lu\n", files_recovered);
        fclose(disk);
    }

// ─── MODE 2: TARGET IS A REGULAR DIRECTORY FOLDER (Only for Ghost copies/remnants) Non-Hard delete ───────────────────────
    else {
        //Open the door to the directory/folder
        DIR *dir = opendir(device_path);
        if (dir == NULL) {
            perror("[!] Error opening target directory.");
            printf("[!] Please ensure you have the correct path to access the directory.\n");
            return;
        }

        struct dirent *entry; //Directory entry
        unsigned long sectors_scraped = 0;
        unsigned long files_recovered = 0;

        /*
        readdir() reads the folder contents one item at a time. The while loop will keep spinning until 
        it has looked at every single file and subfolder inside that directory.
        */
        while ((entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strncmp(entry->d_name, "..", 2) == 0) {
                continue; // Skip current and parent directory entries
            }

            //Glue the path of that specific file or directory
            char full_path[1024];
            snprintf(full_path, sizeof(full_path), "%s/%s", device_path, entry->d_name);

            struct stat path_stat;
            if (stat(full_path, &path_stat) != 0 || S_ISDIR(path_stat.st_mode)) {
                continue;
            }

            FILE *file = fopen(full_path, "rb");
            if (file == NULL) {
                continue;
            }

            sectors_scraped++;

            unsigned char header[16];
            size_t bytes_read = fread(header, 1, sizeof(header), file);

            for (size_t i = 0; i < num_signatures; i++) {
                if (bytes_read >= signatures[i].length &&
                memcmp(header, signatures[i].magic_bytes, signatures[i].length) == 0) {

                    files_recovered++;
                    long sector_map = 0;

                    long total_blocks = path_stat.st_size / 512;
                    if (path_stat.st_size % 512 != 0) {
                        total_blocks++; // Account for partial trailing block configurations
                    }

                    char destination[1200];
                    snprintf(destination, sizeof(destination), "recovered_files/recovered_S%ld_B%ld%s", 
                        sector_map, total_blocks, signatures[i].extension);

                    printf("[*] Match! File '%s' is verified structurally as a %s\n", entry->d_name, signatures[i].description);
                   
                    FILE *dest_file = fopen(destination, "wb");
                    if (dest_file != NULL) {
                        fseek(file, 0, SEEK_SET);

                        unsigned char crawl_buffer[512];
                        size_t bytes;
                        while ((bytes = fread(crawl_buffer, 1, sizeof(crawl_buffer), file)) > 0) {
                            fwrite(crawl_buffer, 1, bytes, dest_file);
                        }
                        fclose(dest_file);
                    } else {
                        perror("[!] Error creating extraxtion.");
                        files_recovered--;
                    }
                    break;
                }
            }
            fclose(file);
        }
        closedir(dir);
        printf("\n[*] Crawling complete. Total files scanned: %lu\n", sectors_scraped);
        printf("[*] Total files recovered: %lu\n", files_recovered);
    }

    filter(device_path);
} 