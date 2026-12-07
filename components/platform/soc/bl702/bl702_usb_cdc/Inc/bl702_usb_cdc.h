#ifndef __BL702_USB_CDC_H__
#define __BL702_USB_CDC_H__


#include "bl702_glb.h"
#include "bl702_usb.h"
#ifdef CFG_USB_CDC_DUAL
#include "usbd_cdc.h"
#endif


void usb_cdc_start(int fd_console);
void usb_cdc_monitor(void);
int usb_cdc_is_port_open(void);
int usb_cdc_read(uint8_t *data, uint32_t len);
int usb_cdc_write(const uint8_t *data, uint32_t len);
int usb_cdc_data_send(const uint8_t *data, uint32_t len);
void usb_cdc_stop(void);
void usb_cdc_restore(void);
void usb_cdc_data_out_irq(uint8_t epnum);
void usb_cdc_update_serial_number(uint32_t * pdeviceserial0, uint32_t * pdeviceserial1, uint32_t * pdeviceserial2);

#ifdef CFG_USB_CDC_DUAL
int usb_cdc2_read(uint8_t *data, uint32_t len);
int usb_cdc2_write(const uint8_t *data, uint32_t len);
void usb_cdc2_set_line_coding(const USBD_CDC_LineCodingTypeDef *coding);
void usb_cdc2_ctrl_line(uint8_t dtr, uint8_t rts);
void usb_cdc2_set_line_coding_cb(const USBD_CDC_LineCodingTypeDef *coding);
void usb_cdc2_ctrl_line_cb(uint8_t dtr, uint8_t rts);
#endif

#endif
