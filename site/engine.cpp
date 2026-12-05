// The synaptic engine built for a browser (WebAssembly, wasi): the chat's whole server side -- every /api/... route
// the chat page asks (site/pages/app.mjs), with the JSON the chat's server sent -- over the chat the server ran (site/chat.cpp's Chat: the same
// answers) and a store whose files the page gives it (store/src/mem_store.cpp: the store in memory, no git). The page
// is a thin wrapper (site/web): it fetches the published files, seeds them here, and passes each request through.
// What a visitor adds (an upload, an answer accepted or rejected) changes only this page's copy.
//
// Exports (a WASI reactor; strings in and out through the module's memory, each result valid until the next call):
//   syn_alloc(n) / syn_free(p)   memory for what the page passes in
//   syn_seed(path, bytes, n)     a file, before the store is opened: the store's own, or the site's ("site/...":
//                                site/knowledge.json, the questions it may suggest; site/version, the build it is)
//   syn_open()                   the store opened: {"ready":true,"nodes":N} or {"ready":false,"error":...}
//   syn_api(request)             "METHOD PATH\nBODY" -> "STATUS JSON" (a three-digit HTTP status, a space, the body)
//   syn_ingest(bytes, n, end)    a document's next chunk, raw, as the page takes it off the device: read into facts as
//                                it arrives (each cut at a paragraph's end, the rest read with the next); `end` 0 while
//                                chunks follow, 1 at the document's end, 2 where reading stops before it (the
//                                paragraph the last chunk cut let go); the store written at the end -> "STATUS JSON"
//                                ({"paragraphs":N,"more":bool})
//   syn_result_len()             the last result's length in bytes
//
// Kept in svr-net/knowledge: the store (store/src/mem_store.cpp, its GitStore) reaches GitHub through the page's host
// (the import synstore.http: the worker, which holds the visitor's token -- the engine never does). POST
// /api/knowledge/connect makes the visitor's copy from svr-net/knowledge's stores/uploads (where it holds one); POST
// /api/knowledge/publish commits the copy there as stores/uploads, fast-forward only (GitStore::publishDir).
#include "chat.cpp"

#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <utility>

#include "synstore/mem_store.hpp"   // memSeed: the store's files, given before it opens

// One thread (a browser's WebAssembly): a thread_local's destructor runs at exit, as any static's does.
extern "C" int __cxa_atexit(void (*)(void*), void*, void*);
extern "C" int __cxa_thread_atexit(void (*dtor)(void*), void* obj, void* dso) { return __cxa_atexit(dtor, obj, dso); }

namespace {
const std::string kRepo = "web";   // the store's name (no file: its files are in memory)
std::unique_ptr<Store> gStore;
std::unique_ptr<Chat> gChat;
std::string gResult, gOpenError = "the store is not open";
std::map<std::string, std::string> gSite;   // the site's files (site/...)
std::unique_ptr<synstore::Ingestor> gReading;   // a document being read in parts, until its last part
std::size_t gReadParagraphs = 0;               // the paragraphs its parts held, for the reply to its last
std::string gCarry;                            // of a document sent in raw chunks: the paragraph a chunk's end cut
// Where the visitor's copy is kept: svr-net/knowledge, its main, the directory stores/uploads.
const std::string kRemote = "https://github.com/svr-net/knowledge.git", kRemoteBranch = "main", kDir = "stores/uploads";

const char* result(std::string s) {
  gResult = std::move(s);
  return gResult.c_str();
}

// ── JSON in: the little a request body holds (an object of strings, booleans and lists of strings) ──
struct Json {
  enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
  bool b = false;
  std::string s;
  std::vector<Json> a;
  std::vector<std::pair<std::string, Json>> o;
  const Json* at(const std::string& k) const {
    for (const auto& [key, v] : o)
      if (key == k) return &v;
    return nullptr;
  }
  std::string str(const std::string& k) const {
    const Json* v = at(k);
    return v && v->kind == Str ? v->s : v && v->kind == Num ? v->s : std::string();
  }
};
struct Reader {
  const std::string& t;
  std::size_t i = 0;
  void ws() {
    while (i < t.size() && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
  }
  [[noreturn]] void bad() { throw std::runtime_error("bad JSON"); }
  void utf8(unsigned cp, std::string& out) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) out += char(0xC0 | cp >> 6), out += char(0x80 | (cp & 63));
    else if (cp < 0x10000) out += char(0xE0 | cp >> 12), out += char(0x80 | (cp >> 6 & 63)), out += char(0x80 | (cp & 63));
    else out += char(0xF0 | cp >> 18), out += char(0x80 | (cp >> 12 & 63)), out += char(0x80 | (cp >> 6 & 63)), out += char(0x80 | (cp & 63));
  }
  unsigned hex4() {
    if (i + 4 > t.size()) bad();
    const unsigned v = std::stoul(t.substr(i, 4), nullptr, 16);
    i += 4;
    return v;
  }
  std::string text() {
    if (t[i] != '"') bad();
    std::string out;
    for (++i; i < t.size() && t[i] != '"'; ++i) {
      if (t[i] != '\\') { out += t[i]; continue; }
      if (++i >= t.size()) bad();
      switch (t[i]) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          ++i;
          unsigned cp = hex4();
          if (cp >= 0xD800 && cp < 0xDC00 && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u') {
            i += 2;
            cp = 0x10000 + ((cp - 0xD800) << 10) + (hex4() - 0xDC00);
          }
          utf8(cp, out);
          --i;
          break;
        }
        default: out += t[i];
      }
    }
    if (i >= t.size()) bad();
    ++i;
    return out;
  }
  Json value() {
    ws();
    if (i >= t.size()) bad();
    Json v;
    const char c = t[i];
    if (c == '"') {
      v.kind = Json::Str, v.s = text();
    } else if (c == '[') {
      v.kind = Json::Arr, ++i, ws();
      if (i < t.size() && t[i] == ']') { ++i; return v; }
      for (;;) {
        v.a.push_back(value()), ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == ']') { ++i; break; }
        bad();
      }
    } else if (c == '{') {
      v.kind = Json::Obj, ++i, ws();
      if (i < t.size() && t[i] == '}') { ++i; return v; }
      for (;;) {
        ws();
        std::string k = text();
        ws();
        if (i >= t.size() || t[i++] != ':') bad();
        v.o.emplace_back(std::move(k), value()), ws();
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == '}') { ++i; break; }
        bad();
      }
    } else if (t.compare(i, 4, "true") == 0) {
      v.kind = Json::Bool, v.b = true, i += 4;
    } else if (t.compare(i, 5, "false") == 0) {
      v.kind = Json::Bool, i += 5;
    } else if (t.compare(i, 4, "null") == 0) {
      i += 4;
    } else {
      const std::size_t from = i;
      while (i < t.size() && std::strchr("+-0123456789.eE", t[i])) ++i;
      if (i == from) bad();
      v.kind = Json::Num, v.s = t.substr(from, i - from);
    }
    return v;
  }
};
Json parse(const std::string& t) {
  if (glue::oneLine(t).empty()) return Json{Json::Obj};
  Reader r{t};
  Json v = r.value();
  r.ws();
  if (r.i != t.size()) r.bad();
  return v;
}

// ── the store and the chat ──
std::string serveBranch() { return gStore ? gStore->serve_branch() : std::string("main"); }
// The chat's session, made again from the store as it now is (after an upload or a witness).
std::string reopen() {
  std::string err;
  gChat.reset();
  gStore = Store::open(kRepo, &err);
  if (!gStore) return gOpenError = err, "{\"ready\":false,\"error\":" + glue::jsonText(err) + "}";
  std::unique_ptr<synstore::Session> engine;
  try {
    engine = gStore->session();
  } catch (const std::exception& e) {
    gOpenError = e.what();
    return "{\"ready\":false,\"error\":" + glue::jsonText(e.what()) + "}";
  }
  gChat = std::make_unique<Chat>(std::move(engine), kRepo);
  return "{\"ready\":true,\"nodes\":" + std::to_string(gStore->parts(serveBranch())) + "}";
}

std::string reply(int status, const std::string& json) { return std::to_string(status) + " " + json; }
std::string error(int status, const std::string& what) { return reply(status, "{\"error\":" + glue::jsonText(what) + "}"); }
// {"status":"ready", ...the chat's own fields}
std::string ready(const std::string& obj) {
  return reply(200, obj.size() > 2 ? "{\"status\":\"ready\"," + obj.substr(1) : "{\"status\":\"ready\"}");
}

// The questions the chat may suggest: site/knowledge.json's "suggested".
std::vector<std::string> suggestedQuestions() {
  static std::vector<std::string> qs;
  static bool read = false;
  if (!read) {
    read = true;
    try {
      const Json k = parse(gSite["site/knowledge.json"]);
      if (const Json* s = k.at("suggested"))
        for (const Json& q : s->a)
          if (q.kind == Json::Str) qs.push_back(q.s);
    } catch (const std::exception&) {
    }
  }
  return qs;
}

// A document read into the visitor's copy, as `synaptic upload` reads one, in the parts the page sends (each cut at a
// paragraph's end): each part's paragraphs one record, read into facts as it arrives and its text kept nowhere; after
// the last, the store is written and the chat made again from it. The number of paragraphs the part held.
std::size_t readPart(const std::string& text, bool last) {
  std::vector<std::string> paragraphs;
  std::string cur;
  std::istringstream in{text};
  for (std::string l; std::getline(in, l);) {
    if (l.find_first_not_of(" \t\r\f\v") == std::string::npos) {
      if (!glue::oneLine(cur).empty()) paragraphs.push_back(glue::oneLine(cur));
      cur.clear();
    } else {
      cur += " " + l;
    }
  }
  if (!glue::oneLine(cur).empty()) paragraphs.push_back(glue::oneLine(cur));
  if (!paragraphs.empty()) {
    if (!gReading) gReading = gStore->ingest(true);
    std::string doc;
    for (const auto& p : paragraphs) doc += (doc.empty() ? "" : "\n") + p;
    gReading->append({"", doc});
    Store::readNow(*gReading);
  }
  if (last && gReading) {
    auto reading = std::move(gReading);
    reading->finish();
    reopen();
  }
  return paragraphs.size();
}

// Where the last paragraph of `text` ends (after a blank line); else its last line's end; else its end.
std::size_t paragraphEnd(const std::string& text) {
  for (std::size_t i = text.size(); i-- > 0;) {
    if (text[i] != '\n') continue;
    std::size_t j = i;
    while (j > 0 && (text[j - 1] == '\r' || text[j - 1] == ' ' || text[j - 1] == '\t')) --j;
    if (j > 0 && text[j - 1] == '\n') return i + 1;
  }
  const std::size_t line = text.rfind('\n');
  return line == std::string::npos ? text.size() : line + 1;
}

// A document's next chunk, raw: what ends at its last paragraph's end read now, the rest with the next chunk (at the
// document's end, read too; where reading stops before it, let go).
std::string ingestChunk(std::string_view bytes, int end) {
  const bool last = end != 0;
  std::string text = std::move(gCarry);
  text.append(bytes);
  const std::size_t cut = end == 1 ? text.size() : paragraphEnd(text);
  gCarry = last ? std::string() : text.substr(cut);
  text.resize(cut);
  std::size_t n = readPart(text, last);
  if (!last) return gReadParagraphs += n, reply(200, "{\"paragraphs\":" + std::to_string(gReadParagraphs) + ",\"more\":true}");
  n += std::exchange(gReadParagraphs, 0);
  if (!n) return error(400, "the document has no text");
  return reply(200, "{\"paragraphs\":" + std::to_string(n) + ",\"more\":false}");
}

// The visitor's copy made from what svr-net/knowledge keeps as stores/uploads; where it keeps none yet, the copy stays
// the site's store, and the first publish makes stores/uploads from it.
std::string connectRemote() {
  if (gReading) return error(409, "a document is still being read");
  std::string err;
  auto git = synstore::GitStore::open(kRepo, kRemote, &err);
  if (!git || !git->fetchRemote(kRemoteBranch, &err)) return error(502, err);
  // made apart first: a directory that holds no store yet (its README alone) leaves the copy as it is
  std::string from, codec;
  if (git->branchFromDir("uploads", "refs/remotes/origin/" + kRemoteBranch, kDir, "the store, from " + kDir, &err)) {
    if (git->readBlob("uploads", "c/codec", &codec, &err) && !git->replaceBranch("local", "uploads", &err)) return error(500, err);
    if (!codec.empty()) from = kDir;
  } else if (err.find("holds no") == std::string::npos) {
    return error(502, err);
  }
  const std::string opened = reopen();
  if (!gChat) return reply(500, opened);
  return reply(200, "{\"connected\":true,\"repo\":\"svr-net/knowledge\",\"dir\":" + glue::jsonText(kDir) + ",\"from\":" +
                        glue::jsonText(from) + ",\"nodes\":" + std::to_string(gStore->parts(serveBranch())) + "}");
}

// The visitor's copy committed to svr-net/knowledge as stores/uploads (fast-forward only; nothing where nothing changed).
std::string publishRemote() {
  if (gReading) return error(409, "a document is still being read");
  std::string err, oid;
  auto git = synstore::GitStore::open(kRepo, kRemote, &err);
  if (!git) return error(502, err);
  if (!git->branchExists("local")) return reply(200, "{\"published\":\"\",\"unchanged\":true}");
  if (!git->publishDir("local", kRemoteBranch, kDir, kDir + ": meaning read in a browser (the chat)", &oid, &err)) return error(502, err);
  return reply(200, "{\"published\":" + glue::jsonText(oid) + ",\"unchanged\":" + (oid.empty() ? "true" : "false") + "}");
}

bool isLead(const std::string& s) {
  if (s.empty() || s.size() > 16) return false;
  for (char c : s)
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  return true;
}

// One request, routed as the chat's server routed it.
std::string route(const std::string& method, const std::string& path, const std::string& bodyText) {
  if (method == "GET" && path == "/api/store/state")
    return reply(200, gChat ? "{\"state\":\"ready\"}" : "{\"state\":\"error\",\"detail\":" + glue::jsonText(gOpenError) + "}");
  if (!gChat) return error(503, gOpenError);
  if (method == "GET" && path == "/api/store/info") {
    const std::string serve = serveBranch();
    std::string codec;
    for (const auto& b : gStore->stat())
      if (b.name == serve && b.present) codec = b.codec;
    return reply(200, "{\"enabled\":true,\"nodes\":" + std::to_string(gStore->parts(serve)) + ",\"branch\":" +
                          glue::jsonText(serve) + ",\"codec\":" + glue::jsonText(codec) + ",\"files\":[],\"version\":" +
                          glue::jsonText(glue::oneLine(gSite["site/version"])) + ",\"where\":\"in this browser\"}");
  }
  if (method == "GET" && path == "/api/store/files") return reply(200, "{\"files\":[]}");
  if (method == "GET" && path == "/api/store/suggested") {
    std::vector<std::string> f{"suggested"};
    for (const auto& q : suggestedQuestions()) f.push_back(q);
    const std::string s = gChat->suggested(f);   // a slice at a time: the page asks again until they are known
    if (s.find("\"pending\"") != std::string::npos) return reply(200, "{\"status\":\"warming\",\"state\":\"suggesting\"}");
    return ready(s);
  }
  if (method != "POST") return error(404, "no such endpoint");
  Json body;
  try {
    body = parse(bodyText);
  } catch (const std::exception&) {
    return error(400, "bad JSON");
  }
  if (path == "/api/store/ask") {
    const std::string query = glue::oneLine(body.str("query"));
    if (query.empty()) return error(400, "empty query");
    std::vector<std::string> f{"ask", query};
    if (const Json* h = body.at("history")) {
      const std::size_t from = h->a.size() > 6 ? h->a.size() - 6 : 0;
      for (std::size_t i = from; i < h->a.size(); ++i) {
        const std::string t = glue::oneLine(h->a[i].kind == Json::Str ? h->a[i].s : "", 400);
        if (!t.empty()) f.push_back(t);
      }
    }
    const std::string a = gChat->ask(f);
    if (a.rfind("{\"error\":", 0) == 0) return reply(503, "{\"error\":" + glue::jsonText("the answering engine failed: " + a) + "}");
    return ready(a);
  }
  // An answer judged by meaning against a gold one (the answer agent's OP_JUDGE, qecga/live.hpp, Session::judge): the
  // concepts each names, one capsule or carried into the other's cap by the store's "be" / "kind" senses -- never a
  // spelling. What the site test checks every golden answer by.
  if (path == "/api/store/judge") {
    if (!gChat || !gChat->session()) return error(503, "the store holds no capsules to judge by");
    return reply(200, synaptic::knowledge::judged(*gChat->session(), glue::oneLine(body.str("question")), glue::oneLine(body.str("gold"), 4000),
                                                  glue::oneLine(body.str("answer"), 4000)));
  }
  // The questions a text's own facts answer, read by the grammar memory alone (knowledge::questions): what the end to
  // end test (site/e2e.mjs) asks of each batch it reads, judged by meaning.
  if (path == "/api/store/questions") return reply(200, synaptic::knowledge::questions(body.str("text")));
  if (path == "/api/store/witness") {
    const std::string query = glue::oneLine(body.str("query")), lead = body.str("lead");
    if (query.empty() || !isLead(lead)) return error(400, "a question and its answer's concept are needed");
    const Json* acc = body.at("accepted");
    gStore->witness(query, std::strtoull(lead.c_str(), nullptr, 16), !(acc && acc->kind == Json::Bool && !acc->b));
    reopen();
    return reply(200, "{\"ok\":true}");
  }
  if (path == "/api/knowledge/connect") return connectRemote();
  if (path == "/api/knowledge/publish") return publishRemote();
  if (path == "/api/docs") {   // {"text": a part, "more": true while parts follow}
    const Json* more = body.at("more");
    const bool last = !(more && more->kind == Json::Bool && more->b);
    std::size_t n = readPart(body.str("text"), last);
    if (!last) return gReadParagraphs += n, reply(200, "{\"paragraphs\":" + std::to_string(n) + ",\"more\":true}");
    n += std::exchange(gReadParagraphs, 0);
    if (!n) return error(400, "the document has no text");
    return reply(200, "{\"paragraphs\":" + std::to_string(n) + "}");
  }
  return error(404, "no such endpoint");
}
}  // namespace

extern "C" {

__attribute__((export_name("syn_alloc"))) char* syn_alloc(std::size_t n) { return static_cast<char*>(std::malloc(n + 1)); }
__attribute__((export_name("syn_free"))) void syn_free(char* p) { std::free(p); }
__attribute__((export_name("syn_result_len"))) std::size_t syn_result_len() { return gResult.size(); }

__attribute__((export_name("syn_seed"))) void syn_seed(const char* path, const char* bytes, std::size_t n) {
  const std::string p = path;
  if (p.rfind("site/", 0) == 0) gSite[p] = std::string(bytes, n);
  else synstore::memSeed("main", p, std::string(bytes, n));
}

__attribute__((export_name("syn_open"))) const char* syn_open() { return result(reopen()); }

__attribute__((export_name("syn_ingest"))) const char* syn_ingest(const char* bytes, std::size_t n, int end) {
  if (!gChat) return result(error(503, gOpenError));
  try {
    return result(ingestChunk(std::string_view(bytes ? bytes : "", n), end == 1 || end == 2 ? end : 0));
  } catch (const std::exception& e) {
    gReading.reset();
    gCarry.clear();
    gReadParagraphs = 0;
    return result(error(500, e.what()));
  }
}

__attribute__((export_name("syn_api"))) const char* syn_api(const char* request) {
  const std::string r = request;
  const std::size_t nl = r.find('\n'), sp = r.find(' ');
  const std::string head = r.substr(0, nl);
  const std::string method = sp < head.size() ? head.substr(0, sp) : head;
  std::string path = sp < head.size() ? head.substr(sp + 1) : "";
  path = path.substr(0, path.find('?'));
  try {
    return result(route(method, path, nl == std::string::npos ? "" : r.substr(nl + 1)));
  } catch (const std::exception& e) {
    return result(error(500, e.what()));
  }
}

}  // extern "C"
