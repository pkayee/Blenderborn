// A small JSON value that never throws. A missing key or wrong type yields the supplied default, which
// is what makes old readers tolerate new files.
#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bb {
    class Json {
    public:
        enum Type { Null,
                    Bool,
                    Number,
                    String,
                    Array,
                    Object };
        Json() = default;
        Json(bool value)
            : type_(Bool)
            , number_(value) {}

        Json(double value)
            : type_(Number)
            , number_(value) {}

        Json(float value)
            : type_(Number)
            , number_(value)
            , single_(true) {}

        Json(int value)
            : type_(Number)
            , number_(value) {}

        Json(const char* value)
            : type_(String)
            , text_(value) {}

        Json(std::string value)
            : type_(String)
            , text_(std::move(value)) {}

        static Json array() {
            Json json;
            json.type_ = Array;
            return json;
        }

        static Json object() {
            Json json;
            json.type_ = Object;
            return json;
        }

        Type type() const {
            return type_;
        }

        bool isNull() const {
            return type_ == Null;
        }

        double asNumber(double fallback = 0) const {
            return type_ == Number || type_ == Bool ? number_ : fallback;
        }

        float asFloat(float fallback = 0) const {
            return float(asNumber(fallback));
        }

        int asInteger(int fallback = 0) const;   // clamped to int range
        bool asBool(bool fallback = false) const {
            return type_ == Bool || type_ == Number ? number_ != 0 : fallback;
        }

        std::string asText(std::string fallback = "") const {
            return type_ == String ? text_ : fallback;
        }

        const std::vector<Json>& items() const {
            return items_;
        }

        const std::vector<std::pair<std::string, Json>>& members() const {
            return members_;
        }

        const Json& operator[](std::string_view key) const;   // Null when absent
        const Json& at(size_t i) const;   // Null when out of range
        Json& set(std::string key, Json json);
        Json& push(Json json);

        std::string dump(bool pretty = false) const;
        static bool parse(std::string_view text, Json& out, std::string& error);

    private:
        void write(std::string& out, int indent) const;
        Type type_ = Null;
        double number_ = 0;
        bool single_ = false;   // write with float precision so values stay short but exact
        std::string text_;
        std::vector<Json> items_;
        std::vector<std::pair<std::string, Json>> members_;
    };
}   // namespace bb
