#pragma once
//
// Commands over BLE. The phone writes a text command to the NUS RX
// characteristic and the reply comes back on TX. The log is streamed in the
// same format as on the serial console:
//   log      all entries
//   stop     cancel a running download
//   clearlog erase all entries
//   wakeup [ID1]  call one sleeping tracker, or all; the reply is "Wakeup sent",
//                 "Wakeup failed" or "Error: invalid ID1"
// While one request is running, others are ignored, except stop.
//
#include <stdbool.h>
#include <stdint.h>

// Call before ble_nus_init().
void log_download_init(void);

// True while a download is running; live messages should be held back so they
// don't end up inside the downloaded text.
bool log_download_active(void);

// True while a "wakeup" command from the phone waits to be sent; *id1 is the
// tracker to call. The main loop sends the call, because it owns the LoRa
// module, then reports the result, which is passed on to the phone.
bool log_download_wakeup_requested(uint32_t *id1);
void log_download_wakeup_done(bool sent);
