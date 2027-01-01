#include "Editor/Settings.h"

#include <Glassier/Platform/Preferences.h>

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

namespace IconComposer {

namespace {

namespace Preferences = Glassier::Platform::Preferences;
using Stored = Glassier::Asset::Value;

constexpr std::string_view kDomain = "Icon Composer";
constexpr std::size_t kMostColors = 10;

Stored Of(bool value) {
    Stored stored;
    stored.kind = Stored::Kind::Boolean, stored.boolean = value;
    return stored;
}
Stored Of(double value) {
    Stored stored;
    stored.kind = Stored::Kind::Real, stored.real = value;
    return stored;
}
Stored Of(const std::vector<double>& values) {
    Stored stored;
    stored.kind = Stored::Kind::Array;
    for (const double value : values) {
        Stored& each = stored.items.emplace_back();
        each.kind = Stored::Kind::Real, each.real = value;
    }
    return stored;
}

void Take(std::string_view key, bool& into) {
    if (const std::optional<Stored> stored = Preferences::CopyValue(kDomain, key); stored && stored->kind == Stored::Kind::Boolean) into = stored->boolean;
}
void Take(std::string_view key, double& into) {
    if (const std::optional<Stored> stored = Preferences::CopyValue(kDomain, key); stored && stored->kind == Stored::Kind::Real) into = stored->real;
}
void Take(const Stored& from, std::string_view key, std::vector<double>& into) {
    const Stored* const held = from.Find(key);
    if (held == nullptr) return;
    for (const Stored& each : held->items) {
        if (each.kind == Stored::Kind::Real) into.push_back(each.real);
        else if (each.kind == Stored::Kind::Integer) into.push_back(static_cast<double>(each.integer));
    }
}

Settings Kept() {
    Settings settings;
    Take("SnapToGuides", settings.snapsToGuides);
    Take("ShowPreviewStrip", settings.showsPreviewStrip);
    Take("PreviewStripAllScales", settings.showsEveryScale);
    Take("preview-strip-width", settings.stripWidth);
    if (const std::optional<Stored> sizes = Preferences::CopyValue(kDomain, "previewSizeCustomizations"))
        for (const auto& [platform, choice] : sizes->entries) {
            SizeChoice& into = settings.sizes[platform];
            Take(choice, "customSizes", into.custom), Take(choice, "deletedBuiltinSizes", into.deleted);
        }
    if (const std::optional<Stored> colors = Preferences::CopyValue(kDomain, "recentIconColors"))
        for (const Stored& each : colors->items)
            if (const std::optional<IconColor> color = Read<IconColor>(Json::Value::String(each.text)); color && settings.recentColors.size() < kMostColors) settings.recentColors.push_back(*color);
    return settings;
}

} // namespace

Settings& Settings::Get() {
    static Settings settings = Kept();
    return settings;
}

void Settings::Keep() const {
    Stored choices, colors;
    choices.kind = Stored::Kind::Dictionary, colors.kind = Stored::Kind::Array;
    for (const auto& [platform, choice] : sizes) {
        Stored& into = choices.entries[platform];
        into.kind = Stored::Kind::Dictionary;
        into.entries["customSizes"] = Of(choice.custom), into.entries["deletedBuiltinSizes"] = Of(choice.deleted);
    }
    for (const IconColor& color : recentColors) colors.items.emplace_back().text = Written(color).AsString().value_or(std::string());
    std::string error;
    if (!Preferences::SetValues(kDomain, {{"SnapToGuides", Of(snapsToGuides)}, {"ShowPreviewStrip", Of(showsPreviewStrip)}, {"PreviewStripAllScales", Of(showsEveryScale)}, {"preview-strip-width", Of(stripWidth)},
                                          {"previewSizeCustomizations", std::move(choices)}, {"recentIconColors", std::move(colors)}}, &error))
        std::fprintf(stderr, "Icon Composer: its settings were not kept: %s\n", error.c_str());
}

void KeepRecentColor(const IconColor& color) {
    std::vector<IconColor>& colors = Settings::Get().recentColors;
    if (!colors.empty() && colors.front() == color) return;
    std::erase(colors, color);
    colors.insert(colors.begin(), color);
    if (colors.size() > kMostColors) colors.resize(kMostColors);
    Settings::Get().Keep();
}

} // namespace IconComposer
