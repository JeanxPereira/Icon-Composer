#include "Document/Json.h"

#include <algorithm>
#include <charconv>
#include <cstdint>

namespace IconComposer::Json {

namespace {

void AppendUtf8(std::string& out, std::uint32_t code) {
    const auto put = [&](std::uint32_t byte) { out += static_cast<char>(static_cast<unsigned char>(byte)); };
    if (code < 0x80) {
        put(code);
    } else if (code < 0x800) {
        put(0xC0 | (code >> 6)), put(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        put(0xE0 | (code >> 12)), put(0x80 | ((code >> 6) & 0x3F)), put(0x80 | (code & 0x3F));
    } else {
        put(0xF0 | (code >> 18)), put(0x80 | ((code >> 12) & 0x3F)), put(0x80 | ((code >> 6) & 0x3F)), put(0x80 | (code & 0x3F));
    }
}

std::optional<std::uint32_t> Hex4(std::string_view text) {
    if (text.size() < 4) return std::nullopt;
    std::uint32_t code = 0;
    const auto read = std::from_chars(text.data(), text.data() + 4, code, 16);
    if (read.ec != std::errc() || read.ptr != text.data() + 4) return std::nullopt;
    return code;
}

std::optional<std::string> Unescaped(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '\\') {
            out += raw[i];
            continue;
        }
        if (++i >= raw.size()) return std::nullopt;
        switch (raw[i]) {
            case '"': case '\\': case '/': out += raw[i]; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                std::optional<std::uint32_t> code = Hex4(raw.substr(i + 1));
                if (!code) return std::nullopt;
                i += 4;
                if (*code >= 0xD800 && *code < 0xDC00 && raw.substr(i + 1, 2) == "\\u") {
                    const std::optional<std::uint32_t> low = Hex4(raw.substr(i + 3));
                    if (low && *low >= 0xDC00 && *low < 0xE000) code = 0x10000 + ((*code - 0xD800) << 10) + (*low - 0xDC00), i += 6;
                }
                AppendUtf8(out, *code);
                break;
            }
            default: return std::nullopt;
        }
    }
    return out;
}

std::string Escaped(std::string_view text) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '/': out += "\\/"; break;   // JSONEncoder's, unless told otherwise
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    out += "\\u00";
                    out += kHex[(c >> 4) & 0xF];
                    out += kHex[c & 0xF];
                } else {
                    out += c;
                }
        }
    }
    return out;
}

class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {}

    std::optional<Value> Whole() {
        std::optional<Value> value = Next(0);
        Space();
        if (at_ != text_.size()) return std::nullopt;
        return value;
    }

private:
    static constexpr int kDeepest = 128;

    char Peek() const { return at_ < text_.size() ? text_[at_] : '\0'; }
    bool Take(char c) {
        if (Peek() != c) return false;
        ++at_;
        return true;
    }
    void Space() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' || text_[at_] == '\n' || text_[at_] == '\r')) ++at_;
    }
    bool Word(std::string_view word) {
        if (!text_.substr(at_).starts_with(word)) return false;
        at_ += word.size();
        return true;
    }
    bool Digits() {
        const std::size_t start = at_;
        while (Peek() >= '0' && Peek() <= '9') ++at_;
        return at_ != start;
    }

    std::optional<Value> Next(int depth) {
        if (depth > kDeepest) return std::nullopt;
        Space();
        switch (Peek()) {
            case 'n': return Word("null") ? std::optional(Value()) : std::nullopt;
            case 't': return Word("true") ? std::optional(Value::Bool(true)) : std::nullopt;
            case 'f': return Word("false") ? std::optional(Value::Bool(false)) : std::nullopt;
            case '"': {
                std::optional<std::string> raw = RawText();
                return raw ? std::optional(Value::RawString(std::move(*raw))) : std::nullopt;
            }
            case '[': return List(depth);
            case '{': return Map(depth);
            default: return NumberText();
        }
    }

    std::optional<std::string> RawText() {
        if (!Take('"')) return std::nullopt;
        const std::size_t start = at_;
        while (at_ < text_.size() && text_[at_] != '"') at_ += text_[at_] == '\\' ? 2 : 1;
        if (at_ >= text_.size()) return std::nullopt;
        return std::string(text_.substr(start, at_++ - start));
    }

    std::optional<Value> NumberText() {
        const std::size_t start = at_;
        Take('-');
        if (!Digits()) return std::nullopt;
        if (Take('.') && !Digits()) return std::nullopt;
        if (Peek() == 'e' || Peek() == 'E') {
            ++at_;
            if (Peek() == '+' || Peek() == '-') ++at_;
            if (!Digits()) return std::nullopt;
        }
        return Value::NumberText(std::string(text_.substr(start, at_ - start)));
    }

    std::optional<Value> List(int depth) {
        ++at_;
        std::vector<Value> elements;
        Space();
        if (Take(']')) return Value::Array();
        do {
            std::optional<Value> element = Next(depth + 1);
            if (!element) return std::nullopt;
            elements.push_back(std::move(*element));
            Space();
        } while (Take(','));
        if (!Take(']')) return std::nullopt;
        return Value::Array(std::move(elements));
    }

    std::optional<Value> Map(int depth) {
        ++at_;
        std::vector<Value::Member> members;
        Space();
        if (Take('}')) return Value::Object();
        do {
            Space();
            std::optional<std::string> key = RawText();
            Space();
            if (!key || !Take(':')) return std::nullopt;
            std::optional<Value> value = Next(depth + 1);
            if (!value) return std::nullopt;
            members.emplace_back(std::move(*key), std::move(*value));
            Space();
        } while (Take(','));
        if (!Take('}')) return std::nullopt;
        return Value::Object(std::move(members));
    }

    std::string_view text_;
    std::size_t at_ = 0;
};

void WriteInto(const Value& value, std::size_t depth, std::string& out) {
    const auto line = [&](std::size_t level) { out += '\n', out.append(level * 2, ' '); };
    switch (value.GetKind()) {
        case Value::Kind::Null: out += "null"; break;
        case Value::Kind::Bool: out += *value.AsBool() ? "true" : "false"; break;
        case Value::Kind::Number: out += value.Raw(); break;
        case Value::Kind::String: out += '"', out += value.Raw(), out += '"'; break;
        case Value::Kind::Array: {
            out += '[';
            if (value.Elements().empty()) out += '\n';   // an empty list has an empty line in it
            bool first = true;
            for (const Value& element : value.Elements()) {
                if (!first) out += ',';
                first = false;
                line(depth + 1);
                WriteInto(element, depth + 1, out);
            }
            line(depth);
            out += ']';
            break;
        }
        case Value::Kind::Object: {
            std::vector<const Value::Member*> sorted;
            for (const Value::Member& member : value.Members()) sorted.push_back(&member);
            std::ranges::sort(sorted, {}, [](const Value::Member* member) -> const std::string& { return member->first; });
            out += '{';
            if (sorted.empty()) out += '\n';
            bool first = true;
            for (const Value::Member* member : sorted) {
                if (!first) out += ',';
                first = false;
                line(depth + 1);
                out += '"', out += member->first, out += "\" : ";
                WriteInto(member->second, depth + 1, out);
            }
            line(depth);
            out += '}';
            break;
        }
    }
}

} // namespace

Value Value::Bool(bool value) {
    Value made;
    made.kind_ = Kind::Bool, made.bool_ = value;
    return made;
}

Value Value::Number(double value) {
    char text[64];
    const auto end = std::to_chars(text, text + sizeof text, value == 0.0 ? 0.0 : value);
    return NumberText(std::string(text, end.ptr));
}

Value Value::NumberText(std::string text) {
    Value made;
    made.kind_ = Kind::Number, made.text_ = std::move(text);
    return made;
}

Value Value::String(std::string_view text) { return RawString(Escaped(text)); }

Value Value::RawString(std::string raw) {
    Value made;
    made.kind_ = Kind::String, made.text_ = std::move(raw);
    return made;
}

Value Value::Array(std::vector<Value> elements) {
    Value made;
    made.kind_ = Kind::Array, made.elements_ = std::move(elements);
    return made;
}

Value Value::Object(std::vector<Member> members) {
    Value made;
    made.kind_ = Kind::Object, made.members_ = std::move(members);
    return made;
}

std::optional<bool> Value::AsBool() const { return kind_ == Kind::Bool ? std::optional(bool_) : std::nullopt; }

std::optional<double> Value::AsNumber() const {
    if (kind_ != Kind::Number) return std::nullopt;
    double value = 0.0;
    const auto read = std::from_chars(text_.data(), text_.data() + text_.size(), value);
    if (read.ec != std::errc() || read.ptr != text_.data() + text_.size()) return std::nullopt;
    return value;
}

std::optional<std::string> Value::AsString() const { return kind_ == Kind::String ? Unescaped(text_) : std::nullopt; }

const Value* Value::Find(std::string_view key) const {
    const auto found = std::ranges::find(members_, key, &Member::first);
    return found == members_.end() ? nullptr : &found->second;
}

Value* Value::Find(std::string_view key) {
    const auto found = std::ranges::find(members_, key, &Member::first);
    return found == members_.end() ? nullptr : &found->second;
}

void Value::Set(std::string_view key, Value value) {
    if (Value* here = Find(key)) *here = std::move(value);
    else members_.emplace_back(std::string(key), std::move(value));
}

bool Value::Erase(std::string_view key) {
    return std::erase_if(members_, [&](const Member& member) { return member.first == key; }) > 0;
}

std::optional<Value> Value::Take(std::string_view key) {
    Value* here = Find(key);
    if (here == nullptr) return std::nullopt;
    Value taken = std::move(*here);
    Erase(key);
    return taken;
}

std::optional<Value> Parse(std::string_view text) { return Reader(text).Whole(); }

std::string Write(const Value& value) {
    std::string out;
    WriteInto(value, 0, out);
    return out;
}

} // namespace IconComposer::Json
