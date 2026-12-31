// Reads the small part of Markdown the manual uses, and shows it with a list of contents, search and working links.
// A link to run:some_command becomes a button that runs that command and shows its shortcut.
#include "manual.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "blenderborn/editor/editor.h"
#include "blenderborn/editor/keymap.h"
#include "blenderborn/io/project.h"
#include "blenderborn/core/text.h"
#include "ui.h"

namespace bb {
    using namespace ui;

    namespace {
        constexpr ImU32 kBody = IM_COL32(0xc2, 0xc4, 0xc8, 255);   // softer than white, which stands for bold: the font has one weight
        constexpr const char* kShortcutPage = "SHORTCUTS.md";
        std::string trimmed(std::string text) {
            while (!text.empty() && std::isspace((unsigned char)text.back())) {
                text.pop_back();
            }

            size_t i = 0;
            while (i < text.size() && std::isspace((unsigned char)text[i])) {
                ++i;
            }

            return text.substr(i);
        }

        // Without the marks, for search results and for measuring.
        std::string plain(const std::string& text) {
            std::string out;
            for (size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '*' || text[i] == '`' || text[i] == '[') {
                    continue;
                }

                if (text[i] == ']' && i + 1 < text.size() && text[i + 1] == '(') {
                    i = std::min(text.find(')', i), text.size());
                    continue;
                }

                out += text[i] == '\t' || text[i] == '\n' ? ' ' : text[i];
            }

            return out;
        }

        std::vector<std::string> cut(const std::string& t, char by) {
            std::vector<std::string> out{""};
            for (char c : t) {
                if (c == by) {
                    out.emplace_back();
                } else {
                    out.back() += c;
                }
            }

            return out;
        }

        struct Run {
            std::string text, link;
            bool bold = false, italic = false, code = false;
        };
        std::vector<Run> runsOf(const std::string& text) {
            std::vector<Run> out;
            Run now;
            auto flush = [&] {
                if (!now.text.empty()) {
                    out.push_back(now);
                    now.text.clear();
                }
            };

            for (size_t i = 0; i < text.size(); ++i) {
                if (now.code) {
                    if (text[i] == '`') {
                        flush();
                        now.code = false;
                    } else {
                        now.text += text[i];
                    }
                    continue;
                }

                if (text[i] == '`') {
                    flush();
                    now.code = true;
                    continue;
                }

                if (text.compare(i, 2, "**") == 0) {
                    flush();
                    now.bold = !now.bold;
                    ++i;
                    continue;
                }

                if (text[i] == '*') {
                    flush();
                    now.italic = !now.italic;
                    continue;
                }

                if (text[i] == '[') {
                    const size_t middle = text.find("](", i),
                                 end = middle == std::string::npos ? middle : text.find(
                        ')',
                        middle
                                 );

                    if (end != std::string::npos) {
                        flush();
                        Run l = now;
                        l.text = text.substr(i + 1, middle - i - 1);
                        l.link = text.substr(middle + 2, end - middle - 2);
                        out.push_back(l);
                        i = end;
                        continue;
                    }
                }

                now.text += text[i];
            }

            flush();
            return out;
        }
    }   // namespace

    // The page about what the mouse points at, or about what is selected.
    void Editor::openManual(const std::string& page) {
        if (!page.empty()) {
            return manual->open(page);
        }

        const auto on = [](auto& list) {
            return std::any_of(
                list.begin(),
                list.end(),
                [](auto& x) {
                    return x.selected;
                }
            );
        };

        std::string about;
        if (hovered) {
            switch (hovered->type) {
                case EditorType::View3D:
                    about = "posing.md";
                    if (hovered->view.renderCamera || isFlying()) {
                        about = "cameras.md";
                    } else if (faceHandle() >= 0) {
                        about = "faces.md";
                    } else if (!activeShape.empty()) {
                        about = "props-and-lights.md";
                    }
                    break;
                case EditorType::Outliner:
                    about = "actors.md";
                    break;
                case EditorType::Library:
                    about = std::vector<const char*>{"existing-animations.md", "effects.md", "props-and-lights.md",
                                                     "sound.md"}[size_t(std::clamp(libraryTab, 0, 3))];
                    break;
                case EditorType::Addon:
                    about = "addons.md";
                    break;
                default:
                    if (on(document.sounds)) {
                        about = "sound.md";
                    } else if (on(document.vfx)) {
                        about = "effects.md";
                    } else if (on(document.camera)) {
                        about = "cameras.md";
                    } else if (hovered->type != EditorType::Properties) {
                        about = "timeline.md";
                    } else {
                        about = activeShape.empty() ? "faces.md" : "props-and-lights.md";
                    }
            }
        }

        if (manual->shown && (about.empty() || about == manual->page())) {
            manual->shown = false;   // the same key closes it
        } else {
            manual->open(about.empty() ? "README.md" : about);
        }
    }

    // ---------------------------------------------------------------- pages
    std::vector<Manual::Block> Manual::parse(const std::string& markdown) {
        std::vector<Block> out;
        bool joined = false;   // whether the next line of text belongs to the last block

        for (std::string line : cut(markdown, '\n')) {
            line = trimmed(line);
            if (line.empty()) {
                joined = false;
                continue;
            }

            size_t digits = 0, hashes = 0;
            while (digits < line.size() && std::isdigit((unsigned char)line[digits])) {
                ++digits;
            }
            while (hashes < line.size() && line[hashes] == '#') {
                ++hashes;
            }

            if (hashes && hashes < line.size() && line[hashes] == ' ') {
                out.push_back({Block::Heading, int(hashes), trimmed(line.substr(hashes))});
                joined = false;
            } else if (line.starts_with("- ")) {
                out.push_back({Block::Bullet, 0, line.substr(2)});
                joined = true;
            } else if (digits && digits < 4 && line.compare(digits, 2, ". ") == 0) {
                out.push_back({Block::Number, std::atoi(line.c_str()), line.substr(digits + 2)});
                joined = true;
            } else if (line[0] == '>') {
                out.push_back({Block::Note, 0, trimmed(line.substr(1))});
                joined = true;
            } else if (line[0] == '|') {
                if (line.find_first_not_of("|-: ") == std::string::npos && line.find('-') != std::string::npos) {
                    continue;   // the rule under the header
                }

                std::vector<std::string> cells = cut(line, '|');
                std::string row;
                for (size_t i = 1; i + (line.back() == '|') < cells.size(); ++i) {
                    row += (i > 1 ? "\t" : "") + trimmed(cells[i]);
                }

                if (joined && !out.empty() && out.back().kind == Block::Table) {
                    out.back().text += "\n" + row;
                } else {
                    out.push_back({Block::Table, 0, row});
                }

                joined = true;
            } else if (joined && !out.empty() && out.back().kind != Block::Table) {
                out.back().text += " " + line;
            } else {
                out.push_back({Block::Text, 0, line});
                joined = true;
            }
        }

        return out;
    }

    // The shortcuts as they are now, including the ones that were changed.
    std::string Manual::shortcuts() const {
        std::string table =
            "# All shortcuts\n\nThe keys as they are set now. Change them under **Edit > Preferences > Shortcuts**.\n";
        static const char* const names[] = {"Everywhere", "Over a viewport", "Over the timeline and key editors",
                                            "Over the row of notes"};

        for (int column = 0; column < 4; ++column) {
            std::string rows;
            for (auto& operation : keys_.operations) {
                if (int(operation.context) == column && operation.key) {
                    rows += "| **" + Keymap::name(operation.key) + "** | " + operation.label + " |\n";
                }
            }

            if (!rows.empty()) {
                table += "\n## " + std::string(names[column]) + "\n\n| | |\n|---|---|\n" + rows;
            }
        }

        return table
               +
               "\n## While you move, turn or scale\n\n| | |\n|---|---|\n| **X**, **Y**, **Z** | Only along that axis. Again for the bone's own axis |\n"
               "| **Shift** with X, Y or Z | Along the other two |\n| Numbers | An exact amount |\n| **Ctrl** | In steps |\n| **Shift** | Slowly |\n"
               "| **Enter**, click | Done |\n| **Esc**, right click | Never mind |\n\n## The mouse\n\n| | |\n|---|---|\n"
               "| Middle drag, or Alt and left drag | Turn the view, or slide in a key editor |\n| Shift and middle drag | Slide the view |\n| Wheel | Closer, further |\n"
               "| Alt and wheel | Step through frames |\n| Shift click | Add to the selection |\n| Right click | A menu for what is under the mouse |\n";
    }

    void Manual::load() {
        if (loaded_) {
            return;
        }

        loaded_ = true;
        pages_.clear();
        std::string text, error;

        auto titled = [](Page page) {
            for (auto& block : page.blocks) {
                if (block.kind == Block::Heading) {
                    page.title = block.text;
                    break;
                }
            }

            return page;
        };

        if (!readFile(folder_ + "/README.md", text, error)) {
            return;
        }

        pages_.push_back(titled({"README.md", "", "", parse(text)}));

        // The contents page decides what belongs to the manual, and in which order.
        std::string section;
        for (const Block& block : std::vector<Block>(pages_[0].blocks)) {
            if (block.kind == Block::Heading && block.level == 2) {
                section = block.text;
            }
            if (block.kind != Block::Bullet || section.empty()) {
                continue;
            }

            for (auto& r : runsOf(block.text)) {
                if (r.link.empty()) {
                    continue;
                }

                const std::string file = r.link.substr(r.link.rfind('/') + 1);
                if (file == kShortcutPage) {
                    text = shortcuts();
                } else if (!readFile(folder_ + "/" + file, text, error)) {
                    continue;
                }

                pages_.push_back(titled({file, "", section, parse(text)}));
            }
        }
    }

    const Manual::Page* Manual::get(const std::string& file) const {
        for (auto& page : pages_) {
            if (page.file == file) {
                return &page;
            }
        }

        return nullptr;
    }

    std::vector<Manual::Hit> Manual::find(const std::string& words) const {
        std::vector<std::string> want;
        for (auto& w : cut(lowered(words), ' ')) {
            if (!w.empty()) {
                want.push_back(w);
            }
        }

        std::vector<Hit> out;
        if (want.empty()) {
            return out;
        }

        // One result for each part of a page that has every word somewhere.
        for (size_t page = 1; page < pages_.size(); ++page) {
            const auto& blocks = pages_[page].blocks;
            for (size_t i = 0; i < blocks.size();) {
                size_t end = i + 1;
                while (end < blocks.size() && !(blocks[end].kind == Block::Heading && blocks[end].level <= 2)) {
                    ++end;
                }

                const std::string head = blocks[i].kind == Block::Heading ? blocks[i].text : pages_[page].title;
                std::string all = lowered(plain(head)), title = all;
                for (size_t k = i + 1; k < end; ++k) {
                    all += "\n" + lowered(plain(blocks[k].text));
                }

                int score = 0;
                bool every = true;
                for (auto& w : want) {
                    every = every && all.find(w) != std::string::npos;
                    score += (title.find(w) != std::string::npos ? 4 : 0) + (lowered(pages_[page].title).find(w) !=
                                                                             std::string::npos ? 2 : 0);
                }

                if (every) {
                    Hit hit{page, int(i), head, "", score};
                    for (size_t k = i + 1; k < end && hit.text.empty(); ++k) {
                        const std::string text = plain(blocks[k].text), low = lowered(text);
                        const size_t found = low.find(want[0]);
                        if (found == std::string::npos) {
                            continue;
                        }

                        size_t from = found > 40 ? text.find(' ', found - 40) : 0;
                        if (from == std::string::npos || from > found) {
                            from = found;
                        }

                        hit.text = (from ? "..." : "") + trimmed(
                            text.substr(
                                from,
                                110
                            )
                            ) + (text.size() > from + 110 ? "..." : "");
                    }

                    out.push_back(hit);
                }

                i = end;
            }
        }

        std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.score > b.score; });
        if (out.size() > 60) {
            out.resize(60);
        }

        return out;
    }

    void Manual::go(const std::string& page, float scroll) {
        at_ = page;
        scrollTo_ = scroll;
        toBlock_ = -1;
        search.clear();
    }

    void Manual::open(const std::string& page, int line) {
        if (!shown) {
            loaded_ = false;   // shortcuts may have changed
        }

        load();
        shown = front_ = true;
        if (!at_.empty() && at_ != page) {
            back_.push_back({at_, scroll_});
            forward_.clear();
        }

        go(get(page) ? page : "README.md", 0);
        toBlock_ = line;
    }

    void Manual::follow(const std::string& link) {
        if (link.starts_with("run:")) {
            run_(link.substr(4));
        } else {
            open(link.substr(link.rfind('/') + 1));
        }
    }

    // ---------------------------------------------------------------- drawing
    void Manual::flow(const std::string& text, float size, unsigned color, bool bold) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImFont* font = ImGui::GetFont();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const float wide = std::max(ImGui::GetContentRegionAvail().x, scaled(40)), high = size * 1.5f,
                    space = font->CalcTextSizeA(size, FLT_MAX, 0, " ").x;
        float x = 0, y = 0;

        std::string clicked;
        for (const Run& run : runsOf(text)) {
            const bool command = run.link.starts_with("run:"), strong = bold || run.bold;
            ImU32 textColor = color;

            if (run.code) {
                textColor = kGold;
            } else if (!run.link.empty()) {
                textColor = kCyan;
            } else if (strong) {
                textColor = IM_COL32_WHITE;
            } else if (run.italic) {
                textColor = IM_COL32(0xc8, 0xd4, 0xe4, 255);
            }

            if (command) {
                // A button, kept on one line.
                const Operator* operation = keys_.find(run.link.substr(4));
                const std::string key = operation && operation->key ? Keymap::name(operation->key) : "";
                const float w = font->CalcTextSizeA(size, FLT_MAX, 0, run.text.c_str()).x,
                            keyWidth = key.empty() ? 0 : font->CalcTextSizeA(
                    size,
                    FLT_MAX,
                    0,
                    key.c_str()
                            ).x + scaled(10),
                            all = w + keyWidth + scaled(16);

                if (x > 0 && x + all > wide) {
                    x = 0;
                    y += high;
                }

                const ImVec2 at{start.x + x, start.y + y};
                ImGui::SetCursorScreenPos(at);
                ImGui::PushID(ids_++);

                if (ImGui::InvisibleButton("run", {all, high - scaled(1)})) {
                    clicked = run.link;
                }

                ImGui::PopID();
                const bool over = ImGui::IsItemHovered();
                if (over) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }

                drawList->AddRectFilled(
                    at,
                    {at.x + all, at.y + high - scaled(1)},
                    over ? IM_COL32(0x57, 0x86, 0xcc, 255) : kBlue,
                    scaled(4)
                );

                drawList->AddText(
                    font,
                    size,
                    {at.x + scaled(8), at.y + (high - size) / 2},
                    IM_COL32_WHITE,
                    run.text.c_str()
                );

                if (keyWidth > 0) {
                    drawList->AddText(
                        font,
                        size,
                        {at.x + scaled(18) + w, at.y + (high - size) / 2},
                        IM_COL32(0xc4, 0xd6, 0xf0, 255),
                        key.c_str()
                    );
                }

                x += all;
                continue;
            }

            ImGui::PushID(ids_++);
            int lineCount = 0;

            for (size_t i = 0; i < run.text.size();) {
                if (run.text[i] == ' ') {
                    if (x > 0) {
                        x += space;
                    }
                    ++i;
                    continue;
                }

                const size_t end = std::min(run.text.find(' ', i), run.text.size());
                const char* begin = run.text.c_str() + i, * finish = run.text.c_str() + end;
                const float w = font->CalcTextSizeA(size, FLT_MAX, 0, begin, finish).x;

                // Punctuation right after bold text or a link stays on its line.
                if (x > 0 && x + w > wide && !(i == 0 && std::strchr(".,:;)?!", *begin) && end - i < 3)) {
                    x = 0;
                    y += high;
                }

                const ImVec2 at{start.x + x, start.y + y + (high - size) / 2};
                if (!run.link.empty()) {
                    const bool more = end < run.text.size();
                    ImGui::SetCursorScreenPos({at.x, start.y + y});
                    ImGui::PushID(lineCount++);

                    if (ImGui::InvisibleButton("word", {w + (more ? space : 0), high})) {
                        clicked = run.link;
                    }

                    ImGui::PopID();
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                        textColor = IM_COL32_WHITE;
                    }

                    drawList->AddLine({at.x, at.y + size}, {at.x + w, at.y + size}, alpha(textColor, .5f));
                }

                if (run.code) {
                    drawList->AddRectFilled(
                        {at.x - scaled(2), at.y - scaled(1)},
                        {at.x + w + scaled(2), at.y + size + scaled(1)},
                        IM_COL32(0, 0, 0, 70),
                        scaled(3)
                    );
                }

                drawList->AddText(font, size, at, textColor, begin, finish);
                x += w;
                i = end;
            }

            ImGui::PopID();
        }

        ImGui::SetCursorScreenPos(start);
        ImGui::Dummy({1, y + high});
        if (!clicked.empty()) {
            follow(clicked);
        }
    }

    void Manual::body(const Page& page) {
        const float normal = ImGui::GetFontSize() * 1.07f;
        ids_ = 0;

        // Lines longer than this are tiring to read.
        const float column = std::min(ImGui::GetContentRegionAvail().x - scaled(8), scaled(640));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(scaled(6), scaled(3)));
        ImGui::BeginChild("column", {column, 0}, ImGuiChildFlags_AutoResizeY);

        const std::vector<Block> blocks = page.blocks;   // a link followed below may load the pages again
        for (size_t i = 0; i < blocks.size(); ++i) {
            const Block& block = blocks[i];
            const bool item = block.kind == Block::Bullet || block.kind == Block::Number;
            const bool more = i > 0 && item && blocks[i - 1].kind == block.kind;

            ImGui::Dummy(
                {0, scaled(
                    block.kind == Block::Heading ? (i ? 14.f : 2.f) : more ? 0.f
                    : 4.f
                 )}
            );

            if (int(i) == toBlock_) {
                ImGui::SetScrollHereY(0);
                toBlock_ = -1;
            }

            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImDrawList* drawList = ImGui::GetWindowDrawList();

            if (block.kind == Block::Heading) {
                flow(
                    block.text,
                    normal * (block.level == 1 ? 1.7f : block.level == 2 ? 1.28f
                              : 1.1f),
                    block.level == 1 ? IM_COL32_WHITE : kGold,
                    block.level == 1
                );

                if (block.level == 2) {
                    drawList->AddLine(
                        {at.x, ImGui::GetItemRectMax().y},
                        {at.x + column, ImGui::GetItemRectMax().y},
                        IM_COL32(
                            255,
                            255,
                            255,
                            26
                        )
                    );
                }
            } else if (item) {
                const float in = scaled(block.kind == Block::Number ? 26.f : 18.f), middle = at.y + normal * .75f;
                if (block.kind == Block::Bullet) {
                    drawList->AddCircleFilled({at.x + scaled(8), middle}, scaled(2.2f), kDim);
                } else {
                    const std::string number = std::to_string(block.level) + ".";
                    drawList->AddText(
                        ImGui::GetFont(),
                        normal,
                        {at.x + in - scaled(7) - ImGui::GetFont()->CalcTextSizeA(
                            normal,
                            FLT_MAX,
                            0,
                            number.c_str()
                        ).x, at.y + normal * .25f},
                        kGold,
                        number.c_str()
                    );
                }

                ImGui::Indent(in);
                flow(block.text, normal, kBody);
                ImGui::Unindent(in);
            } else if (block.kind == Block::Note) {
                drawList->ChannelsSplit(2);
                drawList->ChannelsSetCurrent(1);
                ImGui::Dummy({0, scaled(3)});
                ImGui::Indent(scaled(14));
                flow(block.text, normal, kBody);
                ImGui::Unindent(scaled(14));

                ImGui::Dummy({0, scaled(3)});
                const float low = ImGui::GetItemRectMax().y;
                drawList->ChannelsSetCurrent(0);
                drawList->AddRectFilled(at, {at.x + column, low}, IM_COL32(0x47, 0x72, 0xb3, 46), scaled(4));

                drawList->AddRectFilled(at, {at.x + scaled(3), low}, kBlue, scaled(2));
                drawList->ChannelsMerge();
            } else if (block.kind == Block::Table) {
                const auto rows = cut(block.text, '\n');
                const auto head = cut(rows[0], '\t');

                std::vector<size_t> longest(head.size(), 1);
                for (auto& r : rows) {
                    auto c = cut(r, '\t');
                    for (size_t k = 0; k < c.size() && k < head.size(); ++k) {
                        longest[k] = std::max(longest[k], plain(c[k]).size());
                    }
                }

                ImGui::PushID(int(i));
                ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(scaled(8), scaled(2)));

                if (ImGui::BeginTable(
                    "table",
                    int(head.size()),
                    ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings
                    )) {
                    for (size_t k = 0; k < head.size(); ++k) {
                        ImGui::TableSetupColumn(
                            "",
                            ImGuiTableColumnFlags_WidthStretch,
                            float(std::clamp<size_t>(
                                longest[k],
                                12,
                                44
                            ))
                        );
                    }

                    for (size_t row = head[0].empty() && rows[0].find_first_not_of('\t') == std::string::npos ? 1 : 0;
                         row < rows.size(); ++row) {
                        ImGui::TableNextRow();
                        const auto cells = cut(rows[row], '\t');
                        for (size_t k = 0; k < cells.size() && k < head.size(); ++k) {
                            if (ImGui::TableNextColumn(), !cells[k].empty()) {
                                flow(cells[k], normal, row ? kBody : kDim);
                            }
                        }
                    }

                    ImGui::EndTable();
                }

                ImGui::PopStyleVar();
                ImGui::PopID();
            } else {
                flow(block.text, normal, kBody);
            }
        }

        // The next page, so that it can be read like a book.
        for (size_t i = 0; i + 1 < pages_.size(); ++i) {
            if (pages_[i].file == page.file) {
                ImGui::Dummy({0, scaled(18)});
                flow("Next: [" + pages_[i + 1].title + "](" + pages_[i + 1].file + ")", normal, kDim);
                break;
            }
        }

        ImGui::Dummy({0, scaled(24)});
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }

    void Manual::contents() {
        std::string section, open_;
        int block = -1;

        if (trimmed(search).empty()) {
            for (auto& page : pages_) {
                if (page.section != section) {
                    section = page.section;
                    ImGui::Dummy({0, scaled(4)});
                    ImGui::PushStyleColor(ImGuiCol_Text, kGold);

                    ImGui::TextUnformatted(section.c_str());
                    ImGui::PopStyleColor();
                }

                if (ImGui::Selectable((page.file == "README.md" ? "Contents" : page.title.c_str()), page.file == at_)) {
                    open_ = page.file;
                }
            }
        } else {
            if (hitsFor_ != search) {
                hits_ = find(hitsFor_ = search);
            }

            ImGui::TextDisabled("%d found", int(hits_.size()));
            const float w = ImGui::GetContentRegionAvail().x;

            for (size_t i = 0; i < hits_.size(); ++i) {
                const Hit& hit = hits_[i];
                const std::string top = pages_[hit.page].title ==
                    hit.heading ? hit.heading : pages_[hit.page].title + ": " + hit.heading;
                const float titleHeight = ImGui::CalcTextSize(top.c_str(), nullptr, false, w).y,
                            b = hit.text.empty() ? 0 : ImGui::CalcTextSize(hit.text.c_str(), nullptr, false, w).y;
                const ImVec2 at = ImGui::GetCursorScreenPos();
                ImGui::PushID(int(i));

                if (ImGui::Selectable("##hit", false, 0, {0, titleHeight + b + scaled(6)})) {
                    open_ = pages_[hit.page].file;
                    block = hit.block;
                }

                ImGui::PopID();
                auto* drawList = ImGui::GetWindowDrawList();
                drawList->AddText(nullptr, 0, at, kText, top.c_str(), nullptr, w);

                drawList->AddText(
                    nullptr,
                    0,
                    {at.x, at.y + titleHeight + scaled(1)},
                    kDim,
                    hit.text.c_str(),
                    nullptr,
                    w
                );
            }

            if (hits_.empty()) {
                ImGui::TextWrapped("Nothing has all of these words. Try fewer, or simpler ones.");
            }
        }

        if (open_.empty()) {
            return;
        }

        const std::string keep = search;
        open(open_, block);
        search = keep;   // to look at the other results
    }

    void Manual::draw() {
        if (!shown) {
            return;
        }

        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize(
            {std::min(scaled(900), screen.x * .9f), std::min(scaled(640), screen.y * .85f)},
            ImGuiCond_FirstUseEver
        );

        ImGui::SetNextWindowPos({screen.x / 2, screen.y / 2}, ImGuiCond_FirstUseEver, {.5f, .5f});
        ImGui::SetNextWindowSizeConstraints({scaled(420), scaled(240)}, screen);
        if (std::exchange(front_, false)) {
            ImGui::SetNextWindowFocus();
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1);
        ImGui::PushStyleColor(ImGuiCol_Border, kField);

        if (ImGui::Begin("Manual###manual", &shown, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) {
            auto travel = [&](const char* id, ImGuiDir guiFolder, std::vector<Place>& from, std::vector<Place>& to) {
                ImGui::BeginDisabled(from.empty());
                if (ImGui::ArrowButton(id, guiFolder)) {
                    const Place place = from.back();
                    from.pop_back();
                    to.push_back({at_, scroll_});
                    go(place.page, place.scroll);
                }

                ImGui::EndDisabled();
                ImGui::SameLine();
            };

            travel("back", ImGuiDir_Left, back_, forward_);
            travel("forward", ImGuiDir_Right, forward_, back_);
            ImGui::SetNextItemWidth(-1);
            inputText("##find", search, "Search the manual, for example: hide a prop");

            if (pages_.empty()) {
                ImGui::Spacing();
                ImGui::TextWrapped(
                    "The manual's pages are missing. They belong in %s. Install the mod again to get them back. Every command can also be found with %s.",
                    folder_.c_str(),
                    Keymap::name(keys_.find("search")->key).c_str()
                );
            } else {
                const float side = std::clamp(ImGui::GetContentRegionAvail().x * .3f, scaled(150), scaled(270));
                ImGui::BeginChild("contents", {side, 0});
                contents();
                ImGui::EndChild();
                ImGui::SameLine(0, scaled(14));

                // Each page scrolls by itself, so a new one starts at its top.
                ImGui::BeginChild("page", {0, 0});
                if (scrollTo_ >= 0) {
                    ImGui::SetScrollY(scrollTo_);
                    scrollTo_ = -1;
                }

                scroll_ = ImGui::GetScrollY();
                if (const Page* page = get(at_)) {
                    body(*page);
                }

                ImGui::EndChild();
            }
        }

        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
}   // namespace bb
