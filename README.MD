<div align="center">
  <h1>Smart Remote Vacuum Pump</h1>
  <img src="https://github.com/H1M4W4R1/RemoteVacuumPump/blob/master/images/pump.webp?raw=true" alt="Device photo"/>
</div>

This project is a direct upgrade of previous one available <a href="https://github.com/H1M4W4R1/RemoteVacuumPump">here</a>.
Firmware controls a normally-open valve and three parallel 555-type pumps using cheap -100 to 100kPa pressure sensor as feedback.
Pumps can be controlled using 433MHz ASK remote or using BLE.

Current version: `4.1.0`

## Controls

Button A controls the pump:

- Button A follows the selected mode and controller state.
- In `manual` and all `target_*` modes, a start command from button A or BLE `Pump:1;` closes the valve before starting the pump.
- In `target_hysteresis` and `target_adaptive`, button A follows the virtual controller state, so it suspends the controller even when the physical pump is currently idle at target pressure.
- In `current_hysteresis` and `current_adaptive`, with no saved target, A or BLE `Pump:1;` starts preload. With the valve open, this command closes it automatically only if no target is stored. A stored target (including 0 hPa) blocks an open-valve start. A or `Pump:0;` ends preload, captures the latest measurement and immediately enables pressure maintenance.
- During pressure maintenance with the valve closed in either current mode, A or `Pump:0;` pauses regulation and preserves the target even when the motor is idle. Repeated `Pump:1;` commands during active maintenance leave the controller running at the same target. A or `Pump:1;` resumes from pause with the same target. The controller checks pressure before driving the motor.
- In target modes, if the pump or virtual controller is running, button A stops it and marks the pump as temporarily disabled.
- In target modes, pressing button A again manually reactivates the pump and clears temporary disable.

Button B controls the valve:

- Button B toggles the valve lock.
- Button B is ignored when valve remote control is disabled.
- In `manual`, opening the valve with B or `Valve:0;` stops the motor first. Closing the valve alone does not restart it. Stopping the motor with A or `Pump:0;` leaves the valve in its current position.
- Automatic target and current modes only run the pump while the valve is locked.
- In automatic modes, opening the valve immediately stops the motor. In `target_hysteresis` and `target_adaptive` it also disables regulation even if the motor is idle. Closing the valve alone does not resume control. Press A once or send `Pump:1;` to restart.

## Modes

[State transition diagrams for all operating modes](docs/modes.md)

`manual` lets the user control pump and valve directly.

### Automatic pressure direction

Connect the matching pump port before starting. Firmware selects the control direction from target **T**. It cannot detect or switch the hose connection. Changing the sign of the measured pressure **p** during regulation does not change direction.

| Target T | Pump port | Stop at | Hysteresis restart | PID error |
|---|---|---|---|---|
| T ≤ 0 hPa | Suction | p ≤ T | p > T + D | p − T |
| T > 0 hPa | Discharge | p ≥ T | p < T − D | T − p |

**D** is `PressureDeadzone`. At +500 hPa with D = 50 hPa the pump stops at +500 hPa and restarts below +450 hPa. At zero the controller can reduce positive pressure toward atmosphere. It cannot raise negative pressure toward zero.

The `target_*` modes use `TargetPressure`. The `current_*` modes use the saved measurement or the value written via `TargetPressure`. A new capture near atmospheric pressure can change direction. Preload runs at full power until stopped or interrupted. Check the captured value before relying on automatic maintenance.

### Automatic modes

In all `target_*` modes, a start closes the valve and checks the latest valid pressure reading before applying PWM. If the target is already reached or exceeded, the motor stays off. A one-shot cycle is then complete. Hysteresis and adaptive control remain armed and can restart automatically. During active hysteresis or adaptive maintenance, repeating `Pump:1;` does not force a restart, reset PID history or increase PWM. The controller still stops a running motor if the latest reading has reached the target.

`target_oneshot` stops pumping when target pressure is reached. If the user manually disables the pump, the firmware waits for manual reactivation before continuing in `target_oneshot`.

`target_hysteresis` keeps the controller active when the motor stops at the target. With the valve closed, the motor restarts automatically only beyond the restart threshold in the table above. At the threshold itself the motor retains its previous state. Pressing A while the controller is active or sending `Pump:0;` suspends automatic restart until reactivation.

`target_adaptive` uses PWM pump drive with an adaptive PID loop to hold the configured target pressure. It continuously estimates chamber response while pumping and leak/drift while idle, then adjusts pump duty at runtime for chambers that vary between usages.

`current_hysteresis` works like `target_hysteresis`, but it uses the target captured at mode selection, measured at the end of preload or set via BLE.

`current_adaptive` works like `target_adaptive`, but it uses the target captured at mode selection, measured at the end of preload or set via BLE.

Changing mode first stops the motor. Target modes require an explicit pump start after a mode change. Selecting a current mode captures the measured pressure and arms maintenance of that pressure. Opening the valve clears both the captured pressure and the current-mode pause. Setting a new target while the valve is open does not start the motor. Closing the valve then lets the regulator evaluate the new target.

Current modes let the user preload the chamber to the desired pressure, stop the pump, and let firmware maintain that captured pressure while the valve remains locked. If the mode is selected while the pump is already stopped, the firmware captures the current pressure once.

## Calibration

Set `Calibration Active` to `1` over BLE when the valve is open and the sensor is reading atmospheric pressure. The firmware turns pump and valve outputs off before sampling, computes the divider multiplier from the 2.5 V zero-pressure point, stores it in NVS, and clears `Calibration Active`.

If no calibration exists in NVS, the firmware attempts auto-calibration on boot. The valve opens for two seconds before 16 samples are checked for stability. Invalid, saturated, unstable, or implausible samples block startup/calibration. A failed save does not replace the in-memory calibration.

Version 3.0.0 uses calibrated ADC millivolts instead of scaling raw counts against an assumed 3.3 V reference. Older calibration records are recalibrated once on upgrade. **Keep the pressure port physically open to atmosphere during the first boot after upgrading.** Stable readings alone cannot prove atmospheric pressure.

## Timeout and fault behavior

`PumpTimeoutLatch` defaults to `1` on every boot. Pumping time accumulates across motor runs while the valve remains closed. Reaching `MaxPumping` stops the motor without changing the valve position. Restart is blocked until the session ends with the motor stopped and the valve open.

For the requested exceptional behavior, send `PumpTimeoutLatch:0;`. Pumping time then resets whenever the motor stops, including a timeout. BLE/RF may explicitly restart it, and automatic maintenance may restart on a later control iteration. Disabling the latch clears a pumping timeout but preserves any manual pause, including a stop requested while the timeout was latched. Without a manual pause, an armed regulator can restart on the next cycle if pressure calls for it. This setting is not saved in NVS; query it with `PumpTimeoutLatch;`.

`MaxSession` always ends the session by stopping the motor and opening the valve. BLE applies both limits before returning `OK;`. Writing `MaxPumping:0;` stops a running motor without moving the valve. Writing `MaxSession:0;` also opens the valve. Zero blocks the corresponding operation until a positive limit is restored. The normal pumping timeout latch still applies. Elapsed time includes delayed iterations, preserves partial seconds, and handles `millis()` rollover.

Invalid sensor feedback, initialization failures, output failures, or configuration-save failures stop the motor and open the normally-open valve. Commands are blocked after a latched subsystem fault; the watchdog may reset the board. `DefaultOn` is honored only on a power-on reset, after successful initialization and a valid pressure reading; watchdog, software, and brownout resets leave the outputs off.

There is no independent pressure or vacuum cutoff. The accepted target range does not establish equipment pressure limits. See [the review and bench checklist](SAFETY_REVIEW.MD).

## BLE

BLE device name: `OST-RSP`

The firmware uses BLECommand: one service with the three command endpoints below. The legacy Session and Configuration services are removed.

| Endpoint | Access | UUID | Purpose |
|----------|--------|------|---------|
| TX | Write, Write Without Response | `40300002-0023-4bd4-bbd5-a6920e4c5653` | Commands sent to the device |
| RX | Read, Notify | `40300003-0023-4bd4-bbd5-a6920e4c5653` | Command replies |
| NX | Notify | `40300004-0023-4bd4-bbd5-a6920e4c5653` | Live state events |

Service UUID: `40300001-0023-4bd4-bbd5-a6920e4c5653`

Every endpoint value is ASCII. Subscribe to RX for replies and NX for live events. BLECommand also exposes a read-only `Service Name` metadata characteristic at UUID `0x00FF`.

Write TX packets in the form `Command:data;`. Commands are case-insensitive; the documented PascalCase form is preferred. BLE writes may split a packet or include multiple packets. A command without data queries its current value, for example `Mode;` returns `Mode:manual;`. A successful command with data returns `OK;`.

`automatic` is accepted as an alias for `target_hysteresis`; queries always return the canonical mode name. Boolean values are `0` or `1`, time values are whole seconds, and pressure values are whole hPa.

| Command | Set form | Read reply | Accepted value |
|---------|----------|------------|----------------|
| `Mode` | `Mode:automatic;` | `Mode:[mode];` | `manual`, `automatic`, `target_hysteresis`, `target_oneshot`, `target_adaptive`, `current_hysteresis`, or `current_adaptive` |
| `Pump` | `Pump:1;` | `Pump:[0\|1];` | `0` or `1` |
| `Valve` | `Valve:1;` | `Valve:[0\|1];` | `0` or `1` |
| `CurrentPressure` |  --  | `CurrentPressure:[hPa];` | Read only; measured sensor feedback |
| `MaxSession` | `MaxSession:28800;` | `MaxSession:[seconds];` | Integer `0` to `2147483647` seconds |
| `MaxPumping` | `MaxPumping:1500;` | `MaxPumping:[seconds];` | Integer `0` to `2147483647` seconds |
| `PumpTimeoutLatch` | `PumpTimeoutLatch:0;` | `PumpTimeoutLatch:[0\|1];` | `0` or `1`; boot default `1`, not persisted |
| `PumpRemoteDisabled` | `PumpRemoteDisabled:1;` | `PumpRemoteDisabled:[0\|1];` | `0` or `1` |
| `ValveRemoteDisabled` | `ValveRemoteDisabled:1;` | `ValveRemoteDisabled:[0\|1];` | `0` or `1` |
| `TargetPressure` | `TargetPressure:-500;` | `TargetPressure:[hPa];` | Integer `-1000` to `+1000` hPa; `-500` hPa = `-50` kPa |
| `DefaultOn` | `DefaultOn:1;` | `DefaultOn:[0\|1];` | `0` or `1` |
| `CalibrationActive` | `CalibrationActive:1;` | `CalibrationActive:[0\|1];` | `0` or `1` |
| `RfDebounce` | `RfDebounce:250;` | `RfDebounce:[ms];` | Integer 50–5000 ms, default 250 ms. Saved in NVS. |
| `PressureDeadzone` | `PressureDeadzone:50;` | `PressureDeadzone:[hPa];` | Integer `0` to `1000` hPa |
| `SessionTime` | — | `SessionTime:[seconds];` | Read only |
| `PumpTime` | — | `PumpTime:[seconds];` | Read only |
| `LastSessionTime` | — | `LastSessionTime:[seconds];` | Read only |
| `TotalSessionTime` | — | `TotalSessionTime:[seconds];` | Read only |
| `MinimumPressure` | — | `MinimumPressure:[hPa];` | Read only |
| `MaximumPressure` | — | `MaximumPressure:[hPa];` | Read only |

While connected, NX emits an individual event only when one of these live values changes:

```text
Pump:[0|1];
Valve:[0|1];
SessionTime:[seconds];
PumpTime:[seconds];
LastSessionTime:[seconds];
TotalSessionTime:[seconds];
CurrentPressure:[hPa];
MinimumPressure:[hPa];
MaximumPressure:[hPa];
```

Configuration values are never sent through NX. Query their commands to receive their current values through RX.

### Target pressure in current modes

**A rejected capture leaves the motor in its previous state.** The range −1000 to +1000 hPa inclusive applies to both written and measured targets. A valid sensor reading outside this range cannot be captured. BLE returns `ERR:out_of_range;` for the rejected mode selection, preload stop or target write. The RF handler rejects the same capture locally. During preload the motor therefore continues at full power. Open the valve with B or `Valve:0;` to stop without capturing. Sensor faults and time limits still apply.

In `current_hysteresis` and `current_adaptive`, `TargetPressure;` reads the saved target even while paused. Opening the valve clears that target. The query then returns `ERR:no_target;` instead of a stale value. A saved zero returns `TargetPressure:0;`.

Writing `TargetPressure:-350;` sets the target to −350 hPa and ends preload. A paused pump stays paused. If active, the controller evaluates the new target on its next cycle. The write also updates the configured target for `target_*` modes.

### Errors

All errors are returned through RX as `ERR:error_type;`.

| Error type | Meaning |
|------------|---------|
| `invalid_arguments` | The command has an unsupported number of data fields. |
| `invalid_value` | The value is not valid for the command. |
| `no_target` | No saved pressure target in the selected current mode. |
| `out_of_range` | A numeric value or the reading to be captured is outside the allowed range. |
| `operation_failed` | The requested controller or persistent-storage action failed. |
| `unknown_command` | The BLECommand transport received an unregistered command name. |
| `packet_too_long` | Oversized or non-ASCII packet discarded through its terminator. |
| `input_overflow` | Fixed input queue overflowed; queued input discarded and framing resynchronized. |

BLECommand accepts packets up to 256 bytes, including the terminating semicolon, with up to 16 data fields. Control bytes (including embedded NUL) are discarded through the next semicolon and currently use `packet_too_long` as the framing error.

RX and NX notifications are ASCII streams split into chunks of at most 20 bytes, including at the default ATT MTU. Reassemble each stream through `;`; a notification can contain part of a reply. RX Read exposes the latest contiguous transmitted batch. Callbacks copy input to a fixed buffer; the control loop processes at most 128 input bytes per iteration. An overflow discards queued input and resynchronizes at the next semicolon. Reconnect clears incomplete commands and restarts advertising.

`OK;` for `DefaultOn`, `PressureDeadzone`, and `CalibrationActive` acknowledges acceptance; persistence/calibration runs in the control loop. Failures are logged and disable operation. The RF debounce interval also persists. For `RfDebounce`, a changed value is saved before `OK;` is sent. A failed write returns `ERR:operation_failed;` and leaves the active interval unchanged. This transport does not provide authenticated pairing; nearby BLE clients and matching fixed-code RF transmitters remain trusted controllers.

## Pinout

| Signal            | GPIO |
|-------------------|-----:|
| RF_DATA           |   26 |
| OUT_0 / Pump      |   25 |
| OUT_1 / Valve     |   17 |
| ANALOG / Pressure |   34 |

## Pressure sensor information
Pressure sensor: `XGZP6847A100KPGPN`

| Sensor voltage | Pressure |
|---------------:|---------:|
|          0.5 V | -100 kPa |
|          1.5 V |  -50 kPa |
|          2.5 V |    0 kPa |
|          3.5 V |   50 kPa |
|          4.5 V |  100 kPa |

The analog path is filtered with a `750R/330nF` low-pass filter and divided for 3.3 V ADC logic.

## RF Setup

RF button codes are hardcoded in `include/operation/fw_config.h`.

The receiver accepts the same code again after a gap of at least `RfDebounce` milliseconds since the last matching frame. Each repeat during a hold restarts the timer. A different recognized code is accepted immediately. The interval applies to both RF buttons in every mode.

- Send `RfDebounce;` to read the current value. The default reply is `RfDebounce:250;`.
- Send `RfDebounce:200;` to try 200 ms. The next RF poll uses the new value without a reboot. Send `RfDebounce:250;` to restore the default.
- Shorten the interval if separate presses are missed. Increase it if holding a button triggers more than one action. The main loop includes a 50 ms delay, so test the setting with the actual remote.

The valid range is 50–5000 ms inclusive. Out-of-range values return `ERR:out_of_range;` and leave the current value unchanged. A missing or invalid NVS entry defaults to 250 ms.

Open the serial monitor, press remote buttons, and copy logged unknown codes into the button A/B arrays.

## Build

The toolchain is pinned to [pioarduino 55.03.39 (Arduino 3.3.9)](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.39), which provides the LEDC and task-watchdog APIs used here. Project builds enable `-Wall -Wextra -Werror`.

```powershell
pio run
```

Run the hardware-independent regression tests with Python and a C++17 `g++` compiler on PATH:

```powershell
python test/host/run.py
```

These tests compile the production sources against deterministic peripheral substitutes. They do not validate the physical sensor, valve, driver, RF timing, or BLE radio stack.

## Versioning

This project uses semantic versioning. The current released version is `4.1.0`.

When firmware behavior, BLE values, or user-facing documentation changes, update both the current version above and the newest changelog entry in this file. Keep changelog entries newest first.

## Changelog

### 4.1.0 - 2026-12-18

- Added `RfDebounce` to adjust the RF repeat interval over BLE in all modes. Changes take effect immediately and persist in NVS.

### 4.0.4 - 2026-12-18

- Reduced the RF repeat interval from 1000 ms to 250 ms so consecutive presses register sooner.

### 4.0.3 - 2026-12-18

- Translated the operating mode guide and all five state diagrams into English. The guide is now at [docs/modes.md](docs/modes.md). Firmware remains at `4.0.2`.

### 4.0.2 - 2026-12-18

- Keep manual pause independent of the pump timeout latch. Clearing the latch no longer clears an operator pause.
- Repeated starts during active target maintenance preserve hysteresis state and adaptive PWM history.
- Reject out-of-range target captures without changing mode, valve, motor or target. Simplified the transition diagrams and added missing current-mode transitions.

### 4.0.1 - 2026-12-18

- Apply time limits during BLE writes, including zero. A zero pumping limit stops the motor. A zero session limit also opens the valve.
- Check the latest valid pressure before driving the motor on every target-mode start, including repeated BLE commands.
- Clear both the saved target and the pause when opening the valve in current modes. Updated diagrams and synchronized the firmware boot version.

### 4.0.0 - 2026-12-18

- In both current modes, `Pump:1;` with a saved target resumes or maintains regulation without restarting preload. Writing `TargetPressure` ends preload and preserves a pause.
- Breaking BLE change in current modes: `TargetPressure;` reads the saved target or returns `ERR:no_target;` after the valve opens. Zero is a valid target.

### 3.1.8 - 2026-12-18

- Manual RF and BLE valve opening now stops the pump first. Closing the valve alone leaves the motor off. Initialization also sets the pump output inactive before the valve output.

### 3.1.7 - 2026-12-18

- In `target_hysteresis` (including `automatic`) and `target_adaptive`, accepted pump starts close an open valve before driving the motor. Opening the valve disables regulation until the next explicit start.

### 3.1.6 - 2026-12-18

- Fixed button A in both current modes. It now pauses pressure maintenance even when the motor is idle at the target. Pressing A again resumes the same target.

### 3.1.5 - 2026-12-18

- In both current modes, RF and BLE stop commands capture pressure only when ending preload. Stopping automatic pumping pauses regulation. A or `Pump:1;` resumes with the previous target.

### 3.1.4 - 2026-12-18

- In both current modes, RF and BLE pump starts now close an open valve and begin full-power preload when no pressure target is stored.

### 3.1.3 - 2026-12-18

- Updated the mode diagrams to distinguish operator commands, automatic motor stops, restart conditions and timeouts.

### 3.1.2 - 2026-12-18

- Clarified automatic motor stop and restart conditions in the target hysteresis diagram and distinguished them from RF and BLE commands.

### 3.1.1 - 2026-12-18

- In `target_oneshot`, starting the pump by RF or BLE now closes an open valve before driving the motor.

### 3.1.0 - 2026-12-18

- Support positive pressure in all automatic modes. Positive targets select pressure increase. Zero and negative targets select vacuum. Updated diagrams and tests for both directions.

### 3.0.2 - 2026-12-18

- Added state diagrams for RF and BLE control, valve transitions and automatic motor control.

### 3.0.1 - 2026-12-18

- Corrected the documented BLE target range to -1000 through +1000 hPa.
- Fixed manual RF and BLE valve control so opening the valve keeps a running pump on. Calibration still stops the motor and opens the valve.

### 3.0.0 - 2026-10-21

- Fixed fail-open shutdown, initialization gating, actuator ordering, output-error handling, and watchdog registration; prevent default-on restart after watchdog/software/brownout resets.
- Enforce elapsed session and pumping budgets; add default-on `PumpTimeoutLatch` with an explicit opt-out that resets pumping time on each motor stop.
- Repair current-mode preload, hysteresis restart duty, zero-target direction, adaptive arithmetic/history, and held-RF-button debounce.
- Serialize BLE command execution in the control loop, bound input processing, clear stale packets at reconnect, reject overflow/control bytes, and split notifications for the minimum ATT MTU. Make `CurrentPressure` read only and constrain vacuum targets to `-1000..0` hPa (breaking protocol changes).
- Validate ADC/NVS calibration and migrate old calibration records; pin the build platform and add firmware regression tests plus a hardware bench checklist.

### 2.0.4 - 2026-08-06

- Replaced periodic NX `Status` and `Config` batches with individual live-value events emitted only when a value changes.
- Stopped sending configuration values through NX; configuration queries return their values through RX.

### 2.0.0 - 2026-08-06

- Replaced the two-service, multi-characteristic BLE interface with the BLECommand single-service TX/RX/NX command transport.
- Added command replies (`OK;`), queries, documented error replies (`ERR:error_type;`), and one-second NX `Status` and `Config` events.
- Added `automatic` as a BLE command alias for `target_hysteresis`.

### 1.2.0 - 2026-06-14

- Removed ArduinoOTA support and its Wi-Fi access point configuration.
- Removed the BLE `OTA` characteristic from the Configuration service.

### 1.1.1 - 2026-06-14

- Documented valve safety for `manual` mode: opening the valve stops the pump in every mode.

### 1.1.0 - 2026-06-14

- Added `current_hysteresis` mode, which captures the current pressure on BLE/RF pump stop and maintains it with hysteresis.
- Added `current_adaptive` mode, which captures the current pressure on BLE/RF pump stop and maintains it with adaptive PWM control.
- Added automatic-mode valve safety: target and current modes hold the pump while the valve is unlocked.
- Unlocking the valve while the pump is running now immediately puts the pump on hold.
- Updated BLE mode values documentation with the new current modes.

### 1.0.2 - 2026-06-14

- Split controller operation-mode logic into separate firmware files:
  - `fw_controller_manual.cpp`
  - `fw_controller_target_oneshot.cpp`
  - `fw_controller_target_hysteresis.cpp`
  - `fw_controller_target_adaptive.cpp`
- Added shared controller common code for pump duty, output application, shutdown, and pressure threshold helpers.
- Kept `fw_controller.cpp` focused on public controller flow, RF handling, timing, calibration, and mode dispatch.

### 1.0.1 - 2026-06-14

- Added README version tracking information.
- Renamed BLE mode values:
  - `automatic_keep` -> `target_hysteresis`
  - `adaptive_keep` -> `target_adaptive`
  - `automatic_single` -> `target_oneshot`
