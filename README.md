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
| Lambda callbacks with captures | ✓ | — | ✓ | ✓ | — | — | ✓ |
| Name-based task access | ✓ | — | ? | — | — | — | — |
| Microsecond intervals | ✓ | ✓ | — | ✓ | ✓ | ✓ | ✓ |
| Per-task runtime statistics | ✓ | ✓ | ✓ | Partial | — | — | ? |
| External runtime profiling | ✓ | — | ? | — | — | — | — |
| HTML statistics output | ✓ | — | — | — | — | — | — |
| Individual execution conditions | ✓ | — | ✓ | Indirect | — | — | Indirect |
| One-shot tasks | ✓ | — | ✓ | ✓ | ✓ | ? | ✓ |
| Event-driven execution | *1 | — | Indirect | ✓ | — | — | ✓ |
| Catch-up of missed intervals | ✓ | — | ? | ✓ | — | ? | ? |
| Task removal | Set interval 0 | ✓ | ✓ | ✓ | ✓ | ? | ✓ |
| Multiple timing modes | ✓ | Groups | ? | ✓ | — | ? | ? |
| Multiple scheduler instances | — | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| Static memory allocation | — | ✓ | ? | ✓ | ✓ | ✓ | ? |
| Limited number of iterations | — | — | — | ✓ | Via callback | ? | ? |
| Task priorities | — | Groups | — | ✓ | — | ✓ | — |
| Runtime histograms | — | — | ✓ | — | — | — | — |
| JSON statistics output | — | — | ✓ | — | — | — | — |
| Optional FreeRTOS runner | — | ✓ | ✓ | — | — | — | — |
| FreeRTOS runner core affinity | — | — | ✓ | — | — | — | — |
| Thread-safe task registration | — | — | ? | Optional | — | ? | ✓ |

*1 see working example for triggering from ISR or other RTOS task below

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

**Last comparison:** Created by ChatGPT in December 2026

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

**Limitation:** every task called in loop() blocks all other tasks until it returns. As with RTOS tasks and ISRs, split long-running work into shorter steps that are called more often. As for my own projects you may find out that typically there is just a few lines of code per application that need to run in an exakt timing (like switching off a LED so it has the right blink frequency) or need to be triggered by an event (like counting pulses on a line). Wifi, Serial, BLE and alike are all dealt with in separate RTOS tasks and most use cases can take their time interacting with these servcices through the data buffers they need anyways.

## Installation (PlatformIO)

```ini
lib_deps =
  https://github.com/CharlyTheBrave/lib_03_esp32_tiny_scheduler.git
```

To pin a version, append the tag, e.g. `.git#v0.2.1`. While working on the library itself, use the local folder instead: `symlink://../lib_03_esp32_tiny_scheduler` (path relative to the project).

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

### A task that changes its own schedule

`runScheduler()` plans a task's next run before it calls the task. A call inside the task to `triggerTask()`, `triggerTaskDelayed()`, `resetTask()` or `setTaskInterval()` for the same task therefore replaces that plan. A one-shot task can re-trigger itself, e.g. to poll until a result is ready:

```cpp
void readPowerMonitor() {
  if (!ina226.isConversionReady()) {
    triggerTaskDelayed("readPowerMonitor", 500);   // not ready yet: try once more in 0.5 ms
    return;
  }
  power = ina226.getPower();
}
```

A task that triggers itself with `triggerTask()` runs again on the next pass, not in the same one.

### Triggering a task from an ISR or another core

The helpers such as `triggerTask()` are **not thread-safe**. To start a task from an ISR, an RTOS task or a callback on the other core, use an atomic flag and a run condition instead. This approach needs no change to the scheduler:

```cpp
#include <atomic>

std::atomic<bool> displayDirty{false};

void updateDisplay() {
  displayDirty.store(false, std::memory_order_relaxed);   // reset first: an event during drawing triggers another run
  drawDisplay();
}

void setup() {
  scheduleTask("display", updateDisplay, 10000, RELAXED,   // check every 10 ms
               [](){ return displayDirty.load(std::memory_order_relaxed); });
}

// in the ISR, RTOS task or callback:
displayDirty.store(true, std::memory_order_relaxed);
```

Instead of resetting the flag in the task, the condition can read and reset it in one step; the task then needs no knowledge of the flag:

```cpp
scheduleTask("display", drawDisplay, 10000, RELAXED,
             [](){ return displayDirty.exchange(false, std::memory_order_relaxed); });
```

Properties of this pattern:
- Several events before the next check result in one run.
- As with all other schedules: the interval defines how often the condition (here the atomic boolean flag) is checked. It is also the minimum time between two runs, so it limits, for example, the display refresh rate. The task needs an interval greater than 0; with interval 0 the condition is never checked.
- The reaction time is up to one interval plus the runtime of other tasks.
- The flag only signals "something changed". The data itself (e.g. temperature and humidity written by another core) is not protected by it: the task may read a mix of old and new values. If that matters, protect the data separately, e.g. with a critical section or a FreeRTOS queue.

### Rules

- A task may register other tasks.
- Tasks cannot be removed; disable them with `setTaskInterval(name, 0)`. This also cancels a pending trigger, but a later `triggerTask()` runs the task again.
- The helpers are not thread-safe. Call them from `loop()` or from tasks only, not from another core, an RTOS task or an ISR. To trigger a task from there, see [Triggering a task from an ISR or another core](#triggering-a-task-from-an-isr-or-another-core).
- Exception: `recordTaskRuntime()` may be called from a callback or RTOS task, as in the dummy-task example below. It only changes the statistics of that one task. If it runs at the same moment as a statistics output, one measurement may be counted incompletely; nothing else is affected. Do not call it from an ISR.

## Statistics and output

| Function | Output |
|---|---|
| `printSchedulerTable(Serial)` | Text table with interval, mode, runs, min/max/total ms and CPU % per task. |
| `schedulerHtmlTable(out)` | Streams an HTML `<table>` and a "Total CPU%" line into any `Print` (e.g. a chunked web response), for a web status page. Needs no heap for the table. |
| `schedulerHtmlTable()` | The same as a `String` (built in memory, about 160 bytes per task). |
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

- Must have: Add option for running *really* critical tasks as RTOS-Runner tasks and pin it to a core (Critical TS and Mycila have it - required for nicely timed LED-Blinking - the only time critical task I came across so far in my projects ;-)
- Nice-to-have: Static memory usage (although not a huge issue with the typical 10-20 tasks of larger applications and "removing" tasks by setting interval = 0)


