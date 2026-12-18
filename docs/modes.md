# Pump and valve state diagrams

**A** and **B** are buttons on the RF remote. Button A controls the pump or the regulator, depending on the mode. Button B toggles the valve. The diagrams use `Pump` and `Valve` for BLE commands. Send `Pump:1;` to start or resume and `Pump:0;` to stop or pause. Send `Valve:1;` to close the valve and `Valve:0;` to open it.

Selecting a mode successfully over BLE stops the motor and leaves the valve in its current position. In every mode, the motor can run only with the valve closed. A start command closes the valve automatically in `manual`, in all `target_*` modes and in `current_*` modes without a saved target. In a `current_*` mode with a saved target, close the valve before starting.

## When does the pump restart?

The table assumes that both time limits allow operation.

| Mode or phase | What stops the motor with the valve closed? | Can it restart automatically? |
|---|---|---|
| `manual` | A or `Pump:0;`. Pressure has no effect. | No. Press A or send `Pump:1;`. |
| `target_oneshot` | Reaching the target, pressing A or sending `Pump:0;`. | No. Each cycle requires a new start command. |
| `current_*` during preload | A or `Pump:0;` stops the motor and saves the measured pressure if it is in range. | Yes. Pressure maintenance starts once the target is saved. |
| Both hysteresis modes during maintenance | Reaching or passing the target. | Yes, once pressure crosses the restart threshold. |
| Both adaptive modes during maintenance | The controller sets the PWM duty cycle to zero. | Yes, when the controller calculates a positive duty cycle again. |

Automatic restart requires an active controller, a known target and a closed valve. [Time limits and faults](#shared-transitions-and-limits) can interrupt any mode.

## Pressure direction

Connect the correct pump port before starting. The controller selects the direction from the sign of the target **T**. It cannot detect the hose connection or switch ports. **p** is the measured pressure, **D** is the hysteresis width (`PressureDeadzone`) and **E** is the control error.

| Target T | Pump port | Stop condition | Hysteresis restart | Error E |
|---|---|---|---|---|
| T ≤ 0 hPa | Suction | p ≤ T | p > T + D | p − T |
| T > 0 hPa | Discharge | p ≥ T | p < T − D | T − p |

With a target of **0 hPa**, the pump can reduce positive pressure to zero. It stays off when the measured pressure is negative. The direction stays the same when the reading crosses zero.

## 1. Manual control

![Three pump and valve states with six transitions](manual.svg)

**A** toggles the motor. Starting the motor closes the valve. Stopping it leaves the valve in its current position. During pumping, **B** or `Valve:0;` stops the motor before opening the valve and ending the session. Closing the valve alone does not restart the pump. Press A or send `Pump:1;` to restart.

## 2. One-shot operation

In the diagram, **E** is the error defined in the [pressure direction table](#pressure-direction). A positive error means that further pumping is needed.

![Pump operation until the target pressure is reached](oneshot.svg)

When the pump is off, **A** or `Pump:1;` closes an open valve. If the latest valid reading has already reached or passed the target, the cycle ends without starting the motor. Otherwise, the pump starts. Opening the valve stops the pump.

The pump stops when the reading reaches or passes `TargetPressure` in the selected direction. Neither subsequent pressure drift nor closing the valve again restarts the pump. Press A or send `Pump:1;` to start another cycle.

## 3. Maintaining a configured target

![Controller and valve transitions for a target set over BLE](target.svg)

`automatic` is an alias for `target_hysteresis`. **At the target, the motor stops and the controller stays active.** The pump can restart without another press of A.

### When does the motor change state automatically?

These conditions apply to `target_hysteresis` while the controller is active, the valve is closed and neither time limit has expired.

| Motor transition | Vacuum or zero target (T ≤ 0) | Positive pressure (T > 0) |
|---|---|---|
| Running → stopped | p ≤ T | p ≥ T |
| Stopped → running | p > T + D | p < T − D |
| No change | T < p ≤ T + D | T − D ≤ p < T |

With a target of −500 hPa and a hysteresis width of 50 hPa, the motor stops at −500 hPa. It stays off at −450 hPa and restarts automatically at −449 hPa. If the pressure returns to −450 hPa, the motor keeps running.

### RF and BLE commands

Repeating `Pump:1;` during active control preserves the motor state within the hysteresis band. In adaptive mode it preserves the PID history and duty cycle. If the latest reading has reached the target, the controller stops a running motor.

The diagram also applies to `target_adaptive`, where the [PID controller](#5-motor-control) determines motor operation.

- Selecting the mode pauses regulation. A or `Pump:1;` closes an open valve and enables regulation. If the latest valid reading has reached or passed the target, the motor stays off, even after another `Pump:1;`.
- While regulation is active, A or `Pump:0;` pauses it even if the motor is idle. Crossing the restart threshold alone can no longer start the pump.
- B or `Valve:0;` opens the valve and disables regulation even if the motor is already idle. Closing the valve alone does not resume control. Press A once or send `Pump:1;` to close the valve and enable regulation again.

## 4. Maintaining a saved pressure

![Preload, target capture, pressure maintenance and pause transitions](current.svg)

On the arrows, `TargetPressure:T;` sets the target **T** in hPa. Both entered and captured targets must be between −1000 and +1000 hPa inclusive.

**An out-of-range reading does not stop preload.** If the sensor reading is valid but outside the target range, pressing A or sending `Pump:0;` leaves the state unchanged. BLE returns `ERR:out_of_range;`. The same rule applies when selecting a mode that captures the reading or writing an out-of-range target. To stop without saving a target, open the valve with B or `Valve:0;`. Sensor faults and time limits still stop the pump.

**Preload runs at full power without a target.** A or `Pump:0;` saves the latest in-range reading and starts pressure maintenance. To use a specific value instead, send a BLE command such as `TargetPressure:-350;`.

`TargetPressure;` reads the saved target even while paused. Opening the valve clears both the target and the pause. The query then returns `ERR:no_target;`. A reply of `TargetPressure:0;` indicates a valid target of 0 hPa. Changing the target while paused does not start the motor. If you open the valve and enter a new target, closing the valve allows the controller to regulate to that target.

Selecting either mode successfully captures the current reading immediately, even with the valve open. The sign of the saved target determines the direction. Near zero, a small change in the reading can reverse the direction on the next capture. Start on the right side of the diagram in the state that matches the valve position.

- **Valve open, no target.** A or `Pump:1;` closes the valve and starts preload at full power.
- **Valve open, target saved.** Start is blocked. Even 0 hPa counts as a target. Sending `Valve:0;` clears the target even if the valve is already open.
- **Valve closed, no target.** A or `Pump:1;` starts preload at full power.
- **Preload.** This is the only phase in which stopping with A or `Pump:0;` captures a new target and starts regulation.
- **Maintaining pressure with the valve closed.** A or `Pump:0;` pauses regulation and preserves the target, even if the motor is idle. An automatic motor stop leaves regulation active. Repeating `Pump:1;` during active maintenance preserves the target and motor duty cycle.
- **Regulation paused.** A or `Pump:1;` resumes regulation with the saved target. The motor starts only when the [controller conditions](#5-motor-control) are met.
- **Sending `Pump:0;` while the motor is idle.** This pauses active regulation without changing or creating a target. If you send `Pump:0;` again after opening the valve and before entering a new target, the pause persists after you enter the target. Close the valve and resume regulation separately.

## 5. Motor control

This diagram complements sections 3 and 4. It applies during active regulation with a closed valve and a known target, outside preload. Follow the condition for the selected algorithm.

![Automatic motor start and stop conditions for hysteresis and PID](motor.svg)

| Algorithm | Motor starts when | Motor stops when |
|---|---|---|
| H — both hysteresis modes | **E > D** | **E ≤ 0** |
| PID — both adaptive modes | The calculated PWM duty cycle is positive. | The duty cycle reaches zero. The controller always outputs zero when **E ≤ 0**. |

For **T = −500 hPa** and **D = 50 hPa**, the pump stops at −500 hPa, stays off at −450 hPa and restarts at −449 hPa. With **T = +500 hPa** and the same hysteresis width, it stops at +500 hPa, stays off at +450 hPa and restarts at +449 hPa.

## Shared transitions and limits

The diagrams assume a working sensor, enabled remote buttons and time remaining. They omit most repeated commands that leave the state unchanged.

- Limits take effect when written over BLE. `MaxPumping:0;` stops the pump without moving the valve. `MaxSession:0;` also opens the valve. Zero blocks the corresponding operation until a positive limit is restored.
- `MaxPumping` stops the motor and preserves the valve position. With the default latch enabled, restarting requires ending the session with the pump off and the valve open. With `PumpTimeoutLatch:0;`, stopping the motor resets the pumping timer.
- The timeout latch and manual pause are independent. Clearing the latch with `PumpTimeoutLatch:0;` preserves a pause requested via RF or BLE, including one requested during the lockout. Without a pause, an active controller may restart the motor on the next cycle.
- `MaxSession`, calibration and sensor faults stop the motor and open the valve. A latched fault blocks startup.

[Back to README](../README.MD)
