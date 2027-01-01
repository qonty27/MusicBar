#pragma once
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace ynison {
// One reader per socket. Disarming waits for any timeout callback to finish
// so a previous deadline cannot shut down the next receive.
class ReadWatch {
    std::mutex mutex;
    std::condition_variable wake;
    bool closing = false, armed = false;
    std::uint64_t deadline = 0;
    std::jthread worker;

  public:
    explicit ReadWatch(std::function<bool(std::uint64_t)> expire)
        : worker([this, expire = std::move(expire)] {
              std::unique_lock lock(mutex);
              while (!closing) {
                  if (!armed)
                      wake.wait(lock);
                  else if (expire(deadline))
                      armed = false;
                  else
                      wake.wait_for(lock, std::chrono::milliseconds(100));
              }
          }) {}

    ~ReadWatch() {
        {
            std::lock_guard lock(mutex);
            closing = true;
        }
        wake.notify_one();
        // worker is destroyed first and joins before mutex and wake are released.
    }

    class Scope {
        ReadWatch& watch;

      public:
        Scope(ReadWatch& w, std::uint64_t until) : watch(w) {
            std::lock_guard lock(w.mutex);
            w.deadline = until;
            w.armed = true;
            w.wake.notify_one();
        }

        Scope(const Scope&) = delete;

        ~Scope() {
            std::lock_guard lock(watch.mutex);
            watch.armed = false;
            watch.wake.notify_one();
        }
    };
};
}
