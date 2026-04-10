#include "modules/usb_storage_reader.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "fatfs.h"
#include "usb_host.h"

#define USB_STORAGE_READER_BUFFER_SIZE 128U

extern ApplicationTypeDef Appli_state;

static uint8_t read_attempted;

static void print_fatfs_error(const char *operation, FRESULT result)
{
    printf("[usb-storage] %s failed: FRESULT=%d\r\n", operation, (int)result);
}

static FRESULT build_file_path(char *file_path, size_t file_path_size)
{
    int written = snprintf(file_path,
                           file_path_size,
                           "%s%s",
                           USBHPath,
                           USB_STORAGE_READER_FILE_NAME);

    if ((written < 0) || ((size_t)written >= file_path_size)) {
        return FR_INVALID_NAME;
    }

    return FR_OK;
}

static void read_file_once(void)
{
    char file_path[32];
    char buffer[USB_STORAGE_READER_BUFFER_SIZE];
    FIL file;
    UINT bytes_read = 0U;
    FRESULT result;

    result = build_file_path(file_path, sizeof(file_path));
    if (result != FR_OK) {
        print_fatfs_error("build path", result);
        return;
    }

    result = f_mount(&USBHFatFS, USBHPath, 1U);
    if (result != FR_OK) {
        print_fatfs_error("mount", result);
        return;
    }

    result = f_open(&file, file_path, FA_READ);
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
