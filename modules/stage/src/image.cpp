#include "blenderborn/stage/image.h"

#include <array>

#include "blenderborn/io/project.h"

namespace bb {
    // PNG with stored (uncompressed) deflate blocks: no zlib dependency, and fast to write during a bake.
    bool writePng(const std::string& path, const Image& image, std::string& error) {
        static const auto table = [] {
            std::array<uint32_t, 256> table{};
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k) {
                    c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                }
                table[i] = c;
            }

            return table;
        }();

        auto be = [](std::string& s, uint32_t v) {
            for (int i = 3; i >= 0; --i) {
                s += char(v >> (8 * i));
            }
        };

        std::string out = "\x89PNG\r\n\x1a\n";
        auto chunk = [&](const char* tag, const std::string& body) {
            be(out, uint32_t(body.size()));
            std::string t = tag + body;

            uint32_t c = ~0u;
            for (unsigned char b : t) {
                c = table[(c ^ b) & 255] ^ (c >> 8);
            }

            out += t;
            be(out, ~c);
        };

        std::string head;
        be(head, uint32_t(image.width));
        be(head, uint32_t(image.height));
        head += std::string("\x08\x06\0\0\0", 5);
        chunk("IHDR", head);
        std::string raw;
        raw.reserve(image.pixels.size() + size_t(image.height));

        for (int y = 0; y < image.height; ++y) {
            raw += '\0';
            raw.append(reinterpret_cast<const char*>(image.at(0, y)), size_t(image.width) * 4);
        }

        std::string stream = "\x78\x01";
        uint32_t sumLow = 1, sumHigh = 0;

        for (size_t at = 0; at < raw.size(); at += 65535) {
            size_t length = std::min<size_t>(65535, raw.size() - at);
            stream += char(at + length == raw.size());
            stream += char(length & 255);
            stream += char(length >> 8);
            stream += char(~length & 255);
            stream += char(~length >> 8 & 255);
            stream.append(raw, at, length);

            for (size_t i = at; i < at + length; ++i) {
                sumLow = (sumLow + uint8_t(raw[i])) % 65521;
                sumHigh = (sumHigh + sumLow) % 65521;
            }
        }

        be(stream, sumHigh << 16 | sumLow);
        chunk("IDAT", stream);
        chunk("IEND", "");

        return writeFile(path, out, error);
    }
}   // namespace bb
