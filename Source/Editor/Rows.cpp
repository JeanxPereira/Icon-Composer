#include "Editor/Rows.h"

#include <Glassier/Components/HierarchicalColors.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::HierarchicalLevel;
using Glassier::Runtime::EdgeInsets;

namespace {

constexpr double kFieldWidth = 72.0, kFieldCorner = 4.0;

// At most two decimals, none that say nothing.
std::string Shown(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.2f", value);
    std::string shown = text;
    while (shown.back() == '0') shown.pop_back();
    if (shown.back() == '.') shown.pop_back();
    return shown == "-0" ? "0" : shown;
}

// A sum as it is typed: one that begins with an operator goes on from the value there is.
std::optional<double> Evaluated(std::string text, double present) {
    std::erase(text, ' ');
    std::ranges::replace(text, ',', '.');
    if (text.empty()) return std::nullopt;
    const char* at = text.data();
    const char* const end = at + text.size();
    const auto number = [&]() -> std::optional<double> {
        const bool negative = at != end && *at == '-';
        if (at != end && (*at == '-' || *at == '+')) ++at;
        double read = 0.0;
        const auto [next, failed] = std::from_chars(at, end, read);
        if (failed != std::errc()) return std::nullopt;
        at = next;
        return negative ? -read : read;
    };
    // A lone minus sign before a number is the number's.
    double sum = 0.0, term = 0.0;
    if (*at == '+' || *at == '*' || *at == '/') term = present;
    else if (const std::optional<double> first = number()) term = *first;
    else return std::nullopt;
    while (at != end) {
        const char operation = *at++;
        const std::optional<double> next = number();
        if (!next) return std::nullopt;
        if (operation == '+') sum += term, term = *next;
        else if (operation == '-') sum += term, term = -*next;
        else if (operation == '*') term *= *next;
        else if (operation == '/' && *next != 0.0) term /= *next;
        else return std::nullopt;
    }
    return sum + term;
}

} // namespace

Element NumberField::body() {
    const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
    const auto put = [set = set, least = least, most = most](double next, std::uint64_t of) { set(std::clamp(next, least, most), of); };
    const auto commit = [written = written, value = value, put] {
        if (*written == Shown(value)) return;
        if (const std::optional<double> read = Evaluated(*written, value)) put(*read, 0);
    };
    std::vector<Element> parts;
    if (initial && Env<OverRowKey>())
        parts.push_back(PlainButton(SymbolImage("arrow.counterclockwise"_symbol, 10.0, HierarchicalLevel::Secondary).ContentShape(), [put, initial = *initial] { put(initial, 0); }).AccessibilityLabel("Reset value").Help("Reset value"));
    else if (mark) parts.push_back(mark());
    else if (!letter.empty()) parts.push_back(Text(letter, 10.0, HierarchicalLevel::Secondary));
    else if (!symbol.empty()) parts.push_back(SymbolImage(symbol, 10.0, HierarchicalLevel::Secondary));
    if (*focused) {
        parts.push_back(PlainTextField("", Binding<std::string>(written), {.submit = [commit, focused = focused] { commit(), focused = false; }, .keys = [put, written = written, value = value, least = least, most = most](const Glassier::Runtime::KeyPress& press) {
                                if (press.key != Key::Up && press.key != Key::Down) return false;
                                const double next = std::clamp(Evaluated(*written, value).value_or(value) + (press.key == Key::Up ? 1.0 : -1.0) * (press.modifiers.shift ? 10.0 : 1.0), least, most);
                                written = Shown(next);
                                return put(next, 0), true;
                            }})
                            .Focused(focused));
    } else {
        // A long number is made smaller before it is cut.
        parts.push_back((mixed ? Text("Multiple", 11.0, HierarchicalLevel::Secondary).LineLimit(1) : Text(Shown(value)).LineLimit(1).MinimumScaleFactor(0.5)).Frame({.maxWidth = std::numeric_limits<double>::infinity(), .alignment = Glassier::Runtime::Alignment::Trailing()}));
    }
    if (!unit.empty() && !mixed) parts.push_back(Text(unit, 10.0, HierarchicalLevel::Secondary));
    Element field = HStack(Glassier::Runtime::HStackOptions{Center, mixed ? 2.0 : 6.0}, std::move(parts))
                        .Padding(EdgeInsets{2.0, 4.0, 2.0, 4.0})
                        .Frame({.width = kFieldWidth})
                        .Background(Shape(ShapeKind::RoundedRectangle, *focused ? Glassier::Components::TextFieldBackgroundColor(appearance) : Glassier::Components::SystemFillColor(HierarchicalLevel::Tertiary, appearance), kFieldCorner));
    if (*focused) {
        Glassier::Color ring = Glassier::Components::AccentColor(appearance);
        ring.a *= 0.5f;
        return std::move(field)
            .OnChange(*focused, [commit](bool was, bool now) { if (was && !now) commit(); })
            .Background(Canvas([ring](GraphicsContext& context, Glassier::Size size) {
                            context.Stroke(Path::RoundedRectangle({2.0, 2.0, size.width - 4.0, size.height - 4.0}, 5.0), ring, {.width = 4.0});
                        }).Padding(-4.0));
    }
    return std::move(field)
        .ContentShape()
        .OnTapGesture([written = written, focused = focused, value = value] { written = Shown(value), focused = true; })
        .Gesture(DragGesture(3.0)
                     .OnChanged([=, before = before, dragged = dragged, gesture = gesture, value = value, linear = linear, exponent = exponent, factor = factor, editor = editor](const DragValue& drag) {
                         if (*gesture == 0) gesture = editor->NewGesture(), before = value, dragged = 0.0;
                         const Glassier::Point by = drag.Translation();
                         const double along = std::abs(by.x) >= std::abs(by.y) ? by.x : -by.y, step = along - *dragged;
                         const double next = std::floor(*before + std::copysign(std::abs(step) * linear + std::pow(std::abs(step), exponent) * factor, step) + 0.5);
                         if (next == *before) return;
                         dragged = along, before = next;
                         put(next, *gesture);
                     })
                     .OnEnded([gesture = gesture, editor = editor](const DragValue&) { gesture = std::uint64_t{0}, editor->EndGesture(); }))
        .AccessibilityHint("Drag or use arrow keys to adjust. Hold Shift with arrow keys for larger increments.");
}

Element ScopeMenu(std::string chosen, std::vector<MenuItem> items, State<bool> open) {
    return HStack(Center, 4.0, Text(std::move(chosen), 11.0), SymbolImage("chevron.up.chevron.down"_symbol, 8.0))
        .ContentShape()
        .Overlay(Glassier::Components::MenuArea([items = std::move(items)] { return items; }, std::move(open)));
}

Element PropertyRow::body() {
    const std::shared_ptr<Editor> editor = desk.editor;
    const auto menu = [editor, property = property, title = title](std::string what, std::optional<Slot> slot) {
        return [=] {
            return std::vector<MenuItem>{{.title = "Copy " + std::string(slot ? "" : "All ") + what, .symbol = "document.on.document"_symbol, .action = [=] { editor->CopyProperty(property, slot), editor->Tell(); }},
                                         {.title = "Paste " + what, .enabled = Editor::CanPasteProperty(property), .symbol = "document.on.clipboard"_symbol, .action = [=] { editor->PasteProperty(title, property, slot); }}};
        };
    };
    const auto line = [&](int index, std::string name, bool primary, Element accessory, Slot slot) {
        const bool offers = *over == index;
        Element label = HStack({Center, 4.0}, std::move(accessory).Frame({.width = 22.0}), Text(std::move(name), std::nullopt, primary ? HierarchicalLevel::Primary : HierarchicalLevel::Secondary))
                            .ContentShape()
                            .ContextMenu(std::function<std::vector<MenuItem>()>(menu(primary ? title + " Variants" : title, primary ? std::nullopt : std::optional(slot))));
        Element first = HStack({Center, 0.0}, std::move(label), Spacer(), value(slot).Environment<OverRowKey>(offers));
        std::optional<Element> second = below ? below(slot) : std::nullopt;
        if (second) second = std::move(*second).Environment<OverRowKey>(offers);
        Element whole = second ? VStack(Trailing, 6.0, std::move(first), std::move(*second)) : std::move(first);
        return std::move(whole).ContentShape().OnHover([over = over, index](bool now) { over.Update([now, index](int& at) { at = now ? index : at == index ? -1 : at; }); });
    };
    Element art = SymbolImage(symbol, std::nullopt, HierarchicalLevel::Secondary);
    if (focused) return line(0, title, true, std::move(art), editor->Focus(component, true));

    // The slots any of the members has a value of its own for.
    std::set<Slot> slots;
    const std::vector<const Member*> members = editor->Selected();
    for (const Member* const member : members)
        for (const Slot slot : SlotsOf(*member, property))
            if (!slot.IsBase()) slots.insert(slot);
    const Slot shown = editor->Shown();
    const bool watch = shown.idiom == Idiom::WatchOS, platforms = editor->Platforms().size() > 1;
    const auto taken = [&](Slot slot) { return std::ranges::all_of(members, [&](const Member* member) { return OwnValue(*member, property, slot) != nullptr; }); };
    const auto vary = [editor, property = property, title = title](Slot slot) {
        return [editor, property, title, slot] {
            editor->Edit("Add " + title + " Variation", [&](IconDocument& document) {
                for (const Member* const member : editor->Selected()) {
                    const Json::Value* const now = Resolve(*member, property, slot);
                    if (now != nullptr && OwnValue(*member, property, slot) == nullptr) SetValue(*document.Find(member->id), property, slot, Json::Value(*now));
                }
            });
        };
    };
    std::vector<MenuItem> variations;
    const auto offer = [&](Slot slot) { variations.push_back({.title = "Vary for " + NameOf(slot), .enabled = !taken(slot), .action = vary(slot)}); };
    if (!watch) offer({Idiom::Base, shown.appearance});
    if (platforms) offer({shown.idiom, Appearance::Base});
    if (platforms && !watch) offer({shown.idiom, shown.appearance});
    Element first = *over == 0 && !variations.empty()
                        ? SymbolImage("plus"_symbol).ContentShape().Overlay(Glassier::Components::MenuArea([variations] { return variations; }, adding)).Help("Add Variation")
                        : std::move(art);
    std::vector<Element> rows{line(0, title, true, std::move(first), {})};
    int index = 1;
    for (const Slot slot : slots) {
        rows.push_back(Divider().Padding(EdgeInsets{2.0, 24.0, 4.0, 0.0}));
        Element remove = *over == index ? PlainButton(SymbolImage("xmark"_symbol), [editor, property = property, title = title, slot] {
                                              editor->Edit("Remove " + title + " Variation", [&](IconDocument& document) {
                                                  for (const Member* const member : editor->Selected()) SetValue(*document.Find(member->id), property, slot, std::nullopt);
                                              });
                                          }).Help("Remove Variation")
                                        : Element(Spacer());
        rows.push_back(line(index++, NameOf(slot), false, std::move(remove), slot));
    }
    return VStack(Glassier::Runtime::VStackOptions{Center, 0.0}, std::move(rows));
}

namespace {

bool hasOwnSymbols = false;

} // namespace

void HasOwnSymbols(bool has) { hasOwnSymbols = has; }

std::string OwnSymbol(std::string name) {
    static const std::pair<std::string_view, std::string> kNearest[] = {
        {"custom.image.fill", "paintbrush"_symbol},
        {"custom.image.mode", "square.on.circle"_symbol},
        {"custom.image.specular", "light.max"_symbol},
        {"custom.image.blur", "aqi.medium"_symbol},
        {"custom.image.translucency", "square.bottomhalf.filled"_symbol},
        {"custom.image.shadow", "square.on.square"_symbol},
        {"custom.image.refraction", "eyeglasses"_symbol},
        {"effects", "sparkles"_symbol},
        {"icon.grid", "grid"_symbol},
        {"gauge.chart.lefthalf.righthalf", "gauge.with.dots.needle.50percent"_symbol},
        {"custom.image.replace", "arrow.trianglehead.2.clockwise.rotate.90"_symbol},
    };
    if (!hasOwnSymbols)
        for (const auto& [own, nearest] : kNearest)
            if (own == name) return nearest;
    return name;
}

} // namespace IconComposer
