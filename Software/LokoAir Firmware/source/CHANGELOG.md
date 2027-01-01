## Unreleased

### Feat

- **au915, dr**: set fixed DR3 for AU915
- **gtrace**: set configurable size of gtraces
- **time**: add timestamp in air packet
- **gnss-trace-vbat**: add vbat to gnss trace

### Fix

- **cli**: fix ci commits
- **print-info**: fix print info for off
- **lorawan**: remove from mode message from cli
- **led**: led lighting on disconnect
- **sleep-off**: add sleep off command

## v2.1.0 (2026-07-27)

### Feat

- **schedule**: add main logic
- **sch-cli**: add cli setup for scheduler
- **RTC**: sync-up

### Fix

- **power**: power on shutdown
- **tcxo**: enable  tcxo before init

## v2.0.42 (2026-07-01)

### Fix

- **print**: fix error print
- **gnss-trace**: init trace before send
- **tcxo**: enable tcxo power

## v2.0.37 (2026-06-11)

### Feat

- **request-mode**: disable request mode
- **lora-wake-up**: add request mode for receive lora wake-up packet and send location
- **sf**: add sf parameter

### Fix

- **reset-loop**: fix reset loop
- **debug**: apply debug state instantly after command
- **static-issues**: fix static analyzer issues

## v2.0.18 (2026-04-15)

### Fix

- **load-zero**: load zero check improvement
