#include "router.hpp"

#include <stdexcept>

#include "synaptic/common.hpp"
#include "synaptic/math.hpp"

namespace synaptic {

namespace {
constexpr int kRounds = 3;  // how often the centres are moved to the middle of what is nearest to them
constexpr std::size_t kSome = 2048;  // the entries the centres are found in, at most

std::size_t padded(std::size_t n) { return (n + math::kLanes - 1) / math::kLanes * math::kLanes; }

/// The angle of a product of unit vectors, where the greatest product is the nearest.
double angle_of(double product, bool elliptic) { return std::acos(std::clamp(elliptic ? std::fabs(product) : product, -1.0, 1.0)); }
}  // namespace

int Router::levels() const {
  int most = 0;
  for (const Sphere& s : spheres_) most = std::max(most, static_cast<int>(s.depth) + 1);
  return most;
}

std::uint32_t Router::any() const {
  for (const Sphere& s : spheres_) {
    if (!s.divided && !s.in.empty()) return s.in.front();
  }
  return kNone;
}

std::size_t Router::bytes() const {
  std::size_t bytes = sizeof(*this) + spheres_.capacity() * sizeof(Sphere) + is_changed_.capacity() + changed_.capacity() * sizeof(std::uint32_t);
  for (const Sphere& s : spheres_) bytes += s.in.capacity() * sizeof(std::uint32_t) + s.centres.capacity() * sizeof(double);
  for (const auto& [tag, with] : with_) bytes += sizeof(tag) + sizeof(with) + with.in.capacity();
  return bytes;
}

void Router::angles(const double* q, const Sphere& sphere, double* out) const {
  math::dot_columns(q, sphere.centres.data(), dim_, sphere.in.size(), out);
  for (std::size_t k = 0; k < sphere.in.size(); ++k) out[k] = angle_of(out[k], elliptic_);
}

double Router::angle(const double* q, const double* v) const {
  double product = 0.0;
  for (std::size_t i = 0; i < dim_; ++i) product += q[i] * v[i];
  return angle_of(product, elliptic_);
}

void Router::nearest(const std::vector<double>& centres, std::size_t parts, const double* v, std::uint8_t* part, double* away) const {
  double products[kParts];
  math::dot_columns(v, centres.data(), dim_, parts, products);
  std::size_t best = 0;
  double most = -2.0;
  for (std::size_t p = 0; p < parts; ++p) {
    const double near = elliptic_ ? std::fabs(products[p]) : products[p];
    if (near > most) {
      most = near;
      best = p;
    }
  }
  *part = static_cast<std::uint8_t>(best);
  if (away != nullptr) *away = angle_of(most, false);
}

std::size_t Router::middle(const std::vector<const double*>& points, std::size_t parts, std::vector<double>& centres) const {
  const std::size_t n = points.size();
  centres.assign(padded(parts) * dim_, 0.0);
  const auto put = [&](std::size_t p, const double* v) {
    for (std::size_t i = 0; i < dim_; ++i) centres[p / math::kLanes * math::kLanes * dim_ + i * math::kLanes + p % math::kLanes] = v[i];
  };
  for (std::size_t p = 0; p < parts; ++p) {
    const std::size_t apart = n / parts;
    put(p, points[p * apart + Rng::mix(n, p) % apart]);
  }
  std::vector<double> sums(parts * dim_);
  for (int round = 0; round < kRounds; ++round) {
    std::fill(sums.begin(), sums.end(), 0.0);
    for (const double* v : points) {
      std::uint8_t p = 0;
      nearest(centres, parts, v, &p, nullptr);
      double sign = 1.0;
      if (elliptic_) {  // v and -v are one point: the one on the centre's side
        double product = 0.0;
        const double* c = &centres[p / math::kLanes * math::kLanes * dim_ + p % math::kLanes];
        for (std::size_t i = 0; i < dim_; ++i) product += v[i] * c[i * math::kLanes];
        if (product < 0.0) sign = -1.0;
      }
      for (std::size_t i = 0; i < dim_; ++i) sums[p * dim_ + i] += sign * v[i];
    }
    for (std::size_t p = 0; p < parts; ++p) {
      double* sum = &sums[p * dim_];
      double square = 0.0;
      for (std::size_t i = 0; i < dim_; ++i) square += sum[i] * sum[i];
      if (!(square > 1e-18)) continue;  // nothing is nearest to it, or what is has no middle: it stays
      const double length = std::sqrt(square);
      for (std::size_t i = 0; i < dim_; ++i) sum[i] /= length;
      put(p, sum);
    }
  }
  return parts;
}

std::uint32_t Router::make_parts(std::uint32_t sphere, const std::vector<double>& centres, std::size_t parts,
                                 const std::vector<std::uint32_t>& entries, const std::vector<std::uint8_t>& part,
                                 const std::vector<double>& away) {
  const auto first = static_cast<std::uint32_t>(spheres_.size());
  std::uint32_t child[kParts];
  std::size_t count[kParts] = {};
  for (const std::uint8_t p : part) ++count[p];
  std::uint32_t made = 0;
  for (std::size_t p = 0; p < parts; ++p) child[p] = count[p] == 0 ? kNone : first + made++;
  if (made < 2) return 0;  // all on one spot, or as good as
  spheres_.resize(first + made);
  Sphere& whole = spheres_[sphere];
  whole.divided = true;
  std::vector<std::uint32_t>().swap(whole.in);
  whole.centres.assign(padded(made) * dim_, 0.0);
  for (std::size_t p = 0; p < parts; ++p) {
    if (child[p] == kNone) continue;
    Sphere& s = spheres_[child[p]];
    s.up = sphere;
    s.size = static_cast<std::uint32_t>(count[p]);
    s.depth = whole.depth + 1;
    s.in.reserve(count[p]);
    const std::size_t to = child[p] - first;
    for (std::size_t i = 0; i < dim_; ++i) {
      whole.centres[to / math::kLanes * math::kLanes * dim_ + i * math::kLanes + to % math::kLanes] =
          centres[p / math::kLanes * math::kLanes * dim_ + i * math::kLanes + p % math::kLanes];
    }
    whole.in.push_back(child[p]);
  }
  for (std::size_t i = 0; i < entries.size(); ++i) {
    Sphere& s = spheres_[child[part[i]]];
    s.in.push_back(entries[i]);
    s.radius = std::max(s.radius, away[i]);
  }
  for (auto& [tag, with] : with_) with.in.resize(spheres_.size());
  return made;
}

void Router::divide(std::uint32_t sphere, const At& at) {
  const std::vector<std::uint32_t> entries = spheres_[sphere].in;
  if (spheres_[sphere].depth >= deepest_) {
    spheres_[sphere].room = kNone;
    return;
  }
  std::vector<const double*> points(entries.size());
  for (std::size_t i = 0; i < entries.size(); ++i) points[i] = at(entries[i]);
  const std::size_t parts = middle(points, std::clamp<std::size_t>(entries.size() / kEach, 2, kParts), spheres_[sphere].centres);
  const std::vector<double> centres = std::move(spheres_[sphere].centres);
  spheres_[sphere].centres.clear();
  std::vector<std::uint8_t> part(entries.size());
  std::vector<double> away(entries.size());
  for (std::size_t i = 0; i < entries.size(); ++i) nearest(centres, parts, points[i], &part[i], &away[i]);
  const std::uint32_t made = make_parts(sphere, centres, parts, entries, part, away);
  if (made == 0) {
    spheres_[sphere].room = static_cast<std::uint32_t>(2 * entries.size());
    return;
  }
  const std::vector<std::uint32_t> into = spheres_[sphere].in;
  for (const std::uint32_t s : into) {
    if (spheres_[s].in.size() > kFull) divide(s, at);
  }
}

void Router::add(std::uint32_t entry, const At& at, const TagsOf& tags_of, std::vector<std::uint32_t>& lies_in) {
  const double* v = at(entry);
  std::uint32_t s = 0;
  while (true) {
    ++spheres_[s].size;
    if (!spheres_[s].divided) break;
    std::uint8_t part = 0;
    double away = 0.0;
    nearest(spheres_[s].centres, spheres_[s].in.size(), v, &part, &away);
    s = spheres_[s].in[part];
    if (away > spheres_[s].radius) {
      spheres_[s].radius = away;
      changed(s);
    }
  }
  spheres_[s].in.push_back(entry);
  lies_in[entry] = s;
  changed(s);
  const auto known = [&](std::uint32_t e) {
    tags_of(e, [&](std::uint32_t tag) {
      if (knows(tag)) mark(tag, lies_in[e]);
    });
  };
  if (!with_.empty()) known(entry);
  if (spheres_[s].in.size() <= spheres_[s].room) return;
  const std::size_t before = spheres_.size();
  divide(s, at);
  for (std::size_t k = before; k < spheres_.size(); ++k) {
    changed(static_cast<std::uint32_t>(k));
    if (spheres_[k].divided) continue;
    for (const std::uint32_t e : spheres_[k].in) {
      lies_in[e] = static_cast<std::uint32_t>(k);
      if (!with_.empty()) known(e);
    }
  }
}

void Router::remove(std::uint32_t entry, std::vector<std::uint32_t>& lies_in) {
  const std::uint32_t s = lies_in[entry];
  if (s == kNone) return;
  lies_in[entry] = kNone;
  auto& in = spheres_[s].in;
  in.erase(std::find(in.begin(), in.end(), entry));
  changed(s);
  for (std::uint32_t up = s; up != kNone; up = spheres_[up].up) --spheres_[up].size;
}

void Router::begin(Dividing& d, const At& at) const {
  const std::size_t n = d.entries.size();
  std::vector<const double*> points(std::min(n, kSome));
  for (std::size_t i = 0; i < points.size(); ++i) points[i] = at(d.entries[i * n / points.size()]);
  d.parts = middle(points, kParts, d.centres);
  d.part.resize(n);
  d.away.resize(n);
}

void Router::place(Dividing& d, std::size_t first, std::size_t last, const At& at) const {
  for (std::size_t i = first; i < last; ++i) nearest(d.centres, d.parts, at(d.entries[i]), &d.part[i], &d.away[i]);
}

void Router::finish(Dividing& d, std::vector<Dividing>& more, std::vector<Dividing>& small) {
  const auto later = [&](std::uint32_t sphere, std::vector<std::uint32_t>&& entries) {
    Dividing next;
    next.sphere = sphere;
    next.entries = std::move(entries);
    (next.entries.size() > kLarge && spheres_[sphere].depth < deepest_ ? more : small).push_back(std::move(next));
  };
  spheres_[d.sphere].size = static_cast<std::uint32_t>(d.entries.size());
  if (make_parts(d.sphere, d.centres, d.parts, d.entries, d.part, d.away) == 0) {
    spheres_[d.sphere].in = d.entries;
    spheres_[d.sphere].room = static_cast<std::uint32_t>(2 * d.entries.size());
    return;
  }
  const std::vector<std::uint32_t> into = spheres_[d.sphere].in;
  for (const std::uint32_t s : into) {
    if (spheres_[s].in.size() > kFull) later(s, std::move(spheres_[s].in));
  }
}

Router Router::grow(const Dividing& d, const At& at) const {
  Router own(dim_, elliptic_, deepest_);
  own.spheres_[0].in = d.entries;
  own.spheres_[0].size = static_cast<std::uint32_t>(d.entries.size());
  own.spheres_[0].depth = spheres_[d.sphere].depth;
  if (d.entries.size() > kFull) own.divide(0, at);
  return own;
}

void Router::put_in(const Dividing& d, Router&& grown) {
  // Its first sphere is the one they were grown in; the others come behind those here.
  const auto base = static_cast<std::uint32_t>(spheres_.size() - 1);
  const auto here = [&](std::uint32_t s) { return s == 0 ? d.sphere : base + s; };
  for (Sphere& s : grown.spheres_) {
    if (s.divided) {
      for (std::uint32_t& c : s.in) c = here(c);
    }
    if (s.up != kNone) s.up = here(s.up);
  }
  Sphere& top = spheres_[d.sphere];
  Sphere& first = grown.spheres_[0];
  first.up = top.up;
  first.radius = top.radius;
  top = std::move(first);
  spheres_.insert(spheres_.end(), std::make_move_iterator(grown.spheres_.begin() + 1), std::make_move_iterator(grown.spheres_.end()));
}

std::vector<std::uint32_t> Router::known_tags() const {
  std::vector<std::uint32_t> out;
  for (const auto& [tag, with] : with_) out.push_back(tag);
  return out;
}

void Router::forget_from(std::uint32_t tag) {
  std::erase_if(with_, [tag](const auto& one) { return one.first >= tag; });
}

void Router::mark(std::uint32_t tag, std::uint32_t sphere) {
  std::vector<std::uint8_t>& with = with_.at(tag).in;
  for (std::uint32_t s = sphere; s != kNone && with[s] == 0; s = spheres_[s].up) with[s] = 1;
}

const std::uint8_t* Router::with(std::uint32_t tag) const {
  const auto found = with_.find(tag);
  return found == with_.end() ? nullptr : found->second.in.data();
}

// --- in a file ---------------------------------------------------------------------------------
void Router::changed(std::uint32_t sphere) {
  if (anew_) return;  // all of it is written
  if (is_changed_.size() < spheres_.size()) is_changed_.resize(spheres_.size());
  if (is_changed_[sphere] != 0) return;
  is_changed_[sphere] = 1;
  changed_.push_back(sphere);
}

bool Router::save(std::uint32_t channel, bool whole, const std::function<bool(const spacefile::Out&)>& write) {
  constexpr std::size_t kMost = std::size_t{1} << 20;
  whole = whole || anew_;
  const std::size_t n = whole ? spheres_.size() : changed_.size();
  spacefile::Out out;
  bool ok = true;
  for (std::size_t k = 0; ok && (k < n || k == 0);) {
    out.clear();
    out.u32(channel);
    out.u8(whole && k == 0 ? 1 : 0);
    out.u32(static_cast<std::uint32_t>(spheres_.size()));
    out.u8(all_.closes ? 1 : 0);
    out.u64(all_.at);
    const std::size_t count_at = out.size();
    out.u32(0);
    std::uint32_t count = 0;
    for (; k < n && (count == 0 || out.size() < kMost); ++k, ++count) {
      const std::uint32_t at = whole ? static_cast<std::uint32_t>(k) : changed_[k];
      const Sphere& s = spheres_[at];
      out.var(at);
      out.var(s.room);
      out.f64(s.radius);
      out.u8(s.divided ? 1 : 0);
      out.var(s.in.size());
      std::uint32_t last = 0;
      for (const std::uint32_t in : s.in) {
        out.near(static_cast<std::int64_t>(in) - last);
        last = in;
      }
      for (std::size_t c = 0; s.divided && c < s.in.size(); ++c) {
        for (std::size_t i = 0; i < dim_; ++i) out.f64(s.centres[c / math::kLanes * math::kLanes * dim_ + i * math::kLanes + c % math::kLanes]);
      }
    }
    out.patch_u32(count_at, count);
    ok = write(out);
    if (n == 0) break;
  }
  anew_ = !ok;
  is_changed_.clear();
  changed_.clear();
  return ok;
}

void Router::load(spacefile::In& in) {
  if (in.u8() != 0) spheres_.assign(1, Sphere{});
  const std::uint32_t spheres = in.u32();
  if (spheres < spheres_.size()) throw std::runtime_error("fewer spheres than there were");
  all_.closes = in.u8() != 0;
  all_.at = static_cast<std::size_t>(in.u64());
  for (std::uint32_t left = in.u32(); left > 0; --left) {
    const std::uint64_t at = in.var();
    if (at >= spheres) throw std::runtime_error("a sphere out of range");
    if (at >= spheres_.size()) spheres_.resize(static_cast<std::size_t>(at) + 1);
    Sphere s;
    s.room = static_cast<std::uint32_t>(in.var());
    s.radius = in.f64();
    s.divided = in.u8() != 0;
    const std::size_t n = in.count();
    if (s.divided && (n < 2 || n > kParts)) throw std::runtime_error("a sphere divided into too many");
    s.in.resize(n);
    std::int64_t last = 0;
    for (std::uint32_t& x : s.in) {
      last += in.near();
      if (last < 0 || last >= kNone) throw std::runtime_error("what lies in a sphere is out of range");
      x = static_cast<std::uint32_t>(last);
    }
    if (s.divided) {
      s.centres.assign(padded(n) * dim_, 0.0);
      for (std::size_t c = 0; c < n; ++c) {
        for (std::size_t i = 0; i < dim_; ++i) s.centres[c / math::kLanes * math::kLanes * dim_ + i * math::kLanes + c % math::kLanes] = in.f64();
      }
    }
    spheres_[static_cast<std::size_t>(at)] = std::move(s);
  }
  if (!in.done()) throw std::runtime_error("a record longer than its contents");
}

bool Router::loaded(std::size_t entries, const std::function<bool(std::uint32_t)>& is, std::vector<std::uint32_t>& lies_in) {
  // Down from the first: every sphere once, and every entry once.
  std::vector<std::uint32_t> order{0};
  std::size_t held = 0;
  for (std::size_t k = 0; k < order.size(); ++k) {
    const std::uint32_t at = order[k];
    Sphere& s = spheres_[at];
    s.size = 0;
    if (!(s.radius >= 0.0)) return false;
    for (const std::uint32_t in : s.in) {
      if (!s.divided) {
        if (in >= lies_in.size() || lies_in[in] != kNone || !is(in)) return false;
        lies_in[in] = at;
        ++s.size;
        continue;
      }
      if (in == 0 || in >= spheres_.size() || order.size() >= spheres_.size()) return false;
      spheres_[in].up = at;
      spheres_[in].depth = s.depth + 1;
      order.push_back(in);
    }
    held += s.size;
  }
  if (order.size() != spheres_.size() || held != entries) return false;
  for (std::size_t k = order.size(); k-- > 1;) spheres_[spheres_[order[k]].up].size += spheres_[order[k]].size;
  anew_ = false;
  return true;
}

}  // namespace synaptic
