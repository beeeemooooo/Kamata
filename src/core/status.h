#pragma once
// The outcome of something that returns no value: it worked, or a message says what failed and where.
#include <string>
#include <utility>

#include "core/outcome.h"

namespace kamata::core {

struct Done {};
using Status = Outcome<Done>;

inline Status done() { return Status::success(Done{}); }
inline Status failed(std::string message, ErrorKind kind = ErrorKind::Failed) { return Status::failure(std::move(message), kind); }

}  // namespace kamata::core
