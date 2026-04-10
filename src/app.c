#include "app.h"
#include "modules/usb_storage_reader.h"

void init(void)
{
    usb_storage_reader_init();
}

void poll(void)
{
    usb_storage_reader_poll();
}
