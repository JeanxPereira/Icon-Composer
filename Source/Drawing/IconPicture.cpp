// Over the renderer of the program before this one (Previous/), until Glassier draws an icon's document itself. Nothing else names it.
#include "Drawing/IconPicture.h"

#include "Source/IconComposerFoundation/IconBundle.h"
#include "Source/RenderBox/Device.h"
#include "Source/RenderBox/IconRenderer.h"
#include "Source/RenderBox/Mono.h"
#include "Source/RenderBox/RenderCache.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <thread>

namespace IconComposer {

namespace {

namespace fs = std::filesystem;

constexpr double kBackdropScale = 0.5;   // pixels of what is behind for one of the icon

// Every layer without its glass.
void WithoutGlass(IconDocument& document) {
    for (Member& group : document.icon.children) {
        for (Member& layer : group.children) {
            layer.properties.Erase("glass-specializations");
            layer.properties.Set("glass", Written(false));
        }
    }
}

// The spectrum the tint is chosen in, and the colour at a place of it.
rb::IconRenderOptions::TintRecolour TintAt(double position, double alpha) {
    static constexpr double kStops[7][3] = {{255, 14, 0}, {255, 155, 0}, {255, 212, 0}, {0, 215, 33}, {0, 7, 255}, {161, 0, 242}, {255, 14, 0}};
    const double at = std::clamp(position, 0.0, 1.0) * 6.0;
    const int from = std::min(5, static_cast<int>(at));
    const auto mix = [&](int channel) { return std::lerp(kStops[from][channel], kStops[from + 1][channel], at - from) / 255.0; };
    return {mix(0), mix(1), mix(2), alpha};
}

std::optional<rb::MonoLook> LookOf(const Asked& asked) {
    rb::MonoLook look;
    switch (asked.rendition) {
        case Rendition::LightColor:
        case Rendition::DarkColor: return std::nullopt;
        case Rendition::LightTint: look.kind = rb::MonoLook::Kind::TintedLight; break;
        case Rendition::DarkTint: look.kind = rb::MonoLook::Kind::TintedDark, look.tint = TintAt(asked.tintPosition, asked.tintAlpha); break;
        case Rendition::LightClear: look.kind = rb::MonoLook::Kind::ClearLight; break;
        case Rendition::DarkClear: look.kind = rb::MonoLook::Kind::ClearDark; break;
    }
    look.squareSide = std::round(asked.side * kBackdropScale);
    return look;
}

rb::ClearBackdrop Behind(const Asked& asked) {
    rb::ClearBackdrop behind;
    behind.width = behind.height = static_cast<std::uint32_t>(std::max(1.0, std::round(asked.side * kBackdropScale)));
    behind.pixelsPerPoint = kBackdropScale;
    behind.rgba.resize(std::size_t{behind.width} * behind.height * 4, 255);
    for (std::size_t i = 0; i < behind.rgba.size(); ++i)
        if (i % 4 != 3) behind.rgba[i] = static_cast<std::uint8_t>(std::lround(std::clamp(asked.behind[i % 4], 0.0f, 1.0f) * 255.0f));
    return behind;
}

} // namespace

Appearance AppearanceOf(Rendition rendition) {
    switch (rendition) {
        case Rendition::LightColor: return Appearance::Light;
        case Rendition::DarkColor: return Appearance::Dark;
        case Rendition::LightTint:
        case Rendition::DarkTint:
        case Rendition::LightClear:
        case Rendition::DarkClear: return Appearance::Tinted;
    }
    return Appearance::Base;
}

// The old renderer reads the pictures from a folder: one of this drawer's own, in the temporary files.
struct IconDrawer::Impl {
    rb::Result<rb::Device> device = rb::Device::create(rb::DeviceOptions{.validation = false});
    rb::RenderCache cache;
    fs::path folder;
    std::map<std::string, Picture> written;

    Impl() {
        static std::atomic<int> count = 0;
        folder = fs::temp_directory_path() / ("IconComposer-" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + "-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + "-" + std::to_string(count++));
    }
    ~Impl() {
        std::error_code ignored;
        for (const auto& [name, picture] : written) fs::remove(folder / "Assets" / fs::path(std::u8string(name.begin(), name.end())), ignored);
        fs::remove(folder / "icon.json", ignored);
        fs::remove(folder / "Assets", ignored);
        fs::remove(folder, ignored);
    }
};

IconDrawer::IconDrawer() : impl_(std::make_unique<Impl>()) {}
IconDrawer::~IconDrawer() = default;

IconPicture IconDrawer::Draw(const IconDocument& document, const Asked& asked) {
    IconPicture made;
    if (!impl_->device) return made.error = impl_->device.error(), made;
    IconDocument drawn = document;
    if (asked.mode == RenderMode::Disabled) WithoutGlass(drawn);
    if (!drawn.Save(impl_->folder, &made.error)) return made;
    for (const std::string& name : drawn.UsedPictures())
        if (const auto held = drawn.assets.find(name); held != drawn.assets.end()) impl_->written[name] = held->second;
    const std::optional<icf::IconBundle> bundle = icf::IconBundle::open(impl_->folder);
    if (!bundle) return made.error = "The document could not be drawn", made;

    rb::IconRenderOptions options;
    options.size = static_cast<std::uint32_t>(asked.side);
    options.subdivisions = std::clamp(static_cast<int>(std::lround(16.0 * asked.side / 512.0)), 16, 256);
    options.context.appearance = static_cast<icf::Appearance>(AppearanceOf(asked.rendition));   // the same names in the same order
    options.context.idiom = static_cast<icf::Idiom>(asked.platform);
    options.generation = asked.mode == RenderMode::Generation26 ? rb::DesignGeneration::G26 : rb::DesignGeneration::G27;
    options.cache = &impl_->cache;
    const std::optional<rb::MonoLook> look = LookOf(asked);
    if (look) rb::prepareMono(options, *look);
    rb::Result<rb::RenderedIcon> icon = rb::renderIconGpu(*impl_->device, *bundle, options);
    if (!icon) return made.error = icon.error(), made;
    if (look) made.error = rb::finishMono(*icon, *look, Behind(asked), options.context.idiom, options.size);
    if (!made.error.empty()) return made;

    made.side = static_cast<int>(icon->width);
    made.rgba.resize(icon->rgba.size());
    std::ranges::transform(icon->rgba, made.rgba.begin(), [](float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f)); });
    for (const rb::SkippedLayer& skipped : icon->skipped) made.notes.push_back(skipped.layer + ": " + skipped.why);
    return made;
}

} // namespace IconComposer
