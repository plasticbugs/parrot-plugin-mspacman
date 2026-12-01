// cvpad_xi.h -- cvpad.c's TinyUSB class driver for Xbox pads (xinput.h).
//
// TinyUSB takes an application's class drivers from one function,
// usbh_app_driver_get_cb(), as one array. cvpad.c defines that function
// with this driver alone. Firmware that has drivers of its own defines
// CVPAD_OWN_APP_DRIVERS for cvpad.c, and puts CVPAD_XI_DRIVER in its own
// array (cvusb_midih.c does, beside its MIDI driver).
#pragma once
#include "tusb.h"
#include "host/usbh_pvt.h"

bool cvpad_xi_init(void);
bool cvpad_xi_deinit(void);
uint16_t cvpad_xi_open(uint8_t rhport, uint8_t daddr, tusb_desc_interface_t const *itf, uint16_t max_len);
bool cvpad_xi_set_config(uint8_t daddr, uint8_t itf_num);
bool cvpad_xi_xfer_cb(uint8_t daddr, uint8_t ep, xfer_result_t result, uint32_t n);
void cvpad_xi_close(uint8_t daddr);

#define CVPAD_XI_DRIVER                                                                                       \
    {                                                                                                         \
        .name = "XINPUT", .init = cvpad_xi_init, .deinit = cvpad_xi_deinit, .open = cvpad_xi_open,            \
        .set_config = cvpad_xi_set_config, .xfer_cb = cvpad_xi_xfer_cb, .close = cvpad_xi_close,             \
    }
