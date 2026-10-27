#ifndef EVENT_TRACE_H
#define EVENT_TRACE_H

#include "types.h"

/* Retained development trace.  The installed recovery bootstub's linked XSEG
 * ends at 0x01DC.  Keep the trace below the independently reserved
 * 0x5FF0..0x5FFF hotplug/DFU/mode-cookie window. */
#define EVENT_TRACE_XDATA_ADDRESS 0x5E00u
#define EVENT_TRACE_CAPACITY 20u
#define EVENT_TRACE_MAGIC 0x31545645UL  /* "EVT1" in little endian */
#define EVENT_TRACE_MAGIC_INVERSE ((uint32_t)~EVENT_TRACE_MAGIC)
#define EVENT_TRACE_VERSION 3u
typedef enum {
  EVENT_TRACE_EVENT_BOOT = 1,
  EVENT_TRACE_EVENT_RAW_START = 2,
  EVENT_TRACE_EVENT_POLL_CHANGE = 3,
  EVENT_TRACE_EVENT_USB_BUS_RESET = 4,
  EVENT_TRACE_EVENT_USB_LINK = 5,
  EVENT_TRACE_EVENT_USB_SS_FAIL = 6,
  EVENT_TRACE_EVENT_F3_ON_REQUEST = 7,
  EVENT_TRACE_EVENT_F3_ON_L0 = 8,
  EVENT_TRACE_EVENT_F3_ON_FAULT = 9,
  EVENT_TRACE_EVENT_F3_OFF = 10,
  EVENT_TRACE_EVENT_RESET_REQUEST = 11,
  EVENT_TRACE_EVENT_HOST_MARKER = 12,
  EVENT_TRACE_EVENT_LINK_LOSS_LATCH = 13,
  EVENT_TRACE_EVENT_USB2_FALLBACK_PRE = 14,
  EVENT_TRACE_EVENT_USB2_FALLBACK_APPLIED = 15,
  EVENT_TRACE_EVENT_MODE3_EDGE = 16,
  EVENT_TRACE_EVENT_MODE3_CANCEL = 17,
  EVENT_TRACE_EVENT_SHADOW_4MS = 18,
  EVENT_TRACE_EVENT_SHADOW_8MS = 19,
  EVENT_TRACE_EVENT_SHADOW_16MS = 20,
  EVENT_TRACE_EVENT_SHADOW_32MS = 21,
  EVENT_TRACE_EVENT_SHADOW_64MS = 22,
  EVENT_TRACE_EVENT_LED_WOULD_RED = 23,
} event_trace_event_t;
_Static_assert(sizeof(event_trace_event_t) == 1,
               "event_trace_event_t must be one byte");

#if defined(RECOVERY_USERFW) && !defined(RECOVERY_DUAL_PERSONA)

typedef struct {
  uint32_t magic;
  uint32_t magic_inverse;
  uint8_t version;
  uint8_t entry_size;
  uint8_t capacity;
  uint8_t write_index;
  uint8_t count;
  uint8_t flags;
  uint16_t boot_epoch;
  uint32_t sample_tick;
  uint16_t dropped;
  uint16_t reserved;
} event_trace_header_t;
_Static_assert(sizeof(event_trace_header_t) == 24,
               "event trace header must be 24 bytes");

typedef struct {
  uint32_t tick;
  uint8_t event;
  uint8_t persona;
  uint8_t reset_reason;
  uint8_t usb_periph;
  uint8_t usb_phy_91c0;
  uint8_t usb_link_91d1;
  uint8_t usb_buf_9300;
  uint8_t usb_status_9100;
  uint8_t cc81;
  uint8_t cc91;
  uint8_t cc99;
  uint8_t phy_mode_e302;
  uint8_t int_c806;
  uint8_t int_c80a;
  uint8_t ltssm;
  uint8_t perst;
  uint8_t dma;
  uint8_t flags;
} event_trace_entry_t;
_Static_assert(sizeof(event_trace_entry_t) == 22,
               "event trace entry must be 22 bytes");

typedef struct {
  event_trace_header_t header;
  event_trace_entry_t entries[EVENT_TRACE_CAPACITY];
} event_trace_storage_t;

typedef struct {
  uint8_t event;
  uint8_t usb_periph;
  uint8_t reset_reason;
  uint8_t reserved;
} event_trace_command_t;
_Static_assert(sizeof(event_trace_command_t) == 4,
               "event trace command must be four bytes");

#define EVENT_TRACE_END_ADDRESS \
  (EVENT_TRACE_XDATA_ADDRESS + (uint16_t)sizeof(event_trace_storage_t))
#define EVENT_TRACE_SIGNATURE_SIZE 14u
#define EVENT_TRACE_LAST_SIGNATURE_ADDRESS EVENT_TRACE_END_ADDRESS
#define EVENT_TRACE_WORK_SIGNATURE_ADDRESS \
  (EVENT_TRACE_LAST_SIGNATURE_ADDRESS + EVENT_TRACE_SIGNATURE_SIZE)
#define EVENT_TRACE_RESERVED_END_ADDRESS \
  (EVENT_TRACE_WORK_SIGNATURE_ADDRESS + EVENT_TRACE_SIGNATURE_SIZE)
#define EVENT_TRACE_COMMAND_ADDRESS EVENT_TRACE_RESERVED_END_ADDRESS
#define EVENT_TRACE_REGION_END_ADDRESS \
  (EVENT_TRACE_COMMAND_ADDRESS + (uint16_t)sizeof(event_trace_command_t))
_Static_assert(EVENT_TRACE_REGION_END_ADDRESS <= 0x5FF0u,
               "retained event trace overlaps bootstub cookies");

void event_trace_init(void);
void event_trace_record_pending(void);
void event_trace_record_reset(reset_reason_t reason);
void event_trace_poll(void);

extern volatile __xdata __at(EVENT_TRACE_COMMAND_ADDRESS)
  event_trace_command_t event_trace_command;
#define event_trace_record(event_value, periph_value) do { \
  event_trace_command.event = (uint8_t)(event_value); \
  event_trace_command.usb_periph = (uint8_t)(periph_value); \
  event_trace_command.reset_reason = (uint8_t)boot_mode_last_reason(); \
  event_trace_record_pending(); \
} while (0)

#else

#define event_trace_init() do { } while (0)
#define event_trace_record(event_value, periph_value) do { \
  (void)(event_value); (void)(periph_value); \
} while (0)
#define event_trace_record_reset(reason) do { (void)(reason); } while (0)
#define event_trace_poll() do { } while (0)
#endif /* RECOVERY_USERFW && !RECOVERY_DUAL_PERSONA */

#endif /* EVENT_TRACE_H */
