#include "synaptic/space_file.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace synaptic::spacefile {

namespace {

constexpr std::array<std::uint32_t, 256> make_table() {
  std::array<std::uint32_t, 256> t{};
  for (std::uint32_t i = 0; i < 256; ++i) {
    std::uint32_t c = i;
    for (int k = 0; k < 8; ++k) c = (c & 1u) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    t[i] = c;
  }
  return t;
}
constexpr std::array<std::uint32_t, 256> kTable = make_table();

std::uint32_t le32(const std::uint8_t* p) noexcept {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 | static_cast<std::uint32_t>(p[2]) << 16 |
         static_cast<std::uint32_t>(p[3]) << 24;
}

std::uint64_t le64(const std::uint8_t* p) noexcept {
  return static_cast<std::uint64_t>(le32(p)) | static_cast<std::uint64_t>(le32(p + 4)) << 32;
}

void put32(std::uint8_t* p, std::uint32_t x) noexcept {
  for (int i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(x >> (8 * i));
}

std::string os_reason() { return errno != 0 ? std::string(": ") + std::strerror(errno) : std::string(); }

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t n, std::uint32_t crc) noexcept {
  crc = ~crc;
  for (std::size_t i = 0; i < n; ++i) crc = kTable[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
  return ~crc;
}

// --- Out / In ------------------------------------------------------------------------------
void Out::u32(std::uint32_t x) {
  for (int i = 0; i < 4; ++i) b_.push_back(static_cast<std::uint8_t>(x >> (8 * i)));
}

void Out::u64(std::uint64_t x) {
  for (int i = 0; i < 8; ++i) b_.push_back(static_cast<std::uint8_t>(x >> (8 * i)));
}

void Out::f64(double x) {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &x, sizeof bits);
  u64(bits);
}

void Out::patch_u32(std::size_t at, std::uint32_t x) {
  for (int i = 0; i < 4; ++i) b_.at(at + static_cast<std::size_t>(i)) = static_cast<std::uint8_t>(x >> (8 * i));
}

void Out::str(std::string_view s) {
  u32(static_cast<std::uint32_t>(s.size()));
  b_.insert(b_.end(), s.begin(), s.end());
}

void Out::var(std::uint64_t x) {
  for (; x >= 0x80; x >>= 7) b_.push_back(static_cast<std::uint8_t>(x | 0x80));
  b_.push_back(static_cast<std::uint8_t>(x));
}

void In::need(std::size_t k) const {
  if (n_ - at_ < k) throw std::runtime_error("a record is shorter than its contents");
}

std::uint8_t In::u8() {
  need(1);
  return p_[at_++];
}

std::uint32_t In::u32() {
  need(4);
  const std::uint32_t x = le32(p_ + at_);
  at_ += 4;
  return x;
}

std::uint64_t In::u64() {
  need(8);
  const std::uint64_t x = le64(p_ + at_);
  at_ += 8;
  return x;
}

double In::f64() {
  const std::uint64_t bits = u64();
  double x = 0.0;
  std::memcpy(&x, &bits, sizeof x);
  return x;
}

std::string In::str() { return std::string(view(u32())); }

std::string_view In::view(std::size_t n) {
  need(n);
  const std::string_view s(reinterpret_cast<const char*>(p_ + at_), n);
  at_ += n;
  return s;
}

std::uint64_t In::var() {
  std::uint64_t x = 0;
  for (unsigned shift = 0; shift < 64; shift += 7) {
    const std::uint8_t b = u8();
    x |= static_cast<std::uint64_t>(b & 0x7F) << shift;
    if (b < 0x80) return x;
  }
  throw std::runtime_error("a number in a record is too long");
}

std::size_t In::count() {
  const std::uint64_t n = var();
  if (n > left()) throw std::runtime_error("a record is shorter than its contents");
  return static_cast<std::size_t>(n);
}

// --- Writer --------------------------------------------------------------------------------
Writer::~Writer() {
  if (f_ != nullptr) std::fclose(f_);
}

bool Writer::fail(const std::string& what) {
  if (why_.empty()) why_ = what + os_reason();
  return false;
}

bool Writer::open(const std::string& path, bool fresh) {
  path_ = path;
  errno = 0;
  f_ = std::fopen(path.c_str(), fresh ? "wb" : "r+b");
  if (f_ == nullptr) return fail("cannot " + std::string(fresh ? "create " : "open ") + path);
  if (!fresh && ::fseeko(f_, 0, SEEK_END) != 0) return fail("cannot write " + path);
  if (fresh) {
    std::uint8_t header[kHeaderBytes] = {};
    std::memcpy(header, kMagic, sizeof kMagic);
    put32(header + 8, kVersion);
    errno = 0;
    if (std::fwrite(header, 1, sizeof header, f_) != sizeof header) return fail("cannot write " + path);
    written_ += sizeof header;
  }
  return true;
}

void Writer::open_memory(bool header) {
  memory_ = true;
  path_ = "memory";
  mem_.clear();
  if (header) {
    mem_.resize(kHeaderBytes);
    std::memcpy(mem_.data(), kMagic, sizeof kMagic);
    put32(mem_.data() + 8, kVersion);
    written_ += kHeaderBytes;
  }
}

bool Writer::record(std::uint8_t type, const Out& payload) {
  if ((f_ == nullptr && !memory_) || !why_.empty()) return false;
  const std::vector<std::uint8_t>& p = payload.bytes();
  if (p.size() > kMaxRecord) return fail("a record of " + std::to_string(p.size()) + " bytes is too long for " + path_);
  std::uint8_t head[5];
  head[0] = type;
  put32(head + 1, static_cast<std::uint32_t>(p.size()));
  std::uint8_t tail[4];
  put32(tail, crc32(p.data(), p.size(), crc32(head, sizeof head)));
  if (memory_) {
    mem_.insert(mem_.end(), head, head + sizeof head);
    mem_.insert(mem_.end(), p.begin(), p.end());
    mem_.insert(mem_.end(), tail, tail + sizeof tail);
    written_ += sizeof head + p.size() + sizeof tail;
    return true;
  }
  errno = 0;
  if (std::fwrite(head, 1, sizeof head, f_) != sizeof head || (!p.empty() && std::fwrite(p.data(), 1, p.size(), f_) != p.size()) ||
      std::fwrite(tail, 1, sizeof tail, f_) != sizeof tail) {
    return fail("cannot write " + path_);
  }
  written_ += sizeof head + p.size() + sizeof tail;
  return true;
}

bool Writer::close(bool sync) {
  if (f_ == nullptr) return why_.empty();
  errno = 0;
  bool ok = std::fflush(f_) == 0 && (!sync || ::fsync(fileno(f_)) == 0);
  if (!ok) fail("cannot write " + path_);
  errno = 0;
  if (std::fclose(f_) != 0 && ok) {
    // GCOVR_EXCL_START: reached only when the system fails to close a file it has flushed
    ok = false;
    fail("cannot finish writing " + path_);
    // GCOVR_EXCL_STOP
  }
  f_ = nullptr;
  return ok && why_.empty();
}

// --- Reader --------------------------------------------------------------------------------
Reader::~Reader() {
  if (f_ != nullptr) std::fclose(f_);
}

bool Reader::open(const std::string& path, std::string& why, const char* magic, std::uint32_t version, const char* what) {
  errno = 0;
  f_ = std::fopen(path.c_str(), "rb");
  if (f_ == nullptr) {
    why = "cannot open " + path + os_reason();
    return false;
  }
  struct stat st {};
  if (::fstat(fileno(f_), &st) != 0) {
    // GCOVR_EXCL_START: reached only when the system cannot describe a file it has just opened
    why = "cannot look at " + path + os_reason();
    return false;
    // GCOVR_EXCL_STOP
  }
  size_ = static_cast<std::uint64_t>(st.st_size);
  std::uint8_t header[kHeaderBytes];
  if (std::fread(header, 1, sizeof header, f_) != sizeof header || std::memcmp(header, magic, sizeof kMagic) != 0) {
    why = path + " is not " + what;
    return false;
  }
  if (le32(header + 8) != version) {
    why = path + " is " + what + " of version " + std::to_string(le32(header + 8)) + "; this build reads version " +
          std::to_string(version);
    return false;
  }
  at_ = kHeaderBytes;
  return true;
}

bool Reader::open_memory(const std::uint8_t* data, std::size_t n, std::string& why) {
  if (n < kHeaderBytes || std::memcmp(data, kMagic, sizeof kMagic) != 0) {
    why = "the data is not a saved space";
    return false;
  }
  if (le32(data + 8) != kVersion) {
    why = "the data is a saved space of version " + std::to_string(le32(data + 8)) + "; this build reads version " +
          std::to_string(kVersion);
    return false;
  }
  mem_ = data;
  size_ = n;
  at_ = kHeaderBytes;
  return true;
}

bool Reader::get(std::uint8_t* to, std::size_t n, std::uint64_t at) {
  if (mem_ != nullptr) {  // the caller has checked that the record lies within the bytes
    std::memcpy(to, mem_ + at, n);
    return true;
  }
  return std::fread(to, 1, n, f_) == n;
}

Reader::Next Reader::next(std::uint8_t& type, std::vector<std::uint8_t>& payload) {
  if (at_ == size_) return Next::End;
  if (size_ - at_ < kFrameBytes) return Next::Cut;
  std::uint8_t head[5];
  if (!get(head, sizeof head, at_)) return Next::Cut;
  const std::uint32_t n = le32(head + 1);
  if (n > kMaxRecord) return size_ - at_ <= kFrameBytes + 8 ? Next::Cut : Next::Damaged;
  if (size_ - at_ < kFrameBytes + static_cast<std::uint64_t>(n)) return Next::Cut;
  payload.resize(n);
  std::uint8_t tail[4];
  if ((n > 0 && !get(payload.data(), n, at_ + 5)) || !get(tail, sizeof tail, at_ + 5 + n)) return Next::Cut;
  const bool last = at_ + kFrameBytes + n == size_;
  if (crc32(payload.data(), n, crc32(head, sizeof head)) != le32(tail)) return last ? Next::Cut : Next::Damaged;
  type = head[0];
  at_ += kFrameBytes + n;
  return Next::Record;
}

namespace {

// Checks every record `in` reads; `path` names what it reads in `why`.
bool scan_records(Reader& in, const std::string& path, Scan& out, std::string& why) {
  out = Scan{};
  out.size = in.size();
  std::uint8_t type = 0;
  std::vector<std::uint8_t> payload;
  std::uint64_t records = 0;
  for (;;) {
    const std::uint64_t at = in.offset();
    const Reader::Next next = in.next(type, payload);
    if (next == Reader::Next::End || next == Reader::Next::Cut) break;
    if (next == Reader::Next::Damaged) {
      why = path + " is damaged: the record at byte " + std::to_string(at) + " does not match its checksum";
      return false;
    }
    ++records;
    if (type == kCommit) {
      if (payload.size() != 8) {
        why = path + " is damaged: the commit at byte " + std::to_string(at) + " has the wrong length";
        return false;
      }
      out.limit = in.offset();
      out.token = le64(payload.data());
      out.records = records;
    }
  }
  if (out.limit == 0) {
    why = path + " holds no complete save";
    return false;
  }
  return true;
}

}  // namespace

bool scan(const std::string& path, Scan& out, std::string& why) {
  Reader in;
  return in.open(path, why) && scan_records(in, path, out, why);
}

bool scan(const std::uint8_t* data, std::size_t n, Scan& out, std::string& why) {
  Reader in;
  return in.open_memory(data, n, why) && scan_records(in, "the data", out, why);
}

bool is_part(const std::uint8_t* data, std::size_t n) {
  if (n < kHeaderBytes + 5 || std::memcmp(data, kMagic, sizeof kMagic) != 0 || data[kHeaderBytes] != kSettings) return false;
  const std::size_t next = kHeaderBytes + kFrameBytes + le32(data + kHeaderBytes + 1);
  return next < n && data[next] == kPart;
}

std::vector<std::uint8_t> part_in(const std::string& path) {
  const std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(path.c_str(), "rb"), &std::fclose);
  std::vector<std::uint8_t> bytes;
  // As much as tells what it is, then the rest.
  for (std::size_t more = 1 << 12; f != nullptr; more = std::size_t{1} << 20) {
    const std::size_t had = bytes.size();
    bytes.resize(had + more);
    bytes.resize(had + std::fread(bytes.data() + had, 1, more, f.get()));
    if (had == 0 && !is_part(bytes.data(), bytes.size())) return {};
    if (bytes.size() < had + more) return bytes;
  }
  return {};
}

std::string write_file(const std::string& path, const std::vector<std::uint8_t>& bytes) {
  const std::string temporary = path + ".tmp";
  errno = 0;
  std::FILE* const f = std::fopen(temporary.c_str(), "wb");
  if (f == nullptr) return "cannot write " + temporary + os_reason();
  const bool all = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  if (std::fclose(f) != 0 || !all) return "cannot write " + temporary + os_reason();  // GCOVR_EXCL_LINE: a full disk
  return std::rename(temporary.c_str(), path.c_str()) == 0 ? "" : "cannot rename " + temporary + " to " + path + os_reason();
}

// An entry: what there is of it (a byte: its grade, and the flags below), a sphere's radius, a pair's or a circle's shape, its place,
// what it meets, its tags and its links. The numbers of entries count from its own (`near`), or from the one before in a list.
namespace {
constexpr std::uint8_t kGrade = 7;
constexpr std::uint8_t kByName = 8;
constexpr std::uint8_t kHasTags = 16;
constexpr std::uint8_t kHasOut = 32;
constexpr std::uint8_t kHasIn = 64;
constexpr std::uint8_t kHasMeets = 128;  // else it lies in the first entry and meets nothing more
constexpr std::uint8_t kInside = 1;      // Meet::Inside

[[noreturn]] void bad(const char* why) { throw std::runtime_error(std::string("the part does not fit: ") + why); }

/// The next entry, the i-th of a part, whose parts are named by numbers below these.
void read_entry(In& in, std::uint32_t i, std::uint32_t dim, std::size_t entries, std::size_t things, std::size_t tags, PartEntry& e) {
  const auto thing = [&in](std::int64_t from, std::size_t below) {
    const std::int64_t at = from + in.near();
    if (at < 0 || static_cast<std::uint64_t>(at) >= below) bad("it names an entry it does not hold");
    return static_cast<std::uint32_t>(at);
  };
  const auto number = [&in] {
    const double x = in.f64();
    if (!std::isfinite(x)) bad("a number that is not finite");
    return x;
  };
  const auto links = [&](std::vector<PartEntry::Link>& to, bool there, std::size_t below) {
    to.resize(there ? in.count() : 0);
    for (PartEntry::Link& link : to) {
      const std::uint64_t tag = in.var();
      if (tag >= tags) bad("a label it does not name");
      link.tag = static_cast<std::uint32_t>(tag);
      link.end = thing(i, below);
    }
  };
  const std::uint8_t what = in.u8();
  e.grade = what & kGrade;
  if (e.grade < 1 || e.grade > 4) bad("a grade out of range");
  e.by_name = (what & kByName) != 0;
  e.radius = e.grade == 4 ? number() : 0.0;
  e.through.resize(e.grade == 2 || e.grade == 3 ? e.grade : 0);
  for (std::uint32_t& t : e.through) t = thing(i, entries);
  e.round = e.through.empty() ? 0.0 : number();
  e.shape.resize(e.through.empty() ? 0 : in.count());
  if (!e.shape.empty() && e.shape.size() != std::size_t{e.grade} * dim) bad("a shape without its geometry");
  for (double& x : e.shape) x = number();
  e.place.resize(e.by_name ? 0 : dim);
  for (double& x : e.place) x = number();
  if ((what & kHasMeets) == 0) {
    e.meets.assign(1, PartEntry::Meet{0, kInside});
  } else {
    e.meets.resize(in.count());
    std::int64_t last = i;
    for (PartEntry::Meet& m : e.meets) {
      m.how = in.u8();
      if (m.how < 1 || m.how > 7) bad("a meet out of range");
      last = m.with = thing(last, entries);
    }
  }
  if (e.by_name && std::none_of(e.meets.begin(), e.meets.end(), [i](const PartEntry::Meet& m) { return m.how == kInside && m.with < i; })) {
    bad("an entry without a place");
  }
  e.tags.resize((what & kHasTags) != 0 ? in.count() : 0);
  for (std::uint32_t& tag : e.tags) {
    const std::uint64_t t = in.var();
    if (t >= tags) bad("a tag it does not name");
    tag = static_cast<std::uint32_t>(t);
  }
  links(e.out, (what & kHasOut) != 0, things);
  links(e.in, (what & kHasIn) != 0, entries);
}
}  // namespace

void write_entry(Out& out, std::uint32_t i, const PartEntry& e) {
  const auto near = [&out](std::uint32_t to, std::int64_t from) { out.near(static_cast<std::int64_t>(to) - from); };
  const bool alone = e.meets.size() == 1 && e.meets[0].with == 0 && e.meets[0].how == kInside;
  out.u8(static_cast<std::uint8_t>(e.grade | (e.by_name ? kByName : 0) | (e.tags.empty() ? 0 : kHasTags) | (e.out.empty() ? 0 : kHasOut) |
                                   (e.in.empty() ? 0 : kHasIn) | (alone ? 0 : kHasMeets)));
  if (e.grade == 4) out.f64(e.radius);
  for (const std::uint32_t t : e.through) near(t, i);
  if (!e.through.empty()) {
    out.f64(e.round);
    out.var(e.shape.size());
    for (const double x : e.shape) out.f64(x);
  }
  for (const double x : e.place) out.f64(x);
  if (!alone) {
    out.var(e.meets.size());
    std::int64_t last = i;
    for (const PartEntry::Meet& m : e.meets) {
      out.u8(m.how);
      near(m.with, last);
      last = m.with;
    }
  }
  if (!e.tags.empty()) out.var(e.tags.size());
  for (const std::uint32_t tag : e.tags) out.var(tag);
  for (const std::vector<PartEntry::Link>* links : {&e.out, &e.in}) {
    if (!links->empty()) out.var(links->size());
    for (const PartEntry::Link& link : *links) {
      out.var(link.tag);
      near(link.end, i);
    }
  }
}

std::uint32_t Part::find(std::string_view name) const {
  const std::size_t at = table.find(std::hash<std::string_view>{}(name), [&](std::size_t i) { return names[i] == name; });
  return at == SlotTable::kNone ? kNone : static_cast<std::uint32_t>(at);
}

void Part::entry(std::uint32_t i, PartEntry& e) const {
  In in(bytes.data() + at[i], bytes.size() - at[i]);
  read_entry(in, i, dim, names.size(), names.size() + outside.size(), tags.size(), e);
}

std::shared_ptr<const Part> read_part(std::vector<std::uint8_t> bytes) {
  auto part = std::make_shared<Part>();
  part->bytes = std::move(bytes);
  Scan whole;
  std::string why;
  if (!scan(part->bytes.data(), part->bytes.size(), whole, why)) throw std::runtime_error(why);
  // The settings, the part and the commit: unlike the file of a space, it is saved once, so more is no save that was cut short.
  if (whole.records != 3 || whole.limit != whole.size) throw std::runtime_error("the part is damaged: something follows its end");
  const std::uint8_t* const data = part->bytes.data();
  const std::size_t settings = kHeaderBytes + 5;  // after its type and its length
  const std::size_t settings_end = settings + le32(data + kHeaderBytes + 1);
  part->settings.assign(data + settings, data + settings_end);
  part->dim = In(data + settings, settings_end - settings).u32();
  const std::size_t record = settings_end + 4;  // after its checksum
  const std::size_t size = le32(data + record + 1);
  In in(data + record + 5, size);
  const auto texts = [&in](std::vector<std::string_view>& to) {
    to.resize(in.count());
    for (std::string_view& text : to) text = in.view(in.count());
  };
  texts(part->names);
  texts(part->outside);
  texts(part->tags);
  part->links = in.var();
  if (part->names.empty() || part->dim > 1024) bad("it holds nothing");
  // Read once from end to end, so that nothing is wrong with an entry that is read later.
  part->at.reserve(part->names.size());
  part->table.make(part->names.size());
  PartEntry e;
  std::uint64_t links = 0;
  for (std::uint32_t i = 0; i < part->names.size(); ++i) {
    part->at.push_back(static_cast<std::uint32_t>(record + 5 + size - in.left()));
    read_entry(in, i, part->dim, part->names.size(), part->names.size() + part->outside.size(), part->tags.size(), e);
    links += e.out.size();
    if (part->find(part->names[i]) != Part::kNone) bad("a name it holds twice");
    part->table.place(std::hash<std::string_view>{}(part->names[i]), i);
  }
  if (!in.done() || links != part->links) bad("a record that says another number of entries or links than it has");
  return part;
}

bool ends_with_commit(const std::string& path, std::uint64_t size, std::uint64_t token) {
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0 || static_cast<std::uint64_t>(st.st_size) != size || size < kHeaderBytes + kCommitBytes) {
    return false;
  }
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) return false;
  std::uint8_t last[kCommitBytes];
  const bool read = ::fseeko(f, static_cast<off_t>(size - kCommitBytes), SEEK_SET) == 0 &&
                    std::fread(last, 1, sizeof last, f) == sizeof last;
  std::fclose(f);
  if (!read || last[0] != kCommit || le32(last + 1) != 8) return false;
  if (crc32(last + 5, 8, crc32(last, 5)) != le32(last + 13)) return false;
  return le64(last + 5) == token;
}

}  // namespace synaptic::spacefile
