#include "blenderborn/io/json.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace bb {
    static const Json kNull;
    int Json::asInteger(int fallback) const {
        double v = asNumber(fallback);
        if (!(v > INT_MIN)) {
            return INT_MIN;
        }
        return v >= INT_MAX ? INT_MAX : int(v);
    }

    const Json& Json::operator[](std::string_view key) const {
        for (auto& m : members_) {
            if (m.first == key) {
                return m.second;
            }
        }

        return kNull;
    }

    const Json& Json::at(size_t i) const {
        return i < items_.size() ? items_[i] : kNull;
    }

    Json& Json::set(std::string key, Json json) {
        type_ = Object;
        members_.emplace_back(std::move(key), std::move(json));
        return *this;
    }

    Json& Json::push(Json json) {
        type_ = Array;
        items_.push_back(std::move(json));
        return *this;
    }

    static void quote(std::string& out, const std::string& s) {
        out += '"';
        for (unsigned char character : s) {
            if (character == '"' || character == '\\') {
                out += '\\';
                out += char(character);
            } else if (character == '\n') {
                out += "\\n";
            } else if (character < 32) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", character);
                out += b;
            } else {
                out += char(character);
            }
        }

        out += '"';
    }

    void Json::write(std::string& out, int indent) const {
        auto newLine = [&](int n) {
            if (indent >= 0) {
                out += '\n';
                out.append(size_t(n) * 2, ' ');
            }
        };

        char digits[40];
        switch (type_) {
            case Null:
                out += "null";
                break;
            case Bool:
                out += number_ ? "true" : "false";
                break;
            case Number:
                std::snprintf(
                    digits,
                    sizeof digits,
                    single_ ? "%.9g" : "%.17g",
                    std::isfinite(number_) ? number_ : 0.0
                );

                out += digits;
                break;
            case String:
                quote(out, text_);
                break;

            case Array: {
                bool flat = true;   // number rows stay on one line
                for (auto& json : items_) {
                    flat &= json.type_ != Object && json.type_ != Array;
                }

                out += '[';
                for (size_t i = 0; i < items_.size(); ++i) {
                    if (i) {
                        out += ',';
                    }
                    if (!flat) {
                        newLine(indent + 1);
                    }

                    items_[i].write(out, indent < 0 || flat ? -1 : indent + 1);
                }

                if (!flat && !items_.empty()) {
                    newLine(indent);
                }

                out += ']';
                break;
            }
            case Object:
                out += '{';
                for (size_t i = 0; i < members_.size(); ++i) {
                    if (i) {
                        out += ',';
                    }

                    newLine(indent + 1);
                    quote(out, members_[i].first);
                    out += indent >= 0 ? ": " : ":";
                    members_[i].second.write(out, indent < 0 ? -1 : indent + 1);
                }

                if (!members_.empty()) {
                    newLine(indent);
                }

                out += '}';
                break;
        }
    }

    std::string Json::dump(bool pretty) const {
        std::string o;
        write(o, pretty ? 0 : -1);
        return o;
    }

    namespace {
        struct Parser {
            std::string_view source;
            size_t at = 0;
            std::string error;
            bool fail(const char* m) {
                if (error.empty()) {
                    error = std::string(m) + " at byte " + std::to_string(at);
                }
                return false;
            }

            void skipSpace() {
                while (at < source.size()
                       && (source[at] == ' ' || source[at] == '\t' || source[at] == '\n' || source[at] == '\r')) {
                    ++at;
                }
            }

            bool lit(std::string_view w) {
                if (source.substr(at, w.size()) != w) {
                    return fail("unexpected token");
                }
                at += w.size();
                return true;
            }

            static void utf8(std::string& out, unsigned code) {
                if (code < 0x80) {
                    out += char(code);
                } else if (code < 0x800) {
                    out += char(0xC0 | code >> 6);
                    out += char(0x80 | (code & 63));
                } else if (code < 0x10000) {
                    out += char(0xE0 | code >> 12);
                    out += char(0x80 | (code >> 6 & 63));
                    out += char(0x80 | (code & 63));
                } else {
                    out += char(0xF0 | code >> 18);
                    out += char(0x80 | (code >> 12 & 63));
                    out += char(0x80 | (code >> 6 & 63));

                    out += char(0x80 | (code & 63));
                }
            }

            bool hex4(unsigned& v) {
                if (at + 4 > source.size()) {
                    return fail("bad \\u escape");
                }

                v = unsigned(std::strtoul(std::string(source.substr(at, 4)).c_str(), nullptr, 16));
                at += 4;
                return true;
            }

            bool string(std::string& out) {
                if (at >= source.size() || source[at] != '"') {
                    return fail("expected string");
                }

                for (++at; at < source.size() && source[at] != '"'; ++at) {
                    if (source[at] != '\\') {
                        out += source[at];
                        continue;
                    }

                    if (++at >= source.size()) {
                        break;
                    }

                    char character = source[at];
                    if (character == 'n') {
                        out += '\n';
                    } else if (character == 't') {
                        out += '\t';
                    } else if (character == 'r') {
                        out += '\r';
                    } else if (character == 'b') {
                        out += '\b';
                    } else if (character == 'f') {
                        out += '\f';
                    } else if (character == 'u') {
                        unsigned code = 0, w = 0;
                        ++at;
                        if (!hex4(code)) {
                            return false;
                        }

                        if (code >= 0xD800 && code < 0xDC00 && source.substr(at, 2) == "\\u") {
                            at += 2;
                            if (!hex4(w)) {
                                return false;
                            }
                            code = 0x10000 + ((code - 0xD800) << 10) + (w - 0xDC00);
                        }

                        utf8(out, code);
                        --at;
                    } else {
                        out += character;
                    }
                }

                if (at >= source.size()) {
                    return fail("unterminated string");
                }

                ++at;
                return true;
            }

            bool value(Json& json, int depth) {
                if (depth > 64) {
                    return fail("nested too deeply");
                }

                skipSpace();
                if (at >= source.size()) {
                    return fail("unexpected end");
                }

                char character = source[at];
                if (character == '{') {
                    json = Json::object();
                    ++at;
                    skipSpace();

                    if (at < source.size() && source[at] == '}') {
                        ++at;
                        return true;
                    }

                    for (;;) {
                        std::string key;
                        Json item;
                        skipSpace();

                        if (!string(key)) {
                            return false;
                        }

                        skipSpace();
                        if (at >= source.size() || source[at++] != ':') {
                            return fail("expected ':'");
                        }
                        if (!value(item, depth + 1)) {
                            return false;
                        }

                        json.set(std::move(key), std::move(item));
                        skipSpace();
                        if (at < source.size() && source[at] == ',') {
                            ++at;
                            continue;
                        }

                        if (at < source.size() && source[at] == '}') {
                            ++at;
                            return true;
                        }

                        return fail("expected ',' or '}'");
                    }
                }

                if (character == '[') {
                    json = Json::array();
                    ++at;
                    skipSpace();

                    if (at < source.size() && source[at] == ']') {
                        ++at;
                        return true;
                    }

                    for (;;) {
                        Json item;
                        if (!value(item, depth + 1)) {
                            return false;
                        }

                        json.push(std::move(item));
                        skipSpace();
                        if (at < source.size() && source[at] == ',') {
                            ++at;
                            continue;
                        }

                        if (at < source.size() && source[at] == ']') {
                            ++at;
                            return true;
                        }

                        return fail("expected ',' or ']'");
                    }
                }

                if (character == '"') {
                    std::string v;
                    if (!string(v)) {
                        return false;
                    }

                    json = Json(std::move(v));
                    return true;
                }

                if (character == 't') {
                    json = Json(true);
                    return lit("true");
                }

                if (character == 'f') {
                    json = Json(false);
                    return lit("false");
                }

                if (character == 'n') {
                    json = Json();
                    return lit("null");
                }

                size_t end = source.find_first_not_of("+-0123456789.eE", at);
                if (end == at) {
                    return fail("unexpected character");
                }

                std::string n(source.substr(at, end == source.npos ? source.npos : end - at));
                char* endp;
                double d = std::strtod(n.c_str(), &endp);

                if (*endp) {
                    return fail("bad number");
                }

                json = Json(d);
                at = end == source.npos ? source.size() : end;
                return true;
            }
        };
    }   // namespace
    bool Json::parse(std::string_view text, Json& out, std::string& reason) {
        if (text.substr(0, 3) == "\xEF\xBB\xBF") {
            text.remove_prefix(3);
        }

        Parser parser{text, 0, {}};
        if (parser.value(out, 0)) {
            parser.skipSpace();
            if (parser.at == text.size()) {
                return true;
            }
            parser.fail("trailing data");
        }

        reason = parser.error;
        return false;
    }
}   // namespace bb
