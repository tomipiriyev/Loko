#pragma once
//
// Serial command REPL (port of COMMAND_RECEIVER). Runs in its own FreeRTOS task
// reading lines from the console UART. Commands: set / info / help / wakeup /
// log / clearlog / savelog / mem / exit.
//
#include <stdbool.h>
#include "settings.h"

void console_start(settings_t *settings);

// True once the user issued "exit" (the main loop reacts to this).
bool console_exit_requested(void);

// True once per "wakeup" command; *id1 is then the tracker to call. The main
// loop sends the call, because it owns the LoRa module.
bool console_wakeup_requested(uint32_t *id1);
