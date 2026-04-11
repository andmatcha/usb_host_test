#include "modules/usb_storage_reader.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fatfs.h"
#include "usb_host.h"

#define USB_STORAGE_READER_BUFFER_SIZE 128U
#define USB_STORAGE_READER_PATH_BUFFER_SIZE 256U
#define USB_STORAGE_READER_MAX_DIRECTORY_ENTRIES 16U
#define USB_STORAGE_READER_MAX_SEARCH_DEPTH 4U

extern ApplicationTypeDef Appli_state;

static uint8_t read_attempted;

static void print_fatfs_error(const char *operation, FRESULT result)
{
    printf("[usb-storage] %s failed: FRESULT=%d\r\n", operation, (int)result);
}

static const char *path_basename(const char *path)
{
    const char *basename = path;

    while (*path != '\0') {
        if ((*path == '/') || (*path == '\\')) {
            basename = path + 1;
        }
        path++;
    }

    return basename;
}

static uint8_t is_current_or_parent_directory(const char *name)
{
    if ((name[0] == '.') && (name[1] == '\0')) {
        return 1U;
    }

    if ((name[0] == '.') && (name[1] == '.') && (name[2] == '\0')) {
        return 1U;
    }

    return 0U;
}

static char to_lower_ascii(char c)
{
    if ((c >= 'A') && (c <= 'Z')) {
        return (char)(c - 'A' + 'a');
    }

    return c;
}

static uint8_t strings_equal_ignore_ascii_case(const char *left, const char *right)
{
    while ((*left != '\0') && (*right != '\0')) {
        if (to_lower_ascii(*left) != to_lower_ascii(*right)) {
            return 0U;
        }

        left++;
        right++;
    }

    return (uint8_t)((*left == '\0') && (*right == '\0'));
}

static FRESULT copy_path(char *destination, size_t destination_size, const char *source)
{
    int written = snprintf(destination, destination_size, "%s", source);

    if ((written < 0) || ((size_t)written >= destination_size)) {
        return FR_INVALID_NAME;
    }

    return FR_OK;
}

static FRESULT join_path(char *path, size_t path_size, const char *directory, const char *name)
{
    const size_t directory_length = strlen(directory);
    const char *name_suffix = name;
    const char *separator = "";
    int written;

    if (directory_length == 0U) {
        return FR_INVALID_NAME;
    }

    if ((directory[directory_length - 1U] == '/') && (name[0] == '/')) {
        name_suffix = name + 1;
    } else if ((directory[directory_length - 1U] != '/') && (name[0] != '/')) {
        separator = "/";
    }

    written = snprintf(path, path_size, "%s%s%s", directory, separator, name_suffix);
    if ((written < 0) || ((size_t)written >= path_size)) {
        return FR_INVALID_NAME;
    }

    return FR_OK;
}

static FRESULT build_file_path(char *file_path, size_t file_path_size)
{
    return join_path(file_path, file_path_size, USBHPath, USB_STORAGE_READER_FILE_NAME);
}

static void print_directory_entries(const char *directory_path)
{
    DIR directory;
    FILINFO file_info;
    FRESULT result;
    unsigned int entry_count = 0U;

    result = f_opendir(&directory, directory_path);
    if (result != FR_OK) {
        print_fatfs_error("opendir", result);
        return;
    }

    printf("[usb-storage] entries under %s\r\n", directory_path);

    for (;;) {
        result = f_readdir(&directory, &file_info);
        if (result != FR_OK) {
            print_fatfs_error("readdir", result);
            break;
        }

        if (file_info.fname[0] == '\0') {
            if (entry_count == 0U) {
                printf("[usb-storage]   <empty>\r\n");
            }
            break;
        }

        if (is_current_or_parent_directory(file_info.fname) != 0U) {
            continue;
        }

        printf("[usb-storage]   %s%s\r\n",
               file_info.fname,
               ((file_info.fattrib & AM_DIR) != 0U) ? "/" : "");

        entry_count++;
        if (entry_count >= USB_STORAGE_READER_MAX_DIRECTORY_ENTRIES) {
            printf("[usb-storage]   ...\r\n");
            break;
        }
    }

    (void)f_closedir(&directory);
}

static FRESULT find_file_recursive(const char *directory_path,
                                   const char *target_name,
                                   unsigned int depth,
                                   char *found_path,
                                   size_t found_path_size)
{
    DIR directory;
    FILINFO file_info;
    FRESULT result;

    if (depth > USB_STORAGE_READER_MAX_SEARCH_DEPTH) {
        return FR_NO_FILE;
    }

    result = f_opendir(&directory, directory_path);
    if (result != FR_OK) {
        return result;
    }

    for (;;) {
        char entry_path[USB_STORAGE_READER_PATH_BUFFER_SIZE];

        result = f_readdir(&directory, &file_info);
        if (result != FR_OK) {
            break;
        }

        if (file_info.fname[0] == '\0') {
            result = FR_NO_FILE;
            break;
        }

        if (is_current_or_parent_directory(file_info.fname) != 0U) {
            continue;
        }

        result = join_path(entry_path, sizeof(entry_path), directory_path, file_info.fname);
        if (result != FR_OK) {
            break;
        }

        if ((file_info.fattrib & AM_DIR) != 0U) {
            result = find_file_recursive(entry_path,
                                         target_name,
                                         depth + 1U,
                                         found_path,
                                         found_path_size);
            if (result == FR_OK) {
                break;
            }
            if (result != FR_NO_FILE) {
                break;
            }
            continue;
        }

        if (strings_equal_ignore_ascii_case(file_info.fname, target_name) != 0U) {
            result = copy_path(found_path, found_path_size, entry_path);
            break;
        }
    }

    (void)f_closedir(&directory);
    return result;
}

static void read_file_once(void)
{
    char file_path[USB_STORAGE_READER_PATH_BUFFER_SIZE];
    char buffer[USB_STORAGE_READER_BUFFER_SIZE];
    FIL file;
    UINT bytes_read = 0U;
    FRESULT result;

    result = build_file_path(file_path, sizeof(file_path));
    if (result != FR_OK) {
        print_fatfs_error("build path", result);
        return;
    }

    printf("[usb-storage] opening %s\r\n", file_path);

    result = f_mount(&USBHFatFS, USBHPath, 1U);
    if (result != FR_OK) {
        print_fatfs_error("mount", result);
        return;
    }

    result = f_open(&file, file_path, FA_READ);
    if (result == FR_NO_FILE) {
        char discovered_path[USB_STORAGE_READER_PATH_BUFFER_SIZE];

        printf("[usb-storage] %s was not found in the root path\r\n", file_path);
        print_directory_entries(USBHPath);

        result = find_file_recursive(USBHPath,
                                     path_basename(USB_STORAGE_READER_FILE_NAME),
                                     0U,
                                     discovered_path,
                                     sizeof(discovered_path));
        if (result == FR_OK) {
            result = copy_path(file_path, sizeof(file_path), discovered_path);
            if (result == FR_OK) {
                printf("[usb-storage] found %s at %s\r\n",
                       path_basename(USB_STORAGE_READER_FILE_NAME),
                       file_path);
                result = f_open(&file, file_path, FA_READ);
            }
        } else if (result == FR_NO_FILE) {
            printf("[usb-storage] %s was not found anywhere under %s\r\n",
                   path_basename(USB_STORAGE_READER_FILE_NAME),
                   USBHPath);
        }
    }

    if (result != FR_OK) {
        print_fatfs_error("open", result);
        (void)f_mount(NULL, USBHPath, 0U);
        return;
    }

    result = f_read(&file, buffer, sizeof(buffer) - 1U, &bytes_read);
    (void)f_close(&file);
    (void)f_mount(NULL, USBHPath, 0U);

    if (result != FR_OK) {
        print_fatfs_error("read", result);
        return;
    }

    buffer[bytes_read] = '\0';
    printf("[usb-storage] read %u bytes from %s\r\n", (unsigned int)bytes_read, file_path);
    printf("%s\r\n", buffer);
}

void usb_storage_reader_init(void)
{
    read_attempted = 0U;
    printf("[usb-storage] waiting for USB mass storage...\r\n");
}

void usb_storage_reader_poll(void)
{
    if (read_attempted != 0U) {
        return;
    }

    if (Appli_state != APPLICATION_READY) {
        return;
    }

    read_attempted = 1U;
    printf("[usb-storage] USB mass storage ready\r\n");
    read_file_once();
}
