// The manual window. Its pages are the Markdown files of docs/manual, read from the mod's folder.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace bb {
    class Keymap;
    class Manual {
    public:
        Manual(std::string folder, Keymap& keys, std::function<void(const std::string&)> run)
            : folder_(std::move(folder))
            , keys_(keys)
            , run_(std::move(run)) {}

        void open(const std::string& page, int line = -1);   // a file name such as "faces.md"
        void draw();
        bool shown = false;
        std::string page() const {
            return at_;
        }

        std::string search;

        struct Block {
            enum Kind { Text,
                        Heading,
                        Bullet,
                        Number,
                        Note,
                        Table } kind = Text;
            int level = 0;   // of a heading, or a list item's number
            std::string text;   // cells are split by '\t', rows by '\n'
        };
        struct Page {
            std::string file, title, section;
            std::vector<Block> blocks;
        };
        struct Hit {
            size_t page;
            int block;
            std::string heading, text;
            int score;
        };
        static std::vector<Block> parse(const std::string& markdown);
        std::vector<Hit> find(const std::string& words) const;
        const std::vector<Page>& pages() {
            load();
            return pages_;
        }

    private:
        struct Place {
            std::string page;
            float scroll;
        };
        void load();
        std::string shortcuts() const;
        const Page* get(const std::string& file) const;
        void go(const std::string& page, float scroll);
        void follow(const std::string& link);
        void contents();
        void body(const Page& page);
        // Text with **bold**, *italic*, `code` and links, wrapped to the space there is.
        void flow(const std::string& text, float size, unsigned color, bool bold = false);

        std::string folder_, at_, hitsFor_;
        Keymap& keys_;
        std::function<void(const std::string&)> run_;
        std::vector<Page> pages_;
        std::vector<Hit> hits_;
        std::vector<Place> back_, forward_;
        bool loaded_ = false, front_ = false;
        int toBlock_ = -1, ids_ = 0;
        float scrollTo_ = -1, scroll_ = 0;
    };
}   // namespace bb
