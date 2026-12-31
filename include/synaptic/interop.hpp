/* Synaptic - interop: a C ABI for plugins and for embedding the engine, and
 * the C++ registry behind it.
 *
 * Plugins are registered by name before a program that uses them is run:
 *
 *   metric      space S { dim: 8, metric: my_metric }      a routing dissimilarity
 *   embedding   space S { dim: 8, embedding: my_embedding } text -> vector, used by embed(S, "...")
 *   backend     quantum { backend: my_backend }            state evolution (simulator or hardware adapter)
 *
 * Built in: metrics `midpoint` and `path`, the embedding `hash`, the backends
 * `statevector` and `density`.
 *
 * Trade-offs
 *  - The registry is process-wide state: lists that only grow, changed by
 *    compare-exchange (no lock; a registered plugin is never replaced). Register
 *    plugins before engines start; a plugin function is then called from the actor
 *    that owns the space or the machine, one call at a time per actor, but
 *    two actors (two spaces) may call the same function at the same time, so
 *    a plugin must be re-entrant.
 *  - A plugin metric need not be a metric in the mathematical sense (declare
 *    it with is_metric = 0); recall is then a measured quantity, as with the
 *    built-in conformal distances.
 *  - The `hash` embedding is feature hashing of byte trigrams: deterministic
 *    and dependency-free, a stand-in for a real embedding model, not one.
 *  - A plugin backend has no snapshot and no noise channels.
 *  - WebAssembly: the C ABI is plain C (no exceptions cross it); building the
 *    library with Emscripten is an untested seam (CMake option SYNAPTIC_WASM).
 */
#ifndef SYNAPTIC_INTEROP_H
#define SYNAPTIC_INTEROP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Distance between two unit vectors of `dim` coordinates. */
typedef double (*synaptic_metric_fn)(const double* u, const double* v, size_t dim, void* user);
/* Writes `dim` coordinates for the text (need not be normalised). Returns 0 on success. */
typedef int (*synaptic_embedding_fn)(const char* text, size_t length, double* out, size_t dim, void* user);

typedef struct synaptic_backend_vtable {
  void* (*create)(void* user);
  void (*destroy)(void* state);
  size_t (*num_qubits)(void* state);
  /* Appends n qubits in |0>. */
  void (*grow)(void* state, size_t n);
  /* matrix: dim*dim complex numbers, row-major, as (re, im) pairs; dim = 2^n_targets;
   * the first target is the most significant bit of the local index. The
   * matrix acts where every control qubit has its control value (1 or 0). */
  void (*apply)(void* state, const double* matrix, size_t dim, const uint32_t* targets, size_t n_targets,
                const uint32_t* controls, const uint8_t* control_values, size_t n_controls);
  double (*prob_one)(void* state, uint32_t qubit);
  void (*collapse)(void* state, uint32_t qubit, int outcome);
  /* Optional (may be NULL): <P> of a Pauli string, paulis[i] on qubits[i]. */
  double (*expect_pauli)(void* state, const char* paulis, const uint32_t* qubits, size_t n);
} synaptic_backend_vtable;

/* Each returns 1 on success, 0 if the name is empty, reserved or already taken. */
int synaptic_register_metric(const char* name, synaptic_metric_fn fn, void* user, int is_metric);
int synaptic_register_embedding(const char* name, synaptic_embedding_fn fn, void* user);
int synaptic_register_backend(const char* name, const synaptic_backend_vtable* vtable, void* user);

/* Embedding the engine. */
typedef struct synaptic_engine synaptic_engine;
const char* synaptic_version(void);
/* threads = 0: deterministic replay mode. */
synaptic_engine* synaptic_engine_new(uint64_t seed, unsigned threads);
/* Runs one chunk of source; returns 0 on success, 1 if there were errors. */
int synaptic_engine_run(synaptic_engine* engine, const char* source);
/* Everything printed so far, one line per print. Valid until the next call on this engine. */
const char* synaptic_engine_output(synaptic_engine* engine);
/* Diagnostics of the last run, one JSON object per line. Valid until the next call on this engine. */
const char* synaptic_engine_diagnostics(synaptic_engine* engine);
void synaptic_engine_free(synaptic_engine* engine);

#ifdef __cplusplus
} /* extern "C" */

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "synaptic/geometry.hpp"
#include "synaptic/quantum.hpp"

namespace synaptic::interop {

using MetricFn = std::function<double(const Vec&, const Vec&)>;
using EmbeddingFn = std::function<Vec(std::string_view text, std::size_t dim)>;
using BackendFactory = std::function<std::unique_ptr<quantum::IQuantumBackend>()>;

/// False if the name is empty, built in or already registered.
bool register_metric(const std::string& name, MetricFn fn, bool is_metric);
bool register_embedding(const std::string& name, EmbeddingFn fn);
bool register_backend(const std::string& name, BackendFactory factory);

/// A registered plugin metric, or null.
std::shared_ptr<const IDistanceMetric> find_metric(const std::string& name);
/// `hash` or a registered embedding.
std::optional<EmbeddingFn> find_embedding(const std::string& name);
/// A new backend from a registered factory, or null.
std::unique_ptr<quantum::IQuantumBackend> make_backend(const std::string& name);

/// The built-in `hash` embedding: signed feature hashing of byte trigrams
/// (FNV-1a), ASCII letters folded to lower case. Not normalised.
Vec hash_embedding(std::string_view text, std::size_t dim);

}  // namespace synaptic::interop
#endif /* __cplusplus */

#endif /* SYNAPTIC_INTEROP_H */
