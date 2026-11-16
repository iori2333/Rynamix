#include "dnx/json.h"

#include "dnx/pathutil.h"

#include <charconv>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>

namespace dnx::json {

namespace {

struct Parser {
    const std::string& s;
    std::size_t i = 0;
    std::string err;

    explicit Parser(const std::string& text) : s(text) {}

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
            ++i;
    }
    bool eof() const { return i >= s.size(); }

    std::string parseString() {
        std::string out;
        if (i >= s.size() || s[i] != '"') { err = "expected string"; return out; }
        ++i;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) break;
            char e = s[i++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    if (i + 4 > s.size()) { err = "bad \\u"; return out; }
                    unsigned cp = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = s[i++];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                    }
                    // UTF-8 encode (BMP only; surrogate pairs are rare in these files)
                    if (cp < 0x80) out += (char)cp;
                    else if (cp < 0x800) {
                        out += (char)(0xC0 | (cp >> 6));
                        out += (char)(0x80 | (cp & 0x3F));
                    } else {
                        out += (char)(0xE0 | (cp >> 12));
                        out += (char)(0x80 | ((cp >> 6) & 0x3F));
                        out += (char)(0x80 | (cp & 0x3F));
                    }
                    break;
                }
                default: out += e; break;
            }
        }
        if (i < s.size()) ++i;  // closing quote
        return out;
    }

    static bool isDigit(char c) { return c >= '0' && c <= '9'; }

    ValuePtr parseValue(int depth = 0) {
        if (depth > 200) { err = "nesting too deep"; return nullptr; }
        ws();
        if (eof()) { err = "unexpected end"; return nullptr; }
        auto v = std::make_shared<Value>();
        char c = s[i];
        if (c == '{') {
            ++i; v->type = Value::Type::Object; ws();
            if (i < s.size() && s[i] == '}') { ++i; return v; }
            while (!eof()) {
                ws();
                std::string key = parseString();
                if (!err.empty()) return nullptr;
                ws();
                if (eof() || s[i] != ':') { err = "expected ':'"; return nullptr; }
                ++i;
                auto child = parseValue(depth + 1);
                if (!child) return nullptr;
                v->obj[key] = child;
                ws();
                if (eof()) { err = "unterminated object"; return nullptr; }
                if (s[i] == ',') { ++i; continue; }
                if (s[i] == '}') { ++i; return v; }
                err = "expected ',' or '}'";
                return nullptr;
            }
            err = "unterminated object";
            return nullptr;
        }
        if (c == '[') {
            ++i; v->type = Value::Type::Array; ws();
            if (i < s.size() && s[i] == ']') { ++i; return v; }
            while (!eof()) {
                auto child = parseValue(depth + 1);
                if (!child) return nullptr;
                v->arr.push_back(child);
                ws();
                if (eof()) { err = "unterminated array"; return nullptr; }
                if (s[i] == ',') { ++i; continue; }
                if (s[i] == ']') { ++i; return v; }
                err = "expected ',' or ']'";
                return nullptr;
            }
            err = "unterminated array";
            return nullptr;
        }
        if (c == '"') {
            v->type = Value::Type::String;
            v->str = parseString();
            return err.empty() ? v : nullptr;
        }
        if (c == 't' && s.compare(i, 4, "true") == 0) { i += 4; v->type = Value::Type::Bool; v->b = true; return v; }
        if (c == 'f' && s.compare(i, 5, "false") == 0) { i += 5; v->type = Value::Type::Bool; return v; }
        if (c == 'n' && s.compare(i, 4, "null") == 0) { i += 4; return v; }
        if (c == '-' || isDigit(c)) {
            const std::size_t start = i;
            if (s[i] == '-') ++i;
            while (i < s.size() && isDigit(s[i])) ++i;
            if (i < s.size() && s[i] == '.') {
                ++i;
                while (i < s.size() && isDigit(s[i])) ++i;
            }
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                ++i;
                if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
                while (i < s.size() && isDigit(s[i])) ++i;
            }
            v->type = Value::Type::Number;
            double out = 0;
            const char* first = s.data() + start;
            const char* last = s.data() + i;
            auto [ptr, ec] = std::from_chars(first, last, out);
            v->num = (ec == std::errc{} && ptr == last) ? out : 0.0;
            return v;
        }
        err = std::string("unexpected char '") + c + "'";
        return nullptr;
    }
};

}  // namespace

ValuePtr Value::parse(const std::string& text, std::string* err) {
    Parser p(text);
    auto v = p.parseValue();
    if (!v && err) *err = p.err;
    else if (err) err->clear();
    return v;
}

ValuePtr Value::parseFile(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (err) *err = "cannot open " + path; return nullptr; }
    std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    return parse(text, err);
}

ValuePtr Value::parseFile(const std::filesystem::path& path, std::string* err) {
    // std::ifstream has a wide-path constructor on Windows, so this keeps the
    // original UTF-16 name intact.
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (err) *err = "cannot open " + pathToUtf8(path);
        return nullptr;
    }
    std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    return parse(text, err);
}

}  // namespace dnx::json
