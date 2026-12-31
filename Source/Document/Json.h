#pragma once

// The JSON of an icon document. A number keeps the text it was written with and a string its raw bytes, so what an edit does not touch is
// written back to the byte.

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace IconComposer::Json {

class Value {
public:
    using Member = std::pair<std::string, Value>;
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Value() = default;
    static Value Bool(bool value);
    static Value Number(double value);   // the shortest text that reads back the same, without ".0"
    static Value NumberText(std::string text);
    static Value String(std::string_view text);
    static Value RawString(std::string raw);   // the bytes between the quotes
    static Value Array(std::vector<Value> elements = {});
    static Value Object(std::vector<Member> members = {});

    Kind GetKind() const { return kind_; }
    bool IsObject() const { return kind_ == Kind::Object; }
    bool IsArray() const { return kind_ == Kind::Array; }

    std::optional<bool> AsBool() const;
    std::optional<double> AsNumber() const;
    std::optional<std::string> AsString() const;   // its escapes read

    const std::string& Raw() const { return text_; }
    const std::vector<Value>& Elements() const { return elements_; }
    std::vector<Value>& Elements() { return elements_; }
    const std::vector<Member>& Members() const { return members_; }

    const Value* Find(std::string_view key) const;
    Value* Find(std::string_view key);
    void Set(std::string_view key, Value value);
    bool Erase(std::string_view key);
    std::optional<Value> Take(std::string_view key);

    bool operator==(const Value&) const = default;

private:
    Kind kind_ = Kind::Null;
    bool bool_ = false;
    std::string text_;
    std::vector<Value> elements_;
    std::vector<Member> members_;
};

// The whole text is one value, or none.
std::optional<Value> Parse(std::string_view text);
// As the application writes it: two spaces a level, " : " after a key, keys sorted, no line at the end.
std::string Write(const Value& value);

} // namespace IconComposer::Json
