#pragma once
#include <cstdint>
#include <atomic>
#include "time_utils.h"
#ifdef ARDUINO
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

namespace aquarium {

// v43.9.1 Safe RAII Mutex Guard, Bounded Background-Task Wait & Storage Maintenance Coordinator (B07, B18).
// Guarantees:
// 1. Critical section executes ONLY if lock acquisition genuinely succeeded.
// 2. Unlock runs ONLY when this guard actually acquired the lock (never releases an unowned mutex!).
// 3. Safe on null mutex handles (degrades cleanly with ownsLock() == false).
// 4. Storage maintenance NEVER unmounts FFat if any reader/writer or background task failed to drain within timeout.

template <typename LockT>
class ScopedLock {
public:
    ScopedLock(LockT *lock, uint32_t timeoutMs) : lockPtr(lock), acquired(false) {
        if (lockPtr && lockPtr->valid()) {
            acquired = lockPtr->tryLock(timeoutMs);
        }
    }
    ~ScopedLock() {
        if (acquired && lockPtr) {
            lockPtr->unlock();
        }
    }
    ScopedLock(const ScopedLock &) = delete;
    ScopedLock &operator=(const ScopedLock &) = delete;
    ScopedLock(ScopedLock &&) = delete;
    ScopedLock &operator=(ScopedLock &&) = delete;

    bool ownsLock() const { return acquired; }
    explicit operator bool() const { return acquired; }

    void releaseEarly() {
        if (acquired && lockPtr) {
            lockPtr->unlock();
            acquired = false;
        }
    }

private:
    LockT *lockPtr;
    bool acquired;
};

// Wrap-safe bounded wait for an atomic running flag to clear (never called while holding a mutex!).
template <typename NowMsFn, typename YieldFn>
inline bool waitForAtomicFlagClear(const std::atomic<bool> &runningFlag, uint32_t timeoutMs,
                                   NowMsFn nowMsFn, YieldFn yieldFn) {
    if (!runningFlag.load(std::memory_order_acquire)) return true;
    const uint32_t startMs = nowMsFn();
    while (runningFlag.load(std::memory_order_acquire)) {
        if (elapsedMs(nowMsFn(), startMs, timeoutMs)) {
            return !runningFlag.load(std::memory_order_acquire);
        }
        yieldFn();
    }
    return true;
}

// B18: Lock-free storage maintenance & active-user coordinator.
// Prevents unmounting FFat while ANY active reader/writer or background task still holds file handles,
// AND blocks new storage tasks from launching while maintenance is requested or active!
class StorageMaintenanceCoordinator {
public:
    bool tryEnterUser() {
        if (maintRequested.load(std::memory_order_acquire) || maintActive.load(std::memory_order_acquire)) {
            return false;
        }
        activeUsers.fetch_add(1u, std::memory_order_acq_rel);
        // Double-check after incrementing to close the check-then-enter race window!
        if (maintRequested.load(std::memory_order_acquire) || maintActive.load(std::memory_order_acquire)) {
            activeUsers.fetch_sub(1u, std::memory_order_acq_rel);
            return false;
        }
        return true;
    }

    void leaveUser() {
        const uint32_t prev = activeUsers.fetch_sub(1u, std::memory_order_acq_rel);
        if (prev == 0u) {
            // Defensive clamp against accidental unmatched leave (should never happen with RAII lease)
            activeUsers.fetch_add(1u, std::memory_order_acq_rel);
        }
    }

    template <typename RequestStopFn, typename BgBusyFn, typename NowMsFn, typename YieldFn>
    bool beginMaintenance(uint32_t timeoutMs, RequestStopFn requestStopFn, BgBusyFn bgBusyFn,
                          NowMsFn nowMsFn, YieldFn yieldFn) {
        bool expected = false;
        if (!maintRequested.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false; // Another maintenance operation is already in progress
        }
        requestStopFn();
        const uint32_t startMs = nowMsFn();
        while (activeUsers.load(std::memory_order_acquire) > 0u || bgBusyFn()) {
            if (elapsedMs(nowMsFn(), startMs, timeoutMs)) {
                if (activeUsers.load(std::memory_order_acquire) > 0u || bgBusyFn()) {
                    ++timeoutCount;
                    maintRequested.store(false, std::memory_order_release);
                    return false; // TIMED OUT -> caller MUST NOT unmount FFat!
                }
                break;
            }
            yieldFn();
        }
        maintActive.store(true, std::memory_order_release);
        return true;
    }

    void endMaintenance() {
        maintActive.store(false, std::memory_order_release);
        maintRequested.store(false, std::memory_order_release);
    }

    bool isMaintenanceRequestedOrActive() const {
        return maintRequested.load(std::memory_order_acquire) || maintActive.load(std::memory_order_acquire);
    }
    bool isMaintenanceActive() const { return maintActive.load(std::memory_order_acquire); }
    uint32_t activeUserCount() const { return activeUsers.load(std::memory_order_acquire); }
    uint32_t maintenanceTimeouts() const { return timeoutCount.load(std::memory_order_acquire); }

private:
    std::atomic<bool> maintRequested{false};
    std::atomic<bool> maintActive{false};
    std::atomic<uint32_t> activeUsers{0u};
    std::atomic<uint32_t> timeoutCount{0u};
};

class StorageAccessLease {
public:
    explicit StorageAccessLease(StorageMaintenanceCoordinator *coord)
        : coordPtr(coord), acquired(coord ? coord->tryEnterUser() : true) {}
    ~StorageAccessLease() {
        if (acquired && coordPtr) coordPtr->leaveUser();
    }
    StorageAccessLease(const StorageAccessLease &) = delete;
    StorageAccessLease &operator=(const StorageAccessLease &) = delete;

    bool ownsLease() const { return acquired; }
    explicit operator bool() const { return acquired; }

    void releaseEarly() {
        if (acquired && coordPtr) {
            coordPtr->leaveUser();
            acquired = false;
        }
    }

private:
    StorageMaintenanceCoordinator *coordPtr;
    bool acquired;
};

#ifdef ARDUINO
class FreeRtosMutex {
public:
    FreeRtosMutex() = default;
    ~FreeRtosMutex() { destroy(); }
    FreeRtosMutex(const FreeRtosMutex &) = delete;
    FreeRtosMutex &operator=(const FreeRtosMutex &) = delete;

    bool create() {
        if (handle) return true;
        handle = xSemaphoreCreateMutex();
        return handle != nullptr;
    }

    void destroy() {
        if (handle) {
            vSemaphoreDelete(handle);
            handle = nullptr;
        }
    }

    bool valid() const { return handle != nullptr; }

    bool tryLock(uint32_t timeoutMs) {
        if (!handle) return false;
        return xSemaphoreTake(handle, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
    }

    void unlock() {
        if (handle) {
            xSemaphoreGive(handle);
        }
    }

private:
    SemaphoreHandle_t handle = nullptr;
};

using FreeRtosScopedMutex = ScopedLock<FreeRtosMutex>;
#endif

} // namespace aquarium
