#pragma once

// ESP32 Tiny Task Scheduler - cooperative, serialized task runner for loop().
// Usage and rules: see README.md in the library root.

#include <Arduino.h>
#include <functional>
#include <list>
#include <string>

#define TINYSCHEDULER_VERSION "0.2.1"

// ---------- Scheduler modes ----------
constexpr uint8_t RELAXED  = 0;   // next run: time the task finished + interval
constexpr uint8_t ACCURATE = 1;   // next run: last scheduled time + interval (keeps a fixed grid, catches up after delays)

// ---------- Scheduled task ----------
struct ScheduledTask {
    std::string name;                   // Unique task name
    std::function<void()> func;         // The task function
    uint64_t interval;                  // Interval in µs, 0 = no regular runs (only triggered ones: one-shot)
    uint64_t lastRun;                   // Last (scheduled) run timestamp in µs
    uint64_t nextRunAt = 0;             // If != 0: run as soon as esp_timer_get_time() >= nextRunAt (set by triggerTask / triggerTaskDelayed)
    uint8_t mode;                       // RELAXED / ACCURATE
    std::function<bool()> condition;    // Run condition
    bool runtimeStatistics = false;     // Enable profiling for this task
    uint64_t totalRuntime = 0;          // Cumulative runtime (µs)
    uint64_t minRuntime = UINT64_MAX;   // Fastest execution (UINT64_MAX = no run yet)
    uint64_t maxRuntime = 0;            // Slowest execution
    uint32_t runCount = 0;              // Number of executions

    ScheduledTask(const std::string& n,
                  std::function<void()> f,
                  uint64_t i,
                  uint64_t lr,
                  uint8_t m = RELAXED,
                  std::function<bool()> c = []() { return true; },
                  bool stats = true)
      : name(n), func(f), interval(i), lastRun(lr), nextRunAt(0), mode(m), condition(c),
        runtimeStatistics(stats), totalRuntime(0), minRuntime(UINT64_MAX),
        maxRuntime(0), runCount(0) {}
};

// Global task list. std::list keeps element addresses stable, so pointers from findTask() stay valid.
// Read it freely (e.g. for your own statistics page) but never erase elements from it.
extern std::list<ScheduledTask> scheduler;

// ---------- Core ----------
// Registers a task. The first run is at now + interval (not immediately). Returns the new task.
ScheduledTask* scheduleTask(const std::string& name,
                            std::function<void()> f,
                            uint64_t interval,
                            uint8_t mode = RELAXED,
                            std::function<bool()> cond = []{ return true; },
                            bool enableStats = true);

// Call from loop(). Runs every task that is due once, then returns.
void runScheduler();

// ---------- Helpers (return false if no task has that name) ----------
ScheduledTask* findTask(const std::string& name);                     // pointer to the task, nullptr if unknown
bool triggerTask(const std::string& name);                            // run on the next runScheduler() pass
bool triggerTaskDelayed(const std::string& name, uint64_t delayUS);   // run once delayUS from now, then continue with the normal interval
bool resetTask(const std::string& name);                              // restart the interval: next run at now + interval (calling it repeatedly keeps a watchdog task from running)
bool setTaskInterval(const std::string& name, uint64_t newIntervalUS);// change interval, next run at now + newInterval; 0 disables the task and cancels a pending trigger

// ---------- Statistics ----------
// Adds one measured run to a task's statistics. Use it for a "dummy" task (interval 0) whose work
// happens elsewhere, e.g. in a callback or ISR. Safe to call with nullptr.
void recordTaskRuntime(ScheduledTask* task, uint64_t runtimeUS);
double taskCpuPercent(const ScheduledTask& task, uint64_t uptimeUS);  // share of uptime spent in the task, in %

// ---------- Output ----------
// Human-readable table, e.g. printSchedulerTable(Serial);
void printSchedulerTable(Print& out);

// HTML <table> plus a "Total CPU%" line (<div class='info'>), for a web statistics page.
// The Print& variant streams the table piece by piece (e.g. into a chunked web response) and needs
// no heap for the whole table; the String variant builds it in memory (about 160 bytes per task).
void schedulerHtmlTable(Print& out);
String schedulerHtmlTable();

// Machine-readable key=value lines (format of the Womautomation "SCH" frames):
//   BEGIN,UPUS=..,TASKS=..   /  NAME=..,INTUS=..,MODE=A|R,RUN=..,MINUS=..,MAXUS=..,TOTUS=..,CPUX10000=..  /  END,TCPUX10000=..
// writeLine is called once per line, e.g.
//   reportSchedulerState([](const char* l){ writeEncodedFrame(Serial, "SCH", l); });
//   reportSchedulerState([](const char* l){ Serial.println(l); });
using SchedulerLineWriter = std::function<void(const char* line)>;
void reportSchedulerState(const SchedulerLineWriter& writeLine);
