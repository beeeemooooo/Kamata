#pragma once
// A value or a message saying what failed and where. Used by parsers of
// Kamata's file formats, which report bad input and never guess. T must be
// default-constructible.
#include <string>
#include <utility>

namespace kamata::core {

// What kind of failure a failed Outcome is, for the callers that treat one kind differently: a load that ran out of memory is given up with the game still running, any other failure ends the run.
enum class ErrorKind { Failed, OutOfMemory };

template <class T>
struct Outcome {
  T value{};
  std::string error;  // what failed, when ok() is false
  bool succeeded = false;
  ErrorKind kind = ErrorKind::Failed;  // when ok() is false

  bool ok() const { return succeeded; }
  bool outOfMemory() const { return !succeeded && kind == ErrorKind::OutOfMemory; }

  static Outcome success(T v) { return Outcome{std::move(v), {}, true, ErrorKind::Failed}; }
  static Outcome failure(std::string message, ErrorKind kind = ErrorKind::Failed) { return Outcome{T{}, std::move(message), false, kind}; }
};

}  // namespace kamata::core
