#pragma once
#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <utility>

class FileLogger {
    std::wstring path_;
    size_t limit_;
    FILE* file_ = nullptr;
    size_t bytes_ = 0;
    std::mutex mutex_;
    std::atomic_bool enabled_{false};
    std::atomic<DWORD> error_{ERROR_SUCCESS};

    bool Open() {
        if (file_) return true;
        if (path_.empty()) { error_ = ERROR_PATH_NOT_FOUND; return false; }
        if (_wfopen_s(&file_, path_.c_str(), L"ab") != 0) {
            error_ = ERROR_ACCESS_DENIED;
            return false;
        }
        _fseeki64(file_, 0, SEEK_END);
        const auto length = _ftelli64(file_);
        bytes_ = length > 0 ? static_cast<size_t>(length) : 0;
        error_ = ERROR_SUCCESS;
        return true;
    }

public:
    explicit FileLogger(std::wstring path, size_t limit = 4 * 1024 * 1024)
        : path_(std::move(path)), limit_(limit) {}
    ~FileLogger() { Enable(false); }
    bool Enabled() const { return enabled_.load(); }
    DWORD Error() const { return error_.load(); }
    void Enable(bool enabled) {
        std::lock_guard<std::mutex> lock(mutex_);
        enabled_ = enabled;
        if (!enabled && file_) { fclose(file_); file_ = nullptr; }
    }
    void Write(const char* format, va_list args) {
        if (!Enabled()) return;
        char line[1536]{};
        const int length = vsnprintf(line, sizeof(line) - 2, format, args);
        if (length < 0) return;
        const size_t count = (static_cast<size_t>(length) < sizeof(line) - 2)
            ? static_cast<size_t>(length) : sizeof(line) - 3;
        line[count] = '\n';
        std::lock_guard<std::mutex> lock(mutex_);
        if (!Enabled() || !Open()) return;
        if (bytes_ + count + 1 > limit_) {
            fclose(file_);
            file_ = nullptr;
            if (!MoveFileExW(path_.c_str(), (path_ + L".1").c_str(), MOVEFILE_REPLACE_EXISTING)) {
                error_ = GetLastError();
                return;
            }
            if (!Open()) return;
        }
        const size_t written = fwrite(line, 1, count + 1, file_);
        bytes_ += written;
        if (written != count + 1 || fflush(file_) != 0) error_ = ERROR_WRITE_FAULT;
    }
};
