// The library that comes with the language. Its modules are written in Synaptic and held
// here as text: `import "std:list";` joins one to a program like a file of the program's
// own, so its functions are checked, run and compiled like any others. Nothing of it is
// in a program that does not import it, and a function with type parameters is made only
// for the types a program uses it with.
//
// Each text is in canonical form (`synaptic fmt`); `synaptic lib std:list` prints one.
#include "synaptic/ast.hpp"
#include "stdlib_links.hpp"
#include "stdlib_reading.hpp"

namespace synaptic {

namespace {

const char kList[] = R"synaptic(// std:list - working on lists.
//
// Each function is made for the types and the functions it is used with, so a call costs
// what the loop written by hand costs. A function that gives a list back makes a new
// one; one that takes its list `inout` changes the caller's own.
//
// Calls `f` with each item, first to last.
def each<T>(xs: List<T>, f: Fn(T)) {
  for x in xs {
    f(x);
  }
}

// What `f` gives for each item, in order.
def collect<T, U>(xs: List<T>, f: Fn(T) -> U) -> List<U> {
  var out: List<U> = [];
  for x in xs {
    out.append(f(x));
  }
  return out;
}

// What `f` gives for each item, in order, as `collect` gives it. A compiled program with a
// pool of threads (`system { threads: 4 }`) shares the calls out among them, so `f` gives a
// value and does nothing else: it has no effect, does not print, uses no qubit, changes no
// variable around it and calls no function kept as a value (E0327).
def par_collect<T, U>(xs: List<T>, f: Fn(T) -> U) -> List<U> {
  var out: List<U> = [];
  for x in xs {
    out.append(f(x));
  }
  return out;
}

// What `f` gives for each integer from `from` up to, not including, `to`, in order: what
// `par_collect(range(from, to), f)` gives, and that call is this one, so the list of the
// integers is never made. Its calls are shared out as those of `par_collect` are.
def par_collect_range<U>(from: Int, to: Int, f: Fn(Int) -> U) -> List<U> {
  var out: List<U> = [];
  for i in from .. to {
    out.append(f(i));
  }
  return out;
}

// One value worked out of all items, in parts. The parts are decided by the number of items
// alone: up to 1024 items make one part; more make at most 1024 parts of equal size, the
// last one shorter. Each part is folded with `step` from `init`, and the values of the parts
// are joined first to last with `combine`. A compiled program with a pool of threads folds
// the parts on its threads, and the value is the same on any number of threads, Floats
// included. `step` and `combine` give a value and do nothing else (E0327).
def par_fold<T, A>(xs: List<T>, init: A, step: Fn(A, T) -> A, combine: Fn(A, A) -> A) -> A {
  let n = len(xs);
  let size = max(1024, (n + 1023) / 1024);
  var parts: List<A> = [];
  var start = 0;
  while (start < n) {
    var acc = init;
    for i in start .. min(n, start + size) {
      acc = step(acc, xs[i]);
    }
    parts.append(acc);
    start += size;
  }
  var total = init;
  var first = true;
  for part in parts {
    if (first) {
      total = part;
      first = false;
    } else {
      total = combine(total, part);
    }
  }
  return total;
}

// `par_fold` over the integers from `from` up to, not including, `to`: what
// `par_fold(range(from, to), init, step, combine)` gives, and that call is this one, so the
// list of the integers is never made.
def par_fold_range<A>(from: Int, to: Int, init: A, step: Fn(A, Int) -> A, combine: Fn(A, A) -> A) -> A {
  let n = max(0, to - from);
  let size = max(1024, (n + 1023) / 1024);
  var parts: List<A> = [];
  var start = 0;
  while (start < n) {
    var acc = init;
    for i in from + start .. from + min(n, start + size) {
      acc = step(acc, i);
    }
    parts.append(acc);
    start += size;
  }
  var total = init;
  var first = true;
  for part in parts {
    if (first) {
      total = part;
      first = false;
    } else {
      total = combine(total, part);
    }
  }
  return total;
}

// Calls `f` with each item. A compiled program with a pool of threads shares the calls out
// among them, in no fixed order, so `f` does nothing but give a value it drops, or change an
// `Atomic` (E0327).
def par_for<T>(xs: List<T>, f: Fn(T)) {
  for x in xs {
    f(x);
  }
}

// `par_for` over the integers from `from` up to, not including, `to`: what
// `par_for(range(from, to), f)` does, and that call is this one, so the list of the integers
// is never made.
def par_for_range(from: Int, to: Int, f: Fn(Int)) {
  for i in from .. to {
    f(i);
  }
}

// The items `test` holds for, in order.
def keep<T>(xs: List<T>, test: Fn(T) -> Bool) -> List<T> {
  var out: List<T> = [];
  for x in xs {
    if (test(x)) {
      out.append(x);
    }
  }
  return out;
}

// One value worked out of all items: `step(step(start, xs[0]), xs[1]) ...`.
def fold<T, A>(xs: List<T>, start: A, step: Fn(A, T) -> A) -> A {
  var acc = start;
  for x in xs {
    acc = step(acc, x);
  }
  return acc;
}

// Whether `test` holds for at least one item; stops at the first.
def any<T>(xs: List<T>, test: Fn(T) -> Bool) -> Bool {
  for x in xs {
    if (test(x)) {
      return true;
    }
  }
  return false;
}

// Whether `test` holds for every item; stops at the first it does not hold for.
def all<T>(xs: List<T>, test: Fn(T) -> Bool) -> Bool {
  for x in xs {
    if (!test(x)) {
      return false;
    }
  }
  return true;
}

// How many items `test` holds for.
def count<T>(xs: List<T>, test: Fn(T) -> Bool) -> Int {
  var n = 0;
  for x in xs {
    if (test(x)) {
      n += 1;
    }
  }
  return n;
}

// The first item `test` holds for.
def find<T>(xs: List<T>, test: Fn(T) -> Bool) -> Option<T> {
  for x in xs {
    if (test(x)) {
      return Some(x);
    }
  }
  return None;
}

// Where the first item `test` holds for stands.
def find_index<T>(xs: List<T>, test: Fn(T) -> Bool) -> Option<Int> {
  for i in 0 .. len(xs) {
    if (test(xs[i])) {
      return Some(i);
    }
  }
  return None;
}

// Where the first item equal to `item` stands.
def index_of<T>(xs: List<T>, item: T) -> Option<Int> {
  for i in 0 .. len(xs) {
    if (xs[i] == item) {
      return Some(i);
    }
  }
  return None;
}

// Whether an item equal to `item` is in the list.
def contains<T>(xs: List<T>, item: T) -> Bool {
  for x in xs {
    if (x == item) {
      return true;
    }
  }
  return false;
}

// The first item, the last item; `None` of an empty list.
def first<T>(xs: List<T>) -> Option<T> {
  if (len(xs) == 0) {
    return None;
  }
  return Some(xs[0]);
}

def last<T>(xs: List<T>) -> Option<T> {
  if (len(xs) == 0) {
    return None;
  }
  return Some(xs[len(xs) - 1]);
}

// The items of `a`, then those of `b`.
def concat<T>(a: List<T>, b: List<T>) -> List<T> {
  var out = a;
  for x in b {
    out.append(x);
  }
  return out;
}

// Turns the caller's list around where it is.
def reverse<T>(inout xs: List<T>) {
  var i = 0;
  var j = len(xs) - 1;
  while (i < j) {
    let kept = xs[i];
    xs[i] = xs[j];
    xs[j] = kept;
    i += 1;
    j -= 1;
  }
}

// The items last to first, as a new list.
def reversed<T>(xs: List<T>) -> List<T> {
  var out = xs;
  reverse(inout out);
  return out;
}

// The integers from `from` up to, not including, `to`.
def range(from: Int, to: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in from .. to {
    out.append(i);
  }
  return out;
}

// Sorts the caller's list where it is, by `less(a, b)`: whether `a` comes before `b`.
// Items neither of which comes before the other keep the order they had (a merge sort:
// n log n calls of `less`, one copy of the list per pass).
def sort_by<T>(inout xs: List<T>, less: Fn(T, T) -> Bool) {
  let n = len(xs);
  var width = 1;
  while (width < n) {
    let from = xs;
    var lo = 0;
    while (lo < n) {
      let mid = min(lo + width, n);
      let hi = min(lo + 2 * width, n);
      var i = lo;
      var j = mid;
      var k = lo;
      while (i < mid && j < hi) {
        if (less(from[j], from[i])) {
          xs[k] = from[j];
          j += 1;
        } else {
          xs[k] = from[i];
          i += 1;
        }
        k += 1;
      }
      while (i < mid) {
        xs[k] = from[i];
        i += 1;
        k += 1;
      }
      while (j < hi) {
        xs[k] = from[j];
        j += 1;
        k += 1;
      }
      lo += 2 * width;
    }
    width *= 2;
  }
}

// Sorts the caller's list where it is, smallest first, by `<`.
def sort<T: Ordered>(inout xs: List<T>) {
  sort_by(inout xs, fn(a, b) => a < b);
}

// The same as new lists.
def sorted<T: Ordered>(xs: List<T>) -> List<T> {
  var out = xs;
  sort(inout out);
  return out;
}

def sorted_by<T>(xs: List<T>, less: Fn(T, T) -> Bool) -> List<T> {
  var out = xs;
  sort_by(inout out, less);
  return out;
}

// Whether no item is smaller than the one before it.
def is_sorted<T: Ordered>(xs: List<T>) -> Bool {
  for i in 1 .. len(xs) {
    if (xs[i] < xs[i - 1]) {
      return false;
    }
  }
  return true;
}

// In a sorted list: where the first item not smaller than `item` stands (`len(xs)` if
// every item is smaller). Halves the list each step.
def lower_bound<T: Ordered>(xs: List<T>, item: T) -> Int {
  var lo = 0;
  var hi = len(xs);
  while (lo < hi) {
    let mid = lo + (hi - lo) / 2;
    if (xs[mid] < item) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return lo;
}

// In a sorted list: where an item equal to `item` stands.
def binary_search<T: Ordered>(xs: List<T>, item: T) -> Option<Int> {
  let at = lower_bound(xs, item);
  if (at < len(xs) && xs[at] == item) {
    return Some(at);
  }
  return None;
}

// The list without the items that repeat the one before them: of a sorted list, each
// value once.
def dedup<T>(xs: List<T>) -> List<T> {
  var out: List<T> = [];
  for i in 0 .. len(xs) {
    if (i == 0 || !(xs[i] == xs[i - 1])) {
      out.append(xs[i]);
    }
  }
  return out;
}

// The largest and the smallest item by `<`; `None` of an empty list.
def largest<T: Ordered>(xs: List<T>) -> Option<T> {
  if (len(xs) == 0) {
    return None;
  }
  var best = xs[0];
  for x in xs {
    if (best < x) {
      best = x;
    }
  }
  return Some(best);
}

def smallest<T: Ordered>(xs: List<T>) -> Option<T> {
  if (len(xs) == 0) {
    return None;
  }
  var best = xs[0];
  for x in xs {
    if (x < best) {
      best = x;
    }
  }
  return Some(best);
}
)synaptic";

const char kText[] = R"synaptic(// std:text - working on strings.
//
// A string is UTF-8. Positions and lengths count bytes, as `len` and `slice` do; the
// functions that look at letters (`upper`, `lower`, `trim`) know the ASCII ones.
//
// Whether `s` begins with `head`, ends with `tail`.
def starts_with(s: String, head: String) -> Bool {
  return len(head) <= len(s) && slice(s, 0, len(head)) == head;
}

def ends_with(s: String, tail: String) -> Bool {
  return len(tail) <= len(s) && slice(s, len(s) - len(tail), len(s)) == tail;
}

// Where `part` first stands in `s` at or after the byte `from`.
def find_from(s: String, part: String, from: Int) -> Option<Int> {
  let hay = bytes(s);
  let needle = bytes(part);
  let n = len(hay);
  let m = len(needle);
  var at = max(from, 0);
  while (at + m <= n) {
    var k = 0;
    while (k < m && hay[at + k] == needle[k]) {
      k += 1;
    }
    if (k == m) {
      return Some(at);
    }
    at += 1;
  }
  return None;
}

// Where `part` first stands in `s`; whether it does.
def find_text(s: String, part: String) -> Option<Int> {
  return find_from(s, part, 0);
}

def contains_text(s: String, part: String) -> Bool {
  return is_some(find_from(s, part, 0));
}

// The parts of `s` between each `sep`: one part more than there are separators, so
// "a,,b" gives "a", "" and "b". An empty `sep` gives `s` whole.
def split(s: String, sep: String) -> List<String> {
  var out: List<String> = [];
  let hay = bytes(s);
  let mark = bytes(sep);
  let m = len(mark);
  var from = 0;
  if (m > 0) {
    var at = 0;
    while (at + m <= len(hay)) {
      var k = 0;
      while (k < m && hay[at + k] == mark[k]) {
        k += 1;
      }
      if (k == m) {
        out.append(slice(s, from, at));
        at += m;
        from = at;
      } else {
        at += 1;
      }
    }
  }
  out.append(slice(s, from, len(s)));
  return out;
}

// The lines of a text: split at each line end, a carriage return before it dropped; a
// last line without an end counts, an end at the very end starts no empty line.
def lines(s: String) -> List<String> {
  var out: List<String> = [];
  for line in split(s, "\n") {
    if (ends_with(line, "\r")) {
      out.append(slice(line, 0, len(line) - 1));
    } else {
      out.append(line);
    }
  }
  if (len(out) > 0 && len(out[len(out) - 1]) == 0) {
    let dropped = out.pop();
  }
  return out;
}

// The parts with `sep` between them.
def join(parts: List<String>, sep: String) -> String {
  var out: Bytes = [];
  let between = bytes(sep);
  for i in 0 .. len(parts) {
    if (i > 0) {
      for b in between {
        out.append(b);
      }
    }
    for b in bytes(parts[i]) {
      out.append(b);
    }
  }
  return text(out);
}

// `s` written `times` times.
def repeat(s: String, times: Int) -> String {
  var out: Bytes = [];
  let piece = bytes(s);
  for i in 0 .. times {
    for b in piece {
      out.append(b);
    }
  }
  return text(out);
}

// `s` with every `from` turned into `to`, left to right. An empty `from` changes nothing.
def replace(s: String, from: String, to: String) -> String {
  if (len(from) == 0) {
    return s;
  }
  return join(split(s, from), to);
}

// Whether a byte is a space, a tab, a line end or a carriage return; a digit; a letter.
def is_space(b: U8) -> Bool {
  return b == 32 || b == 9 || b == 10 || b == 13;
}

def is_digit(b: U8) -> Bool {
  return b >= 48 && b <= 57;
}

def is_letter(b: U8) -> Bool {
  return b >= 65 && b <= 90 || b >= 97 && b <= 122;
}

// `s` without the spaces, tabs and line ends at its start, at its end, at both.
def trim_start(s: String) -> String {
  let data = bytes(s);
  var from = 0;
  while (from < len(data) && is_space(data[from])) {
    from += 1;
  }
  return slice(s, from, len(s));
}

def trim_end(s: String) -> String {
  let data = bytes(s);
  var to = len(data);
  while (to > 0 && is_space(data[to - 1])) {
    to -= 1;
  }
  return slice(s, 0, to);
}

def trim(s: String) -> String {
  return trim_start(trim_end(s));
}

// `s` with its ASCII letters in upper case, in lower case; other bytes as they are.
def upper(s: String) -> String {
  var data = bytes(s);
  for i in 0 .. len(data) {
    if (data[i] >= 97 && data[i] <= 122) {
      data[i] = data[i] - 32;
    }
  }
  return text(data);
}

def lower(s: String) -> String {
  var data = bytes(s);
  for i in 0 .. len(data) {
    if (data[i] >= 65 && data[i] <= 90) {
      data[i] = data[i] + 32;
    }
  }
  return text(data);
}

// `s` with `fill` in front, or behind, until it is `width` bytes long. `fill` is one
// byte; a longer `s` is given back as it is.
def pad_left(s: String, width: Int, fill: String) -> String {
  if (len(fill) == 0 || len(s) >= width) {
    return s;
  }
  return repeat(slice(fill, 0, 1), width - len(s)) + s;
}

def pad_right(s: String, width: Int, fill: String) -> String {
  if (len(fill) == 0 || len(s) >= width) {
    return s;
  }
  return s + repeat(slice(fill, 0, 1), width - len(s));
}

// The integer a string of digits writes, with `-` or `+` in front if it has one. `None`
// for anything else: no digits, another character, spaces, a number outside `Int`.
def parse_int(s: String) -> Option<Int> {
  let data = bytes(s);
  let n = len(data);
  var at = 0;
  var negative = false;
  if (n > 0 && (data[0] == 45 || data[0] == 43)) {
    negative = data[0] == 45;
    at = 1;
  }
  if (at == n) {
    return None;
  }
  // Counted downwards: the most negative Int has no positive twin.
  let lowest = -9223372036854775807 - 1;
  var value = 0;
  while (at < n) {
    if (!is_digit(data[at])) {
      return None;
    }
    let digit = int(data[at]) - 48;
    if (value < (lowest + digit) / 10) {
      return None;
    }
    value = value * 10 - digit;
    at += 1;
  }
  if (negative) {
    return Some(value);
  }
  if (value == lowest) {
    return None;
  }
  return Some(-value);
}
)synaptic";

const char kMap[] = R"synaptic(// std:map - working on maps.
//
// A map keeps its entries in the order their keys were first set, and every function here
// walks them in that order. A function that gives a map back makes a new one. The names
// follow std:list, with what they work on at the end where a list has the plain name
// (`keep_entries`, `collect_values`), so both modules can be imported side by side.
//
// The value at `key`, or `otherwise` when the map has no such key.
def get_or<K, V>(m: Map<K, V>, key: K, otherwise: V) -> V {
  if (has(m, key)) {
    return m[key];
  }
  return otherwise;
}

// Calls `f` with each key and its value.
def each_entry<K, V>(m: Map<K, V>, f: Fn(K, V)) {
  for k in keys(m) {
    f(k, m[k]);
  }
}

// The entries `test` holds for.
def keep_entries<K, V>(m: Map<K, V>, test: Fn(K, V) -> Bool) -> Map<K, V> {
  var out: Map<K, V> = map();
  for k in keys(m) {
    if (test(k, m[k])) {
      out[k] = m[k];
    }
  }
  return out;
}

// The same keys, each with what `f` gives for its value.
def collect_values<K, V, U>(m: Map<K, V>, f: Fn(V) -> U) -> Map<K, U> {
  var out: Map<K, U> = map();
  for k in keys(m) {
    out[k] = f(m[k]);
  }
  return out;
}

// One value worked out of all entries: `step(step(start, k0, v0), k1, v1) ...`.
def fold_entries<K, V, A>(m: Map<K, V>, start: A, step: Fn(A, K, V) -> A) -> A {
  var acc = start;
  for k in keys(m) {
    acc = step(acc, k, m[k]);
  }
  return acc;
}

// Whether `test` holds for at least one entry, for every entry; for how many.
def any_entry<K, V>(m: Map<K, V>, test: Fn(K, V) -> Bool) -> Bool {
  for k in keys(m) {
    if (test(k, m[k])) {
      return true;
    }
  }
  return false;
}

def all_entries<K, V>(m: Map<K, V>, test: Fn(K, V) -> Bool) -> Bool {
  for k in keys(m) {
    if (!test(k, m[k])) {
      return false;
    }
  }
  return true;
}

def count_entries<K, V>(m: Map<K, V>, test: Fn(K, V) -> Bool) -> Int {
  var n = 0;
  for k in keys(m) {
    if (test(k, m[k])) {
      n += 1;
    }
  }
  return n;
}

// The key of the first entry `test` holds for.
def find_key<K, V>(m: Map<K, V>, test: Fn(K, V) -> Bool) -> Option<K> {
  for k in keys(m) {
    if (test(k, m[k])) {
      return Some(k);
    }
  }
  return None;
}

// The key of the first entry whose value equals `value`.
def key_of<K, V>(m: Map<K, V>, value: V) -> Option<K> {
  for k in keys(m) {
    if (m[k] == value) {
      return Some(k);
    }
  }
  return None;
}

// The entries of `a` and of `b` in one map: those of `a` first, then the keys only `b`
// has. Where both have a key, the value is that of `b`.
def merge<K, V>(a: Map<K, V>, b: Map<K, V>) -> Map<K, V> {
  var out = a;
  for k in keys(b) {
    out[k] = b[k];
  }
  return out;
}

// The same, but where both have a key the value is `both(value in a, value in b)`.
def merge_with<K, V>(a: Map<K, V>, b: Map<K, V>, both: Fn(V, V) -> V) -> Map<K, V> {
  var out = a;
  for k in keys(b) {
    if (has(a, k)) {
      out[k] = both(a[k], b[k]);
    } else {
      out[k] = b[k];
    }
  }
  return out;
}

// A map from two lists: `ks[i]` to `vs[i]`, as far as the shorter list goes. A key that
// comes twice keeps its first place and its last value.
def from_lists<K, V>(ks: List<K>, vs: List<V>) -> Map<K, V> {
  var out: Map<K, V> = map();
  for i in 0 .. min(len(ks), len(vs)) {
    out[ks[i]] = vs[i];
  }
  return out;
}

// The values as keys and the keys as values. A value that comes twice keeps its last key.
def invert<K, V>(m: Map<K, V>) -> Map<V, K> {
  var out: Map<V, K> = map();
  for k in keys(m) {
    out[m[k]] = k;
  }
  return out;
}

// The items of a list under what `key` gives for each: every key with the list of its
// items, in the order they came.
def group_by<T, K>(xs: List<T>, key: Fn(T) -> K) -> Map<K, List<T>> {
  var out: Map<K, List<T>> = map();
  for x in xs {
    let k = key(x);
    if (!has(out, k)) {
      out[k] = [];
    }
    out[k].append(x);
  }
  return out;
}

// How many items of a list give each key.
def count_by<T, K>(xs: List<T>, key: Fn(T) -> K) -> Map<K, Int> {
  var out: Map<K, Int> = map();
  for x in xs {
    let k = key(x);
    if (has(out, k)) {
      out[k] += 1;
    } else {
      out[k] = 1;
    }
  }
  return out;
}

// The items of a list by what `key` gives for each. Of two items with one key the later
// one stays.
def index_by<T, K>(xs: List<T>, key: Fn(T) -> K) -> Map<K, T> {
  var out: Map<K, T> = map();
  for x in xs {
    out[key(x)] = x;
  }
  return out;
}
)synaptic";

const char kSet[] = R"synaptic(// std:set - a set of values, each held once.
//
// A set keeps its values in the order they were first added, and every function here
// walks them in that order. A value is what a map's key may be: an integer, a String, a
// Bool, or a struct, an enum, an Option, a Result or a List made of them. A map holds the
// values, so adding one, looking one up and taking one out take about the same time
// however large the set is. `T: Key` says so: a set of a type that cannot be a map's key is
// refused where it is written (E0324). Two sets are equal (`==`) when they hold the same values, in
// whatever order.
//
// `var seen: Set<String> = empty_set();`, then `seen.add("a")`, `seen.has("a")`.
struct Set<T: Key> {
  private held: Map<T, Bool>,
}

// A set with no values.
def empty_set<T: Key>() -> Set<T> {
  return Set(map());
}

// The items of a list, each once, in the order of their first place in it.
def set_of<T: Key>(xs: List<T>) -> Set<T> {
  var out: Set<T> = empty_set();
  for x in xs {
    out.held[x] = true;
  }
  return out;
}

// Puts `x` in the set: true when it was not there before.
def Set.add<T: Key>(inout s: Set<T>, x: T) -> Bool {
  if (has(s.held, x)) {
    return false;
  }
  s.held[x] = true;
  return true;
}

// Puts each item of `xs` in the set: how many were not there before.
def Set.add_all<T: Key>(inout s: Set<T>, xs: List<T>) -> Int {
  var added = 0;
  for x in xs {
    if (!has(s.held, x)) {
      s.held[x] = true;
      added += 1;
    }
  }
  return added;
}

// Takes `x` out of the set: true when it was there.
def Set.remove<T: Key>(inout s: Set<T>, x: T) -> Bool {
  return erase(s.held, x);
}

// Takes every value out.
def Set.clear<T: Key>(inout s: Set<T>) {
  clear(s.held);
}

// Is `x` in the set?
def Set.has<T: Key>(s: Set<T>, x: T) -> Bool {
  return has(s.held, x);
}

// How many values the set holds.
def Set.size<T: Key>(s: Set<T>) -> Int {
  return len(s.held);
}

def Set.is_empty<T: Key>(s: Set<T>) -> Bool {
  return len(s.held) == 0;
}

// The values, in the order they were first added.
def Set.values<T: Key>(s: Set<T>) -> List<T> {
  return keys(s.held);
}

// The values of `a`, then those of `b` that `a` does not hold.
def Set.union<T: Key>(a: Set<T>, b: Set<T>) -> Set<T> {
  var out = a;
  for x in keys(b.held) {
    out.held[x] = true;
  }
  return out;
}

// The values of `a` that `b` holds too, in the order of `a`.
def Set.intersection<T: Key>(a: Set<T>, b: Set<T>) -> Set<T> {
  var out: Set<T> = empty_set();
  for x in keys(a.held) {
    if (has(b.held, x)) {
      out.held[x] = true;
    }
  }
  return out;
}

// The values of `a` that `b` does not hold, in the order of `a`.
def Set.difference<T: Key>(a: Set<T>, b: Set<T>) -> Set<T> {
  var out: Set<T> = empty_set();
  for x in keys(a.held) {
    if (!has(b.held, x)) {
      out.held[x] = true;
    }
  }
  return out;
}

// Does `b` hold every value of `a`?
def Set.is_subset<T: Key>(a: Set<T>, b: Set<T>) -> Bool {
  for x in keys(a.held) {
    if (!has(b.held, x)) {
      return false;
    }
  }
  return true;
}

// Do `a` and `b` hold no value in common?
def Set.is_disjoint<T: Key>(a: Set<T>, b: Set<T>) -> Bool {
  for x in keys(a.held) {
    if (has(b.held, x)) {
      return false;
    }
  }
  return true;
}
)synaptic";

const char kNum[] = R"synaptic(// std:num - working on numbers.
//
// `Int` wraps when a result does not fit, as the integers of a fixed width do; the
// `checked_` functions and the `to_` conversions say so with `None` instead. A function
// with a type parameter is made for the number type it is used with: `Int`, `Float`,
// `F32`, or an integer of a fixed width. Built in, and so not here: `abs`, `min`, `max`, `pow`
// (of Floats), `floor`, `ceil`, `round`; `smallest` and `largest` of a list are in
// std:list.
//
// `x` kept within `lo` and `hi`: `lo` if it is smaller, `hi` if it is larger.
def clamp<T: Ordered>(x: T, lo: T, hi: T) -> T {
  if (x < lo) {
    return lo;
  }
  if (hi < x) {
    return hi;
  }
  return x;
}

// -1, 0 or 1: whether `x` is below zero, zero, or above it.
def sign<T: Number>(x: T) -> Int {
  if (x < 0) {
    return -1;
  }
  if (x > 0) {
    return 1;
  }
  return 0;
}

// The quotient rounded down, and the remainder that goes with it: it is 0 or has the
// sign of `b`. (`/` rounds towards zero and `%` has the sign of `a`.) So `div_floor(-7,
// 2)` is -4 and `mod_floor(-7, 2)` is 1. `b` is not zero.
def div_floor(a: Int, b: Int) -> Int {
  let q = a / b;
  if (a % b != 0 && (a < 0) != (b < 0)) {
    return q - 1;
  }
  return q;
}

def mod_floor(a: Int, b: Int) -> Int {
  let r = a % b;
  if (r != 0 && (r < 0) != (b < 0)) {
    return r + b;
  }
  return r;
}

// The largest whole number that divides both; never negative, and `gcd(0, 0)` is 0.
def gcd<T: Integer>(a: T, b: T) -> T {
  var x = a;
  var y = b;
  while (y != 0) {
    let r = x % y;
    x = y;
    y = r;
  }
  if (x < 0) {
    return 0 - x;
  }
  return x;
}

// The smallest number above zero that both divide; 0 if one of them is 0.
def lcm<T: Integer>(a: T, b: T) -> T {
  if (a == 0 || b == 0) {
    return 0;
  }
  let m = a / gcd(a, b) * b;
  if (m < 0) {
    return 0 - m;
  }
  return m;
}

// `base` multiplied by itself `exponent` times, by squaring: about log2(exponent)
// multiplications. `ipow(x, 0)` is 1. A negative `exponent` stops the program.
def ipow<T: Number>(base: T, exponent: Int) -> T {
  assert(exponent >= 0, "ipow takes an exponent of 0 or more");
  var result: T = 1;
  var square = base;
  var left = exponent;
  while (left > 0) {
    if (left % 2 == 1) {
      result = result * square;
    }
    left = left / 2;
    if (left > 0) {
      square = square * square;
    }
  }
  return result;
}

// All items added up, multiplied; 0 and 1 of an empty list.
def sum<T: Number>(xs: List<T>) -> T {
  var total: T = 0;
  for x in xs {
    total = total + x;
  }
  return total;
}

def product<T: Number>(xs: List<T>) -> T {
  var total: T = 1;
  for x in xs {
    total = total * x;
  }
  return total;
}

// `a + b`, `a - b`, `a * b` where the result is an `Int`; `None` where it does not fit.
def checked_add(a: Int, b: Int) -> Option<Int> {
  let r = a + b;
  if ((b >= 0) != (r >= a)) {
    return None;
  }
  return Some(r);
}

def checked_sub(a: Int, b: Int) -> Option<Int> {
  let r = a - b;
  if ((b >= 0) != (r <= a)) {
    return None;
  }
  return Some(r);
}

def checked_mul(a: Int, b: Int) -> Option<Int> {
  if (a == 0 || b == 0) {
    return Some(0);
  }
  let r = a * b;
  // The lowest Int times -1 wraps to itself, and dividing it back by -1 does too.
  if (r / b != a || (r < 0) != ((a < 0) != (b < 0))) {
    return None;
  }
  return Some(r);
}

// An `Int` as an integer of a fixed width; `None` where it is outside that width.
// (`u8(n)` and the others keep the low bits instead.)
def to_u8(n: Int) -> Option<U8> {
  if (n < 0 || n > 255) {
    return None;
  }
  return Some(u8(n));
}

def to_u16(n: Int) -> Option<U16> {
  if (n < 0 || n > 65535) {
    return None;
  }
  return Some(u16(n));
}

def to_u32(n: Int) -> Option<U32> {
  if (n < 0 || n > 4294967295) {
    return None;
  }
  return Some(u32(n));
}

def to_u64(n: Int) -> Option<U64> {
  if (n < 0) {
    return None;
  }
  return Some(u64(n));
}

def to_i8(n: Int) -> Option<I8> {
  if (n < -128 || n > 127) {
    return None;
  }
  return Some(i8(n));
}

def to_i16(n: Int) -> Option<I16> {
  if (n < -32768 || n > 32767) {
    return None;
  }
  return Some(i16(n));
}

def to_i32(n: Int) -> Option<I32> {
  if (n < -2147483648 || n > 2147483647) {
    return None;
  }
  return Some(i32(n));
}

// A `U64` as an `Int`; `None` above the largest `Int`. Every other integer of a fixed
// width fits: `int(x)`.
def to_int(n: U64) -> Option<Int> {
  if (n > 9223372036854775807) {
    return None;
  }
  return Some(int(n));
}

// The whole part of a `Float` as an `Int`: 2.9 gives 2 and -2.9 gives -2, as `int(x)`
// does. `None` for what `int(x)` stops the program on: a number outside `Int`, an
// infinity, not-a-number.
def truncated(x: Float) -> Option<Int> {
  if (x != x || x >= 9223372036854775808.0 || x < -9223372036854775808.0) {
    return None;
  }
  // So large that it is an even whole number: halved, converted and doubled, since `int`
  // itself takes numbers below 9.2e18 only.
  if (x >= 9.0e18 || x <= -9.0e18) {
    return Some(int(x / 2.0) * 2);
  }
  return Some(int(x));
}
)synaptic";

const char kTime[] = R"synaptic(// std:time - clocks and the calendar.
//
// Two clocks are built into the language, both read with the `io` effect. `clock_ns()`
// counts nanoseconds from a start of its own and never goes back: it says how long
// something took. `unix_ms()` is the time of day, in milliseconds since
// 1970-01-01T00:00:00Z; whoever sets the machine's clock can set it back.
//
// The calendar needs no clock. It is arithmetic on a Unix time - seconds since
// 1970-01-01T00:00:00Z, negative before - in UTC, in the Gregorian calendar carried back
// before its start, every day 86400 seconds long (a Unix time has no leap seconds).
//
// How long ago the reading `since` of `clock_ns()` was taken: in nanoseconds, and as a
// Duration (`elapsed(start) > 2s`, `elapsed(start) / 1ms`).
def elapsed_ns(since: Int) -> Int with io {
  return clock_ns() - since;
}

def elapsed(since: Int) -> Duration with io {
  return (clock_ns() - since) * 1ns;
}

// A moment in UTC by the calendar: `month` 1 .. 12, `day` 1 .. 31, `hour` 0 .. 23,
// `minute` and `second` 0 .. 59. Year 0 is the year before year 1, -1 the one before it.
struct DateTime {
  year: Int,
  month: Int,
  day: Int,
  hour: Int,
  minute: Int,
  second: Int,
}

// `a / b` and `a % b` rounded down, for a `b` above zero: what a count of days or of
// seconds before 1970 needs.
private def floor_div(a: Int, b: Int) -> Int {
  if (a % b < 0) {
    return a / b - 1;
  }
  return a / b;
}

private def floor_mod(a: Int, b: Int) -> Int {
  if (a % b < 0) {
    return a % b + b;
  }
  return a % b;
}

// Whether a year has 366 days: every fourth year, but of the years that end a century
// only every fourth.
def is_leap_year(year: Int) -> Bool {
  return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

// How many days a month has; 0 for a month that is not 1 .. 12.
def days_in_month(year: Int, month: Int) -> Int {
  if (month < 1 || month > 12) {
    return 0;
  }
  if (month == 2) {
    if (is_leap_year(year)) {
      return 29;
    }
    return 28;
  }
  if (month == 4 || month == 6 || month == 9 || month == 11) {
    return 30;
  }
  return 31;
}

// The days from 1970-01-01 to a date: 0 for that day, negative before it. A `day` past
// the end of its month counts on into the next month.
def days_from_date(year: Int, month: Int, day: Int) -> Int {
  // Years are counted from March, so that a leap day is the last day of its year, and in
  // spans of 400 years, each of which has 146097 days.
  var y = year;
  if (month <= 2) {
    y -= 1;
  }
  let era = floor_div(y, 400);
  let year_of_era = y - era * 400;
  let day_of_year = (153 * floor_mod(month + 9, 12) + 2) / 5 + day - 1;
  let day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

// The date and the time of day of a Unix time.
def DateTime.from_unix(seconds: Int) -> DateTime {
  let days = floor_div(seconds, 86400);
  let rest = floor_mod(seconds, 86400);
  let z = days + 719468;
  let era = floor_div(z, 146097);
  let day_of_era = z - era * 146097;
  let year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  let day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  let shifted = (5 * day_of_year + 2) / 153;
  let day = day_of_year - (153 * shifted + 2) / 5 + 1;
  var month = shifted + 3;
  var year = year_of_era + era * 400;
  if (month > 12) {
    month -= 12;
    year += 1;
  }
  return DateTime(year, month, day, rest / 3600, rest % 3600 / 60, rest % 60);
}

// The Unix time of a moment: the reverse of `DateTime.from_unix`.
def DateTime.unix(t: DateTime) -> Int {
  return days_from_date(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

// Whether every part is in its range, and the day one that its month has.
def DateTime.is_valid(t: DateTime) -> Bool {
  return t.month >= 1 && t.month <= 12 && t.day >= 1 && t.day <= days_in_month(t.year, t.month) && t.hour >= 0 && t.hour <= 23 && t.minute >= 0 && t.minute <= 59 && t.second >= 0 && t.second <= 59;
}

// The day of the week: 1 for Monday up to 7 for Sunday.
def DateTime.weekday(t: DateTime) -> Int {
  // 1970-01-01 was a Thursday.
  return floor_mod(days_from_date(t.year, t.month, t.day) + 3, 7) + 1;
}

// `n` in decimal digits, with zeros in front up to `width` digits.
private def digits(n: Int, width: Int) -> String {
  var out = str(n);
  while (len(out) < width) {
    out = "0" + out;
  }
  return out;
}

// The ISO 8601 text of a moment: `2000-02-29T12:00:00Z`. The year has four digits, more
// if it needs them, and `-` in front if it is before year 0.
def DateTime.iso(t: DateTime) -> String {
  var year = digits(abs(t.year), 4);
  if (t.year < 0) {
    year = "-" + year;
  }
  return year + "-" + digits(t.month, 2) + "-" + digits(t.day, 2) + "T" + digits(t.hour, 2) + ":" + digits(t.minute, 2) + ":" + digits(t.second, 2) + "Z";
}

// The same of a Unix time.
def iso_of_unix(seconds: Int) -> String {
  return DateTime.from_unix(seconds).iso();
}

// The number the bytes `from` up to `to` of `data` write in decimal digits; `None` if
// one of them is not a digit.
private def number_at(data: Bytes, from: Int, to: Int) -> Option<Int> {
  var n = 0;
  for i in from .. to {
    if (data[i] < 48 || data[i] > 57) {
      return None;
    }
    n = n * 10 + int(data[i]) - 48;
  }
  return Some(n);
}

// The moment a text of exactly the form `2000-02-29T12:00:00Z` names: a year of four
// digits, whole seconds, UTC. `None` for any other text, and for a date or a time that
// does not exist (a 30th of February, an hour 24).
def DateTime.parse_iso(s: String) -> Option<DateTime> {
  let data = bytes(s);
  if (len(data) != 20 || data[4] != 45 || data[7] != 45 || data[10] != 84 || data[13] != 58 || data[16] != 58 || data[19] != 90) {
    return None;
  }
  let t = DateTime(try number_at(data, 0, 4), try number_at(data, 5, 7), try number_at(data, 8, 10), try number_at(data, 11, 13), try number_at(data, 14, 16), try number_at(data, 17, 19));
  if (!t.is_valid()) {
    return None;
  }
  return Some(t);
}

// The moment the machine's clock shows, in UTC.
def DateTime.now() -> DateTime with io {
  return DateTime.from_unix(unix_ms() / 1000);
}
)synaptic";

const char kHash[] = R"synaptic(// std:hash - hashes of bytes.
//
// `fnv1a` and `crc32` are fast and short, for tables and checks against accidents; `sha1`
// is the 160-bit hash that names a content (it is no longer safe against someone who makes
// two contents with one hash on purpose); `sha256` and `sha512` are safe against that, and
// `hmac_sha256` and `hmac_sha512` sign data with a secret key. Each can take its data a
// piece at a time, so a file is hashed without holding it.
//
// Where FNV-1a starts: the hash of no bytes.
const FNV1A_START: U64 = 0xcbf29ce484222325;

// The 64-bit FNV-1a hash of `data`, continued from the hash `h` of what came before.
def fnv1a_more(h: U64, data: Bytes) -> U64 {
  var out = h;
  for b in data {
    out = (out ^ u64(b)) * 0x100000001b3;
  }
  return out;
}

// The 64-bit FNV-1a hash of `data`.
def fnv1a(data: Bytes) -> U64 {
  return fnv1a_more(FNV1A_START, data);
}

// A SHA-1 hash being worked out: `Sha1.start()`, then `add` for each piece of the data in
// order, then `finish`. `rest` holds the bytes taken that do not fill a block of 64 yet,
// `taken` how many bytes were taken in all.
struct Sha1 {
  h0: U32,
  h1: U32,
  h2: U32,
  h3: U32,
  h4: U32,
  rest: Bytes,
  taken: Int,
}

private def rotl(x: U32, n: Int) -> U32 {
  return x << n | x >> 32 - n;
}

// Works the 64 bytes of `data` that start at `at` into the state.
// The schedule is an array of 80 words: a compiled program holds it where the function runs, so a block
// allocates nothing.
private def sha1_block(inout s: Sha1, data: Bytes, at: Int) {
  var w: Array<U32, 80> = [0; 80];
  for i in 0 .. 16 {
    let j = at + 4 * i;
    w[i] = u32(data[j]) << 24 | u32(data[j + 1]) << 16 | u32(data[j + 2]) << 8 | u32(data[j + 3]);
  }
  for i in 16 .. 80 {
    w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  }
  var a = s.h0;
  var b = s.h1;
  var c = s.h2;
  var d = s.h3;
  var e = s.h4;
  for i in 0 .. 80 {
    var f: U32 = b ^ c ^ d;
    var k: U32 = 0x6ed9eba1;
    if (i < 20) {
      f = b & c | ~b & d;
      k = 0x5a827999;
    } else {
      if (i >= 40 && i < 60) {
        f = b & c | b & d | c & d;
        k = 0x8f1bbcdc;
      }
      if (i >= 60) {
        k = 0xca62c1d6;
      }
    }
    let t = rotl(a, 5) + f + e + k + w[i];
    e = d;
    d = c;
    c = rotl(b, 30);
    b = a;
    a = t;
  }
  s.h0 += a;
  s.h1 += b;
  s.h2 += c;
  s.h3 += d;
  s.h4 += e;
}

def Sha1.start() -> Sha1 {
  return Sha1(0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0, [], 0);
}

// Takes the next piece of the data. What it holds on to is less than one block.
def Sha1.add(inout s: Sha1, data: Bytes) {
  s.taken += len(data);
  var at = 0;
  if (len(s.rest) > 0) {
    while (at < len(data) && len(s.rest) < 64) {
      s.rest.append(data[at]);
      at += 1;
    }
    if (len(s.rest) < 64) {
      return;
    }
    let block = s.rest;
    sha1_block(inout s, block, 0);
    s.rest = [];
  }
  while (at + 64 <= len(data)) {
    sha1_block(inout s, data, at);
    at += 64;
  }
  while (at < len(data)) {
    s.rest.append(data[at]);
    at += 1;
  }
}

// The hash of everything taken: 20 bytes. The state itself is not changed, so more may
// be added to it afterwards.
def Sha1.finish(s: Sha1) -> Bytes {
  var last = s;
  // The end of the data: a 1 bit, zeros up to 8 bytes before the end of a block, then
  // the count of bits in those 8 bytes, high byte first.
  var tail = s.rest;
  tail.append(0x80);
  while (len(tail) % 64 != 56) {
    tail.append(0);
  }
  let bits = u64(s.taken) * 8;
  for i in 0 .. 8 {
    tail.append(u8(bits >> 56 - 8 * i));
  }
  var at = 0;
  while (at < len(tail)) {
    sha1_block(inout last, tail, at);
    at += 64;
  }
  var out: Bytes = [];
  for word in [last.h0, last.h1, last.h2, last.h3, last.h4] {
    out.append(u8(word >> 24));
    out.append(u8(word >> 16));
    out.append(u8(word >> 8));
    out.append(u8(word));
  }
  return out;
}

// The SHA-1 hash of `data`: 20 bytes.
def sha1(data: Bytes) -> Bytes {
  var s = Sha1.start();
  s.add(data);
  return s.finish();
}

// A SHA-256 hash being worked out, as `Sha1` is: `Sha256.start()`, `add` for each piece,
// `finish`. `h` is the state, eight words.
struct Sha256 {
  h: List<U32>,
  rest: Bytes,
  taken: Int,
}

// The 64 round constants of SHA-256.
private const K256: List<U32> = [
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
];

// Works the 64 bytes of `data` that start at `at` into the state. The schedule is an array of
// 64 words, held where the function runs, and the state changes where it is: a block allocates
// nothing.
private def sha256_block(inout s: Sha256, k: List<U32>, data: Bytes, at: Int) {
  var w: Array<U32, 64> = [0; 64];
  for i in 0 .. 16 {
    let j = at + 4 * i;
    w[i] = u32(data[j]) << 24 | u32(data[j + 1]) << 16 | u32(data[j + 2]) << 8 | u32(data[j + 3]);
  }
  for i in 16 .. 64 {
    let x = w[i - 15];
    let y = w[i - 2];
    let s0 = rotate_right(x, 7) ^ rotate_right(x, 18) ^ x >> 3;
    let s1 = rotate_right(y, 17) ^ rotate_right(y, 19) ^ y >> 10;
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  var a = s.h[0];
  var b = s.h[1];
  var c = s.h[2];
  var d = s.h[3];
  var e = s.h[4];
  var f = s.h[5];
  var g = s.h[6];
  var hh = s.h[7];
  for i in 0 .. 64 {
    let t1 = hh + (rotate_right(e, 6) ^ rotate_right(e, 11) ^ rotate_right(e, 25)) + (e & f ^ ~e & g) + k[i] + w[i];
    let t2 = (rotate_right(a, 2) ^ rotate_right(a, 13) ^ rotate_right(a, 22)) + (a & b ^ a & c ^ b & c);
    hh = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  s.h[0] += a;
  s.h[1] += b;
  s.h[2] += c;
  s.h[3] += d;
  s.h[4] += e;
  s.h[5] += f;
  s.h[6] += g;
  s.h[7] += hh;
}

def Sha256.start() -> Sha256 {
  let h: List<U32> = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19];
  return Sha256(h, [], 0);
}

// Takes the next piece of the data. What it holds on to is less than one block.
def Sha256.add(inout s: Sha256, data: Bytes) {
  s.taken += len(data);
  var at = 0;
  if (len(s.rest) + len(data) < 64) {
    for b in data {
      s.rest.append(b);
    }
    return;
  }
  if (len(s.rest) > 0) {
    while (len(s.rest) < 64) {
      s.rest.append(data[at]);
      at += 1;
    }
    let block = s.rest;
    sha256_block(inout s, K256, block, 0);
    s.rest = [];
  }
  while (at + 64 <= len(data)) {
    sha256_block(inout s, K256, data, at);
    at += 64;
  }
  while (at < len(data)) {
    s.rest.append(data[at]);
    at += 1;
  }
}

// The hash of everything taken: 32 bytes. The state itself is not changed, so more may
// be added to it afterwards.
def Sha256.finish(s: Sha256) -> Bytes {
  var last = s;
  // As for SHA-1: a 1 bit, zeros up to 8 bytes before the end of a block, the count of bits.
  var tail = s.rest;
  tail.append(0x80);
  while (len(tail) % 64 != 56) {
    tail.append(0);
  }
  let bits = u64(s.taken) * 8;
  for i in 0 .. 8 {
    tail.append(u8(bits >> 56 - 8 * i));
  }
  var at = 0;
  while (at < len(tail)) {
    sha256_block(inout last, K256, tail, at);
    at += 64;
  }
  var out: Bytes = [];
  for word in last.h {
    out.append(u8(word >> 24));
    out.append(u8(word >> 16));
    out.append(u8(word >> 8));
    out.append(u8(word));
  }
  return out;
}

// The SHA-256 hash of `data`: 32 bytes.
def sha256(data: Bytes) -> Bytes {
  var s = Sha256.start();
  s.add(data);
  return s.finish();
}

// A SHA-512 hash being worked out, as `Sha256` is, on words of 64 bits and blocks of 128
// bytes.
struct Sha512 {
  h: List<U64>,
  rest: Bytes,
  taken: Int,
}

// The 80 round constants of SHA-512.
private const K512: List<U64> = [
  0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc,
  0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118,
  0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
  0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694,
  0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
  0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
  0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4,
  0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x06ca6351e003826f, 0x142929670a0e6e70,
  0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
  0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
  0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30,
  0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
  0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8,
  0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
  0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
  0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b,
  0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178,
  0x06f067aa72176fba, 0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
  0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c,
  0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817
];

// Works the 128 bytes of `data` that start at `at` into the state. The schedule is an array of
// 80 words, held where the function runs, and the state changes where it is: a block allocates
// nothing.
private def sha512_block(inout s: Sha512, k: List<U64>, data: Bytes, at: Int) {
  var w: Array<U64, 80> = [0; 80];
  for i in 0 .. 16 {
    let j = at + 8 * i;
    var word: U64 = 0;
    for m in 0 .. 8 {
      word = word << 8 | u64(data[j + m]);
    }
    w[i] = word;
  }
  for i in 16 .. 80 {
    let x = w[i - 15];
    let y = w[i - 2];
    let s0 = rotate_right(x, 1) ^ rotate_right(x, 8) ^ x >> 7;
    let s1 = rotate_right(y, 19) ^ rotate_right(y, 61) ^ y >> 6;
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  var a = s.h[0];
  var b = s.h[1];
  var c = s.h[2];
  var d = s.h[3];
  var e = s.h[4];
  var f = s.h[5];
  var g = s.h[6];
  var hh = s.h[7];
  for i in 0 .. 80 {
    let t1 = hh + (rotate_right(e, 14) ^ rotate_right(e, 18) ^ rotate_right(e, 41)) + (e & f ^ ~e & g) + k[i] + w[i];
    let t2 = (rotate_right(a, 28) ^ rotate_right(a, 34) ^ rotate_right(a, 39)) + (a & b ^ a & c ^ b & c);
    hh = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  s.h[0] += a;
  s.h[1] += b;
  s.h[2] += c;
  s.h[3] += d;
  s.h[4] += e;
  s.h[5] += f;
  s.h[6] += g;
  s.h[7] += hh;
}

def Sha512.start() -> Sha512 {
  let h: List<U64> = [0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1, 0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179];
  return Sha512(h, [], 0);
}

// Takes the next piece of the data. What it holds on to is less than one block.
def Sha512.add(inout s: Sha512, data: Bytes) {
  s.taken += len(data);
  var at = 0;
  if (len(s.rest) + len(data) < 128) {
    for b in data {
      s.rest.append(b);
    }
    return;
  }
  if (len(s.rest) > 0) {
    while (len(s.rest) < 128) {
      s.rest.append(data[at]);
      at += 1;
    }
    let block = s.rest;
    sha512_block(inout s, K512, block, 0);
    s.rest = [];
  }
  while (at + 128 <= len(data)) {
    sha512_block(inout s, K512, data, at);
    at += 128;
  }
  while (at < len(data)) {
    s.rest.append(data[at]);
    at += 1;
  }
}

// The hash of everything taken: 64 bytes. The state itself is not changed, so more may
// be added to it afterwards.
def Sha512.finish(s: Sha512) -> Bytes {
  var last = s;
  // A 1 bit, zeros up to 16 bytes before the end of a block, then the count of bits in
  // those 16 bytes, high byte first.
  var tail = s.rest;
  tail.append(0x80);
  while (len(tail) % 128 != 112) {
    tail.append(0);
  }
  let bits = u128(s.taken) * 8;
  for i in 0 .. 16 {
    tail.append(u8(bits >> 120 - 8 * i));
  }
  var at = 0;
  while (at < len(tail)) {
    sha512_block(inout last, K512, tail, at);
    at += 128;
  }
  var out: Bytes = [];
  for word in last.h {
    for m in 0 .. 8 {
      out.append(u8(word >> 56 - 8 * m));
    }
  }
  return out;
}

// The SHA-512 hash of `data`: 64 bytes.
def sha512(data: Bytes) -> Bytes {
  var s = Sha512.start();
  s.add(data);
  return s.finish();
}

// The key of HMAC made the size of a block: hashed first when it is longer, then filled
// with zeros, each byte xor-ed with `pad`.
private def hmac_key(key: Bytes, block: Int, pad: U8) -> Bytes {
  var k = key;
  if (len(k) > block) {
    if (block == 64) {
      k = sha256(k);
    } else {
      k = sha512(k);
    }
  }
  var out: Bytes = [];
  for b in k {
    out.append(b ^ pad);
  }
  while (len(out) < block) {
    out.append(pad);
  }
  return out;
}

// The HMAC of `data` under `key` with SHA-256 (RFC 2104): 32 bytes, which only someone
// holding the key can make.
def hmac_sha256(key: Bytes, data: Bytes) -> Bytes {
  var inner = Sha256.start();
  inner.add(hmac_key(key, 64, 0x36));
  inner.add(data);
  var outer = Sha256.start();
  outer.add(hmac_key(key, 64, 0x5c));
  outer.add(inner.finish());
  return outer.finish();
}

// The HMAC of `data` under `key` with SHA-512: 64 bytes.
def hmac_sha512(key: Bytes, data: Bytes) -> Bytes {
  var inner = Sha512.start();
  inner.add(hmac_key(key, 128, 0x36));
  inner.add(data);
  var outer = Sha512.start();
  outer.add(hmac_key(key, 128, 0x5c));
  outer.add(inner.finish());
  return outer.finish();
}

// What the CRC-32 of a byte's eight bits is, by the byte.
private const CRC32: List<U32> = [
  0x00000000, 0x77073096, 0xee0e612c, 0x990951ba, 0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
  0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988, 0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
  0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de, 0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
  0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec, 0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
  0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172, 0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
  0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940, 0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
  0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116, 0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
  0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924, 0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
  0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a, 0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
  0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818, 0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
  0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e, 0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
  0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c, 0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
  0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2, 0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
  0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0, 0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
  0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086, 0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
  0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4, 0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
  0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a, 0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
  0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8, 0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
  0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe, 0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
  0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc, 0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
  0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252, 0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
  0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60, 0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
  0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236, 0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
  0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04, 0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
  0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a, 0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
  0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38, 0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
  0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e, 0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
  0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c, 0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
  0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2, 0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
  0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0, 0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
  0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6, 0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
  0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94, 0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d
];

// The CRC-32 of `data` (the one of zip, gzip and PNG), continued from the CRC-32 `crc` of
// what came before; the CRC-32 of no bytes is 0.
def crc32_more(crc: U32, data: Bytes) -> U32 {
  var c = ~crc;
  for b in data {
    c = c >> 8 ^ CRC32[int((c ^ u32(b)) & 255)];
  }
  return ~c;
}

// The CRC-32 of `data`.
def crc32(data: Bytes) -> U32 {
  return crc32_more(0, data);
}

// Bytes as text: two hexadecimal digits a byte, `0` .. `9` and `a` .. `f`.
def hex(data: Bytes) -> String {
  let digits = bytes("0123456789abcdef");
  var out: Bytes = [];
  for b in data {
    out.append(digits[int(b >> 4)]);
    out.append(digits[int(b & 15)]);
  }
  return text(out);
}
)synaptic";

const char kSign[] = R"synaptic(// std:sign - signatures with Ed25519 (RFC 8032).
//
// A seed is 32 secret bytes (`random_bytes(32)` makes one); its public key is 32 bytes and
// a signature 64. `ed25519_verify` says whether a signature was made with the seed of a
// public key over exactly that message. Written in Synaptic: a number of the curve's field
// is five limbs of 51 bits, multiplied in 128 bits, and a multiple of a point takes the
// same steps whatever the bits of the number are.
private import "std:hash" as hash;

// A number modulo p = 2^255 - 19: l0 + l1 * 2^51 + l2 * 2^102 + l3 * 2^153 + l4 * 2^204.
// Between steps a limb may hold a few bits more than 51.
private struct Fe25519 {
  l0: U64,
  l1: U64,
  l2: U64,
  l3: U64,
  l4: U64,
}

// A point of the curve in extended coordinates: x = X / Z, y = Y / Z, x * y = T / Z.
private struct EdPoint {
  x: Fe25519,
  y: Fe25519,
  z: Fe25519,
  t: Fe25519,
}

private const MASK51: U64 = 0x7ffffffffffff;

private def fe(n: U64) -> Fe25519 {
  return Fe25519(n, 0, 0, 0, 0);
}

// d of the curve, -121665 / 121666; 2 d; and a square root of -1.
private def fe_d() -> Fe25519 {
  return Fe25519(929955233495203, 466365720129213, 1662059464998953, 2033849074728123, 1442794654840575);
}

private def fe_d2() -> Fe25519 {
  return Fe25519(1859910466990425, 932731440258426, 1072319116312658, 1815898335770999, 633789495995903);
}

private def fe_sqrtm1() -> Fe25519 {
  return Fe25519(1718705420411056, 234908883556509, 2233514472574048, 2117202627021982, 765476049583133);
}

// The limbs brought back to 51 bits; what is carried out of the top comes back in at the
// bottom times 19, because 2^255 is 19 modulo p.
private def fe_carry(a: Fe25519) -> Fe25519 {
  var l0 = a.l0;
  var l1 = a.l1 + (l0 >> 51);
  l0 &= MASK51;
  var l2 = a.l2 + (l1 >> 51);
  l1 &= MASK51;
  var l3 = a.l3 + (l2 >> 51);
  l2 &= MASK51;
  var l4 = a.l4 + (l3 >> 51);
  l3 &= MASK51;
  l0 += (l4 >> 51) * 19;
  l4 &= MASK51;
  l1 += l0 >> 51;
  l0 &= MASK51;
  return Fe25519(l0, l1, l2, l3, l4);
}

private def fe_add(a: Fe25519, b: Fe25519) -> Fe25519 {
  return fe_carry(Fe25519(a.l0 + b.l0, a.l1 + b.l1, a.l2 + b.l2, a.l3 + b.l3, a.l4 + b.l4));
}

// a - b, with 4 p added first so that no limb goes below 0.
private def fe_sub(a: Fe25519, b: Fe25519) -> Fe25519 {
  let l0 = a.l0 + 0x1fffffffffffb4 - b.l0;
  let l1 = a.l1 + 0x1ffffffffffffc - b.l1;
  let l2 = a.l2 + 0x1ffffffffffffc - b.l2;
  let l3 = a.l3 + 0x1ffffffffffffc - b.l3;
  let l4 = a.l4 + 0x1ffffffffffffc - b.l4;
  return fe_carry(Fe25519(l0, l1, l2, l3, l4));
}

private def fe_neg(a: Fe25519) -> Fe25519 {
  return fe_sub(fe(0), a);
}

private def fe_mul(a: Fe25519, b: Fe25519) -> Fe25519 {
  let a0 = u128(a.l0);
  let a1 = u128(a.l1);
  let a2 = u128(a.l2);
  let a3 = u128(a.l3);
  let a4 = u128(a.l4);
  let b0 = u128(b.l0);
  let b1 = u128(b.l1);
  let b2 = u128(b.l2);
  let b3 = u128(b.l3);
  let b4 = u128(b.l4);
  // A limb beyond the top comes back in at the bottom times 19.
  let c1 = b1 * 19;
  let c2 = b2 * 19;
  let c3 = b3 * 19;
  let c4 = b4 * 19;
  let t0 = a0 * b0 + a1 * c4 + a2 * c3 + a3 * c2 + a4 * c1;
  let t1 = a0 * b1 + a1 * b0 + a2 * c4 + a3 * c3 + a4 * c2;
  let t2 = a0 * b2 + a1 * b1 + a2 * b0 + a3 * c4 + a4 * c3;
  let t3 = a0 * b3 + a1 * b2 + a2 * b1 + a3 * b0 + a4 * c4;
  let t4 = a0 * b4 + a1 * b3 + a2 * b2 + a3 * b1 + a4 * b0;
  let s1 = t1 + (t0 >> 51);
  let s2 = t2 + (s1 >> 51);
  let s3 = t3 + (s2 >> 51);
  let s4 = t4 + (s3 >> 51);
  let r0 = (t0 & 0x7ffffffffffff) + (s4 >> 51) * 19;
  let l1 = u64(s1 & 0x7ffffffffffff) + u64(r0 >> 51);
  return Fe25519(u64(r0 & 0x7ffffffffffff), l1, u64(s2 & 0x7ffffffffffff), u64(s3 & 0x7ffffffffffff), u64(s4 & 0x7ffffffffffff));
}

// a to the power e, e as 32 bytes with the lowest first.
private def fe_pow(a: Fe25519, e: Bytes) -> Fe25519 {
  var r = fe(1);
  var i = 255;
  while (i >= 0) {
    r = fe_mul(r, r);
    if (e[i / 8] >> i % 8 & 1 == 1) {
      r = fe_mul(r, a);
    }
    i -= 1;
  }
  return r;
}

// 32 bytes: `low`, then 30 times 0xff, then `high`.
private def exponent(low: U8, high: U8) -> Bytes {
  var e: Bytes = [low];
  for i in 0 .. 30 {
    e.append(0xff);
  }
  e.append(high);
  return e;
}

// 1 / a, as a^(p - 2).
private def fe_invert(a: Fe25519) -> Fe25519 {
  return fe_pow(a, exponent(0xeb, 0x7f));
}

// The number below p, as 32 bytes with the lowest first.
private def fe_bytes(a: Fe25519) -> Bytes {
  let c = fe_carry(fe_carry(a));
  // c is below 2^255; it is p or more when c + 19 reaches 2^255, and then c - p is t.
  var t0 = c.l0 + 19;
  var t1 = c.l1 + (t0 >> 51);
  t0 &= MASK51;
  var t2 = c.l2 + (t1 >> 51);
  t1 &= MASK51;
  var t3 = c.l3 + (t2 >> 51);
  t2 &= MASK51;
  var t4 = c.l4 + (t3 >> 51);
  t3 &= MASK51;
  let take: U64 = 0 - (t4 >> 51);
  t4 &= MASK51;
  let limbs: List<U64> = [c.l0 ^ take & (c.l0 ^ t0), c.l1 ^ take & (c.l1 ^ t1), c.l2 ^ take & (c.l2 ^ t2), c.l3 ^ take & (c.l3 ^ t3), c.l4 ^ take & (c.l4 ^ t4)];
  var out: Bytes = [];
  var held: U128 = 0;
  var bits = 0;
  for limb in limbs {
    held |= u128(limb) << bits;
    bits += 51;
    while (bits >= 8) {
      out.append(u8(held));
      held >>= 8;
      bits -= 8;
    }
  }
  out.append(u8(held));
  return out;
}

// The number of 32 bytes with the lowest first, but for the top bit (the sign of x).
private def fe_from(b: Bytes) -> Fe25519 {
  var limbs: List<U64> = [];
  var held: U128 = 0;
  var bits = 0;
  for i in 0 .. 32 {
    held |= u128(b[i]) << bits;
    bits += 8;
    if (bits >= 51 && len(limbs) < 4) {
      limbs.append(u64(held) & MASK51);
      held >>= 51;
      bits -= 51;
    }
  }
  limbs.append(u64(held) & MASK51);
  return Fe25519(limbs[0], limbs[1], limbs[2], limbs[3], limbs[4]);
}

// a when `mask` is 0, b when it is all ones: the same steps either way.
private def fe_pick(a: Fe25519, b: Fe25519, mask: U64) -> Fe25519 {
  return Fe25519(a.l0 ^ mask & (a.l0 ^ b.l0), a.l1 ^ mask & (a.l1 ^ b.l1), a.l2 ^ mask & (a.l2 ^ b.l2), a.l3 ^ mask & (a.l3 ^ b.l3), a.l4 ^ mask & (a.l4 ^ b.l4));
}

private def ed_pick(a: EdPoint, b: EdPoint, mask: U64) -> EdPoint {
  return EdPoint(fe_pick(a.x, b.x, mask), fe_pick(a.y, b.y, mask), fe_pick(a.z, b.z, mask), fe_pick(a.t, b.t, mask));
}

private def ed_zero() -> EdPoint {
  return EdPoint(fe(0), fe(1), fe(1), fe(0));
}

// The base point B of Ed25519: y = 4 / 5, x even.
private def ed_base() -> EdPoint {
  let x = Fe25519(1738742601995546, 1146398526822698, 2070867633025821, 562264141797630, 587772402128613);
  let y = Fe25519(1801439850948184, 1351079888211148, 450359962737049, 900719925474099, 1801439850948198);
  let t = Fe25519(1841354044333475, 16398895984059, 755974180946558, 900171276175154, 1821297809914039);
  return EdPoint(x, y, fe(1), t);
}

// p + q; the formula holds for every two points, p = q among them.
private def ed_add(p: EdPoint, q: EdPoint) -> EdPoint {
  let a = fe_mul(fe_sub(p.y, p.x), fe_sub(q.y, q.x));
  let b = fe_mul(fe_add(p.y, p.x), fe_add(q.y, q.x));
  let c = fe_mul(fe_mul(p.t, q.t), fe_d2());
  let d = fe_mul(fe_add(p.z, p.z), q.z);
  let e = fe_sub(b, a);
  let f = fe_sub(d, c);
  let g = fe_add(d, c);
  let h = fe_add(b, a);
  return EdPoint(fe_mul(e, f), fe_mul(g, h), fe_mul(f, g), fe_mul(e, h));
}

private def ed_neg(p: EdPoint) -> EdPoint {
  return EdPoint(fe_neg(p.x), p.y, p.z, fe_neg(p.t));
}

// n times p, n as 32 bytes with the lowest first. Each bit of n takes the same steps: the
// two running points are swapped by a mask, not by a branch.
private def ed_times(n: Bytes, p: EdPoint) -> EdPoint {
  var r0 = ed_zero();
  var r1 = p;
  var i = 255;
  while (i >= 0) {
    let mask: U64 = 0 - u64(n[i / 8] >> i % 8 & 1);
    let s0 = ed_pick(r0, r1, mask);
    let s1 = ed_pick(r1, r0, mask);
    let sum = ed_add(s0, s1);
    let twice = ed_add(s0, s0);
    r0 = ed_pick(twice, sum, mask);
    r1 = ed_pick(sum, twice, mask);
    i -= 1;
  }
  return r0;
}

// The 32 bytes of a point: y, and the lowest bit of x in the top bit.
private def ed_bytes(p: EdPoint) -> Bytes {
  let zi = fe_invert(p.z);
  let x = fe_bytes(fe_mul(p.x, zi));
  var out = fe_bytes(fe_mul(p.y, zi));
  out[31] = out[31] | (x[0] & 1) << 7;
  return out;
}

// The point of 32 bytes, or None when they name none: y is p or more, or no x has it.
private def ed_from(b: Bytes) -> Option<EdPoint> {
  if (len(b) != 32) {
    return None;
  }
  let y = fe_from(b);
  var plain = b;
  plain[31] = plain[31] & 0x7f;
  if (fe_bytes(y) != plain) {
    return None;
  }
  // x^2 = u / v; x = u v^3 (u v^7)^((p - 5) / 8), times the root of -1 if that squares to -u / v.
  let yy = fe_mul(y, y);
  let u = fe_sub(yy, fe(1));
  let v = fe_add(fe_mul(yy, fe_d()), fe(1));
  let v3 = fe_mul(fe_mul(v, v), v);
  let v7 = fe_mul(fe_mul(v3, v3), v);
  var x = fe_mul(fe_mul(u, v3), fe_pow(fe_mul(u, v7), exponent(0xfd, 0x0f)));
  let vxx = fe_bytes(fe_mul(v, fe_mul(x, x)));
  if (vxx != fe_bytes(u)) {
    if (vxx != fe_bytes(fe_neg(u))) {
      return None;
    }
    x = fe_mul(x, fe_sqrtm1());
  }
  let sign = b[31] >> 7;
  let xb = fe_bytes(x);
  if (xb == fe_bytes(fe(0)) && sign == 1) {
    return None;
  }
  if (xb[0] & 1 != sign) {
    x = fe_neg(x);
  }
  return Some(EdPoint(x, y, fe(1), fe_mul(x, y)));
}

// The 8 words of 32 bytes, the lowest first; and back.
private def words(b: Bytes) -> List<U32> {
  var out: List<U32> = [];
  for i in 0 .. len(b) / 4 {
    out.append(u32(b[4 * i]) | u32(b[4 * i + 1]) << 8 | u32(b[4 * i + 2]) << 16 | u32(b[4 * i + 3]) << 24);
  }
  return out;
}

private def words_bytes(w: List<U32>) -> Bytes {
  var out: Bytes = [];
  for x in w {
    out.append(u8(x));
    out.append(u8(x >> 8));
    out.append(u8(x >> 16));
    out.append(u8(x >> 24));
  }
  return out;
}

// L = 2^252 + 27742317777372353535851937790883648493, the order of the base point, as 32-bit
// words, the lowest first.
private const ORDER: List<U32> = [
  0x5cf5d3ed, 0x5812631a, 0xa2f79cd6, 0x14def9de, 0, 0, 0, 0x10000000
];

// The number of `b` (bytes, the lowest first) modulo L: 32 bytes. A bit at a time, the same
// steps for every number.
private def sc_reduce(b: Bytes) -> Bytes {
  var r: List<U32> = [0, 0, 0, 0, 0, 0, 0, 0];
  var i = len(b) * 8 - 1;
  while (i >= 0) {
    var carry = u32(b[i / 8] >> i % 8 & 1);
    for j in 0 .. 8 {
      let w = r[j];
      r[j] = w << 1 | carry;
      carry = w >> 31;
    }
    var borrow: U64 = 0;
    var less: List<U32> = [];
    for j in 0 .. 8 {
      let x = u64(r[j]) - u64(ORDER[j]) - borrow;
      less.append(u32(x));
      borrow = x >> 63;
    }
    let take = u32(borrow) - 1;
    for j in 0 .. 8 {
      r[j] = r[j] ^ take & (r[j] ^ less[j]);
    }
    i -= 1;
  }
  return words_bytes(r);
}

// (r + k a) modulo L; k, a and r are 32 bytes each.
private def sc_muladd(k: Bytes, a: Bytes, r: Bytes) -> Bytes {
  let x = words(k);
  let y = words(a);
  var t: List<U64> = [];
  for w in words(r) {
    t.append(u64(w));
  }
  for i in 0 .. 8 {
    t.append(0);
  }
  for i in 0 .. 8 {
    var carry: U64 = 0;
    for j in 0 .. 8 {
      let v = t[i + j] + u64(x[i]) * u64(y[j]) + carry;
      t[i + j] = v & 0xffffffff;
      carry = v >> 32;
    }
    t[i + 8] += carry;
  }
  var w: List<U32> = [];
  for v in t {
    w.append(u32(v));
  }
  return sc_reduce(words_bytes(w));
}

// The secret number of a seed: the first half of its SHA-512 hash, with the bits of RFC 8032
// set and cleared.
private def secret_number(h: Bytes) -> Bytes {
  var a = slice(h, 0, 32);
  a[0] = a[0] & 248;
  a[31] = a[31] & 127 | 64;
  return a;
}

private def hash_of(parts: List<Bytes>) -> Bytes {
  var s = hash.Sha512.start();
  for part in parts {
    s.add(part);
  }
  return s.finish();
}

// The public key of a seed of 32 bytes: 32 bytes, which others use to check what the seed
// signs.
def ed25519_public_key(seed: Bytes) -> Bytes {
  if (len(seed) != 32) {
    fail("an Ed25519 seed is 32 bytes, not " + str(len(seed)));
  }
  return ed_bytes(ed_times(secret_number(hash.sha512(seed)), ed_base()));
}

// The signature of `message` with a seed of 32 bytes: 64 bytes.
def ed25519_sign(seed: Bytes, message: Bytes) -> Bytes {
  if (len(seed) != 32) {
    fail("an Ed25519 seed is 32 bytes, not " + str(len(seed)));
  }
  let h = hash.sha512(seed);
  let a = secret_number(h);
  let own = ed_bytes(ed_times(a, ed_base()));
  let r = sc_reduce(hash_of([slice(h, 32, 64), message]));
  var out = ed_bytes(ed_times(r, ed_base()));
  let k = sc_reduce(hash_of([out, own, message]));
  for b in sc_muladd(k, a, r) {
    out.append(b);
  }
  return out;
}

// Whether `signature` was made over `message` with the seed of `public_key`.
def ed25519_verify(public_key: Bytes, message: Bytes, signature: Bytes) -> Bool {
  if (len(public_key) != 32 || len(signature) != 64) {
    return false;
  }
  let first = slice(signature, 0, 32);
  let s = slice(signature, 32, 64);
  if (sc_reduce(s) != s) {
    return false;
  }
  match (ed_from(public_key)) {
    Some(a) => {
      let k = sc_reduce(hash_of([first, public_key, message]));
      let back = ed_add(ed_times(s, ed_base()), ed_times(k, ed_neg(a)));
      return ed_bytes(back) == first;
    }
    None => {
      return false;
    }
  }
}
)synaptic";

const char kDeflate[] = R"synaptic(// std:deflate - DEFLATE (RFC 1951), the compression of zip, gzip, zlib and PNG, with the
// zlib (RFC 1950) and gzip (RFC 1952) wrappers.
//
// `deflate` finds repeats of 3 to 258 bytes up to 32768 bytes back (hash chains and a lazy
// step) and writes each block of up to 16384 of them with codes of its own, with the fixed
// codes or stored, whichever is the shortest. `inflate` reads any DEFLATE stream, looking a
// code of up to 9 bits up in one step and a longer one bit by bit. Both work a piece at a
// time: `deflate_piece` compresses a piece with the bytes before it as its window, and the
// pieces joined are one stream; an `Inflate` takes a stream in pieces and gives back the
// bytes as they come, holding the last 32768 of them.
private import "std:hash" as hash;
private import "std:list" as list;

private def zeros(n: Int) -> List<Int> {
  var out: List<Int> = [];
  for i in 0 .. n {
    out.append(0);
  }
  return out;
}

private def bit(b: Bool) -> Int {
  if (b) {
    return 1;
  }
  return 0;
}

private def joined(a: Bytes, b: Bytes) -> Bytes {
  var out = a;
  for x in b {
    out.append(x);
  }
  return out;
}

// The last `n` bytes of `b`, or all of them.
private def last_of(b: Bytes, n: Int) -> Bytes {
  if (len(b) <= n) {
    return b;
  }
  return slice(b, len(b) - n, len(b));
}

private def bit_length(v: Int) -> Int {
  return 64 - leading_zeros(v);
}

private def length_code(n: Int) -> Int {
  if (n == 258) {
    return 28;
  }
  let v = n - 3;
  if (v < 8) {
    return v;
  }
  let e = bit_length(v) - 3;
  return 4 * e + (v >> e);
}

private def length_extra(code: Int) -> Int {
  if (code < 8 || code == 28) {
    return 0;
  }
  return code / 4 - 1;
}

private def length_base(code: Int) -> Int {
  if (code == 28) {
    return 258;
  }
  if (code < 8) {
    return code + 3;
  }
  return 3 + (4 + code % 4 << code / 4 - 1);
}

private def distance_code(d: Int) -> Int {
  let v = d - 1;
  if (v < 4) {
    return v;
  }
  let e = bit_length(v) - 2;
  return 2 * e + 2 + (v >> e & 1);
}

private def distance_extra(code: Int) -> Int {
  if (code < 4) {
    return 0;
  }
  return code / 2 - 1;
}

private def distance_base(code: Int) -> Int {
  if (code < 4) {
    return code + 1;
  }
  return (2 + code % 2 << code / 2 - 1) + 1;
}

// The order in which a block's header gives the lengths of the code of code lengths.
private const LENGTH_ORDER: List<Int> = [
  16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
];

// The lengths of the fixed codes: 288 literals and lengths, 30 distances.
private def fixed_literal_lengths() -> List<Int> {
  var out: List<Int> = [];
  for k in 0 .. 288 {
    if (k < 144) {
      out.append(8);
    } else if (k < 256) {
      out.append(9);
    } else if (k < 280) {
      out.append(7);
    } else {
      out.append(8);
    }
  }
  return out;
}

private def fixed_distance_lengths() -> List<Int> {
  var out: List<Int> = [];
  for k in 0 .. 30 {
    out.append(5);
  }
  return out;
}

// Bits written lowest first, as DEFLATE packs them.
private struct BitWriter {
  out: Bytes,
  held: Int,
  count: Int,
}

private def put_bits(inout w: BitWriter, value: Int, bits: Int) {
  w.held = w.held | value << w.count;
  w.count += bits;
  while (w.count >= 8) {
    w.out.append(u8(w.held & 0xff));
    w.held = w.held >> 8;
    w.count -= 8;
  }
}

private def align(inout w: BitWriter) {
  if (w.count > 0) {
    let pad = 8 - w.count;
    put_bits(inout w, 0, pad);
  }
}

// The lengths of a Huffman code for `freq`, none longer than `most` bits: each symbol seen
// gets a code, the least frequent the longest. A code that comes out longer than `most` is
// moved to `most` and shorter codes are split until the code is whole again.
private def code_lengths(freq: List<Int>, most: Int) -> List<Int> {
  var lengths = zeros(len(freq));
  // The symbols seen, the least frequent first and, among those as frequent, the lowest:
  // sorted by their frequency times 512 plus the symbol.
  var keys: List<Int> = [];
  for s in 0 .. len(freq) {
    if (freq[s] > 0) {
      keys.append(freq[s] * 512 + s);
    }
  }
  if (len(keys) == 0) {
    return lengths;
  }
  if (len(keys) == 1) {
    lengths[keys[0] % 512] = 1;
    return lengths;
  }
  list.sort(inout keys);
  var used: List<Int> = [];
  for key in keys {
    used.append(key % 512);
  }
  // Two queues, both by weight: the leaves, and the nodes made from two of them.
  let n = len(used);
  var weight: List<Int> = [];
  var parent: List<Int> = [];
  for s in used {
    weight.append(freq[s]);
    parent.append(0);
  }
  var leaf = 0;
  var node = n;
  while (len(weight) < 2 * n - 1) {
    let made = len(weight);
    var sum = 0;
    for k in 0 .. 2 {
      var take = node;
      if (leaf < n && (node >= made || weight[leaf] <= weight[node])) {
        take = leaf;
        leaf += 1;
      } else {
        node += 1;
      }
      sum += weight[take];
      parent[take] = made;
    }
    weight.append(sum);
    parent.append(0);
  }
  var depth = zeros(2 * n - 1);
  var i = 2 * n - 3;
  while (i >= 0) {
    depth[i] = depth[parent[i]] + 1;
    i -= 1;
  }
  var count = zeros(most + 1);
  for k in 0 .. n {
    count[min(depth[k], most)] += 1;
  }
  var total = 0;
  for l in 1 .. most + 1 {
    total += count[l] << most - l;
  }
  while (total != 1 << most) {
    count[most] -= 1;
    var l = most - 1;
    while (l > 0) {
      if (count[l] > 0) {
        count[l] -= 1;
        count[l + 1] += 2;
        break;
      }
      l -= 1;
    }
    total -= 1;
  }
  var k = 0;
  var l = most;
  while (l >= 1) {
    for c in 0 .. count[l] {
      lengths[used[k]] = l;
      k += 1;
    }
    l -= 1;
  }
  return lengths;
}

// The codes of a canonical Huffman code with these lengths, each with its bits reversed, as
// DEFLATE writes them.
private def codes_of(lengths: List<Int>) -> List<Int> {
  var count = zeros(16);
  for l in lengths {
    count[l] += 1;
  }
  count[0] = 0;
  var next = zeros(16);
  var c = 0;
  for b in 1 .. 16 {
    c = c + count[b - 1] << 1;
    next[b] = c;
  }
  var out: List<Int> = [];
  for l in lengths {
    var r = 0;
    if (l > 0) {
      var v = next[l];
      next[l] += 1;
      for i in 0 .. l {
        r = r << 1 | v & 1;
        v = v >> 1;
      }
    }
    out.append(r);
  }
  return out;
}

private def hash3(s: Bytes, i: Int) -> Int {
  let v = int(s[i]) | int(s[i + 1]) << 8 | int(s[i + 2]) << 16;
  return (v * 2654435761 & 0xffffffff) >> 17;
}

private def insert(s: Bytes, i: Int, inout head: List<Int>, inout prev: List<Int>) {
  if (i + 2 < len(s)) {
    let h = hash3(s, i);
    prev[i] = head[h];
    head[h] = i;
  }
}

// The longest earlier repeat of the bytes at `i`, at most 32768 bytes back: its length
// times 65536 plus its distance, or 0 when none is 3 bytes long.
private def longest(s: Bytes, i: Int, head: List<Int>, prev: List<Int>) -> Int {
  let n = len(s);
  if (i + 2 >= n) {
    return 0;
  }
  let most = min(258, n - i);
  var best = 0;
  var best_at = 0;
  var chain = 128;
  var j = head[hash3(s, i)];
  while (j >= 0 && chain > 0 && i - j <= 32768) {
    chain -= 1;
    if (j < i && s[j + best] == s[i + best]) {
      var l = 0;
      while (l < most && s[j + l] == s[i + l]) {
        l += 1;
      }
      if (l > best) {
        best = l;
        best_at = i - j;
        if (l == most) {
          break;
        }
      }
    }
    j = prev[j];
  }
  if (best < 3) {
    return 0;
  }
  return best << 16 | best_at;
}

// The bytes of `s` from `start` on as tokens: a byte below 256, or a repeat as its length
// times 65536 plus its distance. The bytes before `start` are the window: repeats reach
// back into them.
private def tokens(s: Bytes, start: Int) -> List<Int> {
  let n = len(s);
  var head: List<Int> = [];
  for k in 0 .. 32768 {
    head.append(-1);
  }
  var prev: List<Int> = [];
  for k in 0 .. n {
    prev.append(-1);
  }
  var w = max(0, start - 32768);
  while (w < start) {
    insert(s, w, inout head, inout prev);
    w += 1;
  }
  var out: List<Int> = [];
  var i = start;
  while (i < n) {
    let m = longest(s, i, head, prev);
    let l = m >> 16;
    if (l > 0 && l < 32 && i + 1 < n) {
      // A longer repeat one byte on wins.
      insert(s, i, inout head, inout prev);
      if (longest(s, i + 1, head, prev) >> 16 > l) {
        out.append(int(s[i]));
        i += 1;
      } else {
        out.append(m);
        for k in 1 .. l {
          insert(s, i + k, inout head, inout prev);
        }
        i += l;
      }
    } else if (l > 0) {
      out.append(m);
      for k in 0 .. l {
        insert(s, i + k, inout head, inout prev);
      }
      i += l;
    } else {
      insert(s, i, inout head, inout prev);
      out.append(int(s[i]));
      i += 1;
    }
  }
  return out;
}

// The bits of tokens from..to and the end of the block, with these code lengths.
private def data_bits(toks: List<Int>, from: Int, to: Int, lit: List<Int>, dist: List<Int>) -> Int {
  var b = lit[256];
  for t in from .. to {
    let x = toks[t];
    if (x < 256) {
      b += lit[x];
    } else {
      let lc = length_code(x >> 16);
      let dc = distance_code(x & 0xffff);
      b += lit[257 + lc] + length_extra(lc) + dist[dc] + distance_extra(dc);
    }
  }
  return b;
}

private def put_tokens(inout w: BitWriter, toks: List<Int>, from: Int, to: Int, lit: List<Int>, dist: List<Int>) {
  let lit_code = codes_of(lit);
  let dist_code = codes_of(dist);
  for t in from .. to {
    let x = toks[t];
    if (x < 256) {
      put_bits(inout w, lit_code[x], lit[x]);
    } else {
      let n = x >> 16;
      let d = x & 0xffff;
      let lc = length_code(n);
      put_bits(inout w, lit_code[257 + lc], lit[257 + lc]);
      put_bits(inout w, n - length_base(lc), length_extra(lc));
      let dc = distance_code(d);
      put_bits(inout w, dist_code[dc], dist[dc]);
      put_bits(inout w, d - distance_base(dc), distance_extra(dc));
    }
  }
  put_bits(inout w, lit_code[256], lit[256]);
}

// Writes tokens from..to, which stand for the bytes of `s` from `at` on, as one block:
// with codes of its own, with the fixed codes or stored, whichever is the shortest. Gives
// the number of bytes they stand for.
private def put_block(inout w: BitWriter, s: Bytes, at: Int, toks: List<Int>, from: Int, to: Int, last: Bool) -> Int {
  var lf = zeros(286);
  var df = zeros(30);
  var bytes = 0;
  for t in from .. to {
    let x = toks[t];
    if (x < 256) {
      lf[x] += 1;
      bytes += 1;
    } else {
      lf[257 + length_code(x >> 16)] += 1;
      df[distance_code(x & 0xffff)] += 1;
      bytes += x >> 16;
    }
  }
  lf[256] = 1;
  let ll = code_lengths(lf, 15);
  var dl = code_lengths(df, 15);
  var no_distance = true;
  for l in dl {
    if (l > 0) {
      no_distance = false;
    }
  }
  if (no_distance) {
    dl[0] = 1;
  }
  var hlit = 286;
  while (hlit > 257 && ll[hlit - 1] == 0) {
    hlit -= 1;
  }
  var hdist = 30;
  while (hdist > 1 && dl[hdist - 1] == 0) {
    hdist -= 1;
  }
  let all = joined_lengths(slice(ll, 0, hlit), slice(dl, 0, hdist));
  // The lengths in runs: a symbol, then the bits that follow it and their value.
  var rle: List<Int> = [];
  var a = 0;
  while (a < len(all)) {
    var b = a;
    while (b < len(all) && all[b] == all[a]) {
      b += 1;
    }
    var run = b - a;
    if (all[a] == 0) {
      while (run >= 11) {
        let k = min(run, 138);
        rle.append(18 | 7 << 8 | k - 11 << 16);
        run -= k;
      }
      if (run >= 3) {
        rle.append(17 | 3 << 8 | run - 3 << 16);
        run = 0;
      }
    } else {
      rle.append(all[a]);
      run -= 1;
      while (run >= 3) {
        let k = min(run, 6);
        rle.append(16 | 2 << 8 | k - 3 << 16);
        run -= k;
      }
    }
    while (run > 0) {
      rle.append(all[a]);
      run -= 1;
    }
    a = b;
  }
  var cf = zeros(19);
  for x in rle {
    cf[x & 0xff] += 1;
  }
  var cl = code_lengths(cf, 7);
  // A code of code lengths with one symbol is not whole: a second one of length 1 makes it so.
  var symbols = 0;
  var one = 0;
  for k in 0 .. 19 {
    if (cl[k] > 0) {
      symbols += 1;
      one = k;
    }
  }
  if (symbols == 1) {
    if (one == 0) {
      cl[1] = 1;
    } else {
      cl[0] = 1;
    }
  }
  var hclen = 19;
  while (hclen > 4 && cl[LENGTH_ORDER[hclen - 1]] == 0) {
    hclen -= 1;
  }
  var dynamic = 17 + 3 * hclen + data_bits(toks, from, to, ll, dl);
  for x in rle {
    dynamic += cl[x & 0xff] + (x >> 8 & 0xff);
  }
  let fl = fixed_literal_lengths();
  let fd = fixed_distance_lengths();
  let fixed = 3 + data_bits(toks, from, to, fl, fd);
  let stored = (bytes / 65535 + 1) * 40 + bytes * 8 + 8;
  if (stored < dynamic && stored < fixed) {
    var off = 0;
    while (true) {
      let k = min(65535, bytes - off);
      put_bits(inout w, bit(last && off + k == bytes), 1);
      put_bits(inout w, 0, 2);
      align(inout w);
      put_bits(inout w, k, 16);
      put_bits(inout w, k ^ 0xffff, 16);
      for q in 0 .. k {
        w.out.append(s[at + off + q]);
      }
      off += k;
      if (off >= bytes) {
        break;
      }
    }
  } else if (dynamic <= fixed) {
    put_bits(inout w, bit(last), 1);
    put_bits(inout w, 2, 2);
    put_bits(inout w, hlit - 257, 5);
    put_bits(inout w, hdist - 1, 5);
    put_bits(inout w, hclen - 4, 4);
    for k in 0 .. hclen {
      put_bits(inout w, cl[LENGTH_ORDER[k]], 3);
    }
    let cc = codes_of(cl);
    for x in rle {
      let sym = x & 0xff;
      put_bits(inout w, cc[sym], cl[sym]);
      put_bits(inout w, x >> 16, x >> 8 & 0xff);
    }
    put_tokens(inout w, toks, from, to, ll, dl);
  } else {
    put_bits(inout w, bit(last), 1);
    put_bits(inout w, 1, 2);
    put_tokens(inout w, toks, from, to, fl, fd);
  }
  return bytes;
}

private def joined_lengths(a: List<Int>, b: List<Int>) -> List<Int> {
  var out = a;
  for x in b {
    out.append(x);
  }
  return out;
}

// The DEFLATE stream of `data`, compressed with `window` - the bytes that come before it -
// as the history its repeats may reach back into; only the last 32768 bytes of `window` are
// used. When `last` is false the stream does not end: it stops on a byte with an empty
// stored block (a sync flush), and the stream of the bytes that follow, compressed with
// these as their window, may be joined to it. The pieces of a stream may so be compressed
// one after another, holding one at a time, or at once on many threads.
def deflate_piece(window: Bytes, data: Bytes, last: Bool) -> Bytes {
  let before = last_of(window, 32768);
  let s = joined(before, data);
  let start = len(before);
  let toks = tokens(s, start);
  var w = BitWriter([], 0, 0);
  if (len(toks) == 0 && last) {
    // One empty block with the fixed codes.
    put_bits(inout w, 1, 1);
    put_bits(inout w, 1, 2);
    put_bits(inout w, 0, 7);
  }
  var at = start;
  var t = 0;
  while (t < len(toks)) {
    let to = min(len(toks), t + 16384);
    let covered = put_block(inout w, s, at, toks, t, to, last && to == len(toks));
    at += covered;
    t = to;
  }
  if (!last) {
    put_bits(inout w, 0, 3);
    align(inout w);
    put_bits(inout w, 0, 16);
    put_bits(inout w, 0xffff, 16);
  }
  align(inout w);
  return w.out;
}

// The DEFLATE stream of `data`.
def deflate(data: Bytes) -> Bytes {
  return deflate_piece([], data, true);
}

private struct BitReader {
  at: Int,
  held: Int,
  count: Int,
  short: Bool,
}

private def take_bits(inout r: BitReader, data: Bytes, n: Int) -> Int {
  while (r.count < n) {
    if (r.at >= len(data)) {
      r.short = true;
      return 0;
    }
    r.held = r.held | int(data[r.at]) << r.count;
    r.at += 1;
    r.count += 8;
  }
  let v = r.held & (1 << n) - 1;
  r.held = r.held >> n;
  r.count -= n;
  return v;
}

// The bits a code is looked up by at once: a code no longer than this is found in one step.
private const FAST: Int = 9;

// A canonical code as read: how many codes of each length, the symbols in code order, and by
// the next FAST bits as read, the symbol they start times 16 plus its length (0: a longer code).
private struct Huff {
  count: List<Int>,
  symbol: List<Int>,
  fast: List<Int>,
}

// The code with these lengths, or None when they give more codes than there are.
private def huff(lengths: List<Int>) -> Option<Huff> {
  var count = zeros(16);
  for l in lengths {
    count[l] += 1;
  }
  var symbol = zeros(len(lengths));
  var left = 1;
  for l in 1 .. 16 {
    left = left * 2 - count[l];
    if (left < 0) {
      return None;
    }
  }
  var offs = zeros(16);
  for l in 1 .. 15 {
    offs[l + 1] = offs[l] + count[l];
  }
  for s in 0 .. len(lengths) {
    let l = lengths[s];
    if (l > 0) {
      symbol[offs[l]] = s;
      offs[l] += 1;
    }
  }
  // Each code of at most FAST bits, at every index whose low bits are its bits in the order
  // they are read (the code's highest bit first).
  var fast = zeros(1 << FAST);
  var turned = 0;
  var index = 0;
  for l in 1 .. FAST + 1 {
    for k in 0 .. count[l] {
      var at = turned;
      while (at < 1 << FAST) {
        fast[at] = symbol[index] * 16 + l;
        at += 1 << l;
      }
      index += 1;
      // the next code of this length: one more, counted from the bit read last
      var high = 1 << l - 1;
      while (turned & high != 0) {
        turned = turned ^ high;
        high = high >> 1;
      }
      turned = turned | high;
    }
  }
  return Some(Huff(count, symbol, fast));
}

// The next symbol, or -1 when the bits are not a code of `h` or the data ran out.
private def decode(inout r: BitReader, data: Bytes, h: Huff) -> Int {
  // FAST bits held when the data has them, and a code that short found in one step.
  while (r.count < FAST && r.at < len(data)) {
    r.held = r.held | int(data[r.at]) << r.count;
    r.at += 1;
    r.count += 8;
  }
  let e = h.fast[r.held & (1 << FAST) - 1];
  let length = e % 16;
  if (length > 0 && length <= r.count) {
    r.held = r.held >> length;
    r.count -= length;
    return e / 16;
  }
  var code = 0;
  var first = 0;
  var index = 0;
  for l in 1 .. 16 {
    let b = take_bits(inout r, data, 1);
    code = code | b;
    if (r.short) {
      return -1;
    }
    let c = h.count[l];
    if (code - c < first) {
      return h.symbol[index + code - first];
    }
    index += c;
    first = first + c << 1;
    code = code << 1;
  }
  return -1;
}

private const READ: Int = 0;
private const READ_LAST: Int = 1;
private const SHORT: Int = 2;

private def too_long(limit: Int) -> String {
  return "inflated data longer than the limit of " + str(limit) + " bytes";
}

// The codes of a block up to its end: READ, SHORT when the data runs out first, or an error.
private def read_codes(inout r: BitReader, data: Bytes, inout out: Bytes, top: Int, limit: Int, lit: Huff, dist: Huff) -> Result<Int, String> {
  while (true) {
    let sym = decode(inout r, data, lit);
    if (sym < 0) {
      if (r.short) {
        return Ok(SHORT);
      }
      return Err("a deflate code that the block's codes do not have");
    }
    if (sym < 256) {
      if (len(out) >= top) {
        return Err(too_long(limit));
      }
      out.append(u8(sym));
    } else if (sym == 256) {
      return Ok(READ);
    } else {
      let lc = sym - 257;
      if (lc >= 29) {
        return Err("a deflate length code of 286 or 287");
      }
      let more = take_bits(inout r, data, length_extra(lc));
      let n = length_base(lc) + more;
      let dc = decode(inout r, data, dist);
      if (dc < 0) {
        if (r.short) {
          return Ok(SHORT);
        }
        return Err("a deflate code that the block's codes do not have");
      }
      if (dc >= 30) {
        return Err("a deflate distance code of 30 or 31");
      }
      let back = take_bits(inout r, data, distance_extra(dc));
      let d = distance_base(dc) + back;
      if (r.short) {
        return Ok(SHORT);
      }
      if (d > len(out)) {
        return Err("a deflate distance that reaches back before the start of the data");
      }
      if (len(out) + n > top) {
        return Err(too_long(limit));
      }
      let from = len(out) - d;
      for k in 0 .. n {
        out.append(out[from + k]);
      }
    }
  }
  return Ok(READ);
}

// One block: READ, READ_LAST for the last block of the stream, SHORT when the data runs out
// first, or an error. `out` holds the window and grows by the block's bytes, to `top` at most.
private def read_block(inout r: BitReader, data: Bytes, inout out: Bytes, top: Int, limit: Int) -> Result<Int, String> {
  let last = take_bits(inout r, data, 1);
  let kind = take_bits(inout r, data, 2);
  if (r.short) {
    return Ok(SHORT);
  }
  var done = READ;
  if (last == 1) {
    done = READ_LAST;
  }
  if (kind == 0) {
    // Stored: from the next byte, its length, the length's complement, the bytes. Whole bytes
    // read ahead into `held` are given back.
    r.at -= r.count / 8;
    r.held = 0;
    r.count = 0;
    if (r.at + 4 > len(data)) {
      return Ok(SHORT);
    }
    let n = int(data[r.at]) | int(data[r.at + 1]) << 8;
    let check = int(data[r.at + 2]) | int(data[r.at + 3]) << 8;
    if (n ^ check != 0xffff) {
      return Err("a stored deflate block whose length does not match its check");
    }
    if (r.at + 4 + n > len(data)) {
      return Ok(SHORT);
    }
    if (len(out) + n > top) {
      return Err(too_long(limit));
    }
    for k in 0 .. n {
      out.append(data[r.at + 4 + k]);
    }
    r.at += 4 + n;
    return Ok(done);
  }
  if (kind == 1) {
    var lit = Huff([], [], []);
    var dist = Huff([], [], []);
    match (huff(fixed_literal_lengths())) {
      Some(h) => {
        lit = h;
      }
      None => {
        return Err("the fixed codes");
      }
    }
    match (huff(fixed_distance_lengths())) {
      Some(h) => {
        dist = h;
      }
      None => {
        return Err("the fixed codes");
      }
    }
    let got = try read_codes(inout r, data, inout out, top, limit, lit, dist);
    if (got == SHORT) {
      return Ok(SHORT);
    }
    return Ok(done);
  }
  if (kind == 3) {
    return Err("a deflate block of type 3, which no block is");
  }
  // Codes of its own: how many of each, the code of their lengths, their lengths.
  let hlit = take_bits(inout r, data, 5);
  let hdist = take_bits(inout r, data, 5);
  let hclen = take_bits(inout r, data, 4);
  let nlen = hlit + 257;
  let ndist = hdist + 1;
  let ncode = hclen + 4;
  if (r.short) {
    return Ok(SHORT);
  }
  if (nlen > 286 || ndist > 30) {
    return Err("a deflate header with more codes than there are");
  }
  var lengths = zeros(19);
  for k in 0 .. ncode {
    lengths[LENGTH_ORDER[k]] = take_bits(inout r, data, 3);
  }
  if (r.short) {
    return Ok(SHORT);
  }
  var code = Huff([], [], []);
  match (huff(lengths)) {
    Some(h) => {
      code = h;
    }
    None => {
      return Err("a deflate header whose code lengths do not make a code");
    }
  }
  var all: List<Int> = [];
  while (len(all) < nlen + ndist) {
    let sym = decode(inout r, data, code);
    if (sym < 0) {
      if (r.short) {
        return Ok(SHORT);
      }
      return Err("a deflate header whose code lengths do not make a code");
    }
    if (sym < 16) {
      all.append(sym);
    } else {
      var value = 0;
      var repeat = 0;
      if (sym == 16) {
        if (len(all) == 0) {
          return Err("a deflate header that repeats a length before the first");
        }
        value = all[len(all) - 1];
        repeat = take_bits(inout r, data, 2);
        repeat += 3;
      } else if (sym == 17) {
        repeat = take_bits(inout r, data, 3);
        repeat += 3;
      } else {
        repeat = take_bits(inout r, data, 7);
        repeat += 11;
      }
      if (r.short) {
        return Ok(SHORT);
      }
      if (len(all) + repeat > nlen + ndist) {
        return Err("a deflate header with more code lengths than codes");
      }
      for k in 0 .. repeat {
        all.append(value);
      }
    }
  }
  if (all[256] == 0) {
    return Err("a deflate header without a code for the end of the block");
  }
  var lit = Huff([], [], []);
  var dist = Huff([], [], []);
  match (huff(slice(all, 0, nlen))) {
    Some(h) => {
      lit = h;
    }
    None => {
      return Err("a deflate header whose code lengths do not make a code");
    }
  }
  match (huff(slice(all, nlen, nlen + ndist))) {
    Some(h) => {
      dist = h;
    }
    None => {
      return Err("a deflate header whose code lengths do not make a code");
    }
  }
  let got = try read_codes(inout r, data, inout out, top, limit, lit, dist);
  if (got == SHORT) {
    return Ok(SHORT);
  }
  return Ok(done);
}

// A DEFLATE stream being read a piece at a time.
struct Inflate {
  private input: Bytes,
  private skip: Int,
  private window: Bytes,
  private given: Int,
  private limit: Int,
  private ended: Bool,
  private wait_for: Int,
}

// An `Inflate` that gives at most `limit` bytes in all.
def Inflate.start(limit: Int) -> Inflate {
  return Inflate([], 0, [], 0, limit, false, 0);
}

// An `Inflate` for a stream compressed with `window` as the bytes before it (`deflate_piece`).
def Inflate.after(window: Bytes, limit: Int) -> Inflate {
  return Inflate([], 0, last_of(window, 32768), 0, limit, false, 0);
}

// Reads the blocks the input holds whole; gives their bytes.
private def inflate_run(inout s: Inflate) -> Result<Bytes, String> {
  var r = BitReader(0, 0, 0, false);
  take_bits(inout r, s.input, s.skip);
  var out = s.window;
  let base = len(out);
  let top = base + s.limit - s.given;
  var short = false;
  while (!s.ended && !short) {
    let mark = r;
    let mark_len = len(out);
    let got = try read_block(inout r, s.input, inout out, top, s.limit);
    if (got == SHORT) {
      r = mark;
      if (len(out) > mark_len) {
        out = slice(out, 0, mark_len);
      }
      short = true;
    } else if (got == READ_LAST) {
      s.ended = true;
    }
  }
  var used = r.at * 8 - r.count;
  if (s.ended) {
    used = (used + 7) / 8 * 8;
  }
  s.input = slice(s.input, used / 8, len(s.input));
  s.skip = used % 8;
  if (short) {
    s.wait_for = 2 * len(s.input) + 1;
  } else {
    s.wait_for = 0;
  }
  let fresh = slice(out, base, len(out));
  s.given += len(fresh);
  s.window = last_of(out, 32768);
  return Ok(fresh);
}

// Takes the next piece of the stream; gives the bytes of the blocks it completes, which may
// be none. After the last block, the bytes that follow it are kept (`s.rest()`).
def Inflate.add(inout s: Inflate, piece: Bytes) -> Result<Bytes, String> {
  for x in piece {
    s.input.append(x);
  }
  if (s.ended || len(s.input) < s.wait_for) {
    return Ok([]);
  }
  return inflate_run(inout s);
}

// The bytes of the blocks still held; an error when the stream has not ended.
def Inflate.finish(inout s: Inflate) -> Result<Bytes, String> {
  let fresh = try inflate_run(inout s);
  if (!s.ended) {
    return Err("the deflate stream ends before its last block");
  }
  return Ok(fresh);
}

// Whether the last block of the stream has been read.
def Inflate.ended(s: Inflate) -> Bool {
  return s.ended;
}

// The bytes taken after the end of the stream.
def Inflate.rest(s: Inflate) -> Bytes {
  if (s.ended) {
    return s.input;
  }
  return [];
}

// The bytes of a DEFLATE stream, at most `limit` of them.
def inflate(data: Bytes, limit: Int) -> Result<Bytes, String> {
  return inflate_after([], data, limit);
}

// The bytes of a DEFLATE stream compressed with `window` as the bytes before it.
def inflate_after(window: Bytes, data: Bytes, limit: Int) -> Result<Bytes, String> {
  var s = Inflate.after(window, limit);
  s.input = data;
  return s.finish();
}

// The Adler-32 of `data` continued from the Adler-32 `adler` of what came before; that of no
// bytes is 1.
def adler32_more(adler: U32, data: Bytes) -> U32 {
  var a = int(adler & 0xffff);
  var b = int(adler >> 16);
  var i = 0;
  while (i < len(data)) {
    let stop = min(len(data), i + 65536);
    while (i < stop) {
      a += int(data[i]);
      b += a;
      i += 1;
    }
    a = a % 65521;
    b = b % 65521;
  }
  return u32(b << 16 | a);
}

def adler32(data: Bytes) -> U32 {
  return adler32_more(1, data);
}

private def put_be32(inout out: Bytes, x: U32) {
  out.append(u8(x >> 24));
  out.append(u8(x >> 16));
  out.append(u8(x >> 8));
  out.append(u8(x));
}

private def put_le32(inout out: Bytes, x: U32) {
  out.append(u8(x));
  out.append(u8(x >> 8));
  out.append(u8(x >> 16));
  out.append(u8(x >> 24));
}

private def le32(b: Bytes, at: Int) -> U32 {
  return u32(b[at]) | u32(b[at + 1]) << 8 | u32(b[at + 2]) << 16 | u32(b[at + 3]) << 24;
}

// `data` in the zlib format: a header of 2 bytes, the DEFLATE stream, the Adler-32.
def zlib_compress(data: Bytes) -> Bytes {
  var out: Bytes = [0x78, 0x9c];
  for x in deflate(data) {
    out.append(x);
  }
  put_be32(inout out, adler32(data));
  return out;
}

// The bytes of a zlib stream, at most `limit` of them; an error when the stream is not whole,
// its check value does not match, or bytes follow it.
def zlib_decompress(data: Bytes, limit: Int) -> Result<Bytes, String> {
  if (len(data) < 2) {
    return Err("a zlib stream shorter than its header");
  }
  let cmf = int(data[0]);
  let flg = int(data[1]);
  if (cmf & 0x0f != 8 || cmf >> 4 > 7 || (cmf * 256 + flg) % 31 != 0) {
    return Err("not a zlib header");
  }
  if (flg & 0x20 != 0) {
    return Err("a zlib stream that needs a preset dictionary");
  }
  var s = Inflate.start(limit);
  s.input = slice(data, 2, len(data));
  let out = try s.finish();
  let rest = s.rest();
  if (len(rest) < 4) {
    return Err("a zlib stream without its check value");
  }
  let want = u32(rest[0]) << 24 | u32(rest[1]) << 16 | u32(rest[2]) << 8 | u32(rest[3]);
  if (adler32(out) != want) {
    return Err("a zlib stream whose Adler-32 does not match");
  }
  if (len(rest) > 4) {
    return Err("bytes after the end of the zlib stream");
  }
  return Ok(out);
}

// `data` in the gzip format: a header of 10 bytes (no name, no time), the DEFLATE stream, the
// CRC-32 and the length.
def gzip(data: Bytes) -> Bytes {
  var out: Bytes = [0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff];
  for x in deflate(data) {
    out.append(x);
  }
  put_le32(inout out, hash.crc32(data));
  put_le32(inout out, u32(len(data)));
  return out;
}

// The bytes of a gzip file, every member of it one after another, at most `limit` of them;
// an error when a member is not whole or its CRC-32 or length does not match.
def gunzip(data: Bytes, limit: Int) -> Result<Bytes, String> {
  var out: Bytes = [];
  var at = 0;
  while (at < len(data) || at == 0) {
    if (at + 10 > len(data) || data[at] != 0x1f || data[at + 1] != 0x8b || data[at + 2] != 8) {
      return Err("not a gzip header");
    }
    let flags = int(data[at + 3]);
    if (flags & 0xe0 != 0) {
      return Err("a gzip header with flags that are not defined");
    }
    var p = at + 10;
    if (flags & 4 != 0) {
      if (p + 2 > len(data)) {
        return Err("a gzip header cut short");
      }
      p += 2 + (int(data[p]) | int(data[p + 1]) << 8);
    }
    let names: List<Int> = [8, 16];
    for flag in names {
      if (flags & flag != 0) {
        while (p < len(data) && data[p] != 0) {
          p += 1;
        }
        p += 1;
      }
    }
    if (flags & 2 != 0) {
      p += 2;
    }
    if (p > len(data)) {
      return Err("a gzip header cut short");
    }
    var s = Inflate.start(limit - len(out));
    s.input = slice(data, p, len(data));
    let member = try s.finish();
    let rest = s.rest();
    if (len(rest) < 8) {
      return Err("a gzip member without its CRC-32 and length");
    }
    if (le32(rest, 0) != hash.crc32(member) || le32(rest, 4) != u32(len(member))) {
      return Err("a gzip member whose CRC-32 or length does not match");
    }
    for x in member {
      out.append(x);
    }
    at = len(data) - len(rest) + 8;
  }
  return Ok(out);
}
)synaptic";

const char kJson[] = R"synaptic(// std:json - JSON (RFC 8259): a text read into a value, whole or a piece at a time, and a value
// written as a text.
//
// A `Json` is one of seven variants. A number without a point or an exponent that an Int
// holds is read as an `Integer`, any other number as a `Number` (a Float). An `Object`
// keeps its names in the order of the text; a name given twice keeps its first place and
// its last value. A program that has a variant of these names of its own imports the module
// by a name (`import "std:json" as json;`), and its variants are `json.Text(...)` there.
//
// `parse_json` is strict: one value with nothing after it but spaces, no comments, no comma
// after the last item, strings in UTF-8 without control characters, and arrays and objects
// nested at most 128 deep. An error says what was wrong and where: the line, and the column
// counted in bytes. A byte order mark in front of the text is passed over.
//
// `json_text` writes a value on one line, `json_pretty` with each item on a line of its own,
// both as Python's `json.dumps` writes them (with `separators=(",", ":")`, and with
// `indent`): a `Number` with the fewest digits that give the same Float back, and with a
// point or an exponent, so that it is read back as a `Number`. A Float that is not finite,
// which JSON cannot write, is written `null`.
//
// A `JsonStream` reads a text that is too large to hold. It takes the text in pieces, cut
// anywhere, and gives only the values at the places the program names, each once the text
// has it whole; of the rest nothing is kept.
enum Json {
  Null,
  Boolean(Bool),
  Integer(Int),
  Number(Float),
  Text(String),
  Array(List<Json>),
  Object(Map<String, Json>),
}

private const DEPTH: Int = 128;
private const HEX: String = "0123456789abcdef";
// The words JSON has, and those many programs write for a Float that is not finite.
private const WORDS: List<String> = ["true", "false", "null"];
private const NOT_FINITE: List<String> = ["NaN", "Infinity", "-Infinity"];

// A place in a text, both counted from 1, the column in bytes.
private struct Place {
  line: Int,
  column: Int,
}

// The place `to` bytes further on, past the first `to` bytes of `b`.
private def pass(inout p: Place, b: Bytes, to: Int) {
  for i in 0 .. min(to, len(b)) {
    if (b[i] == 10) {
      p.line += 1;
      p.column = 1;
    } else {
      p.column += 1;
    }
  }
}

// What is wrong with a text, and at which of its bytes.
private struct Wrong {
  what: String,
  at: Int,
}

private def said(what: String, p: Place) -> String {
  return what + " at line " + str(p.line) + ", column " + str(p.column);
}

private def problem(b: Bytes, w: Wrong) -> String {
  var p = Place(1, 1);
  pass(inout p, b, w.at);
  return said(w.what, p);
}

private def hex2(c: U8) -> String {
  let n = int(c);
  return slice(HEX, n >> 4, (n >> 4) + 1) + slice(HEX, n & 15, (n & 15) + 1);
}

// What stands at `at`, for an error.
private def shown(b: Bytes, at: Int) -> String {
  if (at >= len(b)) {
    return "the end of the text";
  }
  let c = b[at];
  if (c > 32 && c < 127) {
    let one: Bytes = [c];
    return "`" + text(one) + "`";
  }
  return "the byte 0x" + hex2(c);
}

private def skip(b: Bytes, inout at: Int) {
  while (at < len(b)) {
    let c = b[at];
    if (c == 32 || c == 10 || c == 13 || c == 9) {
      at += 1;
    } else {
      return;
    }
  }
}

private def digit(c: U8) -> Bool {
  return c >= 48 && c <= 57;
}

// How many bytes the one of `words` that stands at `at` takes, 0 when none does. Unless `b`
// is the `last` of the text, -1 when it ends inside what may be one.
private def word(b: Bytes, at: Int, words: List<String>, last: Bool) -> Int {
  for w in words {
    let ws = bytes(w);
    var k = 0;
    while (k < len(ws) && at + k < len(b) && b[at + k] == ws[k]) {
      k += 1;
    }
    if (k == len(ws)) {
      return k;
    }
    if (!last && k > 0 && at + k == len(b)) {
      return -1;
    }
  }
  return 0;
}

// The number four hexadecimal digits at `at` write, or -1.
private def hex4(b: Bytes, at: Int) -> Int {
  if (at + 4 > len(b)) {
    return -1;
  }
  var v = 0;
  for k in 0 .. 4 {
    let c = int(b[at + k]);
    var d = -1;
    if (c >= 48 && c <= 57) {
      d = c - 48;
    } else if (c >= 97 && c <= 102) {
      d = c - 87;
    } else if (c >= 65 && c <= 70) {
      d = c - 55;
    }
    if (d < 0) {
      return -1;
    }
    v = v * 16 + d;
  }
  return v;
}

// How many bytes the UTF-8 character at `at` takes (RFC 3629: no longer form than it
// needs, no surrogate, nothing above U+10FFFF), or 0 when they are not one.
private def utf8_size(b: Bytes, at: Int) -> Int {
  let c = b[at];
  var size = 0;
  var low: U8 = 0x80;
  var high: U8 = 0xbf;
  if (c >= 0xc2 && c <= 0xdf) {
    size = 2;
  } else if (c == 0xe0) {
    size = 3;
    low = 0xa0;
  } else if (c == 0xed) {
    size = 3;
    high = 0x9f;
  } else if (c >= 0xe1 && c <= 0xef) {
    size = 3;
  } else if (c == 0xf0) {
    size = 4;
    low = 0x90;
  } else if (c == 0xf4) {
    size = 4;
    high = 0x8f;
  } else if (c >= 0xf1 && c <= 0xf3) {
    size = 4;
  } else {
    return 0;
  }
  if (at + size > len(b) || b[at + 1] < low || b[at + 1] > high) {
    return 0;
  }
  for k in 2 .. size {
    if (b[at + k] < 0x80 || b[at + k] > 0xbf) {
      return 0;
    }
  }
  return size;
}

private def put_utf8(inout out: Bytes, code: Int) {
  if (code < 0x80) {
    out.append(u8(code));
  } else if (code < 0x800) {
    out.append(u8(0xc0 | code >> 6));
    out.append(u8(0x80 | code & 0x3f));
  } else if (code < 0x10000) {
    out.append(u8(0xe0 | code >> 12));
    out.append(u8(0x80 | code >> 6 & 0x3f));
    out.append(u8(0x80 | code & 0x3f));
  } else {
    out.append(u8(0xf0 | code >> 18));
    out.append(u8(0x80 | code >> 12 & 0x3f));
    out.append(u8(0x80 | code >> 6 & 0x3f));
    out.append(u8(0x80 | code & 0x3f));
  }
}

// How many bytes the UTF-8 character that starts with `c` takes.
private def utf8_length(c: U8) -> Int {
  if (c < 0xe0) {
    return 2;
  }
  if (c < 0xf0) {
    return 3;
  }
  return 4;
}

// Whether `b` may end inside the escape at `at`: it is not all there, or is the first half of
// a UTF-16 pair whose other half may follow.
private def cut(b: Bytes, at: Int) -> Bool {
  let left = len(b) - at;
  if (left < 2) {
    return true;
  }
  if (b[at + 1] != 117) {
    return false;
  }
  if (left < 6) {
    return true;
  }
  let u = hex4(b, at + 2);
  if (u < 0xd800 || u > 0xdbff || left >= 12) {
    return false;
  }
  return left == 6 || b[at + 6] == 92 && (left == 7 || b[at + 7] == 117);
}

// Goes on from `at` over the bytes of a string that stand for themselves, one a character.
private def plain(b: Bytes, inout at: Int) {
  while (at < len(b) && b[at] >= 32 && b[at] < 128 && b[at] != 34 && b[at] != 92) {
    at += 1;
  }
}

// Goes on with a string from `at`, a place between its quotes, and adds what it says to `out`
// if `keep`. Gives true when it ended: `at` is past its closing quote. Gives false when `b`
// ends first: `at` is then past the last character it holds whole. Unless `b` is the `last`
// of the text, a character or an escape that is not whole is no error.
private def string_on(b: Bytes, inout at: Int, inout out: Bytes, keep: Bool, last: Bool, lenient: Bool) -> Result<Bool, Wrong> {
  while (at < len(b)) {
    let c = b[at];
    if (c == 34) {
      at += 1;
      return Ok(true);
    }
    if (c == 92) {
      if (at + 1 >= len(b) || !last && cut(b, at)) {
        return Ok(false);
      }
      let e = b[at + 1];
      var code = 0;
      if (e == 34 || e == 92 || e == 47) {
        code = int(e);
      } else if (e == 98) {
        code = 8;
      } else if (e == 102) {
        code = 12;
      } else if (e == 110) {
        code = 10;
      } else if (e == 114) {
        code = 13;
      } else if (e == 116) {
        code = 9;
      } else if (e == 117) {
        code = hex4(b, at + 2);
        if (code < 0) {
          return Err(Wrong("a \\u escape without four hexadecimal digits", at));
        }
        if (code >= 0xd800 && code <= 0xdfff) {
          var low = -1;
          if (code <= 0xdbff && at + 7 < len(b) && b[at + 6] == 92 && b[at + 7] == 117) {
            low = hex4(b, at + 8);
          }
          if (low >= 0xdc00 && low <= 0xdfff) {
            code = 0x10000 + (code - 0xd800 << 10) + low - 0xdc00;
            at += 6;
          } else if (lenient) {
            code = 0xfffd;
          } else {
            return Err(Wrong("a \\u escape of half a UTF-16 pair without its other half", at));
          }
        }
        at += 4;
      } else {
        return Err(Wrong("a backslash before " + shown(b, at + 1) + ", which is no escape of JSON", at));
      }
      if (keep) {
        put_utf8(inout out, code);
      }
      at += 2;
    } else if (c < 32) {
      return Err(Wrong("a control character (0x" + hex2(c) + ") inside a string, which JSON writes as \\u00" + hex2(c), at));
    } else if (c < 128) {
      if (keep) {
        out.append(c);
      }
      at += 1;
    } else {
      let size = utf8_size(b, at);
      if (size == 0) {
        if (!last && at + utf8_length(c) > len(b)) {
          return Ok(false);
        }
        return Err(Wrong("bytes that are not UTF-8 inside a string", at));
      }
      if (keep) {
        for k in 0 .. size {
          out.append(b[at + k]);
        }
      }
      at += size;
    }
  }
  return Ok(false);
}

// The string whose opening quote is at `at`; `at` goes past its closing quote.
private def string(b: Bytes, inout at: Int, lenient: Bool) -> Result<String, Wrong> {
  let start = at;
  at += 1;
  plain(b, inout at);
  var out = slice(b, start + 1, at);
  let closed = try string_on(b, inout at, inout out, true, true, lenient);
  if (!closed) {
    return Err(Wrong("a string without its closing quote", start));
  }
  return Ok(text(out));
}

// Whether the 19 digits at `first` are at most the largest Int (or, after a minus, the
// smallest).
private def fits(b: Bytes, first: Int, negative: Bool) -> Bool {
  var most = bytes("9223372036854775807");
  if (negative) {
    most = bytes("9223372036854775808");
  }
  for k in 0 .. 19 {
    if (b[first + k] != most[k]) {
      return b[first + k] < most[k];
    }
  }
  return true;
}

// Passes the number at `at`; gives whether it is written as an Int is, without a point or an
// exponent.
private def number_on(b: Bytes, inout at: Int) -> Result<Bool, Wrong> {
  let start = at;
  let n = len(b);
  if (b[at] == 45) {
    at += 1;
  }
  if (at >= n || !digit(b[at])) {
    return Err(Wrong("a digit expected after `-`, found " + shown(b, at), at));
  }
  if (b[at] == 48) {
    at += 1;
    if (at < n && digit(b[at])) {
      return Err(Wrong("a number with a 0 in front of its digits", start));
    }
  } else {
    while (at < n && digit(b[at])) {
      at += 1;
    }
  }
  var whole = true;
  if (at < n && b[at] == 46) {
    whole = false;
    at += 1;
    if (at >= n || !digit(b[at])) {
      return Err(Wrong("a digit expected after the point, found " + shown(b, at), at));
    }
    while (at < n && digit(b[at])) {
      at += 1;
    }
  }
  if (at < n && (b[at] == 101 || b[at] == 69)) {
    whole = false;
    at += 1;
    if (at < n && (b[at] == 43 || b[at] == 45)) {
      at += 1;
    }
    if (at >= n || !digit(b[at])) {
      return Err(Wrong("a digit expected in the exponent, found " + shown(b, at), at));
    }
    while (at < n && digit(b[at])) {
      at += 1;
    }
  }
  return Ok(whole);
}

private def number(b: Bytes, inout at: Int) -> Result<Json, Wrong> {
  let start = at;
  let whole = try number_on(b, inout at);
  let negative = b[start] == 45;
  var first = start;
  if (negative) {
    first += 1;
  }
  let digits = at - first;
  if (whole && (digits < 19 || digits == 19 && fits(b, first, negative))) {
    var v = 0;
    for i in first .. at {
      v = v * 10 - (int(b[i]) - 48);
    }
    if (!negative) {
      v = -v;
    }
    return Ok(Integer(v));
  }
  return match (parse_float(text(slice(b, start, at)))) {
    Some(x) => Ok(Number(x)),
    None => Err(Wrong("a number that is not one", start)),
  };
}

private def value(b: Bytes, inout at: Int, depth: Int, lenient: Bool) -> Result<Json, Wrong> {
  skip(b, inout at);
  if (at >= len(b)) {
    return Err(Wrong("a value expected, found the end of the text", at));
  }
  let c = b[at];
  if (c == 34) {
    let s = try string(b, inout at, lenient);
    return Ok(Text(s));
  }
  if (lenient && (c == 45 || c == 73 || c == 78)) {
    let odd = word(b, at, NOT_FINITE, true);
    if (odd > 0) {
      at += odd;
      return Ok(Null);
    }
  }
  if (c == 45 || digit(c)) {
    return number(b, inout at);
  }
  if (c == 91 || c == 123) {
    if (depth >= DEPTH) {
      return Err(Wrong("arrays and objects nested more than " + str(DEPTH) + " deep", at));
    }
    at += 1;
    skip(b, inout at);
    if (c == 91) {
      var items: List<Json> = [];
      if (at < len(b) && b[at] == 93) {
        at += 1;
        return Ok(Array(items));
      }
      while (true) {
        let item = try value(b, inout at, depth + 1, lenient);
        items.append(item);
        skip(b, inout at);
        if (at < len(b) && b[at] == 44) {
          at += 1;
        } else if (at < len(b) && b[at] == 93) {
          at += 1;
          return Ok(Array(items));
        } else {
          return Err(Wrong("`,` or `]` expected, found " + shown(b, at), at));
        }
      }
    }
    var fields: Map<String, Json> = map();
    if (at < len(b) && b[at] == 125) {
      at += 1;
      return Ok(Object(fields));
    }
    while (true) {
      skip(b, inout at);
      if (at >= len(b) || b[at] != 34) {
        return Err(Wrong("a name in quotes expected, found " + shown(b, at), at));
      }
      let name = try string(b, inout at, lenient);
      skip(b, inout at);
      if (at >= len(b) || b[at] != 58) {
        return Err(Wrong("`:` expected after the name, found " + shown(b, at), at));
      }
      at += 1;
      let item = try value(b, inout at, depth + 1, lenient);
      fields[name] = item;
      skip(b, inout at);
      if (at < len(b) && b[at] == 44) {
        at += 1;
      } else if (at < len(b) && b[at] == 125) {
        at += 1;
        return Ok(Object(fields));
      } else {
        return Err(Wrong("`,` or `}` expected, found " + shown(b, at), at));
      }
    }
  }
  let size = word(b, at, WORDS, true);
  if (size == 0) {
    return Err(Wrong("a value expected, found " + shown(b, at), at));
  }
  at += size;
  if (c == 110) {
    return Ok(Null);
  }
  return Ok(Boolean(c == 116));
}

private def whole_text(b: Bytes) -> Result<Json, Wrong> {
  var at = 0;
  if (len(b) >= 3 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf) {
    at = 3;
  }
  let v = try value(b, inout at, 0, false);
  skip(b, inout at);
  if (at < len(b)) {
    return Err(Wrong("the text goes on after its value with " + shown(b, at), at));
  }
  return Ok(v);
}

// The value the JSON text `s` writes. A byte order mark at its start is passed over.
def parse_json(s: String) -> Result<Json, String> {
  let b = bytes(s);
  match (whole_text(b)) {
    Ok(v) => {
      return Ok(v);
    }
    Err(w) => {
      return Err(problem(b, w));
    }
  }
}

// What a `JsonStream` is to find next: a value; after `[` a value or `]`, after `{` a name or
// `}`; a name; `:`; after a value of an array or an object `,` or its end; the rest of a
// string, and of a name.
private const VALUE: Int = 0;
private const ITEM: Int = 1;
private const FIRST: Int = 2;
private const NAME: Int = 3;
private const COLON: Int = 4;
private const COMMA: Int = 5;
private const STRING: Int = 6;
private const NAMING: Int = 7;

// A JSON text being read in pieces, for the values at the end of a path. Each step of the
// path goes one level into the text: a name goes to the value of that name in an object,
// `*` to every item of an array and every value of an object, and `**` any number of levels
// down, none too. So `["rows", "*", "text"]` gives the `text` of each of the `rows`,
// `["**", "text"]` every `text` wherever it is, and `[]` the value the text writes.
//
// The text may write any number of values, one after another: JSON lines are one a line. All of
// it is read as strictly as `parse_json` reads, with the same words for what is wrong, and
// the line and column in the whole text. Held are the part of the last piece that is not
// whole yet, the brackets that are open, and the value that is being taken: a value the
// path leads to is given whole, and not looked into for more. The values before a mistake in
// the text are given first; then every call gives the error.
//
// Of its fields: `held` is what came and is not done with, read up to `at`, a number that goes on
// up to `far`; it begins at `begins` in the text. `open` are the brackets around `at`, `steps`
// how much of the path leads to each of them (an object) or to its items, bit `k` for `k`
// steps, and `here` the same for the value that comes next. `quote` is where the string being
// read starts, less than 0 when that is let go of, and then `began` is its place. `from` is
// where the value being taken starts, or -1, with `depth` brackets around it.
struct JsonStream {
  private path: List<String>,
  private lenient: Bool,
  private held: Bytes,
  private at: Int,
  private far: Int,
  private begins: Place,
  private open: Bytes,
  private steps: List<Int>,
  private here: Int,
  private next: Int,
  private name: Bytes,
  private quote: Int,
  private began: Place,
  private from: Int,
  private depth: Int,
  private fresh: Bool,
  private wrong: String,
}

// The steps of `path` that need no level more: a `**` stands for none too.
private def closed(path: List<String>, steps: Int) -> Int {
  var out = steps;
  for k in 0 .. len(path) {
    if (out >> k & 1 == 1 && path[k] == "**") {
      out |= 1 << k + 1;
    }
  }
  return out;
}

// How much of the path leads one level on from where `steps` of it do: to the value called
// `name`, or to an item when it has none.
private def onward(path: List<String>, steps: Int, name: Option<String>) -> Int {
  if (steps == 0) {
    return 0;
  }
  var out = 0;
  for k in 0 .. len(path) {
    if (steps >> k & 1 == 1) {
      if (path[k] == "**") {
        out |= 1 << k;
      } else if (path[k] == "*" || name == Some(path[k])) {
        out |= 1 << k + 1;
      }
    }
  }
  return closed(path, out);
}

// A stream that gives the values at the end of `path`, of 62 steps at most.
def JsonStream.start(path: List<String>) -> JsonStream {
  assert(len(path) <= 62, "a path of more than 62 steps");
  return JsonStream(path, false, [], 0, 0, Place(1, 1), [], [], closed(path, 1), VALUE, [], 0, Place(1, 1), -1, 0, true, "");
}

// A stream that also takes what other programs write and JSON does not have: `NaN`,
// `Infinity` and `-Infinity` are read as `Null`, and half a UTF-16 pair in a string as
// U+FFFD.
def JsonStream.lenient(path: List<String>) -> JsonStream {
  var s = JsonStream.start(path);
  s.lenient = true;
  return s;
}

// Reads what is held, up to what is not whole yet; gives the values it completes.
private def read_on(inout s: JsonStream, inout out: List<Json>, last: Bool) -> Result<Unit, Wrong> {
  var at = s.at;
  if (s.fresh) {
    let mark: Bytes = [0xef, 0xbb, 0xbf];
    var k = 0;
    while (k < 3 && k < len(s.held) && s.held[k] == mark[k]) {
      k += 1;
    }
    if (k < 3 && k == len(s.held) && !last) {
      return Ok();
    }
    if (k == 3) {
      at = 3;
    }
    s.fresh = false;
  }
  while (true) {
    // Whether a value ends at `at`.
    var ended = false;
    if (s.next < STRING) {
      skip(s.held, inout at);
    }
    let more = at < len(s.held);
    if (!more && (!last || s.next == VALUE && len(s.open) == 0)) {
      break;
    }
    var c: U8 = 0;
    if (more) {
      c = s.held[at];
    }
    if (s.next == STRING || s.next == NAMING) {
      let naming = s.next == NAMING;
      var name = s.name;
      s.name = [];
      let keep = naming && s.from < 0 && s.steps[len(s.steps) - 1] != 0;
      let whole = try string_on(s.held, inout at, inout name, keep, last, s.lenient);
      if (!whole) {
        if (last) {
          return Err(Wrong("a string without its closing quote", s.quote));
        }
        s.name = name;
        break;
      }
      if (naming) {
        s.here = 0;
        if (keep) {
          s.here = onward(s.path, s.steps[len(s.steps) - 1], Some(text(name)));
        }
        s.next = COLON;
      } else {
        ended = true;
      }
    } else if (s.next == COLON) {
      if (c != 58) {
        return Err(Wrong("`:` expected after the name, found " + shown(s.held, at), at));
      }
      at += 1;
      s.next = VALUE;
    } else if (s.next == ITEM && c == 93 || s.next == FIRST && c == 125 || s.next == COMMA && c == s.open[len(s.open) - 1] + 2) {
      at += 1;
      pop(s.open);
      pop(s.steps);
      ended = true;
    } else if (s.next == COMMA) {
      let array = s.open[len(s.open) - 1] == 91;
      if (c == 44) {
        at += 1;
        if (array) {
          s.here = s.steps[len(s.steps) - 1];
          s.next = VALUE;
        } else {
          s.next = NAME;
        }
      } else if (array) {
        return Err(Wrong("`,` or `]` expected, found " + shown(s.held, at), at));
      } else {
        return Err(Wrong("`,` or `}` expected, found " + shown(s.held, at), at));
      }
    } else if (s.next == FIRST || s.next == NAME) {
      if (c != 34) {
        return Err(Wrong("a name in quotes expected, found " + shown(s.held, at), at));
      }
      s.quote = at;
      at += 1;
      s.next = NAMING;
    } else {
      if (s.from < 0 && s.here >> len(s.path) & 1 == 1) {
        s.from = at;
        s.depth = len(s.open);
      }
      if (c == 34) {
        s.quote = at;
        at += 1;
        s.next = STRING;
      } else if (c == 91 || c == 123) {
        if (len(s.open) >= DEPTH) {
          return Err(Wrong("arrays and objects nested more than " + str(DEPTH) + " deep", at));
        }
        at += 1;
        s.open.append(c);
        if (c == 91) {
          s.here = onward(s.path, s.here, None);
          s.next = ITEM;
        } else {
          s.next = FIRST;
        }
        s.steps.append(s.here);
      } else {
        var size = 0;
        if (s.lenient && (c == 45 || c == 73 || c == 78)) {
          size = word(s.held, at, NOT_FINITE, last);
        }
        if (size == 0 && (c == 45 || digit(c))) {
          var to = max(at, s.far);
          while (to < len(s.held) && (digit(s.held[to]) || s.held[to] == 45 || s.held[to] == 46 || s.held[to] == 43 || s.held[to] | 32 == 101)) {
            to += 1;
          }
          s.far = to;
          if (to == len(s.held) && !last) {
            break;
          }
          let _ = try number_on(s.held, inout at);
        } else {
          if (size == 0) {
            size = word(s.held, at, WORDS, last);
          }
          if (size < 0) {
            break;
          }
          if (size == 0) {
            return Err(Wrong("a value expected, found " + shown(s.held, at), at));
          }
          at += size;
        }
        ended = true;
      }
    }
    if (ended) {
      if (s.from >= 0 && len(s.open) == s.depth) {
        var start = s.from;
        let v = try value(s.held, inout start, 0, s.lenient);
        out.append(v);
        s.from = -1;
      }
      if (len(s.open) == 0) {
        s.here = closed(s.path, 1);
        s.next = VALUE;
      } else {
        s.next = COMMA;
      }
    }
  }
  s.at = at;
  return Ok();
}

// Reads on, and lets go of what is done with. What is wrong is given once the values before it
// have been.
private def go_on(inout s: JsonStream, last: Bool) -> Result<List<Json>, String> {
  if (s.wrong != "") {
    s.held = [];
    return Err(s.wrong);
  }
  var out: List<Json> = [];
  let got = read_on(inout s, inout out, last);
  var p = s.begins;
  match (got) {
    Err(w) => {
      if (w.at < 0) {
        p = s.began;
      } else {
        pass(inout p, s.held, w.at);
      }
      s.wrong = said(w.what, p);
      if (last || len(out) == 0) {
        return Err(s.wrong);
      }
    }
    Ok => {
      var done = s.at;
      if (s.from >= 0) {
        done = s.from;
      }
      if (s.next >= STRING && s.quote >= 0 && s.quote < done) {
        var q = p;
        pass(inout q, s.held, s.quote);
        s.began = q;
      }
      if (done > 0) {
        pass(inout p, s.held, done);
        s.begins = p;
        s.held = slice(s.held, done, len(s.held));
        s.at -= done;
        s.far -= done;
        s.quote -= done;
        if (s.from >= 0) {
          s.from = 0;
        }
      }
    }
  }
  return Ok(out);
}

// Takes the next piece of the text, which may end anywhere; gives the values it completes,
// which may be none.
def JsonStream.add(inout s: JsonStream, piece: Bytes) -> Result<List<Json>, String> {
  for x in piece {
    s.held.append(x);
  }
  return go_on(inout s, false);
}

// The end of the text: gives the value that ends only there (a number), if any; an error when
// the text ends inside a value.
def JsonStream.finish(inout s: JsonStream) -> Result<List<Json>, String> {
  return go_on(inout s, true);
}

private def put(inout out: Bytes, s: String) {
  for c in bytes(s) {
    out.append(c);
  }
}

private def put_quoted(inout out: Bytes, s: String) {
  out.append(34);
  for c in bytes(s) {
    if (c == 34 || c == 92) {
      out.append(92);
      out.append(c);
    } else if (c >= 32) {
      out.append(c);
    } else if (c == 10) {
      put(inout out, "\\n");
    } else if (c == 13) {
      put(inout out, "\\r");
    } else if (c == 9) {
      put(inout out, "\\t");
    } else if (c == 8) {
      put(inout out, "\\b");
    } else if (c == 12) {
      put(inout out, "\\f");
    } else {
      put(inout out, "\\u00" + hex2(c));
    }
  }
  out.append(34);
}

// A Float as JSON writes it: the fewest digits that give it back, as Python's `repr`.
private def float_text(x: Float) -> String {
  if (!is_finite(x)) {
    return "null";
  }
  var s = shortest(x);
  let bs = bytes(s);
  var mark = -1;
  for i in 0 .. len(bs) {
    if (bs[i] == 101) {
      mark = i;
    }
  }
  if (mark >= 0 && bs[mark + 1] == 43) {
    var e = 0;
    for i in mark + 2 .. len(bs) {
      e = e * 10 + int(bs[i]) - 48;
    }
    if (e < 16) {
      s = str(x, e + 1);
      mark = -1;
    }
  }
  if (mark < 0) {
    for c in bytes(s) {
      if (c == 46) {
        return s;
      }
    }
    return s + ".0";
  }
  return s;
}

private def line(inout out: Bytes, indent: Int, depth: Int) {
  if (indent > 0) {
    out.append(10);
    for i in 0 .. indent * depth {
      out.append(32);
    }
  }
}

private def put_value(inout out: Bytes, v: Json, indent: Int, depth: Int) {
  match (v) {
    Null => {
      put(inout out, "null");
    }
    Boolean(t) => {
      if (t) {
        put(inout out, "true");
      } else {
        put(inout out, "false");
      }
    }
    Integer(i) => {
      put(inout out, str(i));
    }
    Number(x) => {
      put(inout out, float_text(x));
    }
    Text(s) => {
      put_quoted(inout out, s);
    }
    Array(xs) => {
      out.append(91);
      for i in 0 .. len(xs) {
        if (i > 0) {
          out.append(44);
        }
        line(inout out, indent, depth + 1);
        put_value(inout out, xs[i], indent, depth + 1);
      }
      if (len(xs) > 0) {
        line(inout out, indent, depth);
      }
      out.append(93);
    }
    Object(m) => {
      out.append(123);
      var first = true;
      for name in keys(m) {
        if (!first) {
          out.append(44);
        }
        first = false;
        line(inout out, indent, depth + 1);
        put_quoted(inout out, name);
        out.append(58);
        if (indent > 0) {
          out.append(32);
        }
        put_value(inout out, m[name], indent, depth + 1);
      }
      if (len(m) > 0) {
        line(inout out, indent, depth);
      }
      out.append(125);
    }
  }
}

// `v` as a JSON text on one line, without spaces.
def json_text(v: Json) -> String {
  var out: Bytes = [];
  put_value(inout out, v, 0, 0);
  return text(out);
}

// `v` as a JSON text with each item of an array or an object on a line of its own, `indent`
// spaces further in than the line of the array or object that holds it.
def json_pretty(v: Json, indent: Int) -> String {
  var out: Bytes = [];
  put_value(inout out, v, max(indent, 1), 0);
  return text(out);
}

// `s` as a JSON string, in quotes.
def json_quote(s: String) -> String {
  var out: Bytes = [];
  put_quoted(inout out, s);
  return text(out);
}

// The value of the name `name` of an object; `Null` when there is none.
def Json.field(v: Json, name: String) -> Json {
  return match (v) {
    Object(m) if has(m, name) => m[name],
    _ => Null,
  };
}

// The item `i` of an array, counted from 0; `Null` when there is none.
def Json.item(v: Json, i: Int) -> Json {
  return match (v) {
    Array(xs) if i >= 0 && i < len(xs) => xs[i],
    _ => Null,
  };
}

// Whether `v` is an object with the name `name`.
def Json.has(v: Json, name: String) -> Bool {
  return match (v) {
    Object(m) => has(m, name),
    _ => false,
  };
}

// How many items an array has, how many names an object; 0 for any other value.
def Json.size(v: Json) -> Int {
  return match (v) {
    Array(xs) => len(xs),
    Object(m) => len(m),
    _ => 0,
  };
}

// The items of an array; none for any other value.
def Json.items(v: Json) -> List<Json> {
  var none: List<Json> = [];
  return match (v) {
    Array(xs) => xs,
    _ => none,
  };
}

// The names of an object, in their order; none for any other value.
def Json.names(v: Json) -> List<String> {
  var none: List<String> = [];
  return match (v) {
    Object(m) => keys(m),
    _ => none,
  };
}

def Json.is_null(v: Json) -> Bool {
  return match (v) {
    Null => true,
    _ => false,
  };
}

def Json.as_bool(v: Json) -> Option<Bool> {
  return match (v) {
    Boolean(t) => Some(t),
    _ => None,
  };
}

// An `Int`, or a `Float` that is a whole number an Int holds.
def Json.as_int(v: Json) -> Option<Int> {
  return match (v) {
    Integer(i) => Some(i),
    Number(x) if x >= -9223372036854775808.0 && x < 9223372036854775808.0 && float(int(x)) == x => Some(int(x)),
    _ => None,
  };
}

// A `Float`, or an `Int` as a Float.
def Json.as_float(v: Json) -> Option<Float> {
  return match (v) {
    Number(x) => Some(x),
    Integer(i) => Some(float(i)),
    _ => None,
  };
}

def Json.as_text(v: Json) -> Option<String> {
  return match (v) {
    Text(s) => Some(s),
    _ => None,
  };
}
)synaptic";

const char kGrammar[] = R"synaptic(// std:grammar - text read by a grammar learned from a treebank.
//
// A treebank is sentences that people have read: each word with its lemma, its part of speech
// and the relation that joins it to the word it depends on, in CoNLL-U (universaldependencies.org).
// `grammar_learn(treebank, text)` learns from it how to read text: where words and sentences
// begin, each word's part of speech, lemma and features, and the relation from each word to its
// head. From the plain text it learns groups of words first: words used alike, by the words seen
// around them, so that a word the treebank does not have is read like the words it is used like
// ("" learns none). The grammar is bytes, the same bytes from the same treebank and text on
// every machine, so a program learns it once, stores it, and loads it when it runs.
//
// `grammar_load(name, grammar)` gives a name its grammar for the rest of the program;
// `sentences` reads text with it. Reading is a function of the name and the text, so it may run
// in `par_collect`. Nothing in the text is kept by the grammar.
//
// A word as the grammar read it. `form` is the word as written, `lemma` its base form, `upos`
// its part of speech (the universal tags: NOUN, VERB, PROPN, ...), `xpos` the treebank's own
// tag, `feats` its features ("Number=Plur|Person=3"), `head` the number of the word it depends
// on in its sentence (1 the first; 0 for the root) and `rel` the relation it has to that word
// (nsubj, obj, appos, conj, ...: the relations the treebank uses, which `grammar_relations`
// lists). `start` and `end` are where it is in the text, in bytes; words written as one token
// ("don't": "do", "n't") share the token's. `group` is the word's group: bit l is the side of
// split l it went to (the first split in bit 0), so words whose first bits are the same are
// used alike; -1 for a word the grammar learned no group for.
struct Word {
  form: String,
  lemma: String,
  upos: String,
  xpos: String,
  feats: String,
  head: Int,
  rel: String,
  start: Int,
  end: Int,
  group: Int,
}

// A sentence: where it is in the text, in bytes, and its words.
struct Sentence {
  start: Int,
  end: Int,
  words: List<Word>,
}

// How well a grammar reads a treebank's sentences: the share of words given the right part of
// speech, treebank tag and lemma; the share given the right head (`uas`) and the right head
// and relation (`las`); and how well the words and sentences found in the treebank's text
// match its own (the F1 score).
struct Scores {
  words: Int,
  upos: Float,
  xpos: Float,
  lemma: Float,
  uas: Float,
  las: Float,
  tokens: Float,
  sentences: Float,
}

// The sentences of `text`, read by the grammar loaded under `name`.
def sentences(name: String, text: String) -> Result<List<Sentence>, String> {
  let packed = try grammar_read(name, text);
  let sentences: List<Sentence> = try unpack(packed);
  return Ok(sentences);
}

// How well the grammar loaded under `name` reads the sentences of `treebank` (CoNLL-U).
def scores(name: String, treebank: String) -> Result<Scores, String> {
  let packed = try grammar_scores(name, treebank);
  let s: Scores = try unpack(packed);
  return Ok(s);
}
)synaptic";

// std:links is longer than the 65,536 bytes a C++ compiler must take in one string literal, so it is
// written in pieces, cut at line ends, and joined once.
const char kFiles[] = R"synaptic(// std:files - whole files, parts of files, and files kept once, each under its SHA-256.
//
// A file written here is whole or not there: it is written beside its place, forced to the
// device and moved there. A `Shelf` keeps files that never change: each is called by the
// SHA-256 of its bytes, so the same bytes are kept once, however many programs put them there
// at the same time, and what is read back is checked against its name.
private import "std:hash" as hash;
private import "std:list" as list;
private import "std:text" as txt;

// The bytes of a file, read a mebibyte at a time.
def read_file(path: String) -> Result<Bytes, String> with io {
  let f = try open(path);
  var out: Bytes = [];
  while (true) {
    let some = try read(f, 1 << 20);
    if (len(some) == 0) {
      break;
    }
    out = match (len(out) == 0) {
      true => some,
      false => list.concat(out, some),
    };
  }
  try close(f);
  return Ok(out);
}

// `count` bytes of a file from byte `at` on; an error when it ends before them.
def read_part(path: String, at: Int, count: Int) -> Result<Bytes, String> with io {
  let f = try open(path);
  try seek(f, at);
  var out: Bytes = [];
  while (len(out) < count) {
    let some = try read(f, count - len(out));
    if (len(some) == 0) {
      return Err(path + ": ends " + str(count - len(out)) + " bytes early");
    }
    out = match (len(out) == 0) {
      true => some,
      false => list.concat(out, some),
    };
  }
  try close(f);
  return Ok(out);
}

// A file of these bytes at `path`, in place of what was there: written beside it, forced to
// the device and moved over it, so that who reads it finds the one or the other whole.
def write_file(path: String, data: Bytes) -> Result<Unit, String> with io {
  let part = path + ".part";
  let f = try create(part);
  try write(f, data);
  try sync(f);
  try close(f);
  return rename_file(part, path);
}

// Bytes added at the end of a file, which is made when it is not there.
def add_to_file(path: String, data: Bytes) -> Result<Unit, String> with io {
  let f = try open_append(path);
  try write(f, data);
  return close(f);
}

// The SHA-256 of a file, read a mebibyte at a time.
def file_sha256(path: String) -> Result<Bytes, String> with io {
  var sha = hash.Sha256.start();
  let f = try open(path);
  while (true) {
    let some = try read(f, 1 << 20);
    if (len(some) == 0) {
      break;
    }
    sha.add(some);
  }
  try close(f);
  return Ok(sha.finish());
}

// Files kept in a directory, each called by the SHA-256 of its bytes in hexadecimal and
// `ending`. With `spread`, those whose names start with the same two digits are in a directory
// of their own, called so, for shelves of many files.
struct Shelf {
  dir: String,
  ending: String,
  spread: Bool,
}

// The directory a file of this SHA-256 is in.
private def Shelf.place(s: Shelf, digest: Bytes) -> String {
  return match (s.spread) {
    true => s.dir + "/" + slice(hash.hex(digest), 0, 2),
    false => s.dir,
  };
}

def Shelf.path(s: Shelf, digest: Bytes) -> String {
  return s.place(digest) + "/" + hash.hex(digest) + s.ending;
}

def Shelf.holds(s: Shelf, digest: Bytes) -> Bool with io {
  return file_exists(s.path(digest));
}

// These bytes on the shelf, written when they are not there yet; what is given back is their
// SHA-256.
def Shelf.put(s: Shelf, data: Bytes) -> Result<Bytes, String> with io {
  let digest = hash.sha256(data);
  if (!s.holds(digest)) {
    try make_dir(s.place(digest));
    try write_file(s.path(digest), data);
  }
  return Ok(digest);
}

// The file at `path`, written to its end, moved onto the shelf; what is given back is its
// SHA-256.
def Shelf.put_file(s: Shelf, path: String) -> Result<Bytes, String> with io {
  let digest = try file_sha256(path);
  if (s.holds(digest)) {
    try remove_file(path);
  } else {
    try make_dir(s.place(digest));
    try rename_file(path, s.path(digest));
  }
  return Ok(digest);
}

// The bytes whose SHA-256 this is; an error when they are not there, or not those any more.
def Shelf.get(s: Shelf, digest: Bytes) -> Result<Bytes, String> with io {
  let path = s.path(digest);
  if (!file_exists(path)) {
    return Err("no file " + path);
  }
  let data = try read_file(path);
  let its = hash.sha256(data);
  if (its != digest) {
    return Err(path + ": its bytes are not those its name says: their SHA-256 is " + hash.hex(its));
  }
  return Ok(data);
}

// The SHA-256 of every file on the shelf, in their order.
def Shelf.all(s: Shelf) -> Result<List<Bytes>, String> with io {
  var out: List<Bytes> = [];
  if (!is_dir(s.dir)) {
    return Ok(out);
  }
  var dirs = [s.dir];
  if (s.spread) {
    dirs = list.collect(list.keep(try list_dir(s.dir), fn(n: String) => len(n) == 2), fn(n: String) => s.dir + "/" + n);
  }
  for dir in dirs {
    for name in try list_dir(dir) {
      if (len(name) == 64 + len(s.ending) && txt.ends_with(name, s.ending)) {
        match (named_digest(name)) {
          Some(digest) => {
            out.append(digest);
          }
          None => {
          }
        }
      }
    }
  }
  return Ok(out);
}

// The 32 bytes a name starts with in hexadecimal.
private def named_digest(name: String) -> Option<Bytes> {
  let digits = bytes(name);
  var out: Bytes = [];
  for i in 0 .. 32 {
    var value = 0;
    for k in 0 .. 2 {
      let c = int(digits[2 * i + k]);
      if (c >= 48 && c <= 57) {
        value = value * 16 + c - 48;
      } else if (c >= 97 && c <= 102) {
        value = value * 16 + c - 87;
      } else {
        return None;
      }
    }
    out.append(u8(value));
  }
  return Some(out);
}
)synaptic";
const char kIndex[] = R"synaptic(// std:index - an index kept in files: which of many things have a key.
//
// An index is a file that is written once and only read after. It lists things, each a record of as many bytes as the program
// says, and entries in the order of their keys: a key, the number of a thing that has it, and what the program marks of the
// two. A key is a number below 2^48, such as a part of a hash; entries lie in pages of PAGE entries, as the steps from key to
// key, so that n entries whose keys are spread over 2^b take about b - log2(n) + 2 bits each besides the thing and the mark.
// What a key has is found by a few reads, however large the file is.
//
// More things are indexed by more files, and files are merged into one (merge_indexes) a page of each at a time, so that an
// index of any size is built in the memory of a few pages.
//
//   file    "CFINDEX", a format byte (1), the things' records, each with its CRC-32 after it, the pages, the table, the foot
//   page    bits, the lowest of a byte first: the entries (16), the bits k of a step's lower part (6); then of each entry its
//           step from the key before (from the table's for the first): its bits above k as that many ones and a zero, its k
//           lower bits; its thing; its mark. Then CRC-32 (4 bytes, low byte first)
//   table   for each page its first key (6 bytes), where it starts (8) and the CRC-32 of the two
//   foot    how many things, bytes in each, entries, pages, where the table starts, bits of a thing and of a mark (8 bytes
//           each) and their CRC-32
private import "std:files" as files;
private import "std:hash" as hash;
private import "std:list" as list;

private const INDEX_WORD: String = "CFINDEX";
private const PAGE = 2048;
private const FOOT = 60;
private const TABLE_ROW = 18;

// That a thing has a key, and what is marked of it there.
struct IndexEntry {
  key: Int,
  thing: Int,
  mark: Int,
}

// An index file: where it is, and what its foot says (`table` is where the table starts). Each read opens it anew, so any number of
// them may be read at once.
struct Index {
  path: String,
  things: Int,
  width: Int,
  entries: Int,
  pages: Int,
  table: Int,
  thing_bits: Int,
  mark_bits: Int,
}

// ---------------------------------------------------------------- bits
// Numbers of any width, one after another: `held` is the bits not written yet, or read and not given yet, `count` how many they are,
// and `at`, when reading, the bytes taken.
private struct BitRun {
  data: Bytes,
  held: U64,
  count: Int,
  at: Int,
}

private def BitRun.put(inout b: BitRun, value: Int, bits: Int) {
  b.held = b.held | u64(value) << b.count;
  b.count += bits;
  while (b.count >= 8) {
    b.data.append(u8(b.held & 0xff));
    b.held = b.held >> 8;
    b.count -= 8;
  }
}

private def BitRun.take(inout b: BitRun, bits: Int) -> Int {
  while (b.count < bits) {
    b.held = b.held | match (b.at < len(b.data)) {
      true => u64(b.data[b.at]),
      false => u64(0),
    } << b.count;
    b.at += 1;
    b.count += 8;
  }
  let out = int(b.held & (u64(1) << bits) - 1);
  b.held = b.held >> bits;
  b.count -= bits;
  return out;
}

// How many ones come before the next zero, which is passed too.
private def BitRun.ones(inout b: BitRun) -> Int {
  var out = 0;
  while (true) {
    let bit = b.take(1);
    if (bit == 0) {
      return out;
    }
    out += 1;
  }
  return out;
}

// How many bits the numbers below `count` take.
private def bits_for(count: Int) -> Int {
  var bits = 0;
  while (1 << bits < count) {
    bits += 1;
  }
  return bits;
}

private def number_bytes(value: Int, count: Int) -> Bytes {
  var out: Bytes = [];
  for i in 0 .. count {
    out.append(u8(value >> 8 * i & 0xff));
  }
  return out;
}

private def number_at(data: Bytes, at: Int, count: Int) -> Int {
  var out = 0;
  for i in 0 .. count {
    out = out | int(data[at + i]) << 8 * i;
  }
  return out;
}

// ---------------------------------------------------------------- writing
// An index being written, its entries given in order. The table waits in a file of its own.
struct IndexWriter {
  index: Index,
  at: Int,
  page: List<IndexEntry>,
}

def start_index(path: String, things: Int, width: Int, mark_bits: Int) -> Result<IndexWriter, String> with io {
  let out = try create(path);
  try write(out, list.concat(bytes(INDEX_WORD), [u8(1)]));
  try close(out);
  try close(try create(path + TABLE));
  return Ok(IndexWriter(Index(path, things, width, 0, 0, 0, bits_for(things), mark_bits), len(INDEX_WORD) + 1, []));
}

// The file the table waits in is called as the index, with this at its end.
private const TABLE: String = ".table";

// The records of the things, one after another and some at a time, all of them before the
// first entry.
def IndexWriter.things(inout w: IndexWriter, records: Bytes) -> Result<Unit, String> with io {
  var out: Bytes = [];
  for i in 0 .. len(records) / max(1, w.index.width) {
    out = list.concat(out, checked(slice(records, i * w.index.width, (i + 1) * w.index.width)));
  }
  w.at += len(out);
  return files.add_to_file(w.index.path, out);
}

// Some bytes and their CRC-32, low byte first.
private def checked(data: Bytes) -> Bytes {
  return list.concat(data, number_bytes(int(hash.crc32(data)), 4));
}

// Whether bytes end with the CRC-32 of those before it.
private def is_checked(data: Bytes) -> Bool {
  let n = len(data) - 4;
  return n >= 0 && int(hash.crc32(slice(data, 0, n))) == number_at(data, n, 4);
}

def IndexWriter.add(inout w: IndexWriter, e: IndexEntry) -> Result<Unit, String> with io {
  w.page.append(e);
  if (len(w.page) == PAGE) {
    return w.end_page();
  }
  return Ok();
}

private def IndexWriter.end_page(inout w: IndexWriter) -> Result<Unit, String> with io {
  let n = len(w.page);
  if (n == 0) {
    return Ok();
  }
  let first = w.page[0].key;
  var k = 0;
  while (n << k + 1 <= w.page[n - 1].key - first) {
    k += 1;
  }
  var b = BitRun([], 0, 0, 0);
  b.put(n, 16);
  b.put(k, 6);
  var before = first;
  for e in w.page {
    let step = e.key - before;
    if (step < 0 || e.thing < 0 || e.thing >= w.index.things || e.mark >> w.index.mark_bits != 0) {
      return Err("an index takes entries in the order of their keys, of things it lists");
    }
    for i in 0 .. step >> k {
      b.put(1, 1);
    }
    b.put(0, 1);
    b.put(step & (1 << k) - 1, k);
    b.put(e.thing, w.index.thing_bits);
    b.put(e.mark, w.index.mark_bits);
    before = e.key;
  }
  b.put(0, 7);
  // the last byte filled
  let page = checked(b.data);
  try files.add_to_file(w.index.path, page);
  try files.add_to_file(w.index.path + TABLE, checked(list.concat(number_bytes(first, 6), number_bytes(w.at, 8))));
  w.at += len(page);
  w.index.entries += n;
  w.index.pages += 1;
  w.page = [];
  return Ok();
}

// The end of the entries: the file is whole, and on the device.
def IndexWriter.finish(inout w: IndexWriter) -> Result<Unit, String> with io {
  try w.end_page();
  let out = try open_append(w.index.path);
  let table = try open(w.index.path + TABLE);
  while (true) {
    let some = try read(table, 1 << 20);
    if (len(some) == 0) {
      break;
    }
    try write(out, some);
  }
  try close(table);
  try remove_file(w.index.path + TABLE);
  let counts: List<Int> = [w.index.things, w.index.width, w.index.entries, w.index.pages, w.at, w.index.thing_bits, w.index.mark_bits];
  var foot: Bytes = [];
  for x in counts {
    foot = list.concat(foot, number_bytes(x, 8));
  }
  try write(out, checked(foot));
  try sync(out);
  return close(out);
}

// An index of `things`, each a record of the same length, by entries in any order.
def write_index(path: String, things: List<Bytes>, entries: List<IndexEntry>, mark_bits: Int) -> Result<Unit, String> with io {
  var w = try start_index(path, len(things), match (len(things) > 0) {
    true => len(things[0]),
    false => 0,
  }, mark_bits);
  for t in things {
    try w.things(t);
  }
  var all = entries;
  list.sort_by(inout all, fn(a: IndexEntry, b: IndexEntry) => a.key < b.key || a.key == b.key && a.thing < b.thing);
  for e in all {
    try w.add(e);
  }
  return w.finish();
}

// ---------------------------------------------------------------- reading
def open_index(path: String) -> Result<Index, String> with io {
  let size = try file_size(path);
  if (size < len(INDEX_WORD) + 1 + FOOT || try files.read_part(path, 0, len(INDEX_WORD) + 1) != list.concat(bytes(INDEX_WORD), [u8(1)])) {
    return Err(path + ": not an index file");
  }
  let foot = try files.read_part(path, size - FOOT, FOOT);
  if (!is_checked(foot)) {
    return Err(path + ": the index's foot is damaged");
  }
  let n = list.collect(list.range(0, 7), fn(i: Int) => number_at(foot, 8 * i, 8));
  return Ok(Index(path, n[0], n[1], n[2], n[3], n[4], n[5], n[6]));
}

// The records of `count` things from number `first` on.
def Index.records(x: Index, first: Int, count: Int) -> Result<Bytes, String> with io {
  let wide = x.width + 4;
  let data = try files.read_part(x.path, len(INDEX_WORD) + 1 + first * wide, count * wide);
  var out: Bytes = [];
  for i in 0 .. count {
    if (!is_checked(slice(data, i * wide, (i + 1) * wide))) {
      return Err(x.path + ": the record of thing " + str(first + i) + " is damaged");
    }
    out = list.concat(out, slice(data, i * wide, i * wide + x.width));
  }
  return Ok(out);
}

// The rows of the table from page `first` on.
private def Index.rows(x: Index, first: Int, count: Int) -> Result<Bytes, String> with io {
  let data = try files.read_part(x.path, x.table + first * TABLE_ROW, count * TABLE_ROW);
  for i in 0 .. count {
    if (!is_checked(slice(data, i * TABLE_ROW, (i + 1) * TABLE_ROW))) {
      return Err(x.path + ": the index's table is damaged");
    }
  }
  return Ok(data);
}

// The entries of a page.
private def Index.page(x: Index, n: Int) -> Result<List<IndexEntry>, String> with io {
  let both = n + 1 < x.pages;
  let rows = try x.rows(n, match (both) {
    true => 2,
    false => 1,
  });
  let at = number_at(rows, 6, 8);
  let end = match (both) {
    true => number_at(rows, TABLE_ROW + 6, 8),
    false => x.table,
  };
  if (end - at < 8 || end > x.table) {
    return Err(x.path + ": the index's table is damaged");
  }
  let data = try files.read_part(x.path, at, end - at);
  let body = slice(data, 0, len(data) - 4);
  if (!is_checked(data)) {
    return Err(x.path + ": page " + str(n) + " is damaged");
  }
  var b = BitRun(body, 0, 0, 0);
  let count = b.take(16);
  let k = b.take(6);
  var key = number_at(rows, 0, 6);
  var out: List<IndexEntry> = [];
  for i in 0 .. count {
    let step = b.ones();
    let low = b.take(k);
    key += (step << k) + low;
    let thing = b.take(x.thing_bits);
    let mark = b.take(x.mark_bits);
    out.append(IndexEntry(key, thing, mark));
  }
  return Ok(out);
}

// The things that have a key, in their order, `most` of them at most.
def Index.having(x: Index, key: Int, most: Int) -> Result<List<IndexEntry>, String> with io {
  // the first page that may hold it: the last that starts below it
  var lo = 0;
  var hi = x.pages;
  while (lo < hi) {
    let mid = (lo + hi) / 2;
    if (number_at(try x.rows(mid, 1), 0, 6) < key) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  var n = max(0, lo - 1);
  var out: List<IndexEntry> = [];
  while (n < x.pages && len(out) < most) {
    for e in try x.page(n) {
      if (e.key > key) {
        return Ok(out);
      }
      if (e.key == key && len(out) < most) {
        out.append(e);
      }
    }
    n += 1;
  }
  return Ok(out);
}

// ---------------------------------------------------------------- merging
// One of the files being merged: the page it stands in, and what its things' numbers are more in the new file.
private struct MergedIndex {
  index: Index,
  next: Int,
  page: List<IndexEntry>,
  at: Int,
  more: Int,
}

// Several indexes as one, in a new file at `to`: the things of the first, then those of the second, and so on. Of each a page is
// held at a time.
def merge_indexes(from: List<String>, to: String) -> Result<Unit, String> with io {
  var parts: List<MergedIndex> = [];
  var things = 0;
  var width = 0;
  var mark_bits = 0;
  for path in from {
    let x = try open_index(path);
    if (width != 0 && x.width != width) {
      return Err(path + ": its things' records are " + str(x.width) + " bytes long, not " + str(width));
    }
    width = x.width;
    mark_bits = max(mark_bits, x.mark_bits);
    parts.append(MergedIndex(x, 0, [], 0, things));
    things += x.things;
  }
  var w = try start_index(to, things, width, mark_bits);
  for part in parts {
    var at = 0;
    while (at < part.index.things) {
      let count = min(256, part.index.things - at);
      try w.things(try part.index.records(at, count));
      at += count;
    }
  }
  while (true) {
    var least = -1;
    for i in 0 .. len(parts) {
      if (parts[i].at == len(parts[i].page) && parts[i].next < parts[i].index.pages) {
        parts[i].page = try parts[i].index.page(parts[i].next);
        parts[i].next += 1;
        parts[i].at = 0;
      }
      if (parts[i].at < len(parts[i].page) && (least < 0 || parts[i].page[parts[i].at].key < parts[least].page[parts[least].at].key)) {
        least = i;
      }
    }
    if (least < 0) {
      break;
    }
    let e = parts[least].page[parts[least].at];
    parts[least].at += 1;
    try w.add(IndexEntry(e.key, e.thing + parts[least].more, e.mark));
  }
  return w.finish();
}
)synaptic";

}  // namespace

const std::vector<LibraryModule>& library_modules() {
  static const std::vector<LibraryModule> modules = [] {
    std::vector<LibraryModule> all = {
        {"std:list", kList},
        {"std:text", kText},
        {"std:map", kMap},
        {"std:num", kNum},
        {"std:time", kTime},
        {"std:hash", kHash},
        {"std:set", kSet},
        {"std:sign", kSign},
        {"std:deflate", kDeflate},
        {"std:json", kJson},
        {"std:grammar", kGrammar},
        {"std:links", links_source()},
        {"std:files", kFiles},
        {"std:index", kIndex},
    };
    all.insert(all.end(), reading_modules().begin(), reading_modules().end());
    return all;
  }();
  return modules;
}

int library_index(std::string_view name) {
  const std::vector<LibraryModule>& modules = library_modules();
  for (std::size_t k = 0; k < modules.size(); ++k) {
    if (modules[k].name == name) return static_cast<int>(k);
  }
  return -1;
}

bool is_part(std::string_view name) { return name.find('.') != std::string_view::npos; }

}  // namespace synaptic
