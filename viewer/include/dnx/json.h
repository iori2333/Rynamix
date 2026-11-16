// Minimal JSON reader -- enough for the chart/song files the pipeline emits.
// No external dependency, no allocations beyond the parsed tree.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dnx::json {

class Value;
using ValuePtr = std::shared_ptr<Value>;

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<ValuePtr> arr;
    std::map<std::string, ValuePtr> obj;

    bool isNull() const { return type == Type::Null; }
    bool isNum() const { return type == Type::Number; }
    bool isStr() const { return type == Type::String; }
    bool isArr() const { return type == Type::Array; }
    bool isObj() const { return type == Type::Object; }

    double asNum(double def = 0) const { return isNum() ? num : def; }
    int asInt(int def = 0) const { return isNum() ? (int)num : def; }
    std::string asStr(const std::string& def = {}) const { return isStr() ? str : def; }

    const Value* get(const std::string& k) const {
        if (!isObj()) return nullptr;
        auto it = obj.find(k);
        return it == obj.end() ? nullptr : it->second.get();
    }
    const Value* at(size_t i) const {
        if (!isArr() || i >= arr.size()) return nullptr;
        return arr[i].get();
    }

    static ValuePtr parse(const std::string& text, std::string* err = nullptr);
    static ValuePtr parseFile(const std::string& path, std::string* err = nullptr);
    // Path overload: never round-trips through a narrow string, which would
    // corrupt names Windows stores as UTF-16 (e.g. "Anökumene").
    static ValuePtr parseFile(const std::filesystem::path& path,
                              std::string* err = nullptr);
};

}  // namespace dnx::json
