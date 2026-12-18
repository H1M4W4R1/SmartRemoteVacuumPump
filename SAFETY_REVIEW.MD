# Firmware review  --  3.0.0

Author: H1M4W4R1. Review date: 2026-10-21.

## Scope and fixed findings

Reviewed all application sources and headers under `src/` and `include/`, the bundled `lib/BLECommand` transport, build configuration, and documented behavior. This is a software review, not certification of the assembled device. Framework and third-party libraries were inspected at integration boundaries, not exhaustively audited.

| Area | Original failure | Implemented correction |
| --- | --- | --- |
| Controller and timeouts | A failed sensor read left outputs active; startup continued after errors; automatic control could undo a pumping timeout; elapsed time lost delay intervals and cycling reset budgets. | Latch subsystem faults and de-energize outputs; gate initialization; account real elapsed motor/session time with fractional remainders and saturation; enforce limits before automatic control. Preserve valve position at pumping timeout, open at session timeout. |
| Modes and outputs | Current-mode preload was immediately overridden; hysteresis restart retained zero PWM for one iteration; target zero used the wrong control direction; adaptive response multiplication could overflow; motor could start before valve closure. | Explicit preload state; apply duty after state changes; direction selected by target sign, with vacuum at zero; 64-bit response intermediate; reset adaptive history on control transitions; valve interlock in every mode and ordered outputs; check LEDC failures with GPIO-off fallback. |
| Sensor and storage | Rail readings looked valid, raw ADC counts assumed a linear 3.3 V reference, corrupt stored divisors could overflow, suspicious calibration was saved, and save failure still updated RAM. | Use calibrated ADC millivolts and explicit attenuation; validate rail/sensor/divider/deadzone ranges; stable bounded calibration samples; transactional RAM update; invalidate calibration during multi-key saves; migrate pre-millivolt calibration. |
| BLE transport | BLE callbacks changed shared controller state and reply buffers concurrently; incomplete commands survived disconnects; embedded NUL could hide trailing bytes; oversized notifications could truncate at the ATT MTU; measured pressure was writable and numeric overflow was unchecked. | Fixed synchronized input queue; all command handlers and reply buffers owned by the loop; clear connection framing; reject control bytes; 20-byte notification fragments; read-only sensor feedback; `errno` and target validation. |
| RF, watchdog, build | Holding a remote key toggled it again every second; only idle tasks were watched; default-on could restart a pump after fault reset; unpinned platform selection depended on installed packages. | Require a quiet interval before accepting the same RF code; subscribe/feed the control task; power-on-only default start; pin pioarduino 55.03.39 and rc-switch 2.6.4. |

## Agreed timeout policy

`PumpTimeoutLatch:1;` is the boot default. The motor budget accumulates through stops while the valve stays closed. At expiry, motor starts are blocked until the motor is off and the valve is open.

`PumpTimeoutLatch:0;` opts out for exceptional scenarios. Every motor stop clears pumping time, including timeout, so explicit starts and automatic maintenance can resume. The setting is intentionally volatile. Both policies preserve valve position at pumping timeout. Session timeout still vents.

Firmware has no independent positive or negative pressure cutoff. It cannot detect a mismatched pump port. BLE accepts targets from -1000 to +1000 hPa. This range does not establish achievable or safe operating pressures.

## Verification

`python test/host/run.py` compiles every production `.cpp` with C++17, `-Wall -Wextra -Werror`, and substitutes for GPIO/ADC, time, NVS, RF, BLE and watchdog APIs. It exercises all six modes, both timeout policies, subsecond cycling, delayed iterations, timer rollover, sensor faults, output faults, corrupt storage, failed calibration save, BLE parsing/overflow/reconnect, fragmentation, RF debounce, and application startup/reset cases.

`pio run` builds the ESP32 firmware with the pinned platform. Neither command uploads firmware or operates connected hardware.

## Remaining physical and integration limits

- Sensor plausibility cannot detect a sensor stuck at a believable voltage, a blocked pressure tube, or a valve that fails mechanically. First boot after upgrade must occur with the pressure port physically at atmosphere because old calibration is migrated.
- A stopped control task relies on the 15-second task watchdog. Power-on/reset pin behavior, external pull-downs, motor current, valve temperature, and mechanical pressure limits require hardware verification. Software cannot guarantee that a failed transistor or valve de-energizes.
- BLE and fixed-code RF are unauthenticated controllers. Queue synchronization is covered structurally and by single-threaded host tests; actual ESP32 task concurrency, notification delivery/backpressure, reconnect timing, and RF reception require device testing.
- Application queues and control paths use fixed storage; the Arduino BLE/NVS frameworks can allocate internally after startup. The project-wide no-runtime-allocation rule is therefore not a verified property of the complete linked firmware. Host mocks intentionally use dynamic containers and do not run on the device.
- Readback reports requested software output state; there is no electrical actuator feedback. A stable sensor during calibration does not establish atmospheric pressure. Flash endurance, valve vent time, sensor calibration accuracy, and adaptive control tuning must be checked on the actual chamber.

## Bench checklist  --  before normal use

1. Start with the pressure port open to atmosphere and motor power disconnected. Verify both control pins inactive during boot, calibration, failed initialization, and watchdog/software reset; check the new calibration against a reference gauge.
2. Reconnect motor power on an unloaded test chamber. Verify manual BLE/RF start closes the valve, motor PWM drops to zero before the valve opens in every mode, current-mode preload/capture, and target-mode stop/restart using the gauge and actual PWM output.
With a simulated sensor and motor power disconnected, test capture at ±1000 and ±1001 hPa. A rejected capture must leave the previous output unchanged, including full-duty preload. Check that opening the valve still stops PWM. Repeat Pump:1 during maintenance and verify no forced PWM increase.

Verify both ports separately with matching targets. Check that zero selects suction and that hysteresis restarts strictly beyond the deadzone in each direction.

3. Set short timeouts, for example `MaxPumping:3;` and `MaxSession:10;`. With the valve closed, verify the default latch keeps the valve closed and prevents all starts, then verify opt-out permits fresh starts and automatic maintenance. Confirm session timeout always vents. At pumping timeout request a manual pause, release the latch and verify the motor remains off. Repeat without a pause and check automatic restart when pressure calls for it. Write each limit as zero during a run and check PWM and valve state before the next command. At and beyond target, verify with an oscilloscope that repeated target-mode starts produce no PWM pulse. In both current modes, pause, open the valve, set a new target and verify that closing the valve allows regulation again.
4. Inject disconnected/shorted sensor feedback and output-init failure under controlled bench conditions. Verify outputs deactivate, no command restarts the motor after the fault, and watchdog reset does not honor default-on. Test a blocked control loop separately.
5. With a BLE client at ATT MTU 23, send split/multiple/malformed commands, flood input, disconnect midway through a command, and reconnect. Verify complete reconstructed RX/NX messages and re-advertising. Hold RF buttons longer than one second and verify only one action per press.
