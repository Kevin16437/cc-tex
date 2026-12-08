// transcript.cc: incremental reading of Claude Code transcripts (~/.claude/projects/*/*.jsonl).
#include "cctex.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static inline bool has(sv hay, sv needle) {
    return memmem(hay.data(), hay.size(), needle.data(), needle.size()) != nullptr;
}
static bool starts(sv s, sv p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
static sv lstrip(sv s) {
    while (!s.empty() && (s.front() == ' ' || (s.front() >= 9 && s.front() <= 13))) s.remove_prefix(1);
    return s;
}

// Read-only view of a file; only the pages actually touched are faulted in.
struct Mapped {
    const char* p = nullptr;
    size_t n = 0;
    explicit Mapped(const str& path) {
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return;
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size > 0) {
            void* m = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (m != MAP_FAILED) { p = (const char*)m; n = (size_t)st.st_size; }
        }
        close(fd);
    }
    ~Mapped() { if (p) munmap((void*)p, n); }
};

str Turn::reply() const {
    str r;
    for (size_t i = 0; i < texts.size(); i++) {
        if (i) r += "\n\n";
        r += texts[i];
    }
    return r;
}

// Remove <pasted_content ...> / </pasted_content> tags.
static str strip_pasted(sv t) {
    str o;
    size_t i = 0;
    while (i < t.size()) {
        if (t[i] == '<') {
            size_t j = i + 1 + (i + 1 < t.size() && t[i + 1] == '/');
            if (starts(t.substr(j), "pasted_content")) {
                size_t k = t.find('>', j);
                if (k != sv::npos) { i = k + 1; continue; }
            }
        }
        o += t[i++];
    }
    return str(trim(o));
}

static bool feed(Transcript& tr, const JVal& e) {
    if (e["isSidechain"].truthy()) return false;
    const JVal& c = e["message"]["content"];
    str type = e["type"].s();
    if (type == "user" && !e["isMeta"].truthy()) {
        str text;
        if (c.t == 's') {
            text = c.s();
        } else if (c.t == 'a') {
            bool first = true;
            for (const JVal& b : c.kids)
                if (b.t == 'o' && b["type"].raw == "\"text\"") {
                    if (!first) text += '\n';
                    first = false;
                    text += b["text"].s();
                }
        }
        sv l = lstrip(text);
        if (!trim(text).empty() && !starts(l, "<command-") && !starts(l, "<local-command")) {
            tr.turns.emplace_back();
            Turn& t = tr.turns.back();
            t.id = e["uuid"].s();
            t.ts = e["timestamp"].s();
            t.prompt = strip_pasted(text);
            return true;
        }
    } else if (type == "assistant" && !tr.turns.empty() && c.t == 'a') {
        bool got = false;
        for (const JVal& b : c.kids)
            if (b.t == 'o' && b["type"].raw == "\"text\"") {
                str s = b["text"].s();
                if (!trim(s).empty()) {
                    tr.turns.back().texts.push_back(std::move(s));
                    got = true;
                }
            }
        return got;
    }
    return false;
}

bool Transcript::update() {
    off_t size = file_size(path);
    if (size < 0) return false;
    if (size < pos) {  // rewritten: start over
        pos = 0;
        turns.clear();
    }
    if (size == pos) return false;
    Mapped m(path);
    if (!m.p || (off_t)m.n <= pos) return false;
    bool changed = false;
    const char *p = m.p + pos, *end = m.p + m.n;
    JVal e;
    while (p < end) {
        const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
        if (!nl) break;  // incomplete last line: pick it up next time
        sv line(p, (size_t)(nl - p));
        p = nl + 1;
        if (!has(line, "\"type\":\"user\"") && !has(line, "\"type\":\"assistant\"")) continue;
        if (json_parse(line, &e)) changed |= feed(*this, e);
    }
    pos = p - m.p;
    return changed;
}

// ---------------------------------------------------------------- session list
static std::vector<SessInfo*>& info_cache() {
    static std::vector<SessInfo*> v;
    return v;
}

const SessInfo& session_info(const str& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) memset(&st, 0, sizeof st);
    double mtime = (double)st.st_mtimespec.tv_sec + st.st_mtimespec.tv_nsec / 1e9;
    SessInfo* slot = nullptr;
    for (SessInfo* s : info_cache())
        if (s->path == path) {
            if (s->mtime == mtime && s->size == st.st_size) return *s;
            slot = s;
            break;
        }
    if (!slot) {
        slot = new SessInfo;
        info_cache().push_back(slot);
    }
    str custom, ai, first, cwd, last;
    {
        Mapped m(path);
        const char *p = m.p, *end = m.p + m.n;
        JVal e;
        while (p && p < end) {
            const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            sv line(p, (size_t)((nl ? nl : end) - p));
            p = nl ? nl + 1 : end;
            // Title records are short lines; never scan multi-megabyte tool results for them.
            if (line.size() < (1 << 18) &&
                (has(line, "\"custom-title\"") || has(line, "\"ai-title\"") || has(line, "\"last-prompt\""))) {
                if (!json_parse(line, &e)) continue;
                if (e["customTitle"].truthy()) custom = e["customTitle"].s();
                if (e["aiTitle"].truthy()) ai = e["aiTitle"].s();
                if (e["lastPrompt"].truthy()) last = e["lastPrompt"].s();
            } else if (cwd.empty()) {
                const char* c = (const char*)memmem(line.data(), line.size(), "\"cwd\":\"", 7);
                if (c) {
                    const char* q = (const char*)memchr(c + 7, '"', (size_t)(line.data() + line.size() - c - 7));
                    if (q) cwd = json_unescape(sv(c + 6, (size_t)(q - c - 5)));
                }
            }
            if (first.empty() && has(line, "\"type\":\"user\"") && !has(line, "\"isMeta\":true") &&
                json_parse(line, &e)) {
                const JVal& c = e["message"]["content"];
                if (c.t == 's') {
                    str s = c.s();
                    sv t = trim(s);
                    if (!t.empty() && t[0] != '<') first = str(t);
                }
            }
        }
    }
    size_t slash = path.rfind('/');
    str base = path.substr(slash == str::npos ? 0 : slash + 1);
    slot->path = path;
    slot->session = base.size() > 6 ? base.substr(0, base.size() - 6) : base;
    slot->named = !custom.empty() || !ai.empty();
    if (!custom.empty()) slot->title = custom;
    else if (!ai.empty()) slot->title = ai;
    else if (!first.empty()) {  // first 40 characters of the first prompt
        const char *b = first.data(), *q = b, *e = b + first.size();
        uint32_t cp;
        for (int i = 0; i < 40 && q < e; i++) q += utf8_dec(q, e, &cp);
        slot->title.assign(b, (size_t)(q - b));
    } else slot->title = base.substr(0, 8);
    slot->cwd = cwd;
    slot->last = last.empty() ? first : last;
    slot->mtime = mtime;
    slot->size = st.st_size;
    return *slot;
}

// Call f(project_dir_path) for every directory under ~/.claude/projects.
template <class F>
static void each_project(F f) {
    DIR* d = opendir(projects_dir().c_str());
    if (!d) return;
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.' || (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN && e->d_type != DT_LNK)) continue;
        if (!f(projects_dir() + "/" + e->d_name)) break;
    }
    closedir(d);
}

str transcript_path(sv sid) {
    str hit;
    if (sid.empty() || sid.find('/') != sv::npos) return hit;
    each_project([&](const str& dir) {
        str p = dir + "/" + str(sid) + ".jsonl";
        if (!exists(p)) return true;
        hit = p;
        return false;
    });
    return hit;
}

static void list_transcripts(std::vector<std::pair<double, str>>* out, sv prefix) {
    each_project([&](const str& dir) {
        DIR* d = opendir(dir.c_str());
        if (!d) return true;
        while (dirent* e = readdir(d)) {
            size_t n = strlen(e->d_name);
            if (n < 7 || strcmp(e->d_name + n - 6, ".jsonl") != 0 || !starts(e->d_name, prefix)) continue;
            struct stat st;
            if (fstatat(dirfd(d), e->d_name, &st, 0) != 0) continue;
            out->emplace_back((double)st.st_mtimespec.tv_sec + st.st_mtimespec.tv_nsec / 1e9, dir + "/" + e->d_name);
        }
        closedir(d);
        return true;
    });
}

std::vector<str> recent_transcripts(size_t limit) {
    std::vector<std::pair<double, str>> all;
    list_transcripts(&all, "");
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<str> out;
    for (size_t i = 0; i < all.size() && i < limit; i++) out.push_back(std::move(all[i].second));
    return out;
}

str find_session(sv q) {
    if (q.find('/') == sv::npos) {
        std::vector<std::pair<double, str>> hits;
        list_transcripts(&hits, q);
        if (!hits.empty()) return std::max_element(hits.begin(), hits.end())->second;
    }
    str ql = lower(q);
    for (const str& f : recent_transcripts(60))
        if (lower(session_info(f).title).find(ql) != str::npos) return f;
    return "";
}

str last_event_session() {
    int fd = open(events_path().c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return "";
    char buf[4097];
    off_t size = lseek(fd, 0, SEEK_END);
    off_t start = size > 4096 ? size - 4096 : 0;
    ssize_t n = pread(fd, buf, 4096, start);
    close(fd);
    if (n <= 0) return "";
    sv t = trim(sv(buf, (size_t)n));
    size_t nl = t.rfind('\n');
    JVal e;
    if (!json_parse(t.substr(nl == sv::npos ? 0 : nl + 1), &e)) return "";
    return transcript_path(e["session"].s());
}
