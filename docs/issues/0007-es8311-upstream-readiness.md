# ES8311 module checklist

The [upstream driver PR](https://github.com/zephyrproject-rtos/zephyr/pull/113312)
merged on 2026-11-17. The [test-local emulator follow-up](https://github.com/zephyrproject-rtos/zephyr/pull/126135)
is still open as of 2026-11-28. A second codec-driver submission is not needed.

This file describes the older module copy tracked in this repository. Its
driver, binding, emulator and tests still need synchronization with the merged
implementation in a separate change. The out-of-tree Kconfig dependency and
the pinned workspace's test-metadata filename need to remain compatible with
the module build.

## Mechanical checks

`bash verify.sh` runs the readiness checks and source-emission helper. Together
they check:

- C line lengths, ASCII, trailing whitespace and license headers.
- The generic `everest,es8311` compatible and audio-codec driver class.
- Consistency between the documented test count and source declarations.
- Source emission through `scripts/sync_es8311_upstream.py`.

The earlier module validation recorded twister native_sim **81/81**. The
mechanical check confirms that 81 cases remain declared; it does not execute
them. Consult the test reports for the revision actually run.

## Runtime and build validation

The module uses `tests/drivers/audio/es8311/testcase.yaml`, and its emulator
currently lives in `drivers/audio/`. The merged upstream driver and the open
emulator-relocation follow-up have a different source history. Their test
results must not be attributed to this older copy.

After synchronization, run the module's native tests against the pinned
workspace, including errors and cleanup, then build the StickS3 app and the
relevant audio build-all configurations. Recheck the emitted upstream form
separately. The `upstream-main` CI job grafts the module copy into upstream
and attempts a build; it does not compare the implementation with the merged
driver or run audio on a board.

## Hardware evidence

The earlier HW-016 through HW-034 records retain their original experimental
scope and firmware revisions. They do not validate current upstream audio or
a newly synchronized module. A new board result needs its exact revision,
build/flash/serial logs and photo or video evidence.

The app owns supplies, I2S clocks and amplifier sequencing. Any new settling,
clock or power-transition claim must be checked on the board rather than
inferred from register-emulator tests.

Current integration tasks are tracked in [the upstream plan](../07_UPSTREAM_PLAN.md).
