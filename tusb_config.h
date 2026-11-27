/* The CAS program's USB: the console alone, as the SDK's pico_stdio_usb sets
 * it up. Here so it's found before the PX firmware's (the repo root's, with
 * the drive and the printer), whose folder is on this program's path too. */
#ifndef CAS_TUSB_CONFIG_H
#define CAS_TUSB_CONFIG_H

#include "pico/stdio_usb.h"

#define CFG_TUSB_RHPORT0_MODE  (OPT_MODE_DEVICE)
#define CFG_TUD_CDC            (1)
#define CFG_TUD_CDC_RX_BUFSIZE (TUD_OPT_HIGH_SPEED ? 512 : 64)
#define CFG_TUD_CDC_TX_BUFSIZE (TUD_OPT_HIGH_SPEED ? 512 : 64)
#define CFG_TUD_CDC_EP_BUFSIZE (TUD_OPT_HIGH_SPEED ? 512 : 64)
#define CFG_TUD_VENDOR         (0)

#endif
