#pragma once
// An ini file as text (ours, the portable launch: docs/status/k8/portable-launch.md 2): `[section]` lines, `key = value` lines, and comment lines starting with `;` or `#`. It is kept line by line, so a
// value can be changed and the file written back with its comments and order as they were. Names are matched without regard to case. Parsing only: no file is opened here.
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kamata::host {

// `text` with A to Z made a to z (names and values of the settings are matched this way; nothing else is folded).
std::string lowerAscii(std::string_view text);

// A line the parser could not read: its number (1 is the first) and why.
struct IniProblem {
  std::size_t line = 0;
  std::string message;
};

class IniDocument {
 public:
  // Reads `text` (LF or CRLF line ends). Every line that is not empty, a comment, a section or `key = value` is a problem; the lines that read are kept either way.
  static IniDocument parse(std::string_view text, std::vector<IniProblem>& problems);

  // The value of `key` in `section` (spaces around it removed), or none when the file has no such line. The last line wins when a key is written twice.
  std::optional<std::string> value(std::string_view section, std::string_view key) const;

  // The line number of `key` in `section` (for a message), or 0.
  std::size_t lineOf(std::string_view section, std::string_view key) const;

  // Each `key = value` line, with its section and line number, in the file's order.
  struct Entry {
    std::string section, key, value;
    std::size_t line = 0;
  };
  std::vector<Entry> entries() const;

  // Sets `key` in `section` to `value`: the existing line (the last one when the key is written twice, the one `value` reads) is rewritten in place, else a line is added at the end of the section, else the section is added at the end of the file. A line that is added
  // has `comment` (a whole comment line, empty: none) just above it.
  void set(std::string_view section, std::string_view key, std::string_view value, std::string_view comment = {});

  // Rewrites the setting on line `line` (1 is the first) as `key = value`, whichever other lines hold the same key. Nothing for a line that is not a setting.
  void setValueAt(std::size_t line, std::string_view value);

  // Makes line `line` (1 is the first) a comment: "; " before its text, so it no longer counts. Nothing for a line the document does not have.
  void commentOut(std::size_t line);

  // The text, ending with a line end: the one the parsed file's first line ended with (CRLF stays CRLF), LF for a document that had none.
  std::string text() const;

 private:
  bool crlf_ = false;
  struct Line {
    std::string text;      // as read (without its line end), or as rewritten by `set`
    std::string section;   // the section the line is in ("" before the first)
    std::string key;       // a `key = value` line's key, else empty
    std::string value;
  };
  std::vector<Line> lines_;
};

}  // namespace kamata::host
