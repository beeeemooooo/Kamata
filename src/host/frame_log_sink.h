#pragma once
// The frame log's file (PLAN 6.4: "written as CSV on request"): the host's sink for the records of `render/present/plan/frame_log.h`. The renderer does no I/O; the
// loop hands each presented frame's record here. No SDL and no platform header (the layering check holds this file to it): standard C++ file output only, so tests link
// it. The output is flushed every `kFlushEvery` rows, so a run that stops hard (a crash, a kill) leaves at most that many rows missing and, at worst, one unfinished last
// line, which `parseFrameLog` forgives.
#include <cstddef>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

#include "core/outcome.h"
#include "core/status.h"
#include "render/present/plan/frame_log.h"

namespace kamata::host {

constexpr std::size_t kFlushEvery = 240;  // about a second of rows at 240 Hz

class FrameLogSink {
 public:
  // Creates (or truncates) `path` and writes the header line. Fails with the path when the file cannot be made.
  static core::Outcome<std::unique_ptr<FrameLogSink>> open(const std::string& path);
  ~FrameLogSink();
  FrameLogSink(const FrameLogSink&) = delete;
  FrameLogSink& operator=(const FrameLogSink&) = delete;

  // Appends one row; a write that fails is reported here or by `close`.
  core::Status append(const render::FrameLogRecord& record);
  // Flushes and closes; the destructor closes too and drops a failure, so a run that must know calls this.
  core::Status close();

 private:
  explicit FrameLogSink(std::string path) : path_(std::move(path)) {}
  std::ofstream file_;
  std::string path_;
  std::size_t unflushed_ = 0;
};

}  // namespace kamata::host
