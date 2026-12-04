#include "host/ini_document.h"

namespace kamata::host {

namespace {

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// A value up to an inline comment: a `;` or `#` after a space or tab ("rate = 144   ; my monitor"). A `;` with no space before it stays part of the value.
std::string_view withoutComment(std::string_view value) {
  for (std::size_t i = 1; i < value.size(); ++i) {
    if ((value[i] == ';' || value[i] == '#') && (value[i - 1] == ' ' || value[i - 1] == '\t')) return value.substr(0, i);
  }
  return value;
}

}  // namespace

std::string lowerAscii(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

IniDocument IniDocument::parse(std::string_view text, std::vector<IniProblem>& problems) {
  IniDocument doc;
  std::string section;
  std::size_t number = 0;
  bool firstEndSeen = false;   // the file's line end is its first one's
  while (!text.empty() || number == 0) {
    const std::size_t end = text.find('\n');
    std::string_view raw = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    ++number;
    if (!raw.empty() && raw.back() == '\r') {
      raw.remove_suffix(1);
      if (end != std::string_view::npos && !firstEndSeen) doc.crlf_ = true;
    }
    if (end != std::string_view::npos) firstEndSeen = true;
    if (number == 1 && raw.substr(0, 3) == "\xEF\xBB\xBF") raw.remove_prefix(3);   // a byte-order mark an editor may have added
    Line line{std::string(raw), section, {}, {}};
    const std::string_view body = trim(raw);
    if (body.empty() || body.front() == ';' || body.front() == '#') {
    } else if (body.front() == '[') {
      if (body.back() != ']' || trim(body.substr(1, body.size() - 2)).empty()) {
        problems.push_back({number, "a section line is [name]: " + std::string(body)});
      } else {
        section = lowerAscii(trim(body.substr(1, body.size() - 2)));
        line.section = section;
      }
    } else if (const std::size_t eq = body.find('='); eq == std::string_view::npos || trim(body.substr(0, eq)).empty()) {
      problems.push_back({number, "not a setting (key = value), a [section] or a comment: " + std::string(body)});
    } else {
      line.key = lowerAscii(trim(body.substr(0, eq)));
      line.value = std::string(trim(withoutComment(body.substr(eq + 1))));
    }
    doc.lines_.push_back(std::move(line));
    if (end == std::string_view::npos) break;
  }
  return doc;
}

std::optional<std::string> IniDocument::value(std::string_view section, std::string_view key) const {
  std::optional<std::string> found;
  const std::string s = lowerAscii(section), k = lowerAscii(key);
  for (const Line& line : lines_) {
    if (!line.key.empty() && line.section == s && line.key == k) found = line.value;
  }
  return found;
}

std::size_t IniDocument::lineOf(std::string_view section, std::string_view key) const {
  std::size_t found = 0;
  const std::string s = lowerAscii(section), k = lowerAscii(key);
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    if (!lines_[i].key.empty() && lines_[i].section == s && lines_[i].key == k) found = i + 1;
  }
  return found;
}

std::vector<IniDocument::Entry> IniDocument::entries() const {
  std::vector<Entry> out;
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    if (!lines_[i].key.empty()) out.push_back({lines_[i].section, lines_[i].key, lines_[i].value, i + 1});
  }
  return out;
}

void IniDocument::set(std::string_view section, std::string_view key, std::string_view value, std::string_view comment) {
  const std::string s = lowerAscii(section), k = lowerAscii(key);
  Line made{std::string(key) + " = " + std::string(value), s, k, std::string(value)};
  const auto insert = [&](std::size_t at) {   // the comment (if any) and the line, from `at`
    if (!comment.empty()) lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(at++), Line{std::string(comment), s, {}, {}});
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(at), std::move(made));
  };
  std::optional<std::size_t> existing, lastOfSection;
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    if (lines_[i].section != s) continue;
    lastOfSection = i;
    if (lines_[i].key == k) existing = i;
  }
  if (existing) {
    lines_[*existing] = std::move(made);
  } else if (lastOfSection) {
    std::size_t at = *lastOfSection + 1;
    while (at > 0 && trim(lines_[at - 1].text).empty()) --at;   // before the blank lines that end the section
    insert(at);
  } else {
    if (!lines_.empty() && !trim(lines_.back().text).empty()) lines_.push_back({"", lines_.back().section, {}, {}});
    lines_.push_back({"[" + s + "]", s, {}, {}});
    insert(lines_.size());
  }
}

void IniDocument::setValueAt(std::size_t line, std::string_view value) {
  if (line == 0 || line > lines_.size() || lines_[line - 1].key.empty()) return;
  Line& l = lines_[line - 1];
  l.text = l.key + " = " + std::string(value);
  l.value = std::string(value);
}

void IniDocument::commentOut(std::size_t line) {
  if (line == 0 || line > lines_.size()) return;
  Line& l = lines_[line - 1];
  l.text = "; " + l.text;
  l.key.clear();
  l.value.clear();
}

std::string IniDocument::text() const {
  std::string out;
  for (const Line& line : lines_) {
    out += line.text;
    out += crlf_ ? "\r\n" : "\n";
  }
  return out;
}

}  // namespace kamata::host
