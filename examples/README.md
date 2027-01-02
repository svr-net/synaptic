# Examples

Each program has its output next to it (`name.expected`). `docker build --target test`
runs every one of them twice - inside the test suite and through the `synaptic` binary -
and compares.

| Program | Shows |
|---|---|
| `tour.synaptic` | a space of notes put in by name, an actor and a qubit |
| `semantic_search.synaptic` | titled documents found by a text: `nearest` against a look at everything, of those with a tag and within a distance; opposite points of an elliptic space, a `zoom` about a place, a hit as a virtual actor |
| `actors.synaptic` | lazy activation, tell and ask, a transfer between two accounts, idle passivation and reactivation from a snapshot, a supervisor that restarts a failing clerk twice and then stops it |
| `quantum.synaptic` | declared gates, calibrated durations, a Bell pair, `ctrl @` / `negctrl @` / `inv @` / `pow(k) @`, teleportation with mid-circuit measurement and classical branching, `durationof`, a box with a stretch |
| `hybrid_kernel.synaptic` | search hits re-ranked by a swap-test kernel sampled with 4,000 shots, next to the exact value |
| `noise.synaptic` | the density-matrix backend: gate depolarizing, idle decay, damping channels, readout errors |
| `effects.synaptic` | one function per effect, and a handler that narrows its effects |

`brain/` is a larger program, a brain that grows from what it is told: a neuron (an actor) for each name and a synapse for each fact. A
question's thought goes from neuron to neuron; what is told once fades, and what is told again, thought of or slept on lasts.
Where no fact answers, it learns from others of whom it was told such a thing which ways lead to it (`brain/reasoning.synaptic`): a network of its
synapses, which learns by forward differentials, and a nested Monte Carlo that adapts and says how sure it is.
`brain/brain.synaptic` is a talk with it, `brain/exam.synaptic` examines what it works out, and `brain/live.synaptic` is the library by which
[a page](https://svr-net.github.io/synaptic/brain.html) talks to it, with the facts and the answers from Meaning. The page's test
(`meaning/tests/page_test.mjs`) runs that.

`errors/` holds programs the checker rejects, each with the diagnostics it must report:

| Program | Rejected for |
|---|---|
| `errors/space_mix.synaptic` | points of two spaces used together; a position with the wrong number of coordinates |
| `errors/effect_leak.synaptic` | a pure function that routes, a routing function that measures, a handler that sends without `actor_io` |
| `errors/qubit_reuse.synaptic` | a gate on a measured qubit, a moved qubit, the same qubit twice in one gate, a qubit measured on one branch only |

Try them:

    synaptic run examples/tour.synaptic
    synaptic explain examples/semantic_search.synaptic
    synaptic check examples/errors/qubit_reuse.synaptic
    synaptic export-qasm examples/quantum.synaptic
