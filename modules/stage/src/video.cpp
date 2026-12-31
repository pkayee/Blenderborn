#include "blenderborn/stage/video.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <set>
#include <string_view>
#include <thread>
#include <utility>

#include "blenderborn/io/project.h"
#include "blenderborn/stage/sound.h"

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <csignal>
    #include <cstdio>
    #include <cstdlib>
    #include <sys/wait.h>
#endif

namespace bb {
    static std::string ffmpegFolder = ".";
    static bool search = true;   // for ffmpeg, once
    static std::set<int> broken;   // encoders, in this session
    void setFfmpegFolder(const std::string& folder) {
        ffmpegFolder = folder;
        search = true;
        broken.clear();
    }

    static std::function<void(const std::string&)> videoLog;
    void setVideoLog(std::function<void(const std::string&)> log) {
        videoLog = std::move(log);
    }

    static void note(const std::string& text) {
        if (videoLog) {
            videoLog("Video: " + text);
        }
    }

    // In the order to try them. x264 keeps pictures for each thread and for what it looks ahead: with a thread for each of
    // 16 cores that is 1 GB, which a game with many mods does not leave. With four it is half of that, and still quicker
    // than the game. The ones for a graphics card stop at once when that is another make.
    struct Encoder {
        const char* name;
        const char* options;
        bool onCard;
    };
    static const Encoder kEncoders[] = {
        {"x264", "-c:v libx264 -preset medium -crf 16 -threads 4 -x264-params rc-lookahead=20", false},
        {"NVIDIA card", "-c:v h264_nvenc -preset p6 -tune hq -profile:v high -rc vbr -cq 17 -b:v 0", true},
        {"AMD card", "-c:v h264_amf -quality quality -rc cqp -qp_i 16 -qp_p 18 -qp_b 20", true},
        {"Intel graphics", "-c:v h264_qsv -preset slower -global_quality 17", true},
        {"x264, small", "-c:v libx264 -preset veryfast -crf 14 -threads 2 -x264-params rc-lookahead=5:ref=1", false},
        // Also without the processor's special instructions.
        {"x264, careful", "-c:v libx264 -preset veryfast -crf 14 -threads 2 -x264-params asm=0:rc-lookahead=10", false},
        {"Windows", "-c:v h264_mf -rate_control quality -quality 90", false},
        {"MPEG-4", "-c:v mpeg4 -q:v 2", false}
    };

    constexpr int kTooSlow = -1000;   // in place of ffmpeg's own code

    // The files ffmpeg works on. It is another program, and does not see a folder that only the game sees, as with Mod
    // Organizer.
    std::string scratchFile(const std::string& ending) {
        namespace fs = std::filesystem;
        static const std::string kStart = "blenderborn-";
        static std::atomic<int> count{0};
        std::error_code problem;
        const fs::path folder = fs::temp_directory_path(problem);

        static const bool swept = [&] {
            // What a crash left behind. A film can be large.
            std::error_code ignored;
            const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24);
            for (fs::directory_iterator file(folder, ignored), end; !ignored && file != end; file.increment(ignored)) {
                std::error_code busy;
                if (fromPath(file->path().filename()).starts_with(kStart) && file->is_regular_file(busy)
                    && file->last_write_time(busy) < old) {
                    fs::remove(file->path(), busy);
                }
            }

            return true;
        }();

        (void)swept;
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        return fromPath(folder / (kStart + std::to_string(now) + "-" + std::to_string(count++) + ending));
    }

    std::string fileNameFrom(const std::string& name) {
        std::string result;
        for (const char c : name) {
            const bool forbidden = (unsigned char)c < 32
                || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos;
            result += forbidden ? '-' : c;
        }

        while (!result.empty() && (result.back() == ' ' || result.back() == '.')) {
            result.pop_back();   // Windows drops these
        }

        return result.empty() ? "Untitled" : result;
    }

    // Why ffmpeg failed, in its own words: the first line it wrote that is not about its own parts.
    static std::string firstLine(const std::string& file) {
        std::string text;
        std::string ignored;
        readFile(file, text, ignored);
        text = text.substr(0, text.find_first_of("\r\n"));

        if (const size_t end = text.find("] "); !text.empty() && text[0] == '[' && end != text.npos) {
            text.erase(0, end + 2);
        }

        return text.substr(0, 200);
    }

    // Moves a file, also to another drive.
    static bool moveFile(const std::string& from, const std::string& to) {
        namespace fs = std::filesystem;
        std::error_code problem;

        const fs::path target = toPath(to);
        if (target.has_parent_path()) {
            fs::create_directories(target.parent_path(), problem);
        }

        fs::rename(toPath(from), target, problem);
        if (!problem) {
            return true;
        }

        problem.clear();
        if (!fs::copy_file(toPath(from), target, fs::copy_options::overwrite_existing, problem) || problem) {
            return false;
        }

        fs::remove(toPath(from), problem);
        return true;
    }

    // The boxes an MP4 is made of. `action` gets the name of each and what is inside. False if they do not fit.
    static bool eachBox(std::string_view data, const std::function<void(std::string_view, std::string_view)>& action) {
        auto number = [&](size_t from, size_t bytes) {
            uint64_t value = 0;
            for (size_t i = from; i < from + bytes; ++i) {
                value = value << 8 | uint8_t(data[i]);
            }
            return value;
        };

        while (data.size() >= 8) {
            const bool isLong = number(0, 4) == 1 && data.size() >= 16;
            const uint64_t length = isLong ? number(8, 8) : number(0, 4);

            const size_t head = isLong ? 16 : 8;
            if (length < head || length > data.size()) {
                return false;
            }

            action(data.substr(4, 4), data.substr(head, size_t(length) - head));
            data.remove_prefix(size_t(length));
        }

        return data.empty();
    }

    // How many pictures a finished film has. None if it has no index, or if its parts do not fill the file exactly.
    static int picturesIn(const std::string& file) {
        std::ifstream in(toPath(file), std::ios::binary | std::ios::ate);
        if (!in) {
            return 0;
        }

        const auto size = uint64_t(in.tellg());
        std::string index;

        uint64_t at = 0;
        while (at + 8 <= size) {
            char head[16] = {};
            in.seekg(std::streamoff(at));
            in.read(head, std::streamsize(std::min<uint64_t>(16, size - at)));

            uint64_t length = 0;
            for (int i = 0; i < 4; ++i) {
                length = length << 8 | uint8_t(head[i]);
            }

            if (length == 1) {
                length = 0;
                for (int i = 8; i < 16; ++i) {
                    length = length << 8 | uint8_t(head[i]);
                }
            }

            constexpr uint64_t kLargestIndex = 1 << 28;
            if (!in || length < 8 || length > size - at) {
                return 0;
            }

            if (!std::memcmp(head + 4, "moov", 4) && length < kLargestIndex) {
                index.resize(size_t(length));
                in.seekg(std::streamoff(at));
                in.read(index.data(), std::streamsize(length));
            }

            at += length;
        }

        if (at != size) {
            return 0;
        }

        int pictures = 0;
        bool isVideo = false;   // the track being read

        std::function<void(std::string_view, std::string_view)> look = [&](std::string_view name,
                                                                           std::string_view data) {
            if (name == "moov" || name == "trak" || name == "mdia" || name == "minf" || name == "stbl") {
                eachBox(data, look);
            } else if (name == "hdlr" && data.size() >= 12) {
                isVideo = data.substr(8, 4) == "vide";
            } else if (name == "stsz" && data.size() >= 12 && isVideo) {
                for (size_t i = 8; i < 12; ++i) {
                    pictures = pictures << 8 | uint8_t(data[i]);
                }
            }
        };

        return eachBox(index, look) ? pictures : 0;
    }

    // Of a WAV file as writeWav() makes them.
    static float secondsOf(const std::string& wav) {
        std::error_code problem;
        const auto size = std::filesystem::file_size(toPath(wav), problem);
        return problem || size < 44 ? 0 : float(size - 44) / float(kSoundRate * 4);
    }

    int memoryFor(int width, int height) {
        constexpr double kPerMillion = 250;   // for each million pixels, measured with x264, and with room to spare
        return 1000 + int(double(width) * double(height) / 1e6 * kPerMillion);
    }

    int freeMemory() {
#ifdef _WIN32
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof memory;
        return GlobalMemoryStatusEx(&memory) ? int(std::min(memory.ullAvailPhys, memory.ullAvailPageFile) >> 20) : -1;
#else
        std::ifstream in("/proc/meminfo");
        for (std::string line; std::getline(in, line);) {
            if (line.starts_with("MemAvailable:")) {
                return std::atoi(line.c_str() + 13) / 1024;
            }
        }

        return -1;
#endif
    }

    // Runs ffmpeg with a pipe to its input. On Windows this uses CreateProcess: _popen does not work inside
    // programs without a console, which the game is.
#ifdef _WIN32
    static std::wstring wide(const std::string& text) {
        const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
        std::wstring result(size_t(length), 0);
        MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), result.data(), length);
        return result;
    }

    static bool startProgram(
        const std::wstring& program,
        const std::string& arguments,
        HANDLE* input,
        HANDLE* process,
        const std::string& messages = {}   // a file for what it says, or empty

    ) {
        SECURITY_ATTRIBUTES inherited{sizeof inherited, nullptr, TRUE};
        HANDLE readEnd = nullptr;

        HANDLE writeEnd = nullptr;
        if (!CreatePipe(&readEnd, &writeEnd, &inherited, 1 << 22)) {
            return false;
        }

        SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nowhere = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, nullptr);

        HANDLE report = INVALID_HANDLE_VALUE;
        if (!messages.empty()) {
            report = CreateFileW(
                wide(messages).c_str(),
                GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                &inherited,
                CREATE_ALWAYS,
                0,
                nullptr
            );
        }

        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = readEnd;
        startup.hStdOutput = nowhere;
        startup.hStdError = report != INVALID_HANDLE_VALUE ? report : nowhere;
        PROCESS_INFORMATION started{};
        std::error_code ignored;
        std::wstring command = L"\"" + program + L"\" " + wide(arguments);

        const bool ok = CreateProcessW(
            nullptr,
            command.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,   // the game goes first
            nullptr,
            // Not the game's folder, whose DLLs are for the game.
            std::filesystem::temp_directory_path(ignored).c_str(),
            &startup,
            &started
        );

        CloseHandle(readEnd);
        CloseHandle(nowhere);
        if (report != INVALID_HANDLE_VALUE) {
            CloseHandle(report);
        }

        if (!ok) {
            CloseHandle(writeEnd);
            return false;
        }

        CloseHandle(started.hThread);
        *input = writeEnd;
        *process = started.hProcess;

        return true;
    }

    // It may still have many pictures to compress after the last one is sent.
    constexpr DWORD kLongestWait = 15 * 60 * 1000;

    static int finish(HANDLE input, HANDLE process, DWORD longest = kLongestWait) {
        CloseHandle(input);   // end of input: ffmpeg writes the file's index and exits
        DWORD code = 1;
        if (WaitForSingleObject(process, longest) == WAIT_OBJECT_0) {
            GetExitCodeProcess(process, &code);
        } else {
            TerminateProcess(process, 1);
            WaitForSingleObject(process, 5000);
            code = DWORD(kTooSlow);
        }

        CloseHandle(process);
        return int(code);
    }

    static bool quote(const std::string& text, std::string& out) {
        out = "\"" + text + "\"";
        return text.find_first_of("\"\r\n") == text.npos;
    }

    static bool hasCrashed(int code) {
        return unsigned(code) >> 28 == 0xC;   // as in 0xC0000005, access violation
    }

    // Watches a running program until it ends. When it crashes, says in which file: its own, or one that another program
    // put into it.
    static std::string watchCrash(DWORD id) {
        if (!DebugActiveProcess(id)) {
            return "";
        }

        DebugSetProcessKillOnExit(FALSE);
        std::map<uint64_t, std::string> modules;

        auto loaded = [&](void* base, HANDLE file) {
            wchar_t path[1024] = L"?";
            if (file) {
                GetFinalPathNameByHandleW(file, path, DWORD(std::size(path)), 0);
                CloseHandle(file);
            }

            modules[uint64_t(base)] = fromPath(std::filesystem::path(path).filename());
        };

        std::string found;
        DEBUG_EVENT event{};

        while (WaitForDebugEvent(&event, 120000)) {
            DWORD answer = DBG_CONTINUE;
            switch (event.dwDebugEventCode) {
                case CREATE_PROCESS_DEBUG_EVENT:
                    loaded(event.u.CreateProcessInfo.lpBaseOfImage, event.u.CreateProcessInfo.hFile);
                    break;
                case LOAD_DLL_DEBUG_EVENT:
                    loaded(event.u.LoadDll.lpBaseOfDll, event.u.LoadDll.hFile);
                    break;

                case EXCEPTION_DEBUG_EVENT: {
                    const auto& what = event.u.Exception;
                    const bool breakpoint = what.ExceptionRecord.ExceptionCode == EXCEPTION_BREAKPOINT;
                    answer = breakpoint ? DBG_CONTINUE : DBG_EXCEPTION_NOT_HANDLED;

                    if (!breakpoint && !what.dwFirstChance) {
                        const auto address = uint64_t(what.ExceptionRecord.ExceptionAddress);
                        auto next = modules.upper_bound(address);
                        char text[64];
                        const uint64_t from = next == modules.begin() ? 0 : std::prev(next)->first;
                        std::snprintf(text, sizeof text, " at +%llx", (unsigned long long)(address - from));
                        found = (from ? std::prev(next)->second : "no module") + text;
                    }
                    break;
                }
                default:
                    break;
            }

            const bool over = event.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT && event.dwProcessId == id;
            ContinueDebugEvent(event.dwProcessId, event.dwThreadId, answer);
            if (over) {
                break;
            }
        }

        return found;
    }

    static bool startsAtAll(const std::wstring& program) {
        HANDLE input = nullptr;
        HANDLE process = nullptr;
        return startProgram(program, "-version", &input, &process)
               && finish(input, process, 20000) == 0;
    }

    static std::wstring findFfmpeg() {
        namespace fs = std::filesystem;
        std::error_code ignored;

        const fs::path ours = fs::absolute(toPath(ffmpegFolder + "/ffmpeg.exe"), ignored).make_preferred();
        if (fs::exists(ours, ignored)) {
            if (startsAtAll(ours.wstring())) {
                return ours.wstring();
            }

            // Mod Organizer shows the game files that are not really there, and Windows may refuse to start a program
            // from such a place. A copy in the temporary folder is real.
            const fs::path copy = (fs::temp_directory_path(ignored) / "Blenderborn-ffmpeg.exe").make_preferred();
            if (fs::file_size(copy, ignored) != fs::file_size(ours, ignored)) {
                const auto from = ours.u8string();
                const auto to = copy.u8string();
                std::string bytes;

                std::string error;
                if (readFile(std::string(from.begin(), from.end()), bytes, error)) {
                    writeFile(std::string(to.begin(), to.end()), bytes, error);
                }
            }

            if (startsAtAll(copy.wstring())) {
                return copy.wstring();
            }
        }

        return startsAtAll(L"ffmpeg") ? L"ffmpeg" : L"";
    }

    // The ffmpeg that works, or nothing.
    static const std::wstring& ffmpeg() {
        static std::wstring found;
        if (std::exchange(search, false)) {
            found = findFfmpeg();
        }
        return found;
    }

    static bool start(
        const std::string& arguments,
        HANDLE* input,
        HANDLE* process,
        const std::string& messages = {}

    ) {
        return !ffmpeg().empty() && startProgram(ffmpeg(), arguments, input, process, messages);
    }

    bool VideoWriter::available() {
        return !ffmpeg().empty();
    }

    bool VideoWriter::send(const uint8_t* data, size_t size) {
        constexpr size_t kMostAtOnce = 1 << 24;
        while (size) {
            DWORD written = 0;
            if (!WriteFile(pipe_, data, DWORD(std::min(size, kMostAtOnce)), &written, nullptr) || !written) {
                return false;
            }

            data += written;
            size -= written;
        }

        return true;
    }

#else
    static bool hasCrashed(int status) {
        return WIFSIGNALED(status) || (WIFEXITED(status) && WEXITSTATUS(status) > 128 && WEXITSTATUS(status) < 160);
    }

    static bool quote(const std::string& s, std::string& out) {
        out = "'";
        for (char c : s) {
            out += c == '\'' ? std::string("'\\''") : std::string(1, c);
        }

        out += "'";
        return true;
    }

    static const std::string& ffmpeg() {
        static std::string found;
        if (std::exchange(search, false)) {
            found.clear();
            std::string ours;
            quote(ffmpegFolder + "/ffmpeg", ours);

            for (const std::string& program : {ours, std::string("ffmpeg")}) {
                if (found.empty() && std::system((program + " -version > /dev/null 2>&1").c_str()) == 0) {
                    found = program;
                }
            }
        }

        return found;
    }

    bool VideoWriter::available() {
        return !ffmpeg().empty();
    }

    bool VideoWriter::send(const uint8_t* data, size_t size) {
        return std::fwrite(data, 1, size, static_cast<std::FILE*>(pipe_)) == size;
    }

#endif
    bool runFfmpeg(const std::vector<std::string>& arguments) {
        std::string line = "-loglevel error -y -nostdin";
        for (auto& a : arguments) {
            std::string q;
            if (!quote(a, q)) {
                return false;
            }
            line += " " + q;
        }
#ifdef _WIN32
        HANDLE input = nullptr;
        HANDLE process = nullptr;
        return start(line, &input, &process) && finish(input, process) == 0;
#else
        return std::system((ffmpeg() + " " + line + " > /dev/null 2>&1").c_str()) == 0;
#endif
    }

    // One way to make the film.
    struct VideoWriter::Attempt {
        int encoder = 0;
        bool sound = false;
    };

    static std::string describe(int code) {
        char text[48];
        std::snprintf(text, sizeof text, hasCrashed(code) ? "crashed (%#x)" : "failed (%d)", unsigned(code));
        return text;
    }

    std::string VideoWriter::encoder() const {
        return encoder_ < 0 ? "" : kEncoders[encoder_].name;
    }

    // Starts ffmpeg, for the film or for a trial.
    bool VideoWriter::begin(const Attempt& attempt, std::string& error) {
        unfinished_ = scratchFile(".mp4");
        messages_ = scratchFile(".txt");
        std::string output;

        std::string with;
        if (!quote(unfinished_, output) || (attempt.sound && !quote(sound_, with))) {
            error = "The path of a folder contains characters that cannot be used.";
            return false;
        }

        with = attempt.sound ? "-i " + with + " -map 0:v -map 1:a -c:a aac -b:a 256k -shortest" : "-an";
        char head[128];
        std::snprintf(
            head,
            sizeof head,
            "-loglevel error -y -filter_threads 2 -f rawvideo -pix_fmt rgb24 -s %dx%d -r %g -i - ",
            width_,
            height_,
            double(fps_)
        );
#ifdef _WIN32
        const std::string crop =
            "crop=trunc(iw/2)*2:trunc(ih/2)*2,scale=out_color_matrix=bt709:out_range=tv,setparams=color_primaries=bt709:color_trc=bt709";
#else
        const std::string crop =
            "'crop=trunc(iw/2)*2:trunc(ih/2)*2,scale=out_color_matrix=bt709:out_range=tv,setparams=color_primaries=bt709:color_trc=bt709'";
#endif
        // H.264 needs even sizes, so an odd game window loses one row or column.
        const std::string arguments = head + with + " -vf " + crop + " " + kEncoders[attempt.encoder].options
            +
            " -pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv -movflags +faststart "
            + output;
#ifdef _WIN32
        HANDLE input = nullptr;
        HANDLE process = nullptr;
        if (start(arguments, &input, &process, messages_)) {
            pipe_ = input;
            process_ = process;
        }
#else
        std::signal(SIGPIPE, SIG_IGN);
        std::string report;
        quote(messages_, report);
        pipe_ = popen((ffmpeg() + " " + arguments + " 2>" + report).c_str(), "w");
#endif
        sent_ = made_ = 0;
        withSound_ = attempt.sound;
        error = pipe_ ? "" : "Could not start ffmpeg.";

        return pipe_;
    }

    // Waits for ffmpeg. `complete`: there is a whole film, whatever happened after that.
    int VideoWriter::end(bool& complete, std::string& reason) {
#ifdef _WIN32
        const int code = finish(pipe_, process_);
#else
        const int code = pclose(static_cast<std::FILE*>(pipe_));
#endif
        pipe_ = process_ = nullptr;
        reason = firstLine(messages_);

        // ffmpeg can run out of memory, stop early and still call that a success. With sound, the shorter one ends the film.
        made_ = picturesIn(unfinished_);
        const int wanted = withSound_ ? std::min(sent_, int(secondsOf(sound_) * fps_)) : sent_;
        complete = made_ > 0 && made_ + 2 >= wanted;
        std::error_code ignored;
        std::filesystem::remove(toPath(messages_), ignored);

        return code;
    }

    // Makes a short film of nothing in particular, at the real size and with the real sound.
    bool VideoWriter::passes(const Attempt& attempt, std::string& error) {
        // More than encoders keep before they start. Fewer when they are large, because the game waits for this.
        const int frames = int64_t(width_) * height_ > 4000000 ? 30 : 50;
        const std::string name = std::string(kEncoders[attempt.encoder].name) + (attempt.sound ? " with sound" : "");

        auto run = [&](bool& complete, std::string& reason, [[maybe_unused]] std::string* crash) {
            complete = false;
            if (!begin(attempt, reason)) {
                return 1;
            }
#ifdef _WIN32
            std::future<std::string> watch;
            if (crash) {
                watch = std::async(std::launch::async, watchCrash, GetProcessId(process_));
                Sleep(300);
            }
#endif
            for (int frame = 0; frame < frames; ++frame) {
                for (size_t i = 0; i < colors_.size(); ++i) {
                    colors_[i] = uint8_t((i >> 4) + size_t(frame) * 3 + (i * 2654435761u >> 29));
                }
                if (!send(colors_.data(), colors_.size())) {
                    break;
                }

                ++sent_;
            }

            const int code = end(complete, reason);
#ifdef _WIN32
            if (crash) {
                *crash = watch.get();
            }
#endif
            std::error_code ignored;
            std::filesystem::remove(toPath(unfinished_), ignored);
            return code;
        };

        bool complete = false;
        std::string reason;

        const int code = run(complete, reason, nullptr);
        if (complete) {
            note(name + " works" + (code ? ", though it " + describe(code) + " after the end." : "."));
            return true;
        }

        std::string where;
#ifdef _WIN32
        static bool explained = false;
        if (hasCrashed(code) && !std::exchange(explained, true)) {
            bool ignored = false;
            std::string unused;
            run(ignored, unused, &where);
            where = where.empty() ? ", but not when watched" : " in " + where;
        }
#endif
        if (!code || hasCrashed(code)) {
            note("free memory: " + std::to_string(freeMemory()) + " MB.");
        }

        const std::string what = code ? describe(code) : "stopped after " + std::to_string(made_) + " pictures";
        note(name + " " + what + where + (reason.empty() ? "." : ": " + reason));
        error = "ffmpeg " + (reason.empty() ? what + where + "." : "could not write the video: " + reason);

        return false;
    }

    bool VideoWriter::open(
        const std::string& path,
        int width,
        int height,
        float fps,
        std::string& error,
        const std::string& sound,
        bool onCard
    ) {
        broke_ = silent_ = false;
        encoder_ = -1;
        if (!available()) {
            error =
                "ffmpeg was not found. Install the mod again, or put ffmpeg.exe in the game folder, or render PNG frames instead.";
            return false;
        }

        std::error_code problem;

        // Made in the temporary folder, and moved by close().
        target_ = path;
        sound_ = sound.empty() ? "" : fromPath(std::filesystem::absolute(toPath(sound), problem));
        width_ = width;
        height_ = height;
        fps_ = fps;
        colors_.resize(size_t(width) * size_t(height) * 3);

        std::vector<int> order;
        for (int i = 0; i < int(std::size(kEncoders)); ++i) {
            order.push_back(i);
        }

        const int memory = freeMemory();
        if (!onCard && memory >= 0 && memory < memoryFor(width, height)) {
            note("only " + std::to_string(memory) + " MB of memory free, so the graphics card goes first.");
            onCard = true;
        }

        if (onCard) {
            std::stable_partition(order.begin(), order.end(), [](int i) { return kEncoders[i].onCard; });
        }

        // What fails with sound can still work without. The sound is not lost then: it is a file of its own.
        for (const bool withSound : {true, false}) {
            if (withSound && sound.empty()) {
                continue;
            }

            for (const int encoder : order) {
                const Attempt attempt{encoder, withSound};
                if (broken.count(encoder) || !passes(attempt, error)) {
                    continue;
                }

                encoder_ = encoder;
                silent_ = !withSound && !sound.empty();
                char size[96];

                std::snprintf(
                    size,
                    sizeof size,
                    ", %d x %d at %g. Free memory: %d MB.",
                    width,
                    height,
                    double(fps),
                    freeMemory()
                );

                note(std::string("filming with ") + kEncoders[encoder].name + size);
                return begin(attempt, error);
            }
        }

        if (error.empty()) {
            error = "ffmpeg does not work here.";
        }

        return false;
    }

    bool VideoWriter::add(const Image& image, std::string& error) {
        if (!pipe_ || image.width != width_ || image.height != height_) {
            error = "The game's resolution changed, so the film stopped.";
            return false;
        }

        for (size_t i = 0, count = size_t(width_) * size_t(height_); i < count; ++i) {
            colors_[i * 3] = image.pixels[i * 4];
            colors_[i * 3 + 1] = image.pixels[i * 4 + 1];
            colors_[i * 3 + 2] = image.pixels[i * 4 + 2];
        }

        if (send(colors_.data(), colors_.size())) {
            ++sent_;
            return true;
        }

        if (close(error)) {   // it knows why
            error = "ffmpeg stopped before the film was complete.";
        }

        return false;
    }

    bool VideoWriter::close(std::string& error) {
        if (!pipe_) {
            return true;
        }

        bool complete = false;
        std::string reason;

        const int code = end(complete, reason);
        if (code || !complete) {
            note(
                encoder() + " " + (code ? describe(code) : "stopped") + (complete ? " after the end" : "")
                + (reason.empty() ? "" : ": " + reason)
            );

            note(
                std::to_string(sent_) + " pictures sent, " + std::to_string(made_) + " in the film. Free memory: "
                + std::to_string(freeMemory()) + " MB."
            );
        }

        if (!complete || (code && !hasCrashed(code))) {
            std::error_code ignored;
            std::filesystem::remove(toPath(unfinished_), ignored);
            if (code == kTooSlow) {
                error = "ffmpeg took too long to finish the video, and was stopped.";
                return false;
            }

            // Another encoder does not help against a full disk.
            const bool noMemory = reason.find("allocate") != reason.npos || reason.find("malloc") != reason.npos;
            broke_ = !code || noMemory || hasCrashed(code) || kEncoders[encoder_].onCard;
            if (broke_) {
                broken.insert(encoder_);
            }

            error = noMemory ? "There was not enough memory to make the video."
                : reason.empty() ? "ffmpeg " + (code ? describe(code) : "stopped early") + "."
                : "ffmpeg could not write the video: " + reason;
            return false;
        }

        if (!moveFile(unfinished_, target_)) {
            // Most likely the film from last time is still open in a player. Then this one goes beside it.
            const std::string wanted = target_;
            const std::string name = wanted.substr(0, wanted.rfind('.')), ending = wanted.substr(name.size());

            constexpr int kMostBeside = 99;
            for (int number = 2; number <= kMostBeside; ++number) {
                target_ = name + " " + std::to_string(number) + ending;
                std::error_code ignored;
                if (!std::filesystem::exists(toPath(target_), ignored) && moveFile(unfinished_, target_)) {
                    note(wanted + " could not be replaced, so the video is " + target_ + ".");
                    return true;
                }
            }

            target_ = wanted;
            error = "The video is finished, but could not be moved to " + target_ + ". It is here: " + unfinished_;
            return false;
        }

        return true;
    }
}   // namespace bb
