# synaptic -- handover

Elliptic CGA only: every part of the language and its memory is points, caps and versors of the elliptic conformal
model, learned by compute's kernels. No LLM of any kind, no word statistics, no counts (CLAUDE.md, the owner's rule).

## Geometric learning (2026-11-12) -- read this first

The owner's rule on method (CLAUDE.md) replaced the learning. The design, the owner's decisions and the builder's own
choices are in **compute/LEARNING.md**; this branch needs compute's branch `ccr-0992b3d7-fl7e9s`.

- `backend.hpp`: one backend, compute's geometric memory (`geometric_cga.hpp`), on the CPU's fused kernels; built with
  `-DSYNAPTIC_QPU=ON` (needs cargo) learning's largest scan goes to a GPU of the machine's own (`gpuScans`). The
  backend owns the geometry; the interpreter holds names and facts. A fact's operator is its turns as said, one key;
  a program's turns in a row are one operator. `learn` is incremental (`learnMore`): a fact moves only the concepts
  of the groups it joins, and the result is bit-identical to learning everything at once.
- **No Monte Carlo simulator.** `whole` is exact: the turned cap lies inside the answer's.
- **The capsule** (`capsule-geometry-4`, `CAPS4`, `capsule/capsule.hpp`): names as labels, aliases, operators,
  definitions, compiled programs, each fact once grouped by subject, then the geometry -- qubits, and for each
  concept a head byte (wide, bits), its point packed at its own bits (2, 3, 4, 6, 8, 12, 16, or floats) and its cap's
  radius. A memory taken from a capsule reads its geometry as kept; nothing is learned again until a write.
- **Bits are adaptive**, per concept: all begin at 2; a concept is given more where a read of the packed memory
  says what the floats do not or misses its fact.
- **The bound** (`Interpreter::bounded`, `grouped`): max(64 KiB, text / 1000). The whole where it fits; else concepts
  at one point are one, their facts one fact, and as many facts as fit (what the store already answers first, then
  among the widest caps -- the builder's order, not the owner's).
- **The capsule's interpreter** (`tools/engine.cpp`): `capsule` prints a store's capsule as a synaptic program
  (`Interpreter::source`); `interpret` runs synaptic text against the capsule; `interpret --compile` prints the
  machine program (Load / Turn / Ask / Snap / Test) a line compiles to. `synaptic source --image`, `compile --image`
  do the same on an image.
- Measured: 16 of 16 tests; on the golden sets' passages 1 MB of text -> 60,776 B (2,780 facts kept; 193 of 1,302
  reads of what was read still answered); 3 MB -> 55,968 B (1,885 facts; 37 reads); 13.3 MB read in 34 s.
- **What that does not show / not done:** within the bound most of what a large text says is let go, so a large
  store answers little; the per-concept-bits refinement of a whole (unbounded) capsule is slow (102 s at 1 MB) and
  runs only where the whole fits; no GPU of its own was measured; no test where real text makes the space grow; some
  facts the language cannot write back (125 of 2,519 lines of a 1 MB capsule's program are comments); README's
  sections below on the space and backends were partly brought up to date, the rest predates this.
  Building the knowledge engine needs libgit2-dev.

Everything below is from before the geometric learning.

## Where it stands (2026-11-08)

Merged to `main` (PR #20): the review's fixes, each with a regression test that fails on the old code.

| Issue | Status | Test |
|---|---|---|
| #8 new facts not learned (the memory's step had shrunk to ~2e-7: frozen) | fixed | `test_learning` (0/20 → 20/20) |
| #9 write order kept (owner's rule) | fixed: canonical order, name-drawn starting points | `test_rule` (same image, any order) |
| #10 false "no" | fixed: denial only where denied of the subject | `test_answers` |
| #11 unsafe image | fixed: validated, transactional load; temp + rename save; format SYNI3 | `test_image` (722 broken images refused) |
| #12 idle workers spin | fixed: park on a futex | `test_actors` (2.99 s → 0.00 s idle CPU) |
| #13 definitions | fixed: compiled afresh, verb names and self-reference refused | `test_definitions` |
| #17 mid-run turn error | fixed: checked before anything runs | `test_answers` |
| #14 reasoning | improved: branching + branch and bound (true chain 3/20 → 9/20) | `test_reasoning` |
| #15 | half: no self-answers; confidence floor open (see below) | `test_answers` |
| #16 | part: few actors (275 → 7); a full ring no longer livelocks (this branch); compute's `lanes` thread churn open | `test_actors` |
| #18 | part: decimals, sanitizer CI, random state after load; open: write-side misspellings (owner's decision), compute pin, GPU float compare | |
| #19 verbs nearly direction-blind | open -- the main limit | |
| compute#83 undefined behaviour | fixed in compute PR #85 (values identical) | compute's tests |
| compute#84 heavy-tailed learning time | open | |

This branch adds: the full-ring fix (#16), the learning test split in three ctest entries, `ctest -j` in CI, this file.

**Build and test time** (4 cores): build 55 s; tests 30 s serial, 25 s with `-j4`. The one-at-a-time learning test
(~23 s) is the floor: learning time itself (compute#84) is the lever. A shared precompiled header was tried and made
the build slower (70 s: every target waits for it) -- not used.

**Deployment:** svr-net/synaptic is not one of ui's engine components (`ui/engine.sources`: compute, store, capsule).
Merging here changes svr-net/synaptic and its CLI only. Merging compute PR #85 rebuilds ui's engine within ~15 minutes
(`build-artifact.yml`), and the NAS deploys it on `scripts/deploy.sh --if-changed`; its learning is value-identical.

## What is next, in order

1. **#19, the memory's sense of direction.** Measured: learned verbs barely turn (cos(Vx, x) ≈ 0.85-0.97); learning
   pulls subject and object caps together, so `o v` lands in `s` too. In a 1,000-fact memory reversed queries answer
   the subject first at depth 0.73-0.94 -- deeper than freshly learned true facts (0.55-0.66), so **no depth floor can
   separate them** (tried and discarded). The fix is in learning: a step away -- for `s v o` whose reverse is not said,
   push `s`'s cap away from V(o) and back through the spheres (softplus of the cap's firing, as a rival is in a step).
   Design written (compute `stepAwayIn`, opt-in `away` flags to `learn`, null = learning as it is, so capsule is
   untouched); not committed. Needs: the measurement (direction and accuracy on several seeds), then the GPU kernel's
   twin (`compute/webgpu/kernels.hpp`) before synaptic's webgpu backend uses it.
2. **#15's confidence floor** -- after #19, from the same geometry: "known" as learning means it (the object's cap
   firing more than its rivals together), with a verb of many objects in mind (each object is not more than all the
   others).
3. **compute#84** -- learning's passes bounded relative to the facts; then the learning test gets faster.
4. **#16** -- compute's `lanes` on one pool shared with the actors (no threads started per call).
5. **#18** -- pin compute for the tests; compare GPU answers by name and rank, not formatted floats; write-side misspellings
   only with the owner's decision (with few names a cell is wide and would merge new names into old ones).

## The language's direction (the owner's)

**The synaptic elliptic CGA operator grammar language should be a mix of semantic and programmatic code: like ANTLR
or Microsoft's expression concept, mixed with modern programmatic functional languages such as F#.** Every construct
compiles to elliptic CGA -- concepts as points with caps, operators as versors (sphere reflections), programs as
compute's machine (Load, Turn, Ask, Snap, Test, Sample) -- never to anything statistical.

What that asks of the next steps, building on what is there:

- **Grammar rules as in ANTLR** -- named rules with alternatives, repetition and options (`clause := subject verb
  object ('@' role object)*`), compiled to operator patterns: a rule is a composition of versors, an alternative a
  choice between caps, so the grammar that reads text and the operators that answer are one thing in one space.
  `syntax.hpp` is hand-written recursive descent today; a rule language would let grammars be written in synaptic.
- **Expressions as data, as Microsoft's expression trees** -- a query is a tree that can be inspected, rewritten
  (composition simplified: `V . V^` is no turn) and compiled to the machine. `compile` already prints the program; the
  next step is the tree as a value a program can build and pass on.
- **F#-like functional code** -- `let` bindings for concepts and operators (`let cure = kill >> cause`, `>>` the
  versor product), pipelines (`penicillin |> kill |> cause`), lambdas over concepts, pattern matching on answers
  (`match penicillin |> kill with | bacteria -> ... | _ -> ...`), and query expressions (`query { for x in ? kill
  bacteria do ... }`) -- each compiled to versors and the machine's programs, with a type for each (concept, operator,
  answer, chain) inferred.
- Kept from today: facts as writes, definitions compiled into operators of their own, the simulator, the reasoning
  engine growing operators, the space growing, the owner's rule on what is kept.

**Built since** (the other session, ccr-f3ef1d72; `LANGUAGE.md`, `include/synaptic/code.hpp`, `tests/test_code.cpp`):

- **The code layer:** `let` (curried functions too), `fun`, `|>`, `>>` for operators and functions, `match`, `if`,
  lists, `map` / `filter`, and `is` (a query made a test).
- **Expressions as data:**
  - a query is a tree until it is run, compiled to one program however it was built;
  - `<@ … @>` quotations;
  - `show` / `compile` / `run` / `sample`;
  - `simplify` (normal form by laws that keep the program; `v . v^` is deliberately not cancelled, because a read goes
    through the concept between).
- **Grammar rules as in ANTLR:**
  - alternatives of words and captures, with `?` / `*` / `+`;
  - `x:concept` / `x:operator` read a word as the memory's nearest name;
  - `x:R` captures another rule's match;
  - ordered choice with backtracking;
  - actions run only for the winning match.
- **#15 for composed queries:** a query fed on no longer answers the concept it loaded. `(penicillin kill ?) cause ?`
  and `penicillin (kill . cause) ?` now answer the same.
- **The owner's rule:** the image of facts written through code is byte-identical to the image of the same facts
  written plainly.

**Not built yet:**
- type inference before running;
- `let rec`;
- rules compiled to versor patterns, the step above;
- code's reads spread over the actors.

## Working notes

- Build: `cmake -S . -B build -DCOMPUTE_DIR=../compute && cmake --build build -j && ctest --test-dir build -j`.
- The review and its tracking table: the doc "synaptic: implementation review" (claude.ai artifact).
- Every progress report states each of the owner's rules met / partly / not met, and what a result does not show.
