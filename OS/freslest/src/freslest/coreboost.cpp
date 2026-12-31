#include "coreboost.h"
#include <algorithm>
#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/idf_additions.h>

namespace boost {
namespace {
TaskHandle_t worker = nullptr, ui = nullptr;
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
Sample published;
MemoryCheckpoint checkpoints[checkpointCount]{};
std::atomic<Mode> choice{Mode::Automatic}, current{Mode::Balanced};
std::atomic<Work> foreground{Work::Idle};
std::atomic<bool> enabled{true}, watching{false}, clockFault{false};
std::atomic<uint32_t> heartbeat{0};
TaskStatus_t *taskList = nullptr;
unsigned taskCount = 0;

Pool readPool(uint32_t caps) {
    multi_heap_info_t info{};
    heap_caps_get_info(&info, caps);
    return {uint32_t(heap_caps_get_total_size(caps)), uint32_t(info.total_free_bytes),
            uint32_t(info.largest_free_block), uint32_t(info.minimum_free_bytes)};
}
// The existing worker is the sole writer. Do not schedule another timer,
// retain task handles or walk the external heap continuously in the background.
void checkpoint(uint64_t now, const Sample &s) {
    static unsigned next;
    if (next >= checkpointCount) return;
    const uint64_t due = uint64_t(checkpointHours[next]) * 3600000000ULL;
    if (now < due) return;
    if (now - due < 60000000ULL) {
        const auto &i = s.internal;
        const auto e = s.external.total ? s.external : readPool(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        MemoryCheckpoint item{uint16_t(now/60000000ULL),
            {uint16_t(i.free/1024), uint16_t(i.minimum/1024), uint16_t(i.largest/1024)},
            {uint16_t(e.free/1024), uint16_t(e.minimum/1024), uint16_t(e.largest/1024)}};
        portENTER_CRITICAL(&guard);
        checkpoints[next] = item;
        portEXIT_CRITICAL(&guard);
    }
    ++next;
}
uint64_t runtime(TaskHandle_t handle) {
    TaskStatus_t status{};
    vTaskGetInfo(handle, &status, pdFALSE, eReady);
    return status.ulRunTimeCounter;
}
void run(void *) {
    Policy policy;
    Sample s;
    uint64_t previous = 0, previousIdle[2]{}, previousSelf = 0;
    for (;;) {
        const uint64_t now = esp_timer_get_time();
        const uint32_t ms = millis();
        const bool observe = watching.load();
        const auto selected = choice.load();
        if (!previous || now - previous >= 250000) {
            const uint64_t elapsed = now - previous;
            s.windowUs = previous ? uint32_t(elapsed) : 0;
            for (int core = 0; core < 2; ++core) {
                uint64_t idle = ulTaskGetIdleRunTimeCounterForCore(core);
                s.cpu[core] = previous ? busyPercent(idle - previousIdle[core], elapsed) : -1;
                previousIdle[core] = idle;
            }
            // NULL identifies this task even during its first activation.
            uint64_t self = runtime(nullptr);
            s.serviceUs = previous ? uint32_t(self - previousSelf) : 0;
            previousSelf = self;
            previous = now;
            s.internal = readPool(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
            s.stackFree = uxTaskGetStackHighWaterMark(nullptr);
            s.critical = s.internal.free < 16384 || s.internal.largest < 8192 || s.stackFree < 512;
            if (observe) {
                s.external = readPool(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                s.heap = readPool(MALLOC_CAP_8BIT);
            } else { s.external={}; s.heap={}; }
            checkpoint(now, s);
            ++s.sequence;
            s.at = ms;
            portENTER_CRITICAL(&guard);
            published = s;
            portEXIT_CRITICAL(&guard);
        }
        heartbeat.store(ms);
        const int load = s.cpu[0] < 0 || s.cpu[1] < 0 ? -1 : std::max(s.cpu[0], s.cpu[1]);
        current.store(policy.update(selected, foreground.load(), load, ms, s.critical || clockFault.load()));
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(observe ? 1000 : selected == Mode::Automatic ? 4000 : 10000));
    }
}
void wake() { if (worker) xTaskNotifyGive(worker); }
}
const char *name(Mode mode) {
    static const char *const names[] = {"Eco", "Balanced", "Performance", "Game Boost", "Automatic"};
    return names[unsigned(decode(unsigned(mode)))];
}
void begin() {
#if CONFIG_FRESLEST_COREBOOST
    if (worker) return;
    ui = xTaskGetCurrentTaskHandle();
    heartbeat.store(millis());
    if (xTaskCreate(run, "CoreBoost", ServiceStack, nullptr, tskIDLE_PRIORITY + 1, &worker) != pdPASS)
        Serial.println("CoreBoost unavailable. Using standard OS timing.");
#endif
}
void context(Work work, bool monitor) {
    const bool changed = foreground.exchange(work) != work;
    if (watching.exchange(monitor) != monitor || changed) wake();
}
void setMode(Mode mode) {
    if (choice.exchange(decode(unsigned(mode))) != mode) wake();
}
Mode selected() { return choice.load(); }
bool active() { return worker != nullptr && enabled.load(); }
bool enabledProfile(){return enabled.load();}
void enableProfile(bool value){enabled.store(value);applyClock(false);wake();}
bool healthy(uint32_t now) { return active() && now - heartbeat.load() < 22000 && !clockFault.load(); }
Mode effective() { return healthy(millis()) ? current.load() : Mode::Balanced; }
MemoryCheckpoint memoryCheckpoint(unsigned index) {
    if (index >= checkpointCount) return {};
    portENTER_CRITICAL(&guard);
    const auto item = checkpoints[index];
    portEXIT_CRITICAL(&guard);
    return item;
}
Sample sample() {
    portENTER_CRITICAL(&guard);
    Sample s = published;
    portEXIT_CRITICAL(&guard);
    return s;
}
void diagnostics() {
    const auto s=sample();
    Serial.printf("CoreBoost sample %u: mode=%s effective=%s core0=%d core1=%d MHz=%u "
                  "internal_free=%u internal_largest=%u worker_us=%u window_us=%u stack_min_free=%u\n",
                  unsigned(s.sequence),name(selected()),name(effective()),s.cpu[0],s.cpu[1],
                  unsigned(getCpuFrequencyMhz()),unsigned(s.internal.free),unsigned(s.internal.largest),
                  unsigned(s.serviceUs),unsigned(s.windowUs),unsigned(s.stackFree));
}
void applyClock(bool quietLcd) {
    // Both PLL configurations retain the 80 MHz APB. Keep the boot clock for scanout,
    // host/device USB, radios, games and I/O. Only the foreground owns transitions.
    static unsigned applied = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    const unsigned desired = quietLcd && effective() == Mode::Eco ? 160 : CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    if (desired == applied) return;
    if (setCpuFrequencyMhz(desired)) applied = desired;
    else {
        clockFault.store(true);
        setCpuFrequencyMhz(CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ);
        applied = getCpuFrequencyMhz();
        wake();
    }
}
unsigned sensorInterval() {
    Mode mode = effective();
    return mode == Mode::Game || mode == Mode::Eco ? 5000 : 2100;
}
unsigned ioBlock() {
    if (!active()) return 4096;
    Mode mode = effective();
    return mode == Mode::Eco || mode == Mode::Game ? 1024 : mode == Mode::Performance ? 4096 : 2048;
}
int ioCore() {
    const auto s=sample();
    if (!healthy(millis()) || s.cpu[0]<0 || s.cpu[1]<0) return 0;
    return s.cpu[0] > s.cpu[1]+15 ? 1 : 0;
}
bool ioHeadroom(unsigned stackBytes) {
    if (!active()) return true;
    constexpr unsigned caps=MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    unsigned reserve=effective()==Mode::Game?24576:8192;
    return heap_caps_get_largest_free_block(caps)>=stackBytes+512 &&
           heap_caps_get_free_size(caps)>=stackBytes+reserve;
}
unsigned uiInterval() {
    return active() && foreground.load() == Work::Idle && effective() == Mode::Eco ? 32 : 16;
}
void releaseTasks() {
    heap_caps_free(taskList);
    taskList = nullptr;
    taskCount = 0;
}
unsigned captureTasks() {
    releaseTasks();
    const unsigned count = uxTaskGetNumberOfTasks() + 4;
    taskList = static_cast<TaskStatus_t *>(heap_caps_calloc(count, sizeof(*taskList), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (taskList) taskCount = uxTaskGetSystemState(taskList, count, nullptr);
    return taskCount;
}
TaskRow task(unsigned index) {
    if (index >= taskCount) return {};
    const auto &s = taskList[index];
    static const char *const states[] = {"Run", "Ready", "Wait", "Susp", "Done", "?"};
    // A transient task may be deleted after capture. Do not dereference its handle or name.
    const char *label = s.xHandle == worker ? "CoreBoost" : s.xHandle == ui ? "Desktop" :
        s.xHandle == xTaskGetIdleTaskHandleForCore(0) ? "Idle0" :
        s.xHandle == xTaskGetIdleTaskHandleForCore(1) ? "Idle1" : "Task";
    return {unsigned(s.xTaskNumber), unsigned(s.uxCurrentPriority), unsigned(s.usStackHighWaterMark),
            s.xCoreID < 2 ? int(s.xCoreID) : -1, s.ulRunTimeCounter,
            states[std::min(unsigned(s.eCurrentState), 5u)], label};
}
}
