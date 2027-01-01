#pragma once
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>

namespace mb {
inline std::atomic_bool stopping{false};

inline bool diskPath(std::wstring_view path) {
    if (path.size() < 4 || path.size() > 32766 || path[1] != L':' || path[2] != L'\\')
        return false;
    auto d = path[0];
    return ((d >= L'A' && d <= L'Z') || (d >= L'a' && d <= L'z')) &&
           path.find_first_of(L":/\"*?<>|", 2) == path.npos && path.find(L'\0') == path.npos;
}

inline bool fits(size_t used, size_t next, size_t limit) {
    return used <= limit && next <= limit - used;
}

// The posted message is only a wake-up. Its parameters never own data.
template <class T> class Inbox {
    std::mutex lock;
    std::deque<std::unique_ptr<T>> queue;
    bool closed = false;
    std::atomic_uint deferred{0};

  public:
    template <class Notify> bool post(std::unique_ptr<T> value, Notify notify) {
        std::lock_guard guard(lock);
        if (closed || !value)
            return false;
        queue.push_back(std::move(value));
        if (notify())
            return true;
        queue.pop_back();
        return false;
    }

    // One missing wakeup per retained reply. Never run UI code under lock.
    template <class Notify> bool postOrDefer(std::unique_ptr<T> value, Notify notify) {
        return post(std::move(value), [&] {
            if (!notify())
                ++deferred;
            return true;
        });
    }

    unsigned takeDeferred() {
        return deferred.load() == 0 ? 0 : deferred.exchange(0);
    }

    std::unique_ptr<T> take() {
        std::lock_guard guard(lock);
        if (queue.empty())
            return {};
        auto item = std::move(queue.front());
        queue.pop_front();
        return item;
    }

    void close() {
        std::lock_guard guard(lock);
        closed = true;
        queue.clear();
        deferred = 0;
    }
};
}
