#include "TinyScheduler.h"

#include <esp_timer.h>
#include <inttypes.h>

// ESP32 Tiny Task Scheduler - cooperative, serialized task runner for loop() with per-task runtime statistics.
// Usage, parameters, helpers, rules and a comparison with other schedulers: see README.md in the library root.

std::list<ScheduledTask> scheduler;

namespace {

// Where the next runScheduler() pass starts. std::list iterators stay valid when tasks are appended.
std::list<ScheduledTask>::iterator rotationStart;
bool rotationValid = false;

uint64_t nowUS() {
    return static_cast<uint64_t>(esp_timer_get_time());
}

void processTask(ScheduledTask& task, uint64_t now) {
    if (task.interval == 0) return;                          // disabled

    const bool forced = (task.nextRunAt != 0);
    const bool due = forced ? (now >= task.nextRunAt)
                            : ((now > task.lastRun) && ((now - task.lastRun) > task.interval));
    if (!due) return;

    if (task.condition()) {
        if (task.runtimeStatistics) {
            const uint64_t start = nowUS();
            task.func();
            recordTaskRuntime(&task, nowUS() - start);
        } else {
            task.func();
        }
    }

    task.nextRunAt = 0;
    if (task.mode == ACCURATE) {
        // After a forced run, restart the grid at this pass. Adding the interval to an old lastRun would make the
        // task run on every pass until it has caught up.
        task.lastRun = forced ? now : task.lastRun + task.interval;
    } else {
        task.lastRun = nowUS();
    }
}

}  // namespace

ScheduledTask* scheduleTask(const std::string& name,
                            std::function<void()> f,
                            uint64_t interval,
                            uint8_t mode,
                            std::function<bool()> cond,
                            bool enableStats) {
    if (!cond) cond = []() { return true; };
    scheduler.emplace_back(name, f, interval, nowUS(), mode, cond, enableStats);
    return &scheduler.back();
}

void runScheduler() {
    if (scheduler.empty()) return;

    const uint64_t now = nowUS();   // read once, so every task is judged against the same instant

    if (!rotationValid || rotationStart == scheduler.end()) {
        rotationStart = scheduler.begin();
        rotationValid = true;
    }

    const auto start = rotationStart;
    for (auto it = start; it != scheduler.end(); ++it) processTask(*it, now);
    for (auto it = scheduler.begin(); it != start; ++it) processTask(*it, now);

    ++rotationStart;
    if (rotationStart == scheduler.end()) rotationStart = scheduler.begin();
}

ScheduledTask* findTask(const std::string& name) {
    for (auto& task : scheduler) {
        if (task.name == name) return &task;
    }
    return nullptr;
}

bool triggerTask(const std::string& name) {
    ScheduledTask* task = findTask(name);
    if (!task) return false;
    const uint64_t now = nowUS();
    task->nextRunAt = now ? now : 1;
    return true;
}

bool runTaskIn(const std::string& name, uint64_t delayUS) {
    ScheduledTask* task = findTask(name);
    if (!task) return false;
    const uint64_t at = nowUS() + delayUS;
    task->nextRunAt = at ? at : 1;
    return true;
}

bool triggerTaskDelayed(const std::string& name, long long delayUS) {
    ScheduledTask* task = findTask(name);
    if (!task) return false;
    const uint64_t now = nowUS();
    if (delayUS >= 0) {
        task->lastRun = now + static_cast<uint64_t>(delayUS);
    } else {
        const uint64_t back = static_cast<uint64_t>(-delayUS);
        task->lastRun = (back < now) ? now - back : 0;
    }
    task->nextRunAt = 0;
    return true;
}

bool resetTask(const std::string& name) {
    ScheduledTask* task = findTask(name);
    if (!task) return false;
    task->lastRun = nowUS();
    task->nextRunAt = 0;
    return true;
}

bool setTaskInterval(const std::string& name, uint64_t newIntervalUS) {
    ScheduledTask* task = findTask(name);
    if (!task) return false;
    task->interval = newIntervalUS;
    task->lastRun = nowUS();       // first run after newIntervalUS has elapsed
    task->nextRunAt = 0;
    return true;
}

// ---------- Statistics ----------

void recordTaskRuntime(ScheduledTask* task, uint64_t runtimeUS) {
    if (!task) return;
    task->runCount++;
    task->totalRuntime += runtimeUS;
    if (runtimeUS < task->minRuntime) task->minRuntime = runtimeUS;
    if (runtimeUS > task->maxRuntime) task->maxRuntime = runtimeUS;
}

void resetSchedulerStatistics() {
    for (auto& task : scheduler) {
        task.runCount = 0;
        task.totalRuntime = 0;
        task.minRuntime = UINT64_MAX;
        task.maxRuntime = 0;
    }
}

double taskCpuPercent(const ScheduledTask& task, uint64_t uptimeUS) {
    if (uptimeUS == 0) return 0.0;
    return (static_cast<double>(task.totalRuntime) / static_cast<double>(uptimeUS)) * 100.0;
}

// ---------- Output ----------

void printSchedulerTable(Print& out) {
    const uint64_t uptime = nowUS();
    const uint32_t secs = static_cast<uint32_t>(uptime / 1000000ULL);

    out.printf("Scheduler: %u tasks, uptime %ud %02u:%02u:%02u\n",
               static_cast<unsigned>(scheduler.size()),
               static_cast<unsigned>(secs / 86400), static_cast<unsigned>((secs / 3600) % 24),
               static_cast<unsigned>((secs / 60) % 60), static_cast<unsigned>(secs % 60));
    out.printf("%-24s %12s %4s %9s %10s %10s %12s %8s\n",
               "Task", "Interval ms", "Mode", "Runs", "Min ms", "Max ms", "Total ms", "CPU %");
    out.println(F("------------------------ ------------ ---- --------- ---------- ---------- ------------ --------"));

    double totalCpu = 0.0;
    for (const auto& t : scheduler) {
        out.printf("%-24.24s %12.1f %4s ", t.name.c_str(), t.interval / 1000.0,
                   t.interval == 0 ? "off" : (t.mode == ACCURATE ? "A" : "R"));
        if (t.runtimeStatistics && t.runCount > 0) {
            const double cpu = taskCpuPercent(t, uptime);
            totalCpu += cpu;
            out.printf("%9" PRIu32 " %10.3f %10.3f %12.3f %8.4f\n",
                       t.runCount, t.minRuntime / 1000.0, t.maxRuntime / 1000.0, t.totalRuntime / 1000.0, cpu);
        } else {
            out.println(t.runtimeStatistics ? F("  (no data yet)") : F("  (statistics off)"));
        }
    }
    out.printf("Total CPU %% used by tasks: %.4f %%\n", totalCpu);
}

String schedulerHtmlTable() {
    const uint64_t uptime = nowUS();
    String html;
    html.reserve(256 + scheduler.size() * 160);

    html += F("<table><tr>"
              "<th>Name</th><th>Interval (ms)</th>"
              "<th>Run Count</th><th>Min (ms)</th><th>Max (ms)</th><th>Total (ms)</th><th>CPU %</th>"
              "</tr>");

    double totalCpu = 0.0;
    if (scheduler.empty()) {
        html += F("<tr><td colspan='7'><i>No scheduled tasks</i></td></tr>");
    }
    for (const auto& t : scheduler) {
        html += "<tr><td>" + String(t.name.c_str()) + "</td>";
        html += "<td>" + String(t.interval / 1000.0, 1) + "</td>";
        if (t.runtimeStatistics && t.runCount > 0) {
            const double cpu = taskCpuPercent(t, uptime);
            totalCpu += cpu;
            html += "<td>" + String(t.runCount) + "</td>";
            html += "<td>" + String(t.minRuntime / 1000.0, 3) + "</td>";
            html += "<td>" + String(t.maxRuntime / 1000.0, 3) + "</td>";
            html += "<td>" + String(t.totalRuntime / 1000.0, 3) + "</td>";
            html += "<td>" + String(cpu, 4) + "</td>";
        } else {
            html += F("<td colspan='5'><i>Profiling off or no data yet</i></td>");
        }
        html += "</tr>";
    }
    html += F("</table>");
    html += "<div class='info'>Total CPU% used with tasks: " + String(totalCpu, 4) + " %</div>";
    return html;
}

void reportSchedulerState(const SchedulerLineWriter& writeLine) {
    if (!writeLine) return;
    const uint64_t uptime = nowUS();
    uint64_t totalCpuX10000 = 0;
    char line[192];

    snprintf(line, sizeof(line), "BEGIN,UPUS=%" PRIu64 ",TASKS=%u", uptime, static_cast<unsigned>(scheduler.size()));
    writeLine(line);

    for (const auto& t : scheduler) {
        int used = snprintf(line, sizeof(line), "NAME=%s,INTUS=%" PRIu64 ",MODE=%s,RUN=%" PRIu32 ",",
                            t.name.c_str(), t.interval, t.mode == ACCURATE ? "A" : "R", t.runCount);
        if (used < 0 || used >= static_cast<int>(sizeof(line))) used = sizeof(line) - 1;
        if (t.runtimeStatistics && t.runCount > 0) {
            const uint64_t cpuX10000 = uptime > 0 ? (t.totalRuntime * 1000000ULL) / uptime : 0;
            totalCpuX10000 += cpuX10000;
            snprintf(line + used, sizeof(line) - used,
                     "MINUS=%" PRIu64 ",MAXUS=%" PRIu64 ",TOTUS=%" PRIu64 ",CPUX10000=%" PRIu64,
                     t.minRuntime, t.maxRuntime, t.totalRuntime, cpuX10000);
        } else {
            snprintf(line + used, sizeof(line) - used, "STATS=OFF");
        }
        writeLine(line);
    }

    snprintf(line, sizeof(line), "END,TCPUX10000=%" PRIu64, totalCpuX10000);
    writeLine(line);
}
