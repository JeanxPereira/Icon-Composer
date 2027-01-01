#include "Editor/Pictures.h"

#include <utility>

namespace IconComposer {

std::shared_ptr<const Glassier::Image> ToImage(const IconPicture& picture) {
    auto image = std::make_shared<Glassier::Image>(Glassier::Image::Make(picture.side, picture.side));
    for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
        const float alpha = static_cast<float>(picture.rgba[i + 3]) / 255.0f;
        for (std::size_t channel = 0; channel < 3; ++channel) image->rgba[i + channel] = static_cast<float>(picture.rgba[i + channel]) / 255.0f * alpha;
        image->rgba[i + 3] = alpha;
    }
    return image;
}

Pictures::Pictures() : thread_([this] { Run(); }) {}

Pictures::~Pictures() {
    {
        const std::lock_guard lock(mutex_);
        ending_ = true;
    }
    work_.notify_all();
    thread_.join();
}

void Pictures::WhenReady(std::function<void()> told) {
    const std::lock_guard lock(mutex_);
    ready_ = std::move(told);
}

Pictures::Place Pictures::Ask(const std::string& name, std::uint64_t version, const Asked& asked, const std::function<std::shared_ptr<const IconDocument>()>& document, double outline) {
    const std::lock_guard lock(mutex_);
    Place& place = places_[name];
    if (place.version != version || place.asked != asked) {
        place.version = version, place.asked = asked;
        place.wanted = Request{document(), version, asked, outline};
        work_.notify_one();
    }
    return place;
}

std::shared_ptr<const Glassier::Image> Pictures::Of(const std::string& place, const IconDocument& document, std::uint64_t version, const Asked& asked) {
    return Ask(place, version, asked, [&] {
        if (!document_ || version_ != version) document_ = std::make_shared<const IconDocument>(document), version_ = version;
        return document_;
    }).image;
}

std::shared_ptr<const Glassier::Image> Pictures::OfAsset(const std::string& name, const Picture& bytes, int side) {
    Asked asked;
    asked.side = side, asked.mode = RenderMode::Disabled, asked.whole = true;
    // The bytes are never changed: where they are names them.
    return Ask("~" + name, reinterpret_cast<std::uintptr_t>(bytes.get()), asked, [&] { return std::make_shared<const IconDocument>(AssetAlone(name, bytes)); }).image;
}

AssetArt Pictures::ArtOfAsset(const std::string& name, const Picture& bytes, double shown) {
    Asked asked;
    asked.side = OutlineSide / 2, asked.mode = RenderMode::Disabled, asked.whole = true;
    const double scale = OutlineScale(bytes, shown);
    return {Ask("^" + name + "^" + std::to_string(scale), reinterpret_cast<std::uintptr_t>(bytes.get()), asked, [&] { return std::make_shared<const IconDocument>(AssetAlone(name, bytes, scale)); }).image, 1024.0 / scale};
}

std::shared_ptr<const Outline> Pictures::OutlineOfAsset(const std::string& name, const Picture& bytes, double shown) {
    Asked asked;
    asked.side = OutlineSide, asked.mode = RenderMode::Disabled, asked.whole = true;
    const double scale = OutlineScale(bytes, shown);
    const std::uint64_t version = reinterpret_cast<std::uintptr_t>(bytes.get());
    const std::string place = "|" + name + "|";
    if (std::shared_ptr<const Outline> made = Ask(place + std::to_string(scale), version, asked, [&] { return std::make_shared<const IconDocument>(AssetAlone(name, bytes, 0.5 * scale)); }, scale).outline) return made;
    // Until it is there, the one of another scale.
    const std::lock_guard lock(mutex_);
    for (auto each = places_.lower_bound(place); each != places_.end() && each->first.starts_with(place); ++each)
        if (each->second.outline && each->second.version == version) return each->second.outline;
    return nullptr;
}

std::string Pictures::ErrorOf(const std::string& place) const {
    const std::lock_guard lock(mutex_);
    const auto held = places_.find(place);
    return held != places_.end() ? held->second.error : std::string();
}

bool Pictures::Settled() const {
    const std::lock_guard lock(mutex_);
    if (drawing_) return false;
    for (const auto& [name, place] : places_)
        if (place.wanted) return false;
    return true;
}

void Pictures::Run() {
    std::unique_ptr<IconDrawer> drawer;   // made here: it has a device
    std::unique_lock lock(mutex_);
    while (true) {
        auto next = places_.end();
        work_.wait(lock, [&] {
            if (ending_) return true;
            for (next = places_.begin(); next != places_.end() && !next->second.wanted; ++next) {}
            return next != places_.end();
        });
        if (ending_) return;
        const std::string name = next->first;
        const Request request = *std::exchange(next->second.wanted, std::nullopt);
        drawing_ = true;
        lock.unlock();
        if (!drawer) drawer = std::make_unique<IconDrawer>();
        const IconPicture picture = drawer->Draw(*request.document, request.asked);
        const std::shared_ptr<const Glassier::Image> image = picture.error.empty() && request.outline == 0.0 ? ToImage(picture) : nullptr;
        const std::shared_ptr<const Outline> outline = picture.error.empty() && request.outline != 0.0 ? std::make_shared<const Outline>(OutlineOf(picture, request.outline)) : nullptr;
        lock.lock();
        drawing_ = false;
        Place& place = places_[name];
        if (image) place.image = image;
        if (outline) place.outline = outline;
        place.error = picture.error;
        const std::function<void()> told = ready_;
        lock.unlock();
        if (told) told();
        lock.lock();
    }
}

} // namespace IconComposer
