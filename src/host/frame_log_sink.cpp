#include "host/frame_log_sink.h"

#include <utility>

namespace kamata::host {

core::Outcome<std::unique_ptr<FrameLogSink>> FrameLogSink::open(const std::string& path) {
  using Result = core::Outcome<std::unique_ptr<FrameLogSink>>;
  std::unique_ptr<FrameLogSink> sink(new FrameLogSink(path));
  sink->file_.open(path, std::ios::binary | std::ios::trunc);
  if (!sink->file_) return Result::failure("cannot create the frame log " + path);
  sink->file_ << render::frameLogHeader() << '\n';
  sink->file_.flush();
  if (!sink->file_) return Result::failure("cannot write the frame log " + path);
  return Result::success(std::move(sink));
}

FrameLogSink::~FrameLogSink() = default;

core::Status FrameLogSink::append(const render::FrameLogRecord& record) {
  if (!file_.is_open()) return core::failed("the frame log " + path_ + " is closed");
  file_ << render::formatFrameLogRow(record) << '\n';
  if (++unflushed_ >= kFlushEvery) {
    file_.flush();
    unflushed_ = 0;
  }
  if (!file_) return core::failed("cannot write the frame log " + path_);
  return core::done();
}

core::Status FrameLogSink::close() {
  if (!file_.is_open()) return core::done();
  file_.close();
  if (file_.fail()) return core::failed("cannot finish the frame log " + path_);
  return core::done();
}

}  // namespace kamata::host
