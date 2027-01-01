// The sizes a platform's previews have: the person's own beside the platform's.
#include "Editor/Export.h"
#include "Editor/Settings.h"
#include "Editor/Views.h"

#include <Glassier/Components/HierarchicalColors.h>
#include <Glassier/Components/List.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;
using Glassier::Runtime::EdgeInsets;

namespace {

constexpr double kWidth = 340.0, kRow = 25.0;
constexpr const char* kHero = "hero";

// A size as it is typed, to a tenth of a point; none for what is no size.
std::optional<double> SizeIn(std::string text) {
    std::ranges::replace(text, ',', '.');
    double size = 0.0;
    const auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), size);
    size = std::round(size * 10.0) / 10.0;
    return failed == std::errc() && end != text.data() && size > 0.0 ? std::optional(size) : std::nullopt;
}

std::vector<SizesSheet::Row> RowsOf(const std::vector<double>& sizes, int first) {
    std::vector<SizesSheet::Row> rows;
    for (const double size : sizes) rows.push_back({std::to_string(first++), Number(size)});
    return rows;
}

} // namespace

Element SizesSheet::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const Idiom platform = editor->viewer.platform;
    const bool shared = editor->SharedSquares() && platform != Idiom::WatchOS;
    if (rows->empty() && *made == 0) rows = RowsOf(EffectiveSizes(platform, shared), 0), made = static_cast<int>(EffectiveSizes(platform, shared).size()) + 1;
    const auto close = [editor] { editor->asking = Question::None, editor->Tell(); };
    const auto remove = [rows = rows, chosen = chosen](const std::set<std::string>& ids) {
        rows.Update([&](std::vector<Row>& now) { std::erase_if(now, [&](const Row& row) { return ids.contains(row.id); }); });
        chosen = std::set<std::string>();
    };

    std::vector<Row> shown{{kHero, Number(HeroPoints(platform))}};
    shown.insert(shown.end(), rows->begin(), rows->end());
    const auto row = [rows = rows, editing = editing, hero = Number(HeroPoints(platform))](const Row& each) {
        Element size = each.id == kHero ? Text(hero)
                                        : PlainTextField("", Binding<std::string>([text = each.text] { return text; }, [rows, id = each.id](std::string text) {
                                                             rows.Update([&](std::vector<Row>& now) {
                                                                 if (const auto at = std::ranges::find(now, id, &Row::id); at != now.end()) at->text = std::move(text);
                                                             });
                                                         }))
                                              .Focused(Binding<bool>([now = *editing == each.id] { return now; }, [editing, id = each.id](bool on) { editing.Update([&](std::string& now) { now = on ? id : now == id ? std::string() : now; }); }))
                                              .FixedSize(true, false);
        return HStack(Center, 4.0, std::move(size), Text("pt", std::nullopt, HierarchicalLevel::Secondary), Spacer());
    };
    // A new size comes into sight, where it is typed.
    Element list = ScrollViewReader([=, chosen = chosen, editing = editing](const ScrollViewProxy& scroll) {
        return Element(List({ForEach(shown, [](const Row& each) { return each.id; }, row)}, {.selection = Binding<std::set<std::string>>(chosen), .remove = [remove](const std::set<std::string>& ids) { if (!ids.contains(kHero)) remove(ids); }, .style = Glassier::Components::ListStyle::Inset, .background = false, .minRowHeight = kRow}))
            .OnChange(*editing, [scroll](const std::string&, const std::string& now) { if (!now.empty()) scroll.ScrollTo(now); });
    })
                       .Frame({.height = kRow * static_cast<double>(SizesOf(platform, shared).size() + 1)})
                       .ContentMargins(EdgeSet::Bottom, 8.0);

    const auto icon = [](std::string symbol, std::function<void()> action, const char* name) { return PlainButton(SymbolImage(std::move(symbol)).Frame({.width = 24.0, .height = 20.0}).ContentShape(), std::move(action)).AccessibilityLabel(name); };
    const bool removes = !chosen->empty() && !chosen->contains(kHero);
    Element buttons = HStack(Center, 0.0, icon("plus"_symbol, [rows = rows, made = made, chosen = chosen, editing = editing] {
                                                   const std::string id = std::to_string(*made);
                                                   made += 1;
                                                   rows.Update([&](std::vector<Row>& now) { now.push_back({id, {}}); });
                                                   chosen = std::set<std::string>{id}, editing = id;
                                               }, "Add Size"),
                             Divider().Frame({.height = 16.0}), icon("minus"_symbol, [remove, ids = *chosen] { remove(ids); }, "Remove Size").Disabled(!removes), Divider().Frame({.height = 16.0}),
                             PlainButton(Text("Reset to Defaults"), [rows = rows, made = made, platform, shared] {
                                 std::vector<double> own;
                                 for (const PointSize& size : SizesOf(platform, shared)) own.push_back(size.points);
                                 rows = RowsOf(own, *made), made += static_cast<int>(own.size());
                             }).Padding(EdgeInsets{0.0, 8.0, 0.0, 0.0}), Spacer())
                          .Padding(EdgeInsets{5.0, 12.0, 5.0, 20.0});

    const auto done = [rows = rows, platform, shared, close] {
        std::set<double> sizes, own;
        for (const Row& each : *rows)
            if (const std::optional<double> size = SizeIn(each.text)) sizes.insert(*size);
        for (const PointSize& size : SizesOf(platform, shared)) own.insert(size.points);
        SizeChoice choice;
        std::ranges::set_difference(sizes, own, std::back_inserter(choice.custom));
        std::ranges::set_difference(own, sizes, std::back_inserter(choice.deleted));
        Settings::Get().sizes[KeyOf(platform, shared)] = std::move(choice);
        Settings::Get().Keep(), close();
    };
    return VStack(Leading, 0.0,
                  VStack(Leading, 2.0, Text("Customize Point Sizes").Font(Font::Headline()), Text(shared ? "iOS / macOS" : NameOf(platform)).Font(Font::Subheadline()).ForegroundStyle(HierarchicalLevel::Secondary)).Padding(EdgeInsets{16.0, 16.0, 10.0, 16.0}),
                  Divider(), std::move(list).Padding(EdgeInsets{0.0, 12.0, 0.0, 12.0}), Divider(), std::move(buttons), Divider(),
                  HStack(Center, 0.0, Spacer(), PushButton("Done", done).KeyboardShortcut(Key::Return, Glassier::Runtime::KeyModifiers{}).ButtonStyle(BorderedProminent)).Padding(EdgeInsets{10.0, 20.0, 10.0, 20.0}))
        .Frame({.width = kWidth});
}

} // namespace IconComposer
