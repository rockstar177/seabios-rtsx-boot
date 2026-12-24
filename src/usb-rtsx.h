// RTS5129 USB card-reader boot driver for SeaBIOS — header.
//
// This file may be distributed under the terms of the GNU LGPLv3 license.
#ifndef __USB_RTSX_H
#define __USB_RTSX_H

struct usbdevice_s;
struct disk_op_s;

// Called from the USB enumeration path when an RTS5129 is found.
// Returns 0 on success, -1 if the device is not claimed.
int usb_rtsx_setup(struct usbdevice_s *usbdev);

// Block operation dispatch for an RTS5129-backed drive.
int usb_rtsx_process_op(struct disk_op_s *op);

#endif // __USB_RTSX_H
