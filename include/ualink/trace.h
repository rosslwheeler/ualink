#pragma once

#include <atomic>
#include <chrono>
#include <cstring>
#include <format>
#include <print>
#include <string>
#include <string_view>

#ifdef TRACY_ENABLE
#include <Tracy.hpp>
#endif

// UALINK trace macros for zone scoping
#ifdef TRACY_ENABLE
#define UALINK_TRACE_SCOPED(name)   ZoneScopedN(name)
#define UALINK_TRACE_FRAME_MARK()   FrameMark
#define UALINK_ZONE_TEXT(txt, size) ZoneText(txt, size)
#define UALINK_ZONE_VALUE(val)      ZoneValue(val)
#else
#define UALINK_TRACE_SCOPED(name)   ((void) 0)
#define UALINK_TRACE_FRAME_MARK()   ((void) 0)
#define UALINK_ZONE_TEXT(txt, size) ((void) 0)
#define UALINK_ZONE_VALUE(val)      ((void) 0)
#endif

namespace ualink::trace {

// Runtime enable flags - toggle without rebuild
inline std::atomic<bool> g_logging_enabled{false};
inline std::atomic<bool> g_stdout_logging_enabled{false};

// Timestamp tracking for stdout logging
inline std::chrono::steady_clock::time_point g_start_time{};

inline void reset_timestamp() {
  g_start_time = std::chrono::steady_clock::now();
}

inline uint64_t elapsed_us() {
  const auto now = std::chrono::steady_clock::now();
  return static_cast<uint64_t>(
      std::chrono::duration_cast<std::chrono::microseconds>(now - g_start_time).count());
}

// Format wall-clock timestamp as YYYY-MM-DD HH:MM:SS.mmm
inline std::string format_timestamp() {
  const auto now = std::chrono::system_clock::now();
  const auto time_t_now = std::chrono::system_clock::to_time_t(now);
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
  std::tm tm_buf{};
  localtime_r(&time_t_now, &tm_buf);
  return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}",
                     tm_buf.tm_year + 1900,
                     tm_buf.tm_mon + 1,
                     tm_buf.tm_mday,
                     tm_buf.tm_hour,
                     tm_buf.tm_min,
                     tm_buf.tm_sec,
                     static_cast<int>(ms.count()));
}

// Extract filename from path (compile-time friendly)
constexpr std::string_view extract_filename(std::string_view path) {
  const auto pos = path.rfind('/');
  if (pos == std::string_view::npos) {
    return path;
  }
  return path.substr(pos + 1);
}

inline void enable_logging(bool enable = true) {
  g_logging_enabled.store(enable, std::memory_order_relaxed);
}

inline void enable_stdout_logging(bool enable = true) {
  g_stdout_logging_enabled.store(enable, std::memory_order_relaxed);
}

inline bool is_logging_enabled() {
  return g_logging_enabled.load(std::memory_order_relaxed);
}

inline bool is_stdout_logging_enabled() {
  return g_stdout_logging_enabled.load(std::memory_order_relaxed);
}

// Layer color constants
constexpr uint32_t kColorUpli = 0x00FFFF;   // Cyan
constexpr uint32_t kColorTl = 0xFF00FF;     // Magenta
constexpr uint32_t kColorDl = 0xFFA500;     // Orange
constexpr uint32_t kColorCtrl = 0x0080FF;   // Blue
constexpr uint32_t kColorInfo = 0x00FF00;   // Green
constexpr uint32_t kColorWarn = 0xFFFF00;   // Yellow
constexpr uint32_t kColorError = 0xFF0000;  // Red

// ANSI color codes from RGB
inline std::string_view ansi_color_from_rgb(uint32_t color) {
  // Map our layer colors to ANSI escape codes
  if (color == kColorUpli) {
    return "\033[36m";  // Cyan
  }
  if (color == kColorTl) {
    return "\033[35m";  // Magenta
  }
  if (color == kColorDl) {
    return "\033[33m";  // Orange -> Yellow (closest ANSI)
  }
  if (color == kColorCtrl) {
    return "\033[34m";  // Blue
  }
  if (color == kColorInfo) {
    return "\033[32m";  // Green
  }
  if (color == kColorWarn) {
    return "\033[93m";  // Bright Yellow
  }
  if (color == kColorError) {
    return "\033[31m";  // Red
  }
  return "\033[0m";  // Default
}

// Core logging function with source location - checks runtime flag
inline void log_impl(
    std::string_view msg, uint32_t color, std::string_view file, int line, std::string_view func) {
  if (g_logging_enabled.load(std::memory_order_relaxed)) {
#ifdef TRACY_ENABLE
    TracyMessageC(msg.data(), msg.size(), color);
#endif
  }
  if (g_stdout_logging_enabled.load(std::memory_order_relaxed)) {
    std::println("{}[{}] <{}:{}:{}> {}\033[0m",
                 ansi_color_from_rgb(color),
                 format_timestamp(),
                 extract_filename(file),
                 line,
                 func,
                 msg);
  }
}

// Simple log without source location (for backward compatibility)
inline void log(std::string_view msg, uint32_t color = 0xFFFFFF) {
  if (g_logging_enabled.load(std::memory_order_relaxed)) {
#ifdef TRACY_ENABLE
    TracyMessageC(msg.data(), msg.size(), color);
#endif
  }
  if (g_stdout_logging_enabled.load(std::memory_order_relaxed)) {
    std::println("{}[{}] {}\033[0m", ansi_color_from_rgb(color), format_timestamp(), msg);
  }
}

// Layer-specific logging (without source location)
inline void log_upli(std::string_view msg) {
  log(msg, kColorUpli);
}
inline void log_tl(std::string_view msg) {
  log(msg, kColorTl);
}
inline void log_dl(std::string_view msg) {
  log(msg, kColorDl);
}
inline void log_ctrl(std::string_view msg) {
  log(msg, kColorCtrl);
}

// Severity-based logging (without source location)
inline void log_info(std::string_view msg) {
  log(msg, kColorInfo);
}
inline void log_warn(std::string_view msg) {
  log(msg, kColorWarn);
}
inline void log_error(std::string_view msg) {
  log(msg, kColorError);
}

// Format a TL request for logging
inline std::string format_tl_request(uint16_t tag,
                                     std::string_view type,
                                     uint64_t address,
                                     uint32_t size) {
  return std::format("TL TX {} tag={} addr=0x{:X} size={}", type, tag, address, size);
}

// Format a TL response for logging
inline std::string format_tl_response(uint16_t tag, std::string_view type, uint8_t status) {
  return std::format("TL RX {} tag={} status={}", type, tag, status);
}

// Format DL flit header for logging
inline std::string format_dl_flit(uint16_t seq, uint8_t tl_count, bool is_replay = false) {
  return std::format("DL FLIT seq={} tl_flits={}{}", seq, tl_count, is_replay ? " [REPLAY]" : "");
}

// Format DL command for logging
inline std::string format_dl_command(std::string_view cmd, uint16_t ack_seq) {
  return std::format("DL CMD {} ack_seq={}", cmd, ack_seq);
}

// Format CRC result
inline std::string format_crc_result(uint16_t seq, bool valid, uint32_t crc) {
  return std::format("DL CRC seq={} {} crc=0x{:08X}", seq, valid ? "PASS" : "FAIL", crc);
}

}  // namespace ualink::trace

// Macros for logging with source location (use these for detailed debugging)
#define UALINK_LOG(msg, color) ualink::trace::log_impl(msg, color, __FILE__, __LINE__, __func__)
#define UALINK_LOG_UPLI(msg)   UALINK_LOG(msg, ualink::trace::kColorUpli)
#define UALINK_LOG_TL(msg)     UALINK_LOG(msg, ualink::trace::kColorTl)
#define UALINK_LOG_DL(msg)     UALINK_LOG(msg, ualink::trace::kColorDl)
#define UALINK_LOG_CTRL(msg)   UALINK_LOG(msg, ualink::trace::kColorCtrl)
#define UALINK_LOG_INFO(msg)   UALINK_LOG(msg, ualink::trace::kColorInfo)
#define UALINK_LOG_WARN(msg)   UALINK_LOG(msg, ualink::trace::kColorWarn)
#define UALINK_LOG_ERROR(msg)  UALINK_LOG(msg, ualink::trace::kColorError)
