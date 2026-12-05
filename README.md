# Esp32TinyScheduler

Yet another cooperative task scheduler for `loop()` on ESP32 (Arduino framework). Tasks run one after another and each one finishes before the next starts, so tasks need no locking between them. Every task can record its runtime statistics.

It is not a realtime scheduler: a task can be delayed by as long as the longest other task runs. Put timing-critical work into an ISR or an RTOS task.

(Why did I create this? It's like a sauce bolognaise: there's many recipies out there but you want it your style ;-)

If you need more or different features, have a look at other schedulers on GitHub:

## Comparison with Other Task Schedulers

**Legend:** ✓ = supported, — = not supported, ? = not conclusively verified.

| Feature | ESP32 Tiny | Critical TS | Mycila | Arkhipenko | arduino-timer | Light TS | TaskManagerIO |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| Cooperative scheduling | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| Named tasks | ✓ | ✓ | ✓ | — | — | — | — |
| Name-based task access | ✓ | — | ? | — | — | — | — |
| Microsecond intervals | ✓ | ✓ | — | ✓ | ✓ | ✓ | ✓ |
| Multiple scheduler instances | — | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| Static memory allocation | — | ✓ | ? | ✓ | ✓ | ✓ | ? |
| One-shot tasks | — | — | ✓ | ✓ | ✓ | ? | ✓ |
| Limited number of iterations | — | — | — | ✓ | Via callback | ? | ? |
| Task removal | — | ✓ | ✓ | ✓ | ✓ | ? | ✓ |
| Individual execution conditions | ✓ | — | ✓ | Indirect | — | — | Indirect |
| Lambda callbacks with captures | ✓ | — | ✓ | ✓ | — | — | ✓ |
| Task priorities | — | Groups | — | ✓ | — | ✓ | — |
| Multiple timing modes | ✓ | Groups | ? | ✓ | — | ? | ? |
| Catch-up of missed intervals | ✓ | — | ? | ✓ | — | ? | ? |
| Event-driven execution | — | — | Indirect | ✓ | — | — | ✓ |
| Per-task runtime statistics | ✓ | ✓ | ✓ | Partial | — | — | ? |
| Runtime histograms | — | — | ✓ | — | — | — | — |
| HTML statistics output | ✓ | — | — | — | — | — | — |
| JSON statistics output | — | — | ✓ | — | — | — | — |
| External runtime profiling | ✓ | — | ? | — | — | — | — |
| Optional FreeRTOS runner | — | ✓ | ✓ | — | — | — | — |
| FreeRTOS runner core affinity | — | — | ✓ | — | — | — | — |
| Thread-safe task registration | — | — | ? | Optional | — | ? | ✓ |

### Compared Libraries

- [ESP32 Tiny Scheduler](https://github.com/CharlyTheBrave/lib_03_esp32_tiny_scheduler)
- [CriticalTaskScheduler](https://github.com/andrenepomuceno/CriticalTaskScheduler)
- [MycilaTaskManager](https://github.com/mathieucarbou/MycilaTaskManager)
- [TaskScheduler by Anatoli Arkhipenko](https://github.com/arkhipenko/TaskScheduler)
- [arduino-timer](https://github.com/contrem/arduino-timer)
- [LightTaskScheduler](https://github.com/belem2050/LightTaskScheduler)
- [TaskManagerIO](https://github.com/TcMenu/TaskManagerIO)

### Comparison Notes

This comparison focuses on lightweight, cooperative task schedulers
suitable for ESP32 and Arduino-based applications.

The information is based on publicly available documentation and API
descriptions. Features have not been independently verified through
comparative hardware testing. Functionality may change with newer
library versions.

The comparison is intended to highlight architectural differences and
available features rather than establish a performance ranking.

**Last comparison:** December 2026

## When to use the Esp32TinyScheduler

Many functions called from a loop do not need very frequent handling. Most work on an ESP32 can run 1 to 20 times a second and still look like realtime to the user.

| Fits a scheduled task | Needs an ISR or an RTOS task |
|---|---|
| Reading I2C sensors | Blinking a LED with exact timing |
| Processing a serial package (with ACK) | Counting pulses |
| WiFi and webserver handling | |
| Polling a touch screen, refreshing a display | |

Processing the result of an ISR, such as the pulse count, can usually go into a scheduled task again.

**Advantages**
- Very small and simple, yet good enough for many projects (practically all I've done myself so far).
- `loop()` and the program structure stay very clean.
- No semaphores, locks or `volatile` between tasks: each task finishes before the next one starts.
- Runtime statistics per task: run count, min/max/total runtime and % CPU.

**Limitation:** every task blocks everything else until it returns. As with RTOS tasks and ISRs, split long-running work into shorter steps that are called more often.

## Installation (PlatformIO)

```ini
lib_deps =
  https://github.com/CharlyTheBrave/lib_03_esp32_tiny_scheduler.git
```

To pin a version, append the tag, e.g. `.git#v1.0.0`. While working on the library itself, use the local folder instead: `symlink://../lib_03_esp32_tiny_scheduler` (path relative to the project).

## Usage

```cpp
#include <TinyScheduler.h>

void readSensor() { /* ... */ }

void setup() {
  Serial.begin(115200);
  // required: name, func, intervalUS            optional: mode, condition
  scheduleTask("readSensor", readSensor, 10000000, ACCURATE, [](){ return sensorPresent; });  // every 10 s
  // required parameters only, defaults for the rest
  scheduleTask("stats", [](){ printSchedulerTable(Serial); }, 60000000);                    // every 60 s
  triggerTaskDelayed("readSensor", 1000000);   // first reading after 1 s instead of 10 s
}

void loop() {
  runScheduler();
}
```

Register the tasks in `setup()` with:

`scheduleTask(name, func, intervalUS, mode = RELAXED, condition = always, enableStats = true)`

| Parameter | Required? | Meaning |
|---|---|---|
| `name` | **required** | Unique name. The helper functions find the task by it. |
| `func` | **required** | Function to call: `void`, no arguments. To call a function with arguments, wrap the call in a lambda, e.g. `[](){ setLed(3, true); }`. |
| `intervalUS` | **required** | Microseconds between runs. `0`: no regular runs; the task runs only when triggered (see [One-shot tasks](#one-shot-tasks)). |
| `mode` | optional, default `RELAXED` | `RELAXED`: next run = finish time + interval. `ACCURATE`: next run = last scheduled time + interval, so a ticker keeps up after a delay. |
| `condition` | optional, default always `true` | The task runs only if this returns `true`. The interval is used up either way. |
| `enableStats` | optional, default `true` | Records run count, min/max/total runtime (about 5 µs per run). |

The optional parameters can only be left out from the end: to set `condition`, you must also give `mode`.

The first run is at now + interval, not right away. For an earlier first run, call `triggerTask()` or `triggerTaskDelayed()` after registering the task.

### What `runScheduler()` does

Each call runs every task that is due once, then returns. In a busy system that can take a while, so keep other code in `loop()` short or move it into tasks as well.

Each call checks one task further down the list (round robin). The delay caused by long tasks therefore does not always hit the task registered last, ensuring each task does run frequently (although delayed).

## Helpers

All helpers take the task name and return `false` if no task has that name.

| Function | Effect |
|---|---|
| `triggerTask(name)` | Runs the task on the next pass, even if its interval is 0. |
| `triggerTaskDelayed(name, delayUS)` | Runs the task once, `delayUS` from now, even if its interval is 0; then the normal interval continues. |
| `resetTask(name)` | Next run at now + interval; cancels a pending trigger. Calling it again and again keeps a watchdog task from running. |
| `setTaskInterval(name, intervalUS)` | New interval, next run at now + interval; cancels a pending trigger. `0` stops the regular runs. |
| `findTask(name)` | Pointer to the task, or `nullptr`. The pointer stays valid. |

### One-shot tasks

A task with interval 0 never runs by itself. Each `triggerTask()` or `triggerTaskDelayed()` runs it exactly once:

```cpp
scheduleTask("readPowerMonitor", readPowerMonitor, 0);   // registered, but no regular runs

void startMeasurement() {
  ina226.startConversion();
  triggerTaskDelayed("readPowerMonitor", 1100);         // read the result once, 1.1 ms from now
}
```

The run condition still applies: if it returns `false` at that moment, the trigger is used up without a run.

### Rules

- A task may register other tasks.
- Tasks cannot be removed; disable them with `setTaskInterval(name, 0)`. This also cancels a pending trigger, but a later `triggerTask()` runs the task again.
- The helpers are not thread-safe. Call them from `loop()` or from tasks only, not from another core, an RTOS task or an ISR.
- Exception: `recordTaskRuntime()` may be called from a callback or RTOS task, as in the dummy-task example below. It only changes the statistics of that one task. If it runs at the same moment as a statistics output, one measurement may be counted incompletely; nothing else is affected. Do not call it from an ISR.

## Statistics and output

| Function | Output |
|---|---|
| `printSchedulerTable(Serial)` | Text table with interval, mode, runs, min/max/total ms and CPU % per task. |
| `schedulerHtmlTable()` | `String` with an HTML `<table>` and a "Total CPU%" line, for a web status page. |
| `reportSchedulerState(writeLine)` | Key=value lines (`BEGIN,…` / `NAME=…,INTUS=…,…` / `END,TCPUX10000=…`), compatible with the Womautomation `SCH` frames. |
| `recordTaskRuntime(task, us)` | Adds a measurement to a task's statistics, e.g. for a dummy task (interval 0) whose work runs in a callback. |
| `taskCpuPercent(task, uptimeUS)` | Share of uptime spent in the task, in %. |

Example for a dummy task that measures a BLE callback:

```cpp
ScheduledTask* bleProfile = scheduleTask("BLECallback", []{}, 0);   // interval 0: never runs by itself, never triggered
void onBleResult() {
  uint64_t t0 = esp_timer_get_time();
  /* ... */
  recordTaskRuntime(bleProfile, esp_timer_get_time() - t0);
}
```

Example for the `SCH` frames:

```cpp
reportSchedulerState([](const char* line){ writeEncodedFrame(Serial, "SCH", line); });
```

## Most valuable future enhancements

- Must have: Add option for running *really* critical tasks as RTOS-Runner tasks (Critical TS and Mycila have it - required for nicely timed LED-Blinking - the only critical task I came across so far in my projects)
- Must have: One shot option - although  
- Nice-to-have: Static memory usage (although not a huge issue without the typical 10-20 tasks of larger applications)


