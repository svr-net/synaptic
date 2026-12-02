// The owner's rule on method, checked mechanically (CLAUDE.md: "No LLM or machine-learning methods ... No external
// model, embedding, tokenizer or weights"; "Elliptic CGA only"; the rule on maths: all of it in svr-net/compute). The
// same check in compute, synaptic and store (tests/test_policy.cpp, store's test/test_policy.cpp); the check on maths
// (5) is synaptic's: compute is where the maths lives.
//
//   test_policy SOURCE_DIR [BINARY...]
//
// Over every source file of the repository (C++, Rust, JavaScript, shell, Python, CMake, TOML), its comments taken
// out -- a comment may say what is not done ("no softmax, no loss") -- it fails on:
//   1. a machine-learning method by name: softmax, sigmoid, logsumexp, cross-entropy, backpropagation, gradient
//      descent, learning rate, optimizers (Adam, RMSProp), minibatches, dropout, activation functions, normalization
//      layers, negative sampling;
//   2. a model, an embedding, a tokenizer or an ML runtime by name: word2vec, GloVe vectors, fastText, BERT, GPT,
//      LLaMA, Ollama, vLLM, GGML/GGUF, ONNX, TensorFlow, PyTorch, Keras, JAX, Hugging Face, sentence-transformers,
//      SentencePiece, tiktoken -- and hosted inference (OpenAI, Anthropic, Google's, Cohere, Mistral endpoints);
//   3. a file of model weights anywhere in the tree (.onnx, .pt, .pth, .safetensors, .gguf, .ggml, .tflite, .h5,
//      .ckpt, .npy, .npz);
//   4. randomness in production code -- a sampled rival, a stochastic step: std::random_device, a Mersenne twister,
//      rand(), a random distribution or shuffle, Math.random -- anywhere but tests, where a fixed seed makes data;
//   5. maths outside svr-net/compute (the owner: all maths lives there, as fused kernels) -- a trigonometric, root,
//      exponential or absolute-value function called anywhere, code or tests (std::cos, std::sqrt, std::exp, std::fabs,
//      Math.sqrt, ...): synaptic calls compute's kernels, and its tests compare by compute's check.hpp;
//   6. (with BINARY...) a built program linked against an ML runtime (ldd: libtorch, onnxruntime, tensorflow,
//      ggml, llama, openblas-free names of the same).
// Two things named are not used, and are not findings: a term the same clause negates ("no softmax, no loss", "never
// downloaded") -- the rule stated, as the site's pages and the code's messages state it; and the dataset server the
// golden sets' text is fetched from (datasets-server.huggingface.co, huggingface.co/datasets: test input, text only,
// never a model).
// Each finding is printed with its file and line; the test passes only where there are none.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;

namespace {

int findings = 0;
void found(const std::string& where, const std::string& what) {
  std::printf("POLICY %s: %s\n", where.c_str(), what.c_str());
  ++findings;
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// The kind of a source file by its name: how its comments are written. 0: not a source file.
enum Kind { None, CLike, Hash };
Kind kindOf(const fs::path& p) {
  const std::string e = lower(p.extension().string()), n = p.filename().string();
  if (e == ".hpp" || e == ".cpp" || e == ".h" || e == ".cc" || e == ".c" || e == ".rs" || e == ".js" || e == ".mjs" || e == ".cjs" ||
      e == ".wgsl")
    return CLike;
  if (e == ".sh" || e == ".py" || e == ".toml" || e == ".cmake" || n == "CMakeLists.txt" || n == "Dockerfile") return Hash;
  return None;
}

// A file's text with its comments blanked (each comment's characters made spaces, newlines kept, so lines stay
// lines). Strings and raw strings are kept as they are: what a program says it says.
std::string uncommented(const std::string& t, Kind k) {
  std::string out = t;
  std::size_t i = 0;
  const auto blank = [&](std::size_t from, std::size_t to) {
    for (std::size_t j = from; j < to && j < out.size(); ++j)
      if (out[j] != '\n') out[j] = ' ';
  };
  while (i < t.size()) {
    const char c = t[i];
    if (k == CLike && c == 'R' && i + 2 < t.size() && t[i + 1] == '"') {   // a C++ raw string: R"delim( ... )delim"
      const std::size_t open = t.find('(', i + 2);
      if (open != std::string::npos && open - i < 20) {
        const std::string close = ")" + t.substr(i + 2, open - i - 2) + "\"";
        const std::size_t end = t.find(close, open);
        i = end == std::string::npos ? t.size() : end + close.size();
        continue;
      }
    }
    if (c == '"' || c == '\'' || (c == '`' && k == CLike)) {   // a string: skipped whole
      std::size_t j = i + 1;
      while (j < t.size() && t[j] != c && t[j] != '\n') j += t[j] == '\\' ? 2 : 1;
      i = j + 1;
      continue;
    }
    if (k == CLike && c == '/' && i + 1 < t.size() && t[i + 1] == '/') {
      const std::size_t e = t.find('\n', i);
      blank(i, e == std::string::npos ? t.size() : e);
      i = e == std::string::npos ? t.size() : e;
      continue;
    }
    if (k == CLike && c == '/' && i + 1 < t.size() && t[i + 1] == '*') {
      const std::size_t e = t.find("*/", i + 2);
      blank(i, e == std::string::npos ? t.size() : e + 2);
      i = e == std::string::npos ? t.size() : e + 2;
      continue;
    }
    if (k == Hash && c == '#' && !(i + 1 < t.size() && t[i + 1] == '!')) {
      const std::size_t e = t.find('\n', i);
      blank(i, e == std::string::npos ? t.size() : e);
      i = e == std::string::npos ? t.size() : e;
      continue;
    }
    ++i;
  }
  return out;
}

struct Rule {
  const char* what;
  std::regex re;
  bool productionOnly;   // only outside tests (randomness: tests make data with a fixed seed)
};
std::vector<Rule> rules() {
  const auto icase = std::regex::ECMAScript | std::regex::icase;
  const auto word = [&](const char* alternatives) { return std::regex(std::string("(^|[^A-Za-z0-9_])(") + alternatives + ")($|[^A-Za-z0-9_])", icase); };
  return {
      {"a machine-learning method",
       word("softmax|log_?softmax|sigmoid|logsumexp|cross[-_ ]?entropy|log[-_]?loss|backprop(agation)?|gradient[-_ ]?descent|sgd|"
            "learning[-_ ]?rate|lr[-_]?schedule|adamw?|rmsprop|adagrad|mini[-_]?batch(es)?|dropout|relu|gelu|swish|layer[-_]?norm|"
            "batch[-_]?norm|negative[-_ ]?sampling|perceptron|neural[-_ ]?net(work)?s?|backward\\(\\)"),
       false},
      {"a model, embedding, tokenizer or ML runtime",
       word("word2vec|doc2vec|glove[-_.]?(6b|42b|840b|vectors?)|fasttext|bert|roberta|distilbert|gpt[-_]?[0-9a-z]*|llama|ollama|vllm|"
            "ggml|gguf|onnx(runtime)?|tensorflow|tflite|pytorch|libtorch|torch|keras|jax|huggingface|hf[-_]?hub|"
            "sentence[-_]?transformers?|sentencepiece|tiktoken|minilm|mpnet|e5[-_](small|base|large)|bge[-_](small|base|large)"),
       false},
      {"hosted inference", std::regex("(api\\.openai\\.com|openai|api\\.anthropic\\.com|generativelanguage\\.googleapis|"
                                      "api\\.cohere|api\\.mistral|inference\\.huggingface|api-inference)", icase),
       false},
      {"randomness in production code",
       std::regex("(std::random_device|random_device|mt19937|minstd_rand|ranlux|default_random_engine|[^A-Za-z0-9_.]s?rand\\s*\\(|"
                  "_distribution\\s*[<(]|std::shuffle|random_shuffle|Math\\.random|crypto\\.getRandomValues|random\\.random|np\\.random)"),
       true},
      {"maths outside svr-net/compute",
       std::regex("(std::(sqrt|cbrt|cos|sin|tan|acos|asin|atan2?|cosh|sinh|tanh|exp2?|expm1|log|log1p|log2|log10|pow|hypot|fabs|abs|fma|ldexp)|"
                  "Math\\.(sqrt|cbrt|cos|sin|tan|acos|asin|atan2?|exp|log|pow|hypot|abs))\\s*\\("),
       false},
  };
}

// Whether the clause before position `at` of `line` negates what follows: "no", "not", "never", "without", "nothing"
// since the clause began (a '.', ';', ':' after which a new statement may begin is not a clause's end: the rule's own
// lists run "no training of any kind: no softmax, no loss").
bool negated(const std::string& line, std::size_t at) {
  std::size_t from = line.find_last_of(".!?", at == 0 ? 0 : at - 1);
  from = from == std::string::npos ? 0 : from + 1;
  static const std::regex neg("(^|[^A-Za-z])(no|not|never|without|nothing|nor)([^A-Za-z]|$)", std::regex::icase);
  const std::string before = line.substr(from, at - from);
  return std::regex_search(before, neg);
}
// The golden sets' text, fetched for tests: a dataset server, not a model.
bool datasetText(const std::string& line) {
  return line.find("datasets-server.huggingface.co") != std::string::npos || line.find("huggingface.co/datasets") != std::string::npos;
}

bool skippedDir(const std::string& name) {
  return name == ".git" || name == "node_modules" || name == "data" || name == "target" || name.rfind("build", 0) == 0 ||
         name.rfind("bcov", 0) == 0 || name == "Testing" || name == "CMakeFiles";
}
bool testPath(const fs::path& rel) {
  for (const auto& part : rel)
    if (part == "tests" || part == "test") return true;
  return false;
}

// Every source file under `root` scanned, and each binary's links: the findings, each printed.
int scan(const fs::path& rootIn, const std::vector<std::string>& binaries) {
  findings = 0;
  const fs::path root = fs::canonical(rootIn);
  const std::vector<Rule> R = rules();
  const std::array<const char*, 11> weights = {".onnx", ".pt", ".pth", ".safetensors", ".gguf", ".ggml", ".tflite", ".h5", ".ckpt", ".npy", ".npz"};
  std::size_t scanned = 0;
  for (auto it = fs::recursive_directory_iterator(root); it != fs::recursive_directory_iterator(); ++it) {
    const fs::path p = it->path();
    if (it->is_directory()) {
      if (skippedDir(p.filename().string())) it.disable_recursion_pending();
      continue;
    }
    if (!it->is_regular_file()) continue;
    const fs::path rel = fs::relative(p, root);
    const std::string ext = lower(p.extension().string());
    if (std::find(weights.begin(), weights.end(), ext) != weights.end()) found(rel.string(), "a file of model weights (" + ext + ")");
    const Kind k = kindOf(p);
    if (k == None || p.filename() == "test_policy.cpp" || p.filename() == "policy.mjs" || p.filename() == "check-no-external-models.sh") continue;
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string code = uncommented(ss.str(), k);
    ++scanned;
    const bool test = testPath(rel);
    std::istringstream lines(code);
    std::size_t n = 0;
    for (std::string line; std::getline(lines, line);) {
      ++n;
      for (const Rule& r : R) {
        if (r.productionOnly && test) continue;
        for (auto m = std::sregex_iterator(line.begin(), line.end(), r.re); m != std::sregex_iterator(); ++m) {
          if (!r.productionOnly && (negated(line, std::size_t(m->position(0))) || datasetText(line))) continue;
          found(rel.string() + ":" + std::to_string(n), std::string(r.what) + ": \"" + m->str(0) + "\"");
        }
      }
    }
  }
  // the built programs: no ML runtime linked in
  const std::regex runtime("(libtorch|libc10|onnxruntime|tensorflow|libtflite|libggml|libllama|libopenvino|libcudnn|libtriton)",
                           std::regex::icase);
  for (const std::string& b : binaries) {
    const std::string cmd = "ldd '" + b + "' 2>/dev/null";
    std::unique_ptr<FILE, int (*)(FILE*)> pipe(popen(cmd.c_str(), "r"), pclose);
    if (!pipe) continue;
    std::array<char, 512> buf{};
    while (fgets(buf.data(), int(buf.size()), pipe.get())) {
      const std::string line(buf.data());
      if (std::smatch m; std::regex_search(line, m, runtime)) found(b, "linked against an ML runtime: " + m.str(0));
    }
  }
  std::printf("policy: %zu source files scanned under %s, %d finding(s)\n", scanned, root.string().c_str(), findings);
  return findings;
}

// The check checked: a tree with one breach of each kind planted -- each must be found -- and the same tree with each
// only negated in prose, or confined to a test -- none may be.
bool selfTest() {
  const fs::path t = fs::temp_directory_path() / ("synaptic-policy-" + std::to_string(::getpid()));
  fs::remove_all(t);
  fs::create_directories(t / "src"), fs::create_directories(t / "tests");
  const auto write = [](const fs::path& p, const std::string& s) { std::ofstream(p) << s; };
  write(t / "src" / "bad.cpp",
        "float f(float x) { return softmax(x); }\n"          // a method
        "auto z = torch::zeros(3);\n"                         // a runtime
        "const char* u = \"https://api.openai.com/v1\";\n"  // hosted inference
        "std::mt19937 g(1);\n"                                // randomness in production
        "double lr = learning_rate * 2;\n"                   // a method
        "double c = std::cos(0.5);\n");                      // maths outside compute
  write(t / "src" / "run.sh", "#!/bin/sh\npip install sentencepiece\n");
  write(t / "model.gguf", "");
  bool ok = scan(t, {}) == 8;
  fs::remove_all(t), fs::create_directories(t / "src"), fs::create_directories(t / "tests");
  write(t / "src" / "good.cpp",
        "// no softmax, no gradient descent, no learning rate\n"
        "/* never torch, never onnx */\n"
        "const char* rule = \"No machine-learning methods: no softmax, no loss.\";\n"
        "const char* data = \"https://datasets-server.huggingface.co/rows\";\n"
        "int main() { return 0; }\n");
  write(t / "tests" / "data.cpp", "std::mt19937 rng(42);   // test data, a fixed seed\n");
  write(t / "src" / "run.sh", "#!/bin/sh\n# no tokenizer, no weights\necho ok\n");
  ok = ok && scan(t, {}) == 0;
  fs::remove_all(t);
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: test_policy SOURCE_DIR [BINARY...]\n");
    return 2;
  }
  if (!selfTest()) {
    std::printf("policy: FAIL -- the check itself does not find what it must, or finds what it must not\n");
    return 1;
  }
  std::printf("policy: the check finds every planted breach, and nothing in prose or tests\n");
  const int n = scan(argv[1], std::vector<std::string>(argv + 2, argv + argc));
  return n ? 1 : 0;
}
