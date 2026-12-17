#pragma once
// Minimal UTF-16 JSON value, parser and compact serializer for the native UI.
// No external dependency; protocol is newline-delimited JSON from the C++ engine.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ac3::json {

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) out.push_back(char(cp));
    else if (cp <= 0x7FF) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

inline std::string wideToUtf8(const std::wstring& w) {
    std::string out;
    out.reserve(w.size() * 2);
    for (size_t i = 0; i < w.size(); ++i) {
        uint32_t cp = uint16_t(w[i]);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < w.size()) {
            uint32_t lo = uint16_t(w[i + 1]);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                ++i;
            }
        }
        appendUtf8(out, cp);
    }
    return out;
}

inline bool decodeUtf8(const std::string& s, size_t& pos, uint32_t& cp) {
    if (pos >= s.size()) return false;
    unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c < 0x80) { cp = c; ++pos; return true; }
    int extra = 0; uint32_t value = 0;
    if ((c & 0xE0) == 0xC0) { extra = 1; value = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { extra = 2; value = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { extra = 3; value = c & 0x07; }
    else return false;
    if (pos + size_t(extra) >= s.size()) return false;
    for (int i = 1; i <= extra; ++i) {
        unsigned char n = static_cast<unsigned char>(s[pos + i]);
        if ((n & 0xC0) != 0x80) return false;
        value = (value << 6) | (n & 0x3F);
    }
    pos += extra + 1;
    cp = value;
    return true;
}

inline std::wstring utf8ToWide(const std::string& s) {
    std::wstring out;
    size_t pos = 0;
    while (pos < s.size()) {
        uint32_t cp = 0;
        size_t before = pos;
        if (!decodeUtf8(s, pos, cp)) { out.push_back(wchar_t(0xFFFD)); pos = before + 1; continue; }
        if (cp <= 0xFFFF) out.push_back(wchar_t(cp));
        else {
            cp -= 0x10000;
            out.push_back(wchar_t(0xD800 + (cp >> 10)));
            out.push_back(wchar_t(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::wstring string;
    std::vector<Json> array;
    std::vector<std::pair<std::wstring, Json>> object;

    static Json null() { return Json(); }
    static Json makeBool(bool v) { Json j; j.type = Type::Bool; j.boolean = v; return j; }
    static Json makeNumber(double v) { Json j; j.type = Type::Number; j.number = v; return j; }
    static Json makeString(const std::wstring& v) { Json j; j.type = Type::String; j.string = v; return j; }
    static Json makeArray() { Json j; j.type = Type::Array; return j; }
    static Json makeObject() { Json j; j.type = Type::Object; return j; }

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    const Json* find(const std::wstring& key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : object) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    // Case-insensitive lookup used for user-editable settings compatibility.
    const Json* findCI(const wchar_t* key) const {
        if (type != Type::Object) return nullptr;
        std::wstring lowered;
        for (const wchar_t* p = key; *p; ++p) lowered.push_back(towlower(*p));
        for (const auto& kv : object) {
            if (kv.first.size() != lowered.size()) continue;
            bool equal = true;
            for (size_t i = 0; i < kv.first.size(); ++i)
                if (towlower(kv.first[i]) != lowered[i]) { equal = false; break; }
            if (equal) return &kv.second;
        }
        return nullptr;
    }
    Json& set(const std::wstring& key, Json value) {
        if (type != Type::Object) { type = Type::Object; object.clear(); }
        for (auto& kv : object) if (kv.first == key) { kv.second = std::move(value); return kv.second; }
        object.emplace_back(key, std::move(value));
        return object.back().second;
    }
    void push(Json value) {
        if (type != Type::Array) { type = Type::Array; array.clear(); }
        array.push_back(std::move(value));
    }
    std::wstring getString(const wchar_t* key, const std::wstring& fallback = L"") const {
        const Json* v = find(key);
        return v && v->isString() ? v->string : fallback;
    }
    bool getBool(const wchar_t* key, bool fallback = false) const {
        const Json* v = find(key);
        return v && v->isBool() ? v->boolean : fallback;
    }
    double getNumber(const wchar_t* key, double fallback = 0) const {
        const Json* v = find(key);
        return v && v->isNumber() ? v->number : fallback;
    }
};

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {}
    Json parse() {
        skip();
        Json value = value_();
        skip();
        if (pos_ != text_.size()) fail("trailing data");
        return value;
    }
private:
    const std::string& text_;
    size_t pos_ = 0;
    int depth_ = 0;

    [[noreturn]] void fail(const char* message) { throw std::runtime_error(std::string("JSON parse error: ") + message); }
    void skip() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
            else break;
        }
    }
    bool consume(char c) { if (pos_ < text_.size() && text_[pos_] == c) { ++pos_; return true; } return false; }
    Json value_() {
        if (++depth_ > 96) fail("nesting too deep");
        skip();
        if (pos_ >= text_.size()) fail("unexpected end");
        char c = text_[pos_];
        Json result;
        if (c == '{') result = object_();
        else if (c == '[') result = array_();
        else if (c == '"') result = Json::makeString(string_());
        else if (c == 't') { literal_("true"); result = Json::makeBool(true); }
        else if (c == 'f') { literal_("false"); result = Json::makeBool(false); }
        else if (c == 'n') { literal_("null"); result = Json::null(); }
        else result = number_();
        --depth_;
        return result;
    }
    void literal_(const char* word) {
        size_t n = std::strlen(word);
        if (text_.compare(pos_, n, word) != 0) fail("invalid literal");
        pos_ += n;
    }
    Json number_() {
        const char* start = text_.c_str() + pos_;
        char* end = nullptr;
        double value = std::strtod(start, &end);
        if (end == start || !std::isfinite(value)) fail("invalid number");
        pos_ += size_t(end - start);
        return Json::makeNumber(value);
    }
    std::wstring string_() {
        if (!consume('"')) fail("expected string");
        std::wstring out;
        while (pos_ < text_.size()) {
            unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= text_.size()) fail("unterminated escape");
                char e = text_[pos_++];
                switch (e) {
                    case '"': out.push_back(L'"'); break;
                    case '\\': out.push_back(L'\\'); break;
                    case '/': out.push_back(L'/'); break;
                    case 'b': out.push_back(L'\b'); break;
                    case 'f': out.push_back(L'\f'); break;
                    case 'n': out.push_back(L'\n'); break;
                    case 'r': out.push_back(L'\r'); break;
                    case 't': out.push_back(L'\t'); break;
                    case 'u': {
                        if (pos_ + 4 > text_.size()) fail("bad unicode escape");
                        uint32_t unit = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = text_[pos_++];
                            unit <<= 4;
                            if (h >= '0' && h <= '9') unit |= uint32_t(h - '0');
                            else if (h >= 'a' && h <= 'f') unit |= uint32_t(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') unit |= uint32_t(h - 'A' + 10);
                            else fail("bad hex digit");
                        }
                        out.push_back(wchar_t(unit));
                        break;
                    }
                    default: fail("unknown escape");
                }
            } else if (c < 0x80) {
                out.push_back(wchar_t(c));
            } else {
                // Decode one UTF-8 sequence starting at pos_-1.
                --pos_;
                uint32_t cp = 0;
                if (!decodeUtf8(text_, pos_, cp)) fail("invalid UTF-8");
                if (cp <= 0xFFFF) out.push_back(wchar_t(cp));
                else {
                    cp -= 0x10000;
                    out.push_back(wchar_t(0xD800 + (cp >> 10)));
                    out.push_back(wchar_t(0xDC00 + (cp & 0x3FF)));
                }
            }
            if (c < 0x20) fail("control character in string");
        }
        fail("unterminated string");
    }
    Json array_() {
        consume('[');
        Json result = Json::makeArray();
        skip();
        if (consume(']')) return result;
        while (true) {
            result.array.push_back(value_());
            skip();
            if (consume(',')) { skip(); continue; }
            if (consume(']')) return result;
            fail("expected ',' or ']'");
        }
    }
    Json object_() {
        consume('{');
        Json result = Json::makeObject();
        skip();
        if (consume('}')) return result;
        while (true) {
            skip();
            std::wstring key = string_();
            skip();
            if (!consume(':')) fail("expected ':'");
            result.set(key, value_());
            skip();
            if (consume(',')) { skip(); continue; }
            if (consume('}')) return result;
            fail("expected ',' or '}'");
        }
    }
};

inline Json parse(const std::string& utf8) { return Parser(utf8).parse(); }

inline void escapeString(std::string& out, const std::wstring& w) {
    out.push_back('"');
    for (wchar_t wc : w) {
        uint32_t c = uint16_t(wc);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof(buf), "\\u%04x", unsigned(c)); out += buf; }
                else if (c < 0x80) out.push_back(char(c));
                else appendUtf8(out, c);
                break;
        }
    }
    out.push_back('"');
}

inline void write(std::string& out, const Json& j) {
    switch (j.type) {
        case Json::Type::Null: out += "null"; break;
        case Json::Type::Bool: out += j.boolean ? "true" : "false"; break;
        case Json::Type::Number: {
            double v = j.number;
            if (!std::isfinite(v)) { out += "0"; break; }
            if (std::floor(v) == v && std::fabs(v) < 1e15) {
                char buf[40]; std::snprintf(buf, sizeof(buf), "%.0f", v); out += buf;
            } else {
                char buf[48]; std::snprintf(buf, sizeof(buf), "%.17g", v); out += buf;
            }
            break;
        }
        case Json::Type::String: escapeString(out, j.string); break;
        case Json::Type::Array: {
            out.push_back('[');
            for (size_t i = 0; i < j.array.size(); ++i) { if (i) out.push_back(','); write(out, j.array[i]); }
            out.push_back(']');
            break;
        }
        case Json::Type::Object: {
            out.push_back('{');
            for (size_t i = 0; i < j.object.size(); ++i) {
                if (i) out.push_back(',');
                escapeString(out, j.object[i].first);
                out.push_back(':');
                write(out, j.object[i].second);
            }
            out.push_back('}');
            break;
        }
    }
}

inline std::string serialize(const Json& value) {
    std::string out;
    write(out, value);
    return out;
}

} // namespace ac3::json
