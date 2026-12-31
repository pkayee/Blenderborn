// Films, written by ffmpeg: another program, which gets the pictures one by one and may fail or crash by itself.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "blenderborn/stage/image.h"

namespace bb {
    // The folder where the mod brings its own ffmpeg. Set before the first use. Without one there, the game folder and
    // PATH are searched.
    void setFfmpegFolder(const std::string& folder);
    // Where to write what ffmpeg did, for bug reports.
    void setVideoLog(std::function<void(const std::string&)> log);
    // Runs ffmpeg out of sight and waits for it. The arguments are quoted here.
    bool runFfmpeg(const std::vector<std::string>& arguments);

    // A new name in the computer's temporary folder, for a file that ffmpeg reads or writes. Remove the file after use.
    std::string scratchFile(const std::string& ending);
    // A film's name as a file name: without what Windows does not allow there.
    std::string fileNameFrom(const std::string& name);

    // In megabytes. -1 when that is not known. With little of it, videos fail and the game slows down.
    int freeMemory();
    int memoryFor(int width, int height);   // how much should be free for a film of this size

    // Streams frames to an ffmpeg process as H.264. The film appears at its path when it is complete.
    //
    // There are several encoders. Before a film starts, each is tried on a few made-up pictures of the same size, until
    // one works. One that fails later is not used again, so starting over uses the next.
    class VideoWriter {
    public:
        ~VideoWriter() {
            std::string error;
            close(error);
        }

        static bool available();
        // `sound`: a WAV file to go with the pictures, or empty. `onCard`: prefer the graphics card.
        bool open(
            const std::string& path,
            int width,
            int height,
            float fps,
            std::string& error,
            const std::string& sound = {},
            bool onCard = false
        );
        // When this fails, `error` says why. close() is still safe to call.
        bool add(const Image& image, std::string& error);
        bool close(std::string& error);

        // After a failure: ffmpeg broke down, and it is worth making the film again from the start.
        bool canStartOver() const {
            return broke_;
        }

        // It only worked without sound.
        bool isSilent() const {
            return silent_;
        }

        // Where the film is. Not where it was asked for if a film there is open in another program.
        const std::string& savedAs() const {
            return target_;
        }

        std::string encoder() const;   // for people, such as "x264"

    private:
        struct Attempt;
        bool begin(const Attempt& attempt, std::string& error);
        bool passes(const Attempt& attempt, std::string& error);
        bool send(const uint8_t* data, size_t size);
        int end(bool& complete, std::string& reason);
        void* pipe_ = nullptr;   // FILE*, or a Windows pipe handle
        void* process_ = nullptr;   // Windows only
        std::string target_, unfinished_, messages_, sound_;
        int width_ = 0, height_ = 0, encoder_ = -1;
        int sent_ = 0, made_ = 0;   // pictures
        float fps_ = 30;
        bool broke_ = false, silent_ = false, withSound_ = false;
        std::vector<uint8_t> colors_;
    };
}   // namespace bb
