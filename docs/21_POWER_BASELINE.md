# Power baseline and sleep diagnostic

Issue #12 is split into software preparation, wake validation, measurement,
and rail optimization. The standalone diagnostic provides the first stage.
No board is currently available; wake and current measurements are pending.
Keep #12 open.

## Build profiles

Use the normal workspace at Zephyr `697b32395414c8f11a3199479dccf49b9338a1aa`
and SDK 1.0.1. From this repository:

```bash
bash scripts/build_power_baseline.sh idle
bash scripts/build_power_baseline.sh light
bash scripts/build_power_baseline.sh deep
bash scripts/build_power_baseline.sh light quiet
```

Each command replaces the workspace's build directory. Save the ELF, binary,
`.config`, generated `zephyr.dts`, map and build log before the next command.
Flash and monitor with the usual `west flash` / `west espressif monitor` from
that workspace when hardware becomes available. Quiet can be appended to any
profile; it disables logs, printk, console and the boot banner. Validate the
matching verbose image first: a silent image does not establish that the PMIC
preconditions succeeded or that sleep worked. Bootloader/ROM output and debug
hardware are separate from application logging.

This is a different application from the UI demo. It does not start the LCD,
audio, IMU, Grove scanner or radios. It leaves peripheral rails and charging
settings inherited from the board's boot state. Those loads still affect current.
USB serial, other SoC peripherals and boot firmware also remain relevant.

## Preconditions and observable behavior

The M5PM1 MFD disables its I2C idle-shutdown timeout. At startup the diagnostic
reads HW/FW revision, PWR_CFG, I2C_CFG and GPIO_OUT. A failed read or nonzero
SLP_TO stops the diagnostic. It makes no application writes to CHG_EN, boost,
peripheral rails or the PMIC shutdown command. A PMIC shutdown can cut the CPU
supply and cannot be treated as ESP32 sleep.

Idle and light use the same PMIC setup, interval and console-drain delay.
Light enables RTC timer wake and registers standby entry/exit counters. The
standby policy lock is released only after PMIC and wakeup checks succeed.
The output includes elapsed time, raw wake-cause bits and PM notifications.
Notifications show policy activity; elapsed time can also come from ordinary
idle. Neither establishes physical sleep or an energy reduction.

Deep leaves a one-second boot observation window, configures the upstream
board's active-low G11/G12 keys, rejects a held/unreadable key, explicitly
checks EXT1 and timer arming, then calls `sys_poweroff()`. The default timer is
five seconds (Kconfig range 100–60000 ms). The next boot prints raw wake causes
and the EXT1 pin mask. A button that changes after the check may wake the chip
immediately. If preparation fails, no deep-sleep call is made. The PMIC and
peripheral supplies stay on; this is not a complete-board power-off.

Source references at the pinned revision:

- [StickS3 button and I2C mappings](https://github.com/zephyrproject-rtos/zephyr/blob/697b32395414c8f11a3199479dccf49b9338a1aa/boards/m5stack/m5stack_sticks3/m5stack_sticks3_procpu.dts)
- [Official light-sleep sample](https://github.com/zephyrproject-rtos/zephyr/blob/697b32395414c8f11a3199479dccf49b9338a1aa/samples/boards/espressif/light_sleep/src/main.c)
- [Official deep-sleep sample](https://github.com/zephyrproject-rtos/zephyr/blob/697b32395414c8f11a3199479dccf49b9338a1aa/samples/boards/espressif/deep_sleep/src/main.c)
- [GPIO wake setup and error behavior](https://github.com/zephyrproject-rtos/zephyr/blob/697b32395414c8f11a3199479dccf49b9338a1aa/drivers/gpio/gpio_esp32.c)
- [M5PM1 MFD timeout handling](https://github.com/zephyrproject-rtos/zephyr/blob/697b32395414c8f11a3199479dccf49b9338a1aa/drivers/mfd/mfd_m5pm1.c)

## Deferred wake and measurement gates

1. Capture build, flash, serial and photo/video evidence. Record the board/PMIC
   revision, source commit, firmware hash, supply, battery, USB/debug state and
   PMIC snapshot. Confirm timer and each key can wake repeatedly, held keys are
   rejected, and failed preparation does not reach the deep-sleep call.
2. Measure idle/light/deep with the same board and supply conditions. Validate
   verbose behavior first, then use matching quiet images and an external
   current instrument. Record instrument model/range, sampling rate, wiring,
   settling time, observation duration and raw traces. Separate sleep current,
   wake transients and average energy over the complete wake/sleep cycle.
   USB and battery tests need separate records, with all parallel feeds stated.
3. Only after a repeatable baseline, stop dependent I/O and gate one peripheral
   rail at a time. Record current change and verify restore, wake and cold-boot
   behavior. Account for the known codec settling behavior in the risk register.
   Restore ordering and successful wake are required before calling a rail
   optimization complete.

Use `docs/templates/power-measurements.csv` as an empty index of future runs;
store raw traces and logs under `evidence/`. Do not populate it with simulated
current values. Choose an acceptance target after the baseline exists; this
repository currently has no defensible numeric current-reduction claim.
