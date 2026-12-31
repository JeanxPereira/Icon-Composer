#include "Document/History.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace IconComposer;

namespace {

constexpr Slot kDark{Idiom::Base, Appearance::Dark};
constexpr Slot kWatch{Idiom::WatchOS, Appearance::Base};

Member WithOpacity(double value) {
    Member member;
    SetValue(member, "opacity", {}, Written(value));
    return member;
}

} // namespace

TEST_CASE("what is not touched is written back to the byte") {
    const std::string text = "{\n  \"fill\" : \"automatic\",\n  \"groups\" : [\n    {\n      \"layers\" : [\n\n      ],\n      \"opacity\" : 0.10000000000000000555\n    }\n  ],\n  \"name\" : \"a\\/b\\u00e9\"\n}";
    const std::optional<IconDocument> document = IconDocument::FromJson(text, nullptr);
    REQUIRE(document);
    CHECK(document->ToJson() == text);
    CHECK(document->icon.Name() == "a/b\xC3\xA9");
}

TEST_CASE("a text that is not a document does not open") {
    for (const char* text : {"", "[]", "{}", "{\"groups\" : 1}", "{\"groups\" : []} x", "{\"groups\" : [1]}", "{\"groups\" : [{\"layers\" : [2]}]}"}) {
        CAPTURE(text);
        std::string error;
        CHECK_FALSE(IconDocument::FromJson(text, &error));
        CHECK_FALSE(error.empty());
    }
}

TEST_CASE("the platform wins over the appearance, and the nearer platform over the farther") {
    Member member = WithOpacity(0.1);
    SetValue(member, "opacity", kDark, Written(0.2));
    SetValue(member, "opacity", {Idiom::Square, Appearance::Base}, Written(0.3));
    SetValue(member, "opacity", {Idiom::MacOS, Appearance::Base}, Written(0.4));
    CHECK(Resolve<double>(member, "opacity", {Idiom::WatchOS, Appearance::Light}) == 0.1);
    CHECK(Resolve<double>(member, "opacity", {Idiom::WatchOS, Appearance::Dark}) == 0.2);
    CHECK(Resolve<double>(member, "opacity", {Idiom::IOS, Appearance::Dark}) == 0.3);
    CHECK(Resolve<double>(member, "opacity", {Idiom::MacOS, Appearance::Dark}) == 0.4);
}

TEST_CASE("a property goes from plain to variations and back") {
    Member member = WithOpacity(0.5);
    CHECK(member.properties.Find("opacity") != nullptr);
    SetValue(member, "opacity", kDark, Written(0.7));
    CHECK(member.properties.Find("opacity") == nullptr);
    CHECK(SlotsOf(member, "opacity") == std::vector<Slot>{{}, kDark});
    SetValue(member, "opacity", kDark, std::nullopt);
    CHECK(member.properties.Find("opacity-specializations") == nullptr);
    CHECK(Resolve<double>(member, "opacity", kDark) == 0.5);
    SetValue(member, "opacity", {}, std::nullopt);
    CHECK(member.properties.Members().empty());
}

TEST_CASE("a variation for a language stays, and does not win here") {
    Member member;
    member.properties = *Json::Parse(R"({"opacity-specializations":[{"value":1},{"localization":"ar","value":0.2}]})");
    CHECK(Resolve<double>(member, "opacity", kWatch) == 1.0);
    SetValue(member, "opacity", kWatch, Written(0.5));
    CHECK(member.properties.Find("opacity-specializations")->Elements().size() == 3);
}

TEST_CASE("one gesture is one step, and undoing to what was saved is not edited") {
    History history(IconDocument::New());
    const auto name = [](const char* text) { return [text](IconDocument& document) { document.icon.properties.Set("name", Written(text)); }; };
    history.Edit("Rename", name("a"), 7);
    history.Edit("Rename", name("b"), 7);
    history.MarkSaved();
    history.Edit("Move", name("c"));
    CHECK(history.Edited());
    history.Undo();
    CHECK(history.Document().icon.Name() == "b");
    CHECK_FALSE(history.Edited());
    history.Undo();
    CHECK(history.Edited());
    CHECK_FALSE(history.CanUndo());
    history.Redo();
    history.Redo();
    CHECK(history.Document().icon.Name() == "c");
    CHECK(history.UndoName() == "Move");
}

TEST_CASE("a different picture of the same name gets a name of its own") {
    IconDocument document = IconDocument::New();
    const auto picture = [](int byte) { return std::make_shared<const std::vector<std::byte>>(1, std::byte(byte)); };
    CHECK(document.AddPicture("a.svg", picture(1)) == "a.svg");
    CHECK(document.AddPicture("a.svg", picture(1)) == "a.svg");
    CHECK(document.AddPicture("a.svg", picture(2)) == "a 2.svg");
}

// ICON_COMPOSER_DOCUMENTS names a folder of icon documents. Those the application wrote come back to the byte; a person has laid some out by hand.
TEST_CASE("the documents of a folder come back whole") {
    const char* folder = std::getenv("ICON_COMPOSER_DOCUMENTS");
    if (folder == nullptr) return;
    int read = 0, exact = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (entry.path().filename() != "icon.json") continue;
        CAPTURE(entry.path().parent_path().string());
        std::string error;
        const std::optional<IconDocument> document = IconDocument::Open(entry.path().parent_path(), &error);
        CHECK_MESSAGE(document, error);
        if (!document) continue;
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), {}};
        CHECK(document->ToJson() == Json::Write(*Json::Parse(text)));
        ++read, exact += document->ToJson() == text;
    }
    MESSAGE(read, " documents, ", exact, " to the byte");
}
