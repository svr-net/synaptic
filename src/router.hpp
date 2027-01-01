// Synaptic - the router of a channel: spheres within spheres.
//
// A search first has to get near what it looks for. The router is what it goes down by: one sphere holds every entry of a channel
// (the entries of one grade), in it lie a few wide spheres that hold all it holds, in each of those narrower ones, and in the
// narrowest the entries themselves. How deep it goes is told by what lies there: a sphere that holds many is divided into spheres
// about those that lie together, one that holds few is not. A sphere is a centre and how far the farthest entry in it is from that,
// so that how near anything in it can be is known without a look inside.
//
// An entry that comes goes into the nearest sphere all the way down, and each it goes into is widened to hold it; a sphere too full
// is divided. One that goes leaves its sphere as wide as it was. Nothing is drawn: where entries lie decides.
//
// A tag that many entries have is known to the spheres: each says whether something with it lies inside, so that a search for what
// has the tag stays in those.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <unordered_map>
#include <vector>

#include "synaptic/space_file.hpp"

namespace synaptic {

class Router {
 public:
  static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
  static constexpr std::size_t kFull = 64;      ///< entries a sphere holds itself, at most, before it is divided
  static constexpr std::size_t kParts = 16;     ///< spheres one is divided into, at most
  static constexpr std::size_t kEach = 16;      ///< the entries each of them is to get, or more
  static constexpr std::size_t kCommon = 1024;  ///< entries with a tag from which on the spheres know it

  struct Sphere {
    std::uint32_t up = kNone;         ///< the sphere it lies in
    std::uint32_t size = 0;           ///< the entries in it, however deep
    std::uint32_t room = kFull;       ///< a narrowest one: how many it may hold
    std::int32_t depth = 0;
    double radius = 0.0;              ///< the angle from its centre to the farthest it has held
    bool divided = false;
    std::vector<std::uint32_t> in;    ///< the spheres it is divided into, else its entries
    std::vector<double> centres;      ///< of those spheres, side by side (math::dot_columns)
  };
  using At = std::function<const double*(std::uint32_t)>;  ///< where an entry lies: a unit vector
  using TagsOf = std::function<void(std::uint32_t entry, const std::function<void(std::uint32_t tag)>&)>;

  Router(std::size_t dim, bool elliptic, int deepest) : dim_(dim), elliptic_(elliptic), deepest_(deepest), spheres_(1) {}

  const std::vector<Sphere>& spheres() const noexcept { return spheres_; }
  bool empty() const noexcept { return spheres_[0].size == 0; }
  int levels() const;
  std::uint32_t any() const;  ///< one of the entries (kNone: there is none)
  std::size_t bytes() const;

  /// The angle between q and each centre of a divided sphere, into out (kParts at most).
  void angles(const double* q, const Sphere& sphere, double* out) const;
  double angle(const double* q, const double* v) const;

  // --- one at a time ---
  /// `lies_in`: by entry, the narrowest sphere that holds it (kNone: none).
  void add(std::uint32_t entry, const At& at, const TagsOf& tags_of, std::vector<std::uint32_t>& lies_in);
  void remove(std::uint32_t entry, std::vector<std::uint32_t>& lies_in);

  // --- many at once, in pieces any thread may do ---
  /// A sphere too large for one piece, divided: the centres are found in some of its entries (one piece), each run of entries is put
  /// to the nearest (a piece each), and the parts are made spheres (one piece).
  struct Dividing {
    std::uint32_t sphere = 0;
    std::vector<std::uint32_t> entries;
    std::size_t parts = 0;
    std::vector<double> centres;
    std::vector<std::uint8_t> part;
    std::vector<double> away;
  };
  static constexpr std::size_t kLarge = 4096;
  void begin(Dividing& d, const At& at) const;
  void place(Dividing& d, std::size_t first, std::size_t last, const At& at) const;
  /// Those of its parts that are large again go into `more`; the others are to be grown.
  void finish(Dividing& d, std::vector<Dividing>& more, std::vector<Dividing>& small);
  /// The spheres within one that is not large: a router of their own, which is then put in.
  Router grow(const Dividing& d, const At& at) const;
  void put_in(const Dividing& d, Router&& grown);

  /// Every narrowest sphere, to have its entries written over (compact).
  template <class Body>
  void each_leaf(Body&& body) {
    for (std::uint32_t s = 0; s < spheres_.size(); ++s) {
      if (!spheres_[s].divided) body(s, spheres_[s].in);
    }
  }

  // --- tags ---
  bool knows(std::uint32_t tag) const { return with_.count(tag) != 0; }
  void know(std::uint32_t tag) { with_[tag].in.resize(spheres_.size()); }
  void forget_from(std::uint32_t tag);  ///< this tag and all after it
  /// Something in the sphere, and so in those around it, has the tag.
  void mark(std::uint32_t tag, std::uint32_t sphere);
  /// For each sphere whether something in it has (or had) the tag; null when the spheres do not know it.
  const std::uint8_t* with(std::uint32_t tag) const;

  /// Whether going down by the spheres alone mostly finds all that is nearest soon (EcHnsw::judge), and how many entries there were
  /// when that was asked: of all entries, and of those with a tag the spheres know.
  struct Judged {
    bool closes = false;
    std::size_t at = 0;
  };
  Judged& judged(std::uint32_t tag) { return tag == kNone ? all_ : with_.at(tag).judged; }
  bool closes(std::uint32_t tag) const { return tag == kNone ? all_.closes : with_.at(tag).judged.closes; }
  std::vector<std::uint32_t> known_tags() const;

  // --- in a file ---
  /// The spheres that changed since it was last written, all of them when it is new or `whole`, in records of about 1 MiB; `write`
  /// writes one and says whether it could. At least one is written.
  bool save(std::uint32_t channel, bool whole, const std::function<bool(const spacefile::Out&)>& write);
  bool has_changed() const { return anew_ || !changed_.empty(); }
  /// A record's channel has been read; the rest of it. Throws when it does not fit.
  void load(spacefile::In& in);
  /// After the last record: the entry each sphere holds into lies_in, sizes and depths. False when it is no router of `entries`
  /// entries (`is`: whether an entry is one of them).
  bool loaded(std::size_t entries, const std::function<bool(std::uint32_t)>& is, std::vector<std::uint32_t>& lies_in);

 private:
  /// The centres of `parts` parts of n points, each the middle of those nearest to it; how many there are (some may be empty).
  std::size_t middle(const std::vector<const double*>& points, std::size_t parts, std::vector<double>& centres) const;
  void nearest(const std::vector<double>& centres, std::size_t parts, const double* v, std::uint8_t* part, double* away) const;
  void divide(std::uint32_t sphere, const At& at);
  std::uint32_t make_parts(std::uint32_t sphere, const std::vector<double>& centres, std::size_t parts, const std::vector<std::uint32_t>& entries,
                           const std::vector<std::uint8_t>& part, const std::vector<double>& away);

  void changed(std::uint32_t sphere);

  std::size_t dim_;
  bool elliptic_;
  int deepest_;
  std::vector<Sphere> spheres_;
  struct With {
    std::vector<std::uint8_t> in;  ///< by sphere
    Judged judged;
  };
  std::unordered_map<std::uint32_t, With> with_;
  Judged all_;
  bool anew_ = true;                    ///< nothing of it was written
  std::vector<std::uint8_t> is_changed_;  ///< by sphere, and which: since it was last written
  std::vector<std::uint32_t> changed_;
};

}  // namespace synaptic
