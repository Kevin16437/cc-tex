// util.cc: paths, files, UTF-8 / display width, SHA-1 key, subprocesses, minimal JSON.
#include "cctex.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <poll.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "width.inc"

extern char** environ;
bool ZH = false;

// ---------------------------------------------------------------- paths / files
const str& home() {
    static str h = getenv("HOME") ? getenv("HOME") : ".";
    return h;
}
const str& base_dir() { static str s = home() + "/.cache/cc-tex"; return s; }
const str& fcache_dir() { static str s = base_dir() + "/formulas"; return s; }
const str& events_path() { static str s = base_dir() + "/events.log"; return s; }
const str& projects_dir() {  // CCTEX_PROJECTS overrides the location (tests, demos)
    static str s = getenv("CCTEX_PROJECTS") ? getenv("CCTEX_PROJECTS") : home() + "/.claude/projects";
    return s;
}

void mkdirs(const str& path) {
    for (size_t i = 1; i <= path.size(); i++)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

bool read_file(const str& path, str* out) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st;
    out->clear();
    if (fstat(fd, &st) == 0 && st.st_size > 0) out->reserve((size_t)st.st_size);
    char buf[65536];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0) out->append(buf, (size_t)n);
    close(fd);
    return n == 0;
}

bool write_file(const str& path, sv data) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    bool ok = true;
    while (!data.empty()) {
        ssize_t n = write(fd, data.data(), data.size());
        if (n <= 0) { ok = false; break; }
        data.remove_prefix((size_t)n);
    }
    close(fd);
    return ok;
}

off_t file_size(const str& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 ? st.st_size : -1;
}
bool exists(const str& path) { return access(path.c_str(), F_OK) == 0; }

double now() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (double)tv.tv_sec + tv.tv_usec / 1e6;
}

void rm_rf(const str& path) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        if (DIR* d = opendir(path.c_str())) {
            while (dirent* e = readdir(d))
                if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) rm_rf(path + "/" + e->d_name);
            closedir(d);
        }
        rmdir(path.c_str());
    } else {
        unlink(path.c_str());
    }
}

// ---------------------------------------------------------------- text
int utf8_dec(const char* p, const char* e, uint32_t* cp) {
    unsigned char c = (unsigned char)*p;
    if (c < 0x80) { *cp = c; return 1; }
    int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
    if (!n || e - p < n) { *cp = 0xFFFD; return 1; }
    uint32_t v = c & (0xFF >> (n + 1));
    for (int i = 1; i < n; i++) {
        if (((unsigned char)p[i] & 0xC0) != 0x80) { *cp = 0xFFFD; return 1; }
        v = v << 6 | ((unsigned char)p[i] & 0x3F);
    }
    *cp = v;
    return n;
}

static bool in_ranges(const uint32_t (*tab)[2], size_t n, uint32_t cp) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (cp > tab[mid][1]) lo = mid + 1;
        else if (cp < tab[mid][0]) hi = mid;
        else return true;
    }
    return false;
}

int cp_width(uint32_t cp) {
    if (cp < 0x300) return 1;
    if (in_ranges(COMBINING, sizeof COMBINING / sizeof *COMBINING, cp)) return 0;
    return in_ranges(WIDE, sizeof WIDE / sizeof *WIDE, cp) ? 2 : 1;
}

int cwidth(sv s) {
    int w = 0;
    const char *p = s.data(), *e = p + s.size();
    while (p < e) {
        if ((unsigned char)*p < 0x80) { w++; p++; continue; }
        uint32_t cp;
        p += utf8_dec(p, e, &cp);
        w += cp_width(cp);
    }
    return w;
}

bool is_space(uint32_t c) {
    return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x1f) || c == 0x85 || c == 0xA0 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

static bool ascii_space(char c) { return c == ' ' || (c >= 9 && c <= 13); }

sv trim(sv s) {
    while (!s.empty() && ascii_space(s.front())) s.remove_prefix(1);
    while (!s.empty() && ascii_space(s.back())) s.remove_suffix(1);
    return s;
}

str strip_ansi(sv s) {
    str o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\033' && i + 1 < s.size() && s[i + 1] == '[') {
            size_t j = i + 2;
            while (j < s.size() && (isdigit((unsigned char)s[j]) || s[j] == ';')) j++;
            if (j < s.size() && s[j] == 'm') { i = j; continue; }
        }
        o += s[i];
    }
    return o;
}

str short_text(sv in, int w) {
    str t(trim(in));
    for (char& c : t)
        if (c == '\n') c = ' ';
    if (cwidth(t) <= w) return t;
    int acc = 0;
    const char *p = t.data(), *e = p + t.size();
    while (p < e) {
        uint32_t cp;
        int n = utf8_dec(p, e, &cp), cwid = cp_width(cp);
        if (acc + cwid > w - 1) break;
        acc += cwid;
        p += n;
    }
    return t.substr(0, (size_t)(p - t.data())) + "…";
}

str lower(sv s) {
    str o(s);
    for (char& c : o)
        if (c >= 'A' && c <= 'Z') c += 32;
    return o;
}

void append_int(str& s, long v) {
    char b[24];
    s.append(b, (size_t)snprintf(b, sizeof b, "%ld", v));
}

// Plain SHA-1 (only the first 8 bytes are used, as a cache key); same digest as CommonCrypto's.
uint64_t sha1_key(sv data) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    auto rol = [](uint32_t x, int n) { return x << n | x >> (32 - n); };
    uint64_t bits = (uint64_t)data.size() * 8;
    size_t total = (data.size() + 9 + 63) / 64 * 64;
    unsigned char blk[64];
    for (size_t off = 0; off < total; off += 64) {
        for (size_t i = 0; i < 64; i++) {
            size_t p = off + i;
            blk[i] = p < data.size() ? (unsigned char)data[p] : p == data.size() ? 0x80
                   : p >= total - 8 ? (unsigned char)(bits >> (8 * (total - 1 - p))) : 0;
        }
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)blk[4 * i] << 24 | (uint32_t)blk[4 * i + 1] << 16 | (uint32_t)blk[4 * i + 2] << 8 | blk[4 * i + 3];
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    return (uint64_t)h[0] << 32 | h[1];
}

str key_hex(uint64_t key) {
    char b[20];
    snprintf(b, sizeof b, "%016llx", (unsigned long long)key);
    return b;
}

// ---------------------------------------------------------------- processes
str which(const char* name, const char* extra_dirs) {
    str path = getenv("PATH") ? getenv("PATH") : "";
    if (extra_dirs) path += str(":") + extra_dirs;
    size_t i = 0;
    while (i <= path.size()) {
        size_t j = path.find(':', i);
        if (j == str::npos) j = path.size();
        if (j > i) {
            str cand = path.substr(i, j - i) + "/" + name;
            if (access(cand.c_str(), X_OK) == 0) return cand;
        }
        i = j + 1;
    }
    return "";
}

str self_path() {
    char buf[4096];
#ifdef __APPLE__
    uint32_t n = sizeof buf;
    if (_NSGetExecutablePath(buf, &n) != 0) return "cctex";
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "cctex";
    buf[n] = 0;
#endif
    if (buf[0] == '/' && !strstr(buf, "/./") && !strstr(buf, "/../")) return buf;
    char real[4096];
    return realpath(buf, real) ? real : buf;
}

int run(const std::vector<str>& argv, const str& cwd, str* out, sv input, int timeout_s) {
    std::vector<char*> av;
    for (const str& a : argv) av.push_back((char*)a.c_str());
    av.push_back(nullptr);
    int po[2] = {-1, -1}, pi[2] = {-1, -1};
    if (out && pipe(po) != 0) return -1;
    if (!input.empty() && pipe(pi) != 0) return -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    if (!cwd.empty()) posix_spawn_file_actions_addchdir_np(&fa, cwd.c_str());
    if (pi[0] >= 0) {
        posix_spawn_file_actions_adddup2(&fa, pi[0], 0);
        posix_spawn_file_actions_addclose(&fa, pi[1]);
    } else {
        posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    }
    if (out) {
        posix_spawn_file_actions_adddup2(&fa, po[1], 1);
        posix_spawn_file_actions_adddup2(&fa, po[1], 2);
        posix_spawn_file_actions_addclose(&fa, po[0]);
    } else {
        posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    }
    pid_t pid;
    int rc = posix_spawnp(&pid, av[0], &fa, nullptr, av.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    if (po[1] >= 0) close(po[1]);
    if (pi[0] >= 0) close(pi[0]);
    if (rc != 0) {
        if (po[0] >= 0) close(po[0]);
        if (pi[1] >= 0) close(pi[1]);
        return -1;
    }
    if (pi[1] >= 0) {
        while (!input.empty()) {
            ssize_t n = write(pi[1], input.data(), input.size());
            if (n <= 0) break;
            input.remove_prefix((size_t)n);
        }
        close(pi[1]);
    }
    double deadline = now() + timeout_s;
    bool timed_out = false;
    if (out) {
        out->clear();
        char buf[16384];
        for (;;) {
            double left = deadline - now();
            struct pollfd pf = {po[0], POLLIN, 0};
            if (left <= 0 || poll(&pf, 1, (int)(left * 1000) + 1) == 0) { timed_out = true; break; }
            ssize_t n = read(po[0], buf, sizeof buf);
            if (n > 0) out->append(buf, (size_t)n);
            else if (n == 0 || errno != EINTR) break;
        }
        close(po[0]);
    }
    int status = 0;
    for (;;) {
        if (timed_out) kill(pid, SIGKILL);
        pid_t r = waitpid(pid, &status, (out || timed_out) ? 0 : WNOHANG);
        if (r == pid) break;
        if (r < 0 && errno != EINTR) return -1;
        if (r == 0) {  // no pipe to block on: poll for exit with a deadline
            if (now() > deadline) { timed_out = true; continue; }
            usleep(5000);
        }
    }
    if (timed_out) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void put_utf8(str& o, uint32_t cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | cp >> 18); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
}
// ---------------------------------------------------------------- JSON
namespace {
struct JP {
    const char *p, *e;
    int depth;
};
inline void ws(JP& j) {
    while (j.p < j.e && (*j.p == ' ' || *j.p == '\n' || *j.p == '\t' || *j.p == '\r')) j.p++;
}
bool pstr(JP& j, sv* raw) {
    const char* s = j.p++;
    while (j.p < j.e) {
        const char* q = (const char*)memchr(j.p, '"', (size_t)(j.e - j.p));
        if (!q) return false;
        const char* b = q;
        while (b > s + 1 && b[-1] == '\\') b--;
        j.p = q + 1;
        if (((q - b) & 1) == 0) {
            *raw = sv(s, (size_t)(j.p - s));
            return true;
        }
    }
    return false;
}
bool pval(JP& j, JVal* v) {
    ws(j);
    if (j.p >= j.e) return false;
    const char* s = j.p;
    char c = *s;
    if (c == '"') {
        v->t = 's';
        return pstr(j, &v->raw);
    }
    if (c == '{' || c == '[') {
        if (++j.depth > 256) return false;
        char close = c == '{' ? '}' : ']';
        v->t = c == '{' ? 'o' : 'a';
        j.p++;
        ws(j);
        if (j.p < j.e && *j.p == close) {
            j.p++;
        } else {
            for (;;) {
                v->kids.emplace_back();
                JVal& k = v->kids.back();
                if (c == '{') {
                    ws(j);
                    if (j.p >= j.e || *j.p != '"' || !pstr(j, &k.key)) return false;
                    ws(j);
                    if (j.p >= j.e || *j.p++ != ':') return false;
                }
                if (!pval(j, &k)) return false;
                ws(j);
                if (j.p >= j.e) return false;
                char d = *j.p++;
                if (d == close) break;
                if (d != ',') return false;
            }
        }
        j.depth--;
        v->raw = sv(s, (size_t)(j.p - s));
        return true;
    }
    while (j.p < j.e && !memchr(",]} \n\t\r", *j.p, 7)) j.p++;
    v->raw = sv(s, (size_t)(j.p - s));
    if (v->raw.empty()) return false;
    v->t = c == 'n' ? 'n' : (c == 't' || c == 'f') ? 'b' : '0';
    return true;
}
uint32_t hex4(const char* p) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v = v << 4 | (uint32_t)(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    return v;
}
}  // namespace

bool json_parse(sv text, JVal* out) {
    JP j = {text.data(), text.data() + text.size(), 0};
    *out = JVal();
    if (!pval(j, out)) return false;
    ws(j);
    return j.p == j.e;
}

const JVal& JVal::operator[](sv k) const {
    static const JVal missing;
    if (t == 'o')
        for (const JVal& c : kids)
            if (c.key_is(k)) return c;
    return missing;
}

str JVal::s() const { return t == 's' ? json_unescape(raw) : str(); }

bool JVal::truthy() const {
    switch (t) {
        case 'b': return raw[0] == 't';
        case 's': return raw.size() > 2;
        case '0': return raw != "0";
        case 'a': case 'o': return !kids.empty();
        default: return false;
    }
}

str json_unescape(sv q) {
    str o;
    if (q.size() < 2) return o;
    const char *p = q.data() + 1, *e = q.data() + q.size() - 1;
    o.reserve((size_t)(e - p));
    while (p < e) {
        const char* b = (const char*)memchr(p, '\\', (size_t)(e - p));
        if (!b) { o.append(p, (size_t)(e - p)); break; }
        o.append(p, (size_t)(b - p));
        p = b + 1;
        if (p >= e) break;
        char c = *p++;
        switch (c) {
            case 'n': o += '\n'; break;
            case 't': o += '\t'; break;
            case 'r': o += '\r'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'u': {
                if (e - p < 4) { p = e; break; }
                uint32_t cp = hex4(p);
                p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    uint32_t lo = hex4(p + 2);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                }
                put_utf8(o, cp);
                break;
            }
            default: o += c;
        }
    }
    return o;
}

str json_quote(sv s) {
    str o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    return o + "\"";
}

void json_dump(const JVal& v, str& out, int depth) {
    if (v.t != 'a' && v.t != 'o') { out += v.raw; return; }
    if (v.kids.empty()) { out += v.t == 'a' ? "[]" : "{}"; return; }
    out += v.t == 'a' ? "[\n" : "{\n";
    for (size_t i = 0; i < v.kids.size(); i++) {
        out.append((size_t)(depth + 1) * 2, ' ');
        if (v.t == 'o') { out += v.kids[i].key; out += ": "; }
        json_dump(v.kids[i], out, depth + 1);
        out += i + 1 < v.kids.size() ? ",\n" : "\n";
    }
    out.append((size_t)depth * 2, ' ');
    out += v.t == 'a' ? ']' : '}';
}
