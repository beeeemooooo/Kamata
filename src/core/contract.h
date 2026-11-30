#pragma once
// A broken precondition of the caller (a buffer of the wrong size, a read outside what was read): a bug in the program, never a property of the data. It stops the program with a message in
// every build, release too, instead of reading or writing past what was meant. Data that can be bad (a file, a register a chain sets) is checked with a Status or Outcome, not with this.
namespace kamata::core {

[[noreturn]] void contractViolation(const char* what);

}  // namespace kamata::core
