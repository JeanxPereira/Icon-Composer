#pragma once

// The pictures the canvas can have behind the icon: Icon Composer's own, read from its bundle, then the ones the person has added, which are kept in
// their own folder.

#include <Glassier/Types.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace IconComposer {

class Backgrounds {
public:
    struct Entry {
        std::filesystem::path file;
        bool own = false;                                   // the person's
        std::shared_ptr<const Glassier::Image> thumbnail;   // null until it is read
        bool operator==(const Entry&) const = default;
    };

    Backgrounds(std::filesystem::path system, std::filesystem::path own);

    std::vector<Entry> All() const;
    // The picture whole; null when it cannot be read.
    std::shared_ptr<const Glassier::Image> Read(const std::filesystem::path& file) const;
    // Keeps a copy of a picture and says where; empty when it could not.
    std::filesystem::path Add(const std::filesystem::path& file);
    // Takes one of the person's away.
    void Remove(const std::filesystem::path& file);

    void WhenReady(std::function<void()> told);   // a thumbnail is there; told on a thread of its own

private:
    void Look();

    std::filesystem::path system_, own_;
    mutable std::mutex mutex_;
    std::vector<Entry> entries_;
    std::function<void()> ready_;
    std::jthread thread_;
};

} // namespace IconComposer
