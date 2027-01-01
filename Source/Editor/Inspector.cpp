#include "Editor/Colors.h"
#include "Editor/FillColors.h"
#include "Editor/Rows.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace IconComposer {

using namespace Glassier::UI;
using Glassier::Components::FormRowSpec;
using Glassier::Components::FormSectionSpec;
using Glassier::Components::HierarchicalLevel;
using Glassier::Runtime::EdgeInsets;

namespace {

const UI::FileKind kPictures{"Images", {"svg", "png", "jpg", "jpeg", "heic", "heif", "webp"}};

// Choices by their titles, an empty one a line between two groups of them.
template <class T> struct Choice {
    const char* title;
    T value;
};

template <class T, std::size_t N> Element Picker(const Choice<T> (&choices)[N], const Shared<T>& now, std::function<void(T)> choose, std::function<void(std::optional<T>)> preview = {}) {
    std::vector<std::string> titles;
    int chosen = -1;
    for (std::size_t i = 0; i < N; ++i) {
        titles.emplace_back(choices[i].title);
        if (!now.mixed && *choices[i].title != 0 && choices[i].value == now.value) chosen = static_cast<int>(i);
    }
    std::vector<T> values;
    for (const Choice<T>& choice : choices) values.push_back(choice.value);
    std::function<void(int)> over;
    if (preview) over = [values, preview = std::move(preview)](int index) { preview(index >= 0 ? std::optional(values[static_cast<std::size_t>(index)]) : std::nullopt); };
    Element button = PopUpButton(std::move(titles), chosen, [values = std::move(values), choose = std::move(choose)](int index) { choose(values[static_cast<std::size_t>(index)]); }, std::move(over));
    return now.mixed ? HStack(Center, 6.0, Text("Multiple", std::nullopt, HierarchicalLevel::Secondary), std::move(button)) : std::move(button);
}

constexpr Choice<BlendMode> kBlendModes[] = {{"Normal", BlendMode::Normal}, {"", {}}, {"Darken", BlendMode::Darken}, {"Multiply", BlendMode::Multiply}, {"Plus Darker", BlendMode::PlusDarker}, {"", {}},
                                             {"Lighten", BlendMode::Lighten}, {"Screen", BlendMode::Screen}, {"Plus Lighter", BlendMode::PlusLighter}, {"", {}},
                                             {"Overlay", BlendMode::Overlay}, {"Soft Light", BlendMode::SoftLight}, {"Hard Light", BlendMode::HardLight}};
constexpr Choice<Lighting> kModes[] = {{"Individual", Lighting::Individual}, {"Combined", Lighting::Combined}};
constexpr Choice<SpecularHighlight> kSpeculars[] = {{"Off", SpecularHighlight::Off}, {"Automatic", SpecularHighlight::Automatic}, {"Inside", SpecularHighlight::Inside}, {"Outside", SpecularHighlight::Outside}};
constexpr Choice<ShadowKind> kShadows[] = {{"Automatic", ShadowKind::Automatic}, {"Neutral", ShadowKind::Neutral}, {"Chromatic", ShadowKind::LayerColor}, {"", {}}, {"Off", ShadowKind::None}};

// What a group has where its document says nothing.
constexpr Shadow kShadow{ShadowKind::Neutral, 0.5};
constexpr Translucency kTranslucency{true, 0.3};
constexpr double kBlur = 0.5;   // the strength a blur is turned on with

// The height's own mark: the two arrows beside a ruler that stands.
Element HeightMark() {
    return HStack({Center, -4.5}, SymbolImage("arrow.up.and.down"_symbol, 10.0, HierarchicalLevel::Secondary), SymbolImage("ruler"_symbol, 10.0, HierarchicalLevel::Secondary).RotationEffect(-90.0));
}

// The two colours of a gradient, and what exchanges them while the pointer is over them.
struct ColorPair {
    Element first, second;
    std::function<void()> flip;
    State<bool> over = false;
    Element body() {
        Element both = VStack(Trailing, 8.0, first, second);
        if (*over)
            both = std::move(both).Overlay(PlainButton(SymbolImage("arrow.up.arrow.down"_symbol, std::nullopt, HierarchicalLevel::Secondary).ContentShape(), flip).Help("Flip Gradient Colors").AccessibilityLabel("Flip Gradient Colors").Offset(-12.0, 0.0),
                                           Glassier::Runtime::Alignment::Leading());
        return std::move(both).Padding(EdgeInsets{0.0, 16.0, 0.0, 0.0}).ContentShape().OnHover([over = over](bool now) { over = now; });
    }
};

struct Rows {
    Desk desk;
    std::shared_ptr<Editor> editor = desk.editor;

    // A property's row in a section.
    FormRowSpec Row(std::string title, std::string symbol, std::string property, SlotComponent component, bool focused, std::function<Element(Slot)> value, std::function<std::optional<Element>(Slot)> below = {}) const {
        PropertyRow row{desk, std::move(title), std::move(symbol), std::move(property), component, focused, std::move(value), std::move(below)};
        const std::string id = row.title + (focused ? ".focused" : ".all");
        return FormCellRow(Element(std::move(row)).Id(id));
    }

    Element Percent(const Shared<double>& now, double initial, std::function<void(double, std::uint64_t)> set) const {
        return NumberField{.editor = editor, .value = now.value * 100.0, .mixed = now.mixed, .unit = "%", .least = 0.0, .most = 100.0, .initial = initial * 100.0, .set = [set = std::move(set)](double value, std::uint64_t gesture) { set(value / 100.0, gesture); }};
    }

    // A switch, with a word before it where the members do not agree.
    Element Toggle(const Shared<bool>& now, std::function<void(bool)> set) const {
        Element on = Switch(now.value && !now.mixed, std::move(set));
        return now.mixed ? HStack(Center, 6.0, Text("Multiple", std::nullopt, HierarchicalLevel::Secondary), std::move(on)) : std::move(on);
    }

    FormRowSpec Opacity(bool focused) const {
        return Row("Opacity", "square.on.square.intersection.dashed"_symbol, "opacity", SlotComponent::Appearance, focused, [*this](Slot slot) {
            return Percent(SharedValue(*editor, "opacity", slot, 1.0), 1.0, [editor = editor, slot](double value, std::uint64_t gesture) { editor->Set("Change Opacity", "opacity", slot, Written(value), gesture); });
        });
    }

    FormRowSpec Blend(bool focused) const {
        return Row("Blend Mode", "square.2.layers.3d"_symbol, "blend-mode", SlotComponent::Appearance, focused, [*this](Slot slot) {
            return Picker(kBlendModes, SharedValue(*editor, "blend-mode", slot, BlendMode::Normal), std::function([editor = editor, slot](BlendMode mode) { editor->Set("Change Blend Mode", "blend-mode", slot, Written(mode)); }),
                          std::function([editor = editor, slot](std::optional<BlendMode> mode) {
                              if (!mode) return editor->Preview({});
                              editor->Preview([&](IconDocument& document) {
                                  for (const Member* const member : editor->Selected()) SetValue(*document.Find(member->id), "blend-mode", editor->Kept(*member, "blend-mode", slot), Written(*mode));
                              });
                          }));
        });
    }

    // `background` for the icon's own: it has no None.
    FormRowSpec FillOf(bool focused, bool background) const {
        const auto kind = [*this, background](Slot slot) -> Element {
            const Shared<Fill> now = SharedValue(*editor, "fill", slot, Fill{});
            struct Kind {
                const char* title;
                FillKind value;
            };
            static constexpr Kind kKinds[] = {{"None", FillKind::None}, {"Automatic", FillKind::Automatic}, {"", {}}, {"Solid", FillKind::Solid}, {"Gradient", FillKind::AutomaticGradient}, {"", {}},
                                              {"System Light", FillKind::SystemLight}, {"System Dark", FillKind::SystemDark}};
            const FillKind shown = now.value.kind == FillKind::LinearGradient ? FillKind::AutomaticGradient : now.value.kind;
            std::vector<std::string> titles;
            std::vector<FillKind> kinds;
            int chosen = -1;
            for (const Kind& each : kKinds) {
                if (background && each.value == FillKind::None && *each.title != 0) continue;
                if (!now.mixed && *each.title != 0 && each.value == shown) chosen = static_cast<int>(titles.size());
                titles.emplace_back(each.title), kinds.push_back(each.value);
            }
            return PopUpButton(std::move(titles), chosen, [editor = editor, slot, kinds = std::move(kinds), was = now.value](int index) {
                Fill fill{kinds[static_cast<std::size_t>(index)], {}, std::nullopt};
                if (fill.kind == FillKind::Solid || fill.kind == FillKind::AutomaticGradient) fill.colors = {was.colors.empty() ? IconColor{ColorSpace::ExtendedSrgb, {0.0, 0.53333, 1.0, 1.0}} : was.colors.front()};
                editor->Set("Change Fill", "fill", slot, Written(fill));
            });
        };
        const auto colors = [*this, background](Slot slot) -> std::optional<Element> {
            const Shared<Fill> now = SharedValue(*editor, "fill", slot, Fill{});
            if (now.mixed || now.value.colors.empty()) return std::nullopt;
            const Fill fill = now.value;
            const auto write = [editor = editor, slot](const Fill& next, std::uint64_t gesture) { editor->Set("Change Fill Color", "fill", slot, Written(next), gesture); };
            const auto well = [&](const IconColor& color, std::function<Fill(const IconColor&)> with) {
                return FillColorWell{.editor = editor, .color = color, .set = [write, with = std::move(with)](const IconColor& next, std::uint64_t gesture) { write(with(next), gesture); }, .opacity = !background};
            };
            const auto replaced = [fill](std::size_t index) {
                return [fill, index](const IconColor& color) {
                    Fill next = fill;
                    return next.colors[index] = color, next;
                };
            };
            if (fill.kind == FillKind::Solid) return Element(well(fill.colors.front(), replaced(0)));
            // A gradient has two: the second of an automatic one is made from the first, until it is chosen.
            const bool automatic = fill.kind == FillKind::AutomaticGradient;
            const Fill pair = automatic ? PairOf(fill.colors.front()) : fill;
            FillColorWell second = automatic ? well(pair.colors.front(), [pair](const IconColor& color) { return Fill{FillKind::LinearGradient, {pair.colors.back(), color}, Orientation{pair.orientation->stop, pair.orientation->start}}; })
                                             : well(fill.colors.back(), replaced(fill.colors.size() - 1));
            if (automatic) second.word = "Auto";
            second.automatic = FillColorWell::Automatic{[write, own = fill.colors.front()] { write(Fill{FillKind::AutomaticGradient, {own}, std::nullopt}, 0); }, !automatic};
            Fill flipped = pair;
            std::ranges::reverse(flipped.colors);
            return Element(ColorPair{Element(well(fill.colors.front(), replaced(0))), Element(std::move(second)), [editor = editor, slot, flipped] { editor->Set("Flip Gradient", "fill", slot, Written(flipped)); }});
        };
        if (background && AppearanceOf(editor->viewer.rendition) == Appearance::Tinted) return FormCellRow(Text("The background layer cannot be edited in Mono mode.", std::nullopt, HierarchicalLevel::Secondary));
        return Row("Fill", "custom.image.fill", "fill", SlotComponent::Appearance, focused, kind, colors);
    }

    FormRowSpec Effects(bool focused) const {
        return Row("Effects", "effects", "glass", SlotComponent::Appearance, focused, [*this](Slot slot) {
            return Toggle(SharedValue(*editor, "glass", slot, true), [editor = editor, slot](bool on) { editor->Set("Change Effects", "glass", slot, Written(on)); });
        });
    }

    FormRowSpec Mode(bool focused) const {
        return Row("Mode", "custom.image.mode", "lighting", SlotComponent::Appearance, focused, [*this](Slot slot) {
            return Picker(kModes, SharedValue(*editor, "lighting", slot, Lighting::Individual), std::function([editor = editor, slot](Lighting mode) { editor->Set("Change Mode", "lighting", slot, Written(mode)); }));
        });
    }

    FormRowSpec Specular(bool focused) const {
        return Row("Specular", "custom.image.specular", "specular", SlotComponent::Appearance, focused, [*this](Slot slot) {
            return Picker(kSpeculars, SharedValue(*editor, "specular", slot, SpecularHighlight::Automatic), std::function([editor = editor, slot](SpecularHighlight place) { editor->Set("Change Specular", "specular", slot, Written(place)); }));
        });
    }

    // A switch and how much, for what a group has or has not.
    Element Amount(const Shared<bool>& on, const Shared<double>& amount, double initial, std::function<void(bool, double, std::uint64_t)> set) const {
        return HStack(Center, 8.0, Toggle(on, [set, now = amount.value](bool next) { set(next, now, 0); }),
                      Percent(amount, initial, [set, now = on.value](double next, std::uint64_t gesture) { set(now, next, gesture); }));
    }

    FormRowSpec Blur(bool focused) const {
        return Row("Blur", "custom.image.blur", "blur-material", SlotComponent::Appearance, focused, [*this](Slot slot) {
            const Shared<double> strength = SharedValue(*editor, "blur-material", slot, -1.0);   // none is no blur
            return Amount({strength.value >= 0.0, strength.mixed}, {strength.value >= 0.0 ? strength.value : kBlur, strength.mixed}, kBlur, [editor = editor, slot](bool on, double value, std::uint64_t gesture) {
                editor->Set("Change Blur", "blur-material", slot, on ? Written(value) : Json::Value(), gesture);
            });
        });
    }

    FormRowSpec Translucent(bool focused) const {
        return Row("Translucency", "custom.image.translucency", "translucency", SlotComponent::Appearance, focused, [*this](Slot slot) {
            const Shared<Translucency> now = SharedValue(*editor, "translucency", slot, kTranslucency);
            return Amount({now.value.enabled, now.mixed}, {now.value.value, now.mixed}, kTranslucency.value, [editor = editor, slot](bool on, double value, std::uint64_t gesture) {
                editor->Set("Change Translucency", "translucency", slot, Written(Translucency{on, value}), gesture);
            });
        });
    }

    FormRowSpec Shadowed(bool focused) const {
        return Row("Shadow", "custom.image.shadow", "shadow", SlotComponent::Appearance, focused, [*this](Slot slot) {
            const Shared<Shadow> now = SharedValue(*editor, "shadow", slot, kShadow);
            const auto set = [editor = editor, slot](ShadowKind kind, double opacity, std::uint64_t gesture) { editor->Set("Change Shadow", "shadow", slot, Written(Shadow{kind, opacity}), gesture); };
            return HStack(Center, 8.0, Picker(kShadows, Shared<ShadowKind>{now.value.kind, now.mixed}, std::function([set, opacity = now.value.opacity](ShadowKind kind) { set(kind, opacity, 0); })),
                          Percent({now.value.opacity, now.mixed}, kShadow.opacity, [set, kind = now.value.kind](double value, std::uint64_t gesture) { set(kind, value, gesture); }));
        });
    }

    FormRowSpec Refracts(bool focused) const {
        const auto read = [editor = editor](Slot slot) { return SharedValue(*editor, "refractivity", slot, Refractivity{}); };
        const auto on = [*this, read](Slot slot) {
            const Shared<Refractivity> now = read(slot);
            return Toggle({now.value.enabled, now.mixed}, [editor = editor, slot, was = now.value](bool next) {
                editor->Set("Change Refractivity", "refractivity", slot, Written(Refractivity{next, was.strength, was.depth}));
            });
        };
        const auto grid = [*this, read](Slot slot) -> std::optional<Element> {
            const Shared<Refractivity> now = read(slot);
            const auto set = [editor = editor, slot, on = now.value.enabled](double strength, double depth, std::uint64_t gesture) {
                editor->Set("Change Refractivity", "refractivity", slot, Written(Refractivity{on, strength, depth}), gesture);
            };
            const double strength = now.value.strength, depth = now.value.depth;
            Element fields = VStack(Trailing, 6.0,
                                    Element(NumberField{.editor = editor, .value = strength * 100.0, .mixed = now.mixed, .unit = "%", .symbol = "gauge.chart.lefthalf.righthalf", .least = -100.0, .most = 100.0, .initial = 0.0,
                                                        .set = [set, depth](double value, std::uint64_t gesture) { set(value / 100.0, depth, gesture); }}).Help("Strength"),
                                    Element(NumberField{.editor = editor, .value = depth * 100.0, .mixed = now.mixed, .unit = "%", .least = 0.0, .most = 100.0, .initial = 50.0, .mark = HeightMark,
                                                        .set = [set, strength](double value, std::uint64_t gesture) { set(strength, value / 100.0, gesture); }}).Help("Height"));
            return HStack(Center, 0.0, Element(RefractivityGrid{editor, strength, depth, set}), Spacer(8.0), std::move(fields));
        };
        return Row("Refractivity", "custom.image.refraction", "refractivity", SlotComponent::Appearance, focused, on, grid);
    }

    // Strength across and height up, in one place.
    struct RefractivityGrid {
        std::shared_ptr<Editor> editor;
        double strength, depth;
        std::function<void(double, double, std::uint64_t)> set;
        State<std::uint64_t> gesture = std::uint64_t{0};
        Element body() {
            constexpr double kWidth = 200.0, kHeight = 100.0, kDot = 10.0;
            const Glassier::Appearance appearance = Env<Glassier::Components::AppearanceKey>();
            const Glassier::Color accent = Glassier::Components::AccentColor(appearance), line = Glassier::Components::HierarchicalColor(HierarchicalLevel::Primary, appearance);
            return Canvas([=, strength = strength, depth = depth](GraphicsContext& context, Glassier::Size) {
                       GraphicsContext ticks = context;
                       ticks.opacity = 0.25;
                       for (int i = 1; i < 20; ++i) ticks.Fill(Path::Rectangle({i * kWidth / 20.0 - 0.5, kHeight - (i % 5 == 0 ? 8.0 : 4.0), i % 5 == 0 ? 1.5 : 1.0, i % 5 == 0 ? 8.0 : 4.0}), line);
                       for (int i = 1; i < 9; ++i) ticks.Fill(Path::Rectangle({kWidth / 2.0 - (i % 5 == 0 ? 4.0 : 2.0), i * kHeight / 10.0 - 0.5, i % 5 == 0 ? 8.0 : 4.0, i % 5 == 0 ? 1.5 : 1.0}), line);
                       const Path dot = Path::Ellipse({kWidth / 2.0 + strength / 2.0 * kWidth - kDot / 2.0, kHeight / 2.0 - (depth - 0.5) * kHeight - kDot / 2.0, kDot, kDot});
                       Glassier::Color fill = accent;
                       fill.a *= 0.5f;
                       context.Fill(dot, fill);
                       context.Stroke(dot, Glassier::Color{1.0f, 1.0f, 1.0f, 1.0f}, {.width = 0.5});
                   })
                .Frame({.width = kWidth, .height = kHeight})
                .Background(Shape(ShapeKind::RoundedRectangle, Glassier::Components::SystemFillColor(HierarchicalLevel::Tertiary, appearance), 10.0))
                .ContentShape()
                .Gesture(DragGesture(0.0)
                             .OnChanged([editor = editor, set = set, gesture = gesture](const DragValue& drag) {
                                 if (*gesture == 0) gesture = editor->NewGesture();
                                 set(std::clamp((drag.location.x / kWidth - 0.5) * 2.0, -1.0, 1.0), std::clamp(1.0 - drag.location.y / kHeight, 0.0, 1.0), *gesture);
                             })
                             .OnEnded([editor = editor, gesture = gesture](const DragValue&) { gesture = std::uint64_t{0}, editor->EndGesture(); }));
        }
    };

    FormRowSpec Visible(bool focused) const {
        return Row("Visible", "eye"_symbol, "hidden", SlotComponent::Idiom, focused, [*this](Slot slot) {
            const Shared<bool> hidden = SharedValue(*editor, "hidden", slot, false);
            return Toggle({!hidden.value, hidden.mixed}, [editor = editor, slot](bool on) { editor->Set(on ? "Show" : "Hide", "hidden", slot, Written(!on)); });
        });
    }

    FormRowSpec Layout(bool focused) const {
        const auto field = [*this](Slot slot, std::string letter, double Position::* part) {
            const Shared<Position> now = SharedValue(*editor, "position", slot, Position{});
            NumberField made{.editor = editor, .value = now.value.*part, .mixed = now.mixed, .unit = "pt", .letter = std::move(letter), .linear = 1.0, .exponent = 1.375, .factor = 0.125, .initial = part == &Position::scale ? 100.0 : 0.0};
            if (part == &Position::scale) made.value *= 100.0, made.unit = "%", made.letter = {}, made.symbol = "arrow.down.left.and.arrow.up.right"_symbol, made.linear = 0.5, made.exponent = 1.0, made.factor = 0.0;
            // Each member keeps the rest of its own place.
            made.set = [editor = editor, slot, part](double value, std::uint64_t gesture) {
                std::vector<std::pair<MemberId, Position>> places;
                for (const Member* const member : editor->Selected()) {
                    Position place = Resolve<Position>(*member, "position", slot).value_or(Position{});
                    place.*part = part == &Position::scale ? value / 100.0 : value;
                    places.emplace_back(member->id, place);
                }
                editor->Edit("Change Layout", [&](IconDocument& document) {
                    for (const auto& [id, place] : places) SetValue(*document.Find(id), "position", slot, Written(place));
                }, gesture);
            };
            return Element(std::move(made));
        };
        return Row("Layout", "arrow.up.left.and.down.right.and.arrow.up.right.and.down.left"_symbol, "position", SlotComponent::Idiom, focused,
                   [field](Slot slot) { return HStack(Center, 6.0, field(slot, "x", &Position::x), field(slot, "y", &Position::y)); },
                   [field](Slot slot) -> std::optional<Element> { return field(slot, {}, &Position::scale); });
    }

    FormRowSpec ImageOf(bool focused) const {
        return Row("Image", "photo"_symbol, "image-name", SlotComponent::Idiom, focused, [*this](Slot slot) { return Element(ImageMenu{editor, slot}); });
    }

    struct ImageMenu {
        std::shared_ptr<Editor> editor;
        Slot slot;
        State<bool> importing = false;
        Element body() {
            const Shared<std::string> now = SharedValue(*editor, "image-name", slot, std::string());
            const std::string title = now.mixed ? "Multiple Assets" : now.value.empty() ? "(none)" : now.value.size() > 22 ? now.value.substr(0, 9) + "\u2026" + now.value.substr(now.value.size() - 10) : now.value;
            return MenuButton(title, {{.title = "Replace\u2026", .symbol = "custom.image.replace", .action = [importing = importing] { importing = true; }}})
                .FileImporter(importing, kPictures, [editor = editor, slot = slot](const std::vector<std::filesystem::path>& files) {
                    if (!files.empty()) editor->ReplaceImage(files.front(), slot);
                });
        }
    };
};

// The section's title, and at its end what its rows are about: the slot shown, or all.
struct Scope {
    std::string name;
    bool focused;
    std::function<void(bool)> choose;
    State<bool> open = false;
    Element body() {
        return ScopeMenu(focused ? name : "All", {{.title = name, .checked = focused, .action = [choose = choose] { choose(true); }}, {.title = "All", .checked = !focused, .action = [choose = choose] { choose(false); }}}, open);
    }
};

FormSectionSpec SectionOf(const std::shared_ptr<Editor>& editor, std::string title, SlotComponent component, bool Editor::* focus, std::vector<FormRowSpec> rows) {
    FormSectionSpec section = FormSection(std::move(title), std::move(rows));
    section.trailing = Element(Scope{NameOf(editor->Focus(component, true)), (*editor).*focus, [editor, focus](bool focused) {
                                         (*editor).*focus = focused;
                                         editor->Look([](Viewer&) {});
                                     }});
    return section;
}

Element Nothing(std::string text) {
    constexpr double kAll = std::numeric_limits<double>::infinity();
    return Text(std::move(text), std::nullopt, HierarchicalLevel::Tertiary).Font(Font::Title2()).Frame({.maxWidth = kAll, .maxHeight = kAll});
}

// Each section is a Form of its own.
Element Forms(std::vector<FormSectionSpec> sections) {
    std::vector<Element> forms;
    for (FormSectionSpec& section : sections) forms.push_back(GroupedFormView({std::move(section)}).Padding(Glassier::Runtime::EdgeInsets{forms.empty() ? 0.0 : 20.0, 0.0, 0.0, 0.0}));
    return ScrollContainer{{}, VStack(Glassier::Runtime::VStackOptions{Center, 0.0}, std::move(forms))};
}

Element ContentPane(const Desk& desk) {
    std::shared_ptr<Editor> editor = desk.editor;
    const SelectionKind kind = editor->Kind();
    if (kind == SelectionKind::None) return Nothing("No Selection");
    const Rows rows{desk};
    const bool color = editor->focusesAppearance, glass = editor->focusesGlass, composition = editor->focusesComposition;
    std::vector<FormSectionSpec> sections;
    const auto section = [&](const char* title, SlotComponent component, bool Editor::* focus, std::vector<FormRowSpec> of) { sections.push_back(SectionOf(editor, title, component, focus, std::move(of))); };
    switch (kind) {
        case SelectionKind::Icon: section("Color", SlotComponent::Appearance, &Editor::focusesAppearance, {rows.FillOf(color, true)}); break;
        case SelectionKind::Mixed: section("Color", SlotComponent::Appearance, &Editor::focusesAppearance, {rows.Opacity(color)}); break;
        case SelectionKind::Layers:
            section("Color", SlotComponent::Appearance, &Editor::focusesAppearance, {rows.Opacity(color), rows.Blend(color), rows.FillOf(color, false)});
            section("Liquid Glass", SlotComponent::Appearance, &Editor::focusesGlass, {rows.Effects(glass)});
            break;
        case SelectionKind::Groups:
            section("Color", SlotComponent::Appearance, &Editor::focusesAppearance, {rows.Opacity(color), rows.Blend(color)});
            section("Liquid Glass", SlotComponent::Appearance, &Editor::focusesGlass, {rows.Mode(glass), rows.Specular(glass), rows.Blur(glass), rows.Refracts(glass), rows.Translucent(glass), rows.Shadowed(glass)});
            break;
        case SelectionKind::None: break;
    }
    if (kind == SelectionKind::Layers) section("Composition", SlotComponent::Idiom, &Editor::focusesComposition, {rows.Visible(composition), rows.ImageOf(composition), rows.Layout(composition)});
    else if (kind != SelectionKind::Icon) section("Composition", SlotComponent::Idiom, &Editor::focusesComposition, {rows.Visible(composition), rows.Layout(composition)});
    return Forms(std::move(sections));
}

// The platforms the icon is for, and how colours without a space are read.
Element DocumentPane(const Desk& desk) {
    std::shared_ptr<Editor> editor = desk.editor;
    const std::vector<Idiom> platforms = editor->Platforms();
    const bool ios = std::ranges::contains(platforms, Idiom::IOS), macos = std::ranges::contains(platforms, Idiom::MacOS), watch = std::ranges::contains(platforms, Idiom::WatchOS);
    const int squares = editor->SharedSquares() ? 0 : ios && macos ? 1 : ios ? 2 : macos ? 3 : 5;
    const auto write = [editor](int chosen, bool circles) {
        editor->Edit("Change Platforms", [&](IconDocument& document) {
            Json::Value platforms = Json::Value::Object();
            if (circles) platforms.Set("circles", *Json::Parse(R"(["watchOS"])"));
            if (chosen == 0) platforms.Set("squares", Written("shared"));
            else if (chosen == 1) platforms.Set("squares", *Json::Parse(R"(["iOS","macOS"])"));
            else if (chosen == 2) platforms.Set("squares", *Json::Parse(R"(["iOS"])"));
            else if (chosen == 3) platforms.Set("squares", *Json::Parse(R"(["macOS"])"));
            document.icon.properties.Set("supported-platforms", std::move(platforms));
        });
    };
    const bool p3 = Read<std::string>(editor->Document().icon.properties.Find("color-space-for-untagged-svg-colors")) == "display-p3";
    return ScrollContainer{{}, GroupedFormView({FormSection("Platforms", {FormRow("iOS, macOS", PopUpButton({"Shared", "Unique", "iOS Only", "macOS Only", "", "Off"}, squares, [write, watch](int chosen) { write(chosen, watch); })),
                                                                          FormRow("watchOS", Switch(watch, [write, squares](bool on) { write(squares, on); }))}),
                                                FormSection("SVG Colors", {FormRow("Use Display P3 if untagged", Switch(p3, [editor](bool on) {
                                                                                       editor->Edit("Change SVG Colors", [&](IconDocument& document) {
                                                                                           if (on) document.icon.properties.Set("color-space-for-untagged-svg-colors", Written("display-p3"));
                                                                                           else document.icon.properties.Erase("color-space-for-untagged-svg-colors");
                                                                                       });
                                                                                   }).ControlSize(Small))})})};
}

} // namespace

Element Inspector::body() { return desk.editor->pane == InspectorPane::Content ? ContentPane(desk) : DocumentPane(desk); }

} // namespace IconComposer
