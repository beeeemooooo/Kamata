#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "host/live/crash_dump.h"

// The Mac's crash report (docs/status/k13/phase1.md, phase 3), the counterpart of the Windows minidump (crash_dump.cpp): a crash is a signal here, and the handlers below write a text report beside the log,
// `kamata-crash-<time>-p<pid>.txt` (the name of crash_dump.h with the `.txt` extension), and then let the system's crash reporter have the process, which keeps the native report in ~/Library/Logs/DiagnosticReports.
//
// Async-signal safety: every buffer is made before a crash, the digits are written by hand, the time is `clock_gettime`, the name is `formatCrashDumpName`, and the file is written with open(2) and write(2). The raw
// frame addresses are written first; `backtrace_symbols_fd` (which may take a lock in dladdr) comes last, so that a hang or a fault inside it has lost nothing but the names. Its first use is made at the install, so
// that it has loaded what it needs. Unlike Windows, no message box is shown for a crash: a box cannot be made in a signal handler, and the system's own "quit unexpectedly" window comes after it.

namespace kamata::host::live {

namespace {

constexpr char kExtension[] = ".txt";
constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};   // SIGTRAP: arm64's `brk` (`__builtin_trap`, a libc++ hardening stop) arrives as it

char gDirectory[1024];   // where the report goes (made at the install)
char gLogPath[1024];     // named in the report
std::atomic<std::uintptr_t> gReporter{0};   // the thread that is reporting (its pthread_self); 0: none yet
std::atomic<int> gCrashSignal{0};   // the signal being reported (for the alarm that ends a hung report with it)
// A stack overflow reaches the handler on the thread that overflowed. `sigaltstack` is per thread: this is the thread that installs (the main thread) alone; another thread's overflow ends without a report.
alignas(16) char gAlternateStack[64 * 1024];

// Writes `text` to `fd`, all of it (a partial write is continued; a failure ends it).
void writeAll(int fd, const char* text, std::size_t length) {
  while (length > 0) {
    const ssize_t n = write(fd, text, length);
    if (n <= 0) return;
    text += n;
    length -= static_cast<std::size_t>(n);
  }
}

// A small buffer that is filled without allocating: text, decimal and hexadecimal numbers.
class Line {
 public:
  Line& text(const char* s) {
    while (*s != 0 && size_ + 1 < sizeof buffer_) buffer_[size_++] = *s++;
    return *this;
  }
  Line& decimal(std::uint64_t value, int minimumDigits = 1) {
    char digits[24];
    int count = 0;
    do {
      digits[count++] = static_cast<char>('0' + value % 10);
      value /= 10;
    } while (value != 0);
    for (int pad = count; pad < minimumDigits; ++pad) put('0');
    while (count > 0) put(digits[--count]);
    return *this;
  }
  Line& hex(std::uint64_t value) {
    text("0x");
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4) {
      const unsigned digit = static_cast<unsigned>((value >> shift) & 15);
      if (digit == 0 && !started && shift != 0) continue;
      started = true;
      put(static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10));
    }
    return *this;
  }
  const char* c_str() { buffer_[size_] = 0; return buffer_; }
  void flush(int fd) { writeAll(fd, buffer_, size_); size_ = 0; }

 private:
  void put(char c) {
    if (size_ + 1 < sizeof buffer_) buffer_[size_++] = c;
  }
  char buffer_[2048];
  std::size_t size_ = 0;
};

const char* signalName(int signal) {
  switch (signal) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    case SIGABRT: return "SIGABRT";
    case SIGTRAP: return "SIGTRAP";
    default: return "signal";
  }
}

// The days since 1970-01-01 as a civil date (the proleptic Gregorian calendar; Howard Hinnant's algorithm): `gmtime_r` is not async-signal-safe.
void civilFromDays(std::int64_t days, unsigned& year, unsigned& month, unsigned& day) {
  days += 719468;
  const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const unsigned dayOfEra = static_cast<unsigned>(days - era * 146097);
  const unsigned yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
  const unsigned dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
  const unsigned shifted = (5 * dayOfYear + 2) / 153;
  day = dayOfYear - (153 * shifted + 2) / 5 + 1;
  month = shifted < 10 ? shifted + 3 : shifted - 9;
  year = static_cast<unsigned>(yearOfEra + era * 400) + (month <= 2 ? 1 : 0);
}

void writeReport(int signal, const siginfo_t* info) {
  timespec now{};
  clock_gettime(CLOCK_REALTIME, &now);   // async-signal-safe (POSIX), unlike gettimeofday
  const std::int64_t seconds = now.tv_sec;
  CrashDumpStamp stamp;
  civilFromDays(seconds / 86400, stamp.year, stamp.month, stamp.day);
  const unsigned secondOfDay = static_cast<unsigned>(seconds % 86400);
  stamp.hour = secondOfDay / 3600, stamp.minute = secondOfDay % 3600 / 60, stamp.second = secondOfDay % 60;
  stamp.millisecond = static_cast<unsigned>(now.tv_nsec / 1'000'000);
  stamp.processId = static_cast<std::uint32_t>(getpid());

  char file[160];
  formatCrashDumpName(stamp, kExtension, file, sizeof file);
  Line path;
  path.text(gDirectory).text("/").text(file);
  const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);   // never over a file
  Line say;
  say.text("kamata: crashed (").text(signalName(signal)).text(", signal ").decimal(static_cast<std::uint64_t>(signal)).text(")\n");
  say.flush(2);
  if (fd < 0) {
    constexpr char kLost[] = "kamata: the crash report could not be written beside the log\n";
    writeAll(2, kLost, sizeof kLost - 1);
    return;
  }
  Line out;
  out.text("Kamata crash report (nothing is sent anywhere)\n");
  out.text("time (UTC): ").decimal(stamp.year, 4).text("-").decimal(stamp.month, 2).text("-").decimal(stamp.day, 2).text(" ").decimal(stamp.hour, 2).text(":").decimal(stamp.minute, 2).text(":").decimal(stamp.second, 2).text("\n");
  out.text("process: ").decimal(stamp.processId).text("\n");
  out.text("signal: ").text(signalName(signal)).text(" (").decimal(static_cast<std::uint64_t>(signal)).text("), code ").decimal(static_cast<std::uint64_t>(info != nullptr ? info->si_code : 0)).text("\n");
  out.text("fault address: ").hex(info != nullptr ? reinterpret_cast<std::uintptr_t>(info->si_addr) : 0).text("\n");
  out.text("log: ").text(gLogPath).text("\n");
  out.flush(fd);
  void* frames[64];
  const int count = backtrace(frames, 64);   // (the unwinder only walks the stack; its first call was made at the install)
  Line addresses;
  addresses.text("frames of the crashing thread (addresses):\n");
  addresses.flush(fd);
  for (int i = 0; i < count; ++i) {
    addresses.decimal(static_cast<std::uint64_t>(i)).text("  ").hex(reinterpret_cast<std::uintptr_t>(frames[i])).text("\n");
    addresses.flush(fd);
  }
  Line names;
  names.text("symbols (from the same frames; may be missing):\n");
  names.flush(fd);
  alarm(5);   // a paused thread may hold dyld's lock that symbolising needs: the raw addresses are on disk, so a hang here ends, after 5 s, with the original signal (onAlarm)
  backtrace_symbols_fd(frames, count, fd);   // the one call that is not guaranteed async-signal-safe: last
  close(fd);
  Line done;
  done.text("kamata: the crash report is ").text(path.c_str()).text("\n");
  done.flush(2);
}

// A report hung in symbolising: the process ends with the signal it crashed on, not SIGALRM, so the system's crash reporter still files it (on whichever thread takes the alarm).
void onAlarm(int) {
  const int crashed = gCrashSignal.load();
  if (crashed == 0) return;
  ::signal(crashed, SIG_DFL);
  sigset_t unblock;
  sigemptyset(&unblock);
  sigaddset(&unblock, crashed);
  pthread_sigmask(SIG_UNBLOCK, &unblock, nullptr);
  raise(crashed);
}

void onSignal(int signal, siginfo_t* info, void*) {
  const std::uintptr_t me = reinterpret_cast<std::uintptr_t>(pthread_self());
  std::uintptr_t none = 0;
  if (!gReporter.compare_exchange_strong(none, me)) {
    // Another thread is reporting: this one waits for it, which ends the process when its report is written (as on Windows, a second thread must not cut the first one's report short). The same thread
    // again is a fault inside the report itself: nothing more to say, the system's handling follows.
    if (none != me) {
      for (;;) pause();
    }
    ::signal(signal, SIG_DFL);
    raise(signal);
    return;
  }
  gCrashSignal.store(signal);
  struct sigaction alarmAction{};
  alarmAction.sa_handler = onAlarm;
  alarmAction.sa_flags = SA_ONSTACK;
  sigemptyset(&alarmAction.sa_mask);
  sigaction(SIGALRM, &alarmAction, nullptr);
  sigset_t alarmOnly;   // macOS's abort() blocks every signal before it raises SIGABRT: the alarm must get through on this thread all the same
  sigemptyset(&alarmOnly);
  sigaddset(&alarmOnly, SIGALRM);
  pthread_sigmask(SIG_UNBLOCK, &alarmOnly, nullptr);
  writeReport(signal, info);
  ::signal(signal, SIG_DFL);   // the system's own handling follows: its crash reporter keeps the native report
  raise(signal);
}

void copyInto(char* target, std::size_t size, const std::string& text) { std::snprintf(target, size, "%s", text.c_str()); }

}  // namespace

void installSignalCrashReport(const std::string& directory, const std::string& logPath) {
  copyInto(gDirectory, sizeof gDirectory, directory);
  copyInto(gLogPath, sizeof gLogPath, logPath.empty() ? std::string("(no log file)") : logPath);
  try {
    pruneCrashDumps(directory, kCrashDumpsKept, kExtension);
  } catch (...) {   // (a report folder that cannot be listed is no reason not to install the handlers)
  }
  void* warm[4];
  backtrace(warm, 4);   // the first call loads what the unwinder needs: not inside a crash
  stack_t alternate{};
  alternate.ss_sp = gAlternateStack;
  alternate.ss_size = sizeof gAlternateStack;
  sigaltstack(&alternate, nullptr);
  for (const int signal : kSignals) {
    struct sigaction action{};
    action.sa_sigaction = onSignal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    sigaction(signal, &action, nullptr);
  }
}

}  // namespace kamata::host::live
