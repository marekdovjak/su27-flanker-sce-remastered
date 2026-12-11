#pragma once

// Simple thread-safe text log (one file per process, recreated on each start).
namespace slog {

void Init(const char* path);
void Close();
void Write(const char* fmt, ...);

}  // namespace slog

#define LOG(...) ::slog::Write(__VA_ARGS__)
