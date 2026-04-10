#ifndef MODULES_USB_STORAGE_READER_H
#define MODULES_USB_STORAGE_READER_H

#ifndef USB_STORAGE_READER_FILE_NAME
#define USB_STORAGE_READER_FILE_NAME "test.txt"
#endif

void usb_storage_reader_init(void);
void usb_storage_reader_poll(void);

#endif /* MODULES_USB_STORAGE_READER_H */
