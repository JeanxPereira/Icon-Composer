#include "Editor/Backgrounds.h"

#include <Glassier/Platform/ImageIo.h>

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

namespace IconComposer {

namespace fs = std::filesystem;

namespace {

constexpr int kThumbnailPixels = 72 * 2;
constexpr int kMostPixels = 2560;   // a picture takes sixteen bytes a pixel

std::vector<fs::path> PicturesOf(const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code failed;
    for (fs::directory_iterator at(folder, failed), end; !failed && at != end; at.increment(failed))
        if (at->is_regular_file(failed)) files.push_back(at->path());
    std::ranges::sort(files);
    return files;
}

// The middle of a picture, as large as its shorter side.
Glassier::Image SquareOf(const Glassier::Image& image) {
    const int side = std::min(image.width, image.height), left = (image.width - side) / 2, top = (image.height - side) / 2;
    Glassier::Image square = Glassier::Image::Make(side, side);
    for (int y = 0; y < side; ++y)
        std::copy_n(image.rgba.begin() + 4 * (static_cast<std::ptrdiff_t>(top + y) * image.width + left), 4 * side, square.rgba.begin() + 4 * static_cast<std::ptrdiff_t>(y) * side);
    return square;
}

} // namespace

Backgrounds::Backgrounds(fs::path system, fs::path own) : system_(std::move(system)), own_(std::move(own)) { Look(); }

void Backgrounds::Look() {
    std::vector<Entry> entries;
    for (fs::path& file : PicturesOf(system_)) entries.push_back({std::move(file), false, nullptr});
    for (fs::path& file : PicturesOf(own_)) entries.push_back({std::move(file), true, nullptr});
    {
        const std::lock_guard held(mutex_);
        for (Entry& entry : entries)
            if (const auto known = std::ranges::find(entries_, entry.file, &Entry::file); known != entries_.end()) entry.thumbnail = known->thumbnail;
        entries_ = entries;
    }
    thread_ = std::jthread([this, entries = std::move(entries)](const std::stop_token& stop) {
        for (const Entry& entry : entries) {
            if (stop.stop_requested()) return;
            if (entry.thumbnail) continue;
            // Twice as large as needed along the longer side, so that the shorter one has enough.
            const Glassier::Image image = Glassier::LoadImageFile(entry.file.wstring(), kThumbnailPixels * 2, nullptr);
            if (image.width == 0 || image.height == 0) continue;
            const auto thumbnail = std::make_shared<const Glassier::Image>(SquareOf(image));
            std::function<void()> told;
            {
                const std::lock_guard held(mutex_);
                if (const auto at = std::ranges::find(entries_, entry.file, &Entry::file); at != entries_.end()) at->thumbnail = thumbnail;
                told = ready_;
            }
            if (told) told();
        }
    });
}

std::vector<Backgrounds::Entry> Backgrounds::All() const {
    const std::lock_guard held(mutex_);
    return entries_;
}

std::shared_ptr<const Glassier::Image> Backgrounds::Read(const fs::path& file) const {
    auto image = std::make_shared<Glassier::Image>(Glassier::LoadImageFile(file.wstring(), kMostPixels, nullptr));
    return image->width > 0 ? image : nullptr;
}

fs::path Backgrounds::Add(const fs::path& file) {
    if (!Read(file)) return {};
    std::error_code failed;
    fs::create_directories(own_, failed);
    fs::path kept = own_ / file.filename();
    for (int next = 2; fs::exists(kept, failed); ++next) kept = own_ / (file.stem().wstring() + L" " + std::to_wstring(next) + file.extension().wstring());
    if (!fs::copy_file(file, kept, failed)) return {};
    Look();
    return kept;
}

void Backgrounds::Remove(const fs::path& file) {
    const std::vector<Entry> all = All();
    const auto at = std::ranges::find(all, file, &Entry::file);
    if (at == all.end() || !at->own) return;
    std::error_code failed;
    fs::remove(file, failed);
    Look();
}

void Backgrounds::WhenReady(std::function<void()> told) {
    const std::lock_guard held(mutex_);
    ready_ = std::move(told);
}

} // namespace IconComposer
