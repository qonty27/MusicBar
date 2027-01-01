#pragma once
#include <future>
#include <vector>
#include <algorithm>
#include <chrono>
#include "safety.h"

namespace musicbar {
// Only the controller thread modifies this list.
inline std::vector<std::future<void>> workers;

template <class F> void runWorker(F task) {
    if (mb::stopping)
        return;
    std::erase_if(workers, [](auto& job) {
        return job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    });
    workers.emplace_back(std::async(std::launch::async, std::move(task)));
}

struct Apartment {
    Apartment() {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    }

    ~Apartment() {
        winrt::uninit_apartment();
    }
};
}
