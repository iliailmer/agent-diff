#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char *store_name = ".agent-diff";

std::string read_file(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    throw std::runtime_error("cannot read " + path.string());
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_file(const fs::path &path, const std::string &value) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out)
    throw std::runtime_error("cannot write " + path.string());
  out << value;
}

fs::path find_root() {
  auto current = fs::current_path();
  while (true) {
    if (fs::is_directory(current / store_name))
      return current;
    if (current == current.root_path())
      break;
    current = current.parent_path();
  }
  throw std::runtime_error("not initialized; run 'adiff init'");
}

std::vector<std::string> lines(const std::string &text) {
  std::vector<std::string> result;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);)
    result.push_back(line);
  return result;
}

std::vector<std::string> tracked(const fs::path &root) {
  std::vector<std::string> result;
  auto config = root / store_name / "tracked";
  if (!fs::exists(config))
    return result;
  std::istringstream in(read_file(config));
  for (std::string line; std::getline(in, line);)
    if (!line.empty())
      result.push_back(line);
  return result;
}

std::set<std::string> expanded_files(const fs::path &root) {
  std::set<std::string> result;
  for (const auto &item : tracked(root)) {
    fs::path path = root / item;
    if (!fs::exists(path))
      continue;
    if (fs::is_regular_file(path))
      result.insert(fs::relative(path, root).generic_string());
    if (fs::is_directory(path)) {
      for (const auto &entry : fs::recursive_directory_iterator(path)) {
        if (entry.is_regular_file())
          result.insert(fs::relative(entry.path(), root).generic_string());
      }
    }
  }
  return result;
}

std::string head(const fs::path &root) {
  auto path = root / store_name / "HEAD";
  if (!fs::exists(path))
    return {};
  auto value = read_file(path);
  while (!value.empty() && (value.back() == '\n' || value.back() == '\r'))
    value.pop_back();
  return value;
}

fs::path snapshot_files(const fs::path &root, const std::string &id) {
  return root / store_name / "snapshots" / id / "files";
}

std::string make_id() {
  const auto now = std::chrono::system_clock::now();
  const auto seconds =
      std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch())
          .count();
  const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
                          now.time_since_epoch())
                          .count() %
                      1000000;
  std::ostringstream out;
  out << seconds << '-' << std::setw(6) << std::setfill('0') << micros;
  return out.str();
}

void print_diff(const std::string &name, const std::string &before,
                const std::string &after) {
  if (before == after)
    return;
  std::cout << "--- a/" << name << "\n+++ b/" << name << '\n';
  auto a = lines(before), b = lines(after);
  const std::size_t n = a.size(), m = b.size();
  std::vector<std::vector<unsigned>> lcs(n + 1, std::vector<unsigned>(m + 1));
  for (std::size_t i = n; i-- > 0;)
    for (std::size_t j = m; j-- > 0;)
      lcs[i][j] = a[i] == b[j] ? lcs[i + 1][j + 1] + 1
                               : std::max(lcs[i + 1][j], lcs[i][j + 1]);
  std::size_t i = 0, j = 0;
  while (i < n || j < m) {
    if (i < n && j < m && a[i] == b[j]) {
      std::cout << ' ' << a[i] << '\n';
      ++i;
      ++j;
    } else if (j < m && (i == n || lcs[i][j + 1] >= lcs[i + 1][j])) {
      std::cout << '+' << b[j++] << '\n';
    } else {
      std::cout << '-' << a[i++] << '\n';
    }
  }
}

void init() {
  auto store = fs::current_path() / store_name;
  if (fs::exists(store))
    throw std::runtime_error("already initialized");
  fs::create_directories(store / "snapshots");
  write_file(store / "tracked", "");
  std::cout << "initialized " << store << '\n';
}

void track_paths(const std::vector<std::string> &args) {
  auto root = find_root();
  auto items = tracked(root);
  for (auto raw : args) {
    auto absolute = fs::weakly_canonical(fs::current_path() / raw);
    if (!fs::exists(absolute))
      throw std::runtime_error("path does not exist: " + raw);
    if (absolute.string().rfind(root.string(), 0) != 0)
      throw std::runtime_error("path is outside workspace: " + raw);
    auto relative = fs::relative(absolute, root).generic_string();
    if (relative == store_name ||
        relative.rfind(std::string(store_name) + "/", 0) == 0)
      throw std::runtime_error("cannot track the history store");
    if (std::find(items.begin(), items.end(), relative) == items.end())
      items.push_back(relative);
  }
  std::sort(items.begin(), items.end());
  std::ostringstream out;
  for (const auto &item : items)
    out << item << '\n';
  write_file(root / store_name / "tracked", out.str());
  std::cout << "tracking " << items.size() << " path(s)\n";
}

void snapshot(const std::string &message) {
  auto root = find_root();
  auto files = expanded_files(root);
  if (tracked(root).empty())
    throw std::runtime_error("nothing tracked; use 'adiff track <path>'");
  auto id = make_id();
  auto dir = root / store_name / "snapshots" / id;
  fs::create_directories(dir / "files");
  for (const auto &file : files) {
    auto destination = dir / "files" / file;
    fs::create_directories(destination.parent_path());
    fs::copy_file(root / file, destination);
  }
  write_file(dir / "message", message + "\n");
  write_file(dir / "parent", head(root) + "\n");
  write_file(root / store_name / "HEAD", id + "\n");
  std::cout << "snapshot " << id << " (" << files.size() << " file(s))\n";
}

struct Change {
  char kind;
  std::string path;
};

std::vector<Change> changes(const fs::path &root) {
  std::vector<Change> result;
  auto id = head(root);
  auto current = expanded_files(root);
  std::set<std::string> previous;
  if (!id.empty()) {
    auto base = snapshot_files(root, id);
    if (fs::exists(base))
      for (const auto &entry : fs::recursive_directory_iterator(base))
        if (entry.is_regular_file())
          previous.insert(fs::relative(entry.path(), base).generic_string());
  }
  std::set<std::string> all;
  std::set_union(current.begin(), current.end(), previous.begin(),
                 previous.end(), std::inserter(all, all.end()));
  for (const auto &file : all) {
    if (!previous.count(file))
      result.push_back({'A', file});
    else if (!current.count(file))
      result.push_back({'D', file});
    else if (read_file(root / file) !=
             read_file(snapshot_files(root, id) / file))
      result.push_back({'M', file});
  }
  return result;
}

void status() {
  auto root = find_root();
  auto list = changes(root);
  if (list.empty()) {
    std::cout << "clean\n";
    return;
  }
  for (const auto &change : list)
    std::cout << change.kind << "  " << change.path << '\n';
}

void diff() {
  auto root = find_root();
  auto id = head(root);
  if (id.empty())
    throw std::runtime_error("no snapshots yet");
  for (const auto &change : changes(root)) {
    auto old_path = snapshot_files(root, id) / change.path;
    auto new_path = root / change.path;
    print_diff(change.path, fs::exists(old_path) ? read_file(old_path) : "",
               fs::exists(new_path) ? read_file(new_path) : "");
  }
}

void log() {
  auto root = find_root();
  auto id = head(root);
  if (id.empty()) {
    std::cout << "no snapshots\n";
    return;
  }
  while (!id.empty()) {
    auto dir = root / store_name / "snapshots" / id;
    auto message = read_file(dir / "message");
    while (!message.empty() &&
           (message.back() == '\n' || message.back() == '\r'))
      message.pop_back();
    std::cout << id << "  " << message << '\n';
    auto parent = read_file(dir / "parent");
    while (!parent.empty() && (parent.back() == '\n' || parent.back() == '\r'))
      parent.pop_back();
    id = parent;
  }
}

void usage() {
  std::cout << "usage: adiff <init|track|snapshot|status|diff|log>\n";
}

} // namespace

int main(int argc, char **argv) {
  try {
    if (argc < 2) {
      usage();
      return 1;
    }
    std::string command = argv[1];
    if (command == "init")
      init();
    else if (command == "track") {
      if (argc < 3)
        throw std::runtime_error("track needs at least one path");
      track_paths({argv + 2, argv + argc});
    } else if (command == "snapshot") {
      std::string message;
      if (argc == 4 && std::string(argv[2]) == "-m")
        message = argv[3];
      else if (argc != 2)
        throw std::runtime_error("usage: adiff snapshot [-m message]");
      snapshot(message);
    } else if (command == "status")
      status();
    else if (command == "diff")
      diff();
    else if (command == "log")
      log();
    else {
      usage();
      return 1;
    }
  } catch (const std::exception &error) {
    std::cerr << "adiff: " << error.what() << '\n';
    return 1;
  }
}
