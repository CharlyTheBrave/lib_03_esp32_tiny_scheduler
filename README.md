# Esp32TinyScheduler

A cooperative task scheduler for `loop()` on ESP32 (Arduino framework). Tasks run one after another and each one finishes before the next starts, so tasks need no locking between them. Every task can record its runtime statistics.

It is not a realtime scheduler: a task can be delayed by as long as the longest other task runs. Put timing-critical work into an ISR or an RTOS task.

If you need more features, have a look at these schedulers:

| | Esp32TinyScheduler | [arkhipenko/TaskScheduler](https://github.com/arkhipenko/TaskScheduler) | [andrenepomuceno/CriticalTaskScheduler](https://github.com/andrenepomuceno/CriticalTaskScheduler) |
|---|---|---|---|
| Platforms | ESP32 only | Many: AVR, ESP8266/ESP32, STM32, Teensy, nRF52 and more | Many; FreeRTOS part on ESP32, RP2040, nRF52 |
| Model | Cooperative; each pass runs **all** due tasks, starting one task further each time | Cooperative, with layered prioritization | Background tasks: **one** earliest-due task per pass. Critical tasks: all due tasks, optionally in a high-priority FreeRTOS thread |
| Task setup | One call: `scheduleTask("name", func, interval, ...)`, addressed by name | `Task` object, `addTask()`, `enable()` | `TSTask` object, `addTask()`, `enableAll()` |
| Extras | Run condition per task, ACCURATE/RELAXED mode, serial/HTML/key=value statistics output | Limited iterations, status requests (events), timeouts, pause/resume, idle sleep, CPU load statistics, thread-safe use under FreeRTOS | Per-task statistics, critical tasks, no heap use |
| Memory | `std::list`, `std::string`, `std::function` (heap) | Static or dynamic tasks | Static allocation only |

Esp32TinyScheduler is the smallest of the three (one `.cpp` file, about 250 lines of code including usefull helpers). Choose it when an ESP32 project needs named periodic tasks with run conditions and runtime statistics, and nothing more. Choose TaskScheduler for other boards or for events, timeouts and sleep. Choose CriticalTaskScheduler if some tasks must not wait for slow background tasks.

## When to use it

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
  runTaskIn("readSensor", 1000000);   // first reading after 1 s instead of 10 s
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
| `intervalUS` | **required** | Microseconds between runs. `0` disables the task. |
| `mode` | optional, default `RELAXED` | `RELAXED`: next run = finish time + interval. `ACCURATE`: next run = last scheduled time + interval, so a ticker keeps up after a delay. |
| `condition` | optional, default always `true` | The task runs only if this returns `true`. The interval is used up either way. |
| `enableStats` | optional, default `true` | Records run count, min/max/total runtime (about 5 µs per run). |

The optional parameters can only be left out from the end: to set `condition`, you must also give `mode`.

The first run is at now + interval, not right away. For an earlier first run, call `triggerTask()` or `runTaskIn()` after registering the task.

### What `runScheduler()` does

Each call runs every task that is due once, then returns. In a busy system that can take a while, so keep other code in `loop()` short or move it into tasks as well.

Each call checks one task further down the list (round robin). The delay caused by long tasks therefore does not always hit the task registered last, ensuring each task does run frequently (although delayed).

## Helpers

All helpers take the task name and return `false` if no task has that name.

| Function | Effect |
|---|---|
| `triggerTask(name)` | Runs the task on the next pass. |
| `runTaskIn(name, delayUS)` | Runs the task once, `delayUS` from now; then the normal interval continues. |
| `triggerTaskDelayed(name, delayUS)` | Postpones: next run at now + `delayUS` + interval. Calling it again and again keeps a watchdog task from running. |
| `resetTask(name)` | Next run at now + interval. |
| `setTaskInterval(name, intervalUS)` | New interval, next run at now + interval. `0` disables. |
| `findTask(name)` | Pointer to the task, or `nullptr`. The pointer stays valid. |

### Rules

- A task may register other tasks.
- Tasks cannot be removed; disable them with `setTaskInterval(name, 0)`.
- The helpers are not thread-safe. Call them from `loop()` or from tasks only, not from another core, an RTOS task or an ISR.
- Exception: `recordTaskRuntime()` may be called from a callback or RTOS task, as in the dummy-task example below. It only changes the statistics of that one task. If it runs at the same moment as a statistics output, one measurement may be counted incompletely; nothing else is affected. Do not call it from an ISR.

## Statistics and output

| Function | Output |
|---|---|
| `printSchedulerTable(Serial)` | Text table with interval, mode, runs, min/max/total ms and CPU % per task. |
| `schedulerHtmlTable()` | `String` with an HTML `<table>` and a "Total CPU%" line, for a web status page. |
| `reportSchedulerState(writeLine)` | Key=value lines (`BEGIN,…` / `NAME=…,INTUS=…,…` / `END,TCPUX10000=…`), compatible with the Womautomation `SCH` frames. |
| `recordTaskRuntime(task, us)` | Adds a measurement to a task's statistics, e.g. for a dummy task (interval 0) whose work runs in a callback. |
| `resetSchedulerStatistics()` | Clears the statistics of all tasks. |
| `taskCpuPercent(task, uptimeUS)` | Share of uptime spent in the task, in %. |

Example for a dummy task that measures a BLE callback:

```cpp
ScheduledTask* bleProfile = scheduleTask("BLECallback", []{}, 0);   // interval 0: never runs itself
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


