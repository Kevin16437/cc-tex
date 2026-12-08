// layout.cc: terminal geometry, markdown -> rows of text with image placeholders, Kitty placement maths.
#include "cctex.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <unordered_map>

#define BOLD "\033[1m"
#define DIM "\033[2m"
#define CODE "\033[36m"
#define HEAD "\033[1;33m"
#define RED "\033[31m"
#define RESET "\033[0m"
static const double BASELINE = 0.77;  // baseline position within a cell (fraction of the cell height)

Geom G;

void read_geom() {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) {
        G.cols = ws.ws_col;
        G.rows = ws.ws_row;
        G.cw = ws.ws_xpixel ? (double)ws.ws_xpixel / ws.ws_col : 10.0;
        G.ch = ws.ws_ypixel ? (double)ws.ws_ypixel / ws.ws_row : 20.0;
    }
    static bool dpi_set = false;
    if (!dpi_set) {
        // TeX's 12pt em matches the terminal font size (about cell height / 1.25); images are shown
        // at native pixel size, so the DPI is fixed once for the lifetime of the process.
        if (g_dpi <= 0) {
            g_dpi = (int)lround(G.ch / 1.25 * 72.27 / 12 * g_scale);
            if (g_dpi < 80) g_dpi = 80;
        }
        dpi_set = true;
    }
}

// ---------------------------------------------------------------- image registry
static std::vector<ImgInfo> infos;

int img_id(uint64_t key) {
    static std::unordered_map<uint64_t, int> ids;
    auto it = ids.find(key);
    if (it != ids.end()) return it->second;
    ImgInfo im = {key, 1, 1, 1, 0};
    str png = fpng(key), d = png.substr(0, png.size() - 4) + ".d", s;
    int fd = open(png.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        unsigned char h[24];
        if (read(fd, h, 24) == 24) {
            im.w = (int)(h[16] << 24 | h[17] << 16 | h[18] << 8 | h[19]);
            im.h = (int)(h[20] << 24 | h[21] << 16 | h[22] << 8 | h[23]);
        }
        struct stat st;  // keep formulas in use out of the 30-day sweep
        if (fstat(fd, &st) == 0 && time(nullptr) - st.st_mtime > 86400) {
            futimes(fd, nullptr);
            utimes(d.c_str(), nullptr);
        }
        close(fd);
    }
    im.ht = im.h;
    if (read_file(d, &s)) sscanf(s.c_str(), "%d %d", &im.ht, &im.dp);
    if (im.w < 1) im.w = 1;
    if (im.h < 1) im.h = 1;
    infos.push_back(im);
    return ids[key] = (int)infos.size();
}

const ImgInfo& img_info(int id) { return infos[(size_t)id - 1]; }

// Image placeholders inside laid-out text: inline "\x1eI<id>,<cols>\x1f", block "\x1eB<id>,<cols>,<rows>\x1f".
bool parse_mark(const str& line, size_t from, size_t* b, size_t* e, char* kind, int* id, int* c, int* r) {
    size_t p = line.find('\x1e', from);
    if (p == str::npos) return false;
    size_t q = line.find('\x1f', p);
    if (q == str::npos) return false;
    *b = p;
    *e = q + 1;
    *kind = line[p + 1];
    *id = *c = 0;
    *r = 1;
    sscanf(line.c_str() + p + 2, "%d,%d,%d", id, c, r);
    return true;
}

// ---------------------------------------------------------------- tokens
namespace {
struct Unit {
    str esc;
    int w;
    const Formula* block;  // display formula, else null
};
typedef std::vector<Unit> Units;

inline bool cjk(uint32_t cp) { return cp >= 0x2E80 && cp <= 0xFFFF; }

bool blank(const str& s) {
    for (char c : s)
        if (!(c == ' ' || (c >= 9 && c <= 13))) return false;
    return true;
}

// Split text into wrap units: each CJK character alone, other words with their trailing spaces.
void text_units(Units& us, sv t, const char* style, const char* base) {
    const char *p = t.data(), *e = p + t.size();
    while (p < e) {
        const char* s = p;
        uint32_t cp;
        int n = utf8_dec(p, e, &cp);
        p += n;
        if (!cjk(cp)) {
            bool word = !is_space(cp);
            while (p < e) {  // rest of the word
                n = utf8_dec(p, e, &cp);
                if (cjk(cp) || is_space(cp) != !word) break;
                p += n;
            }
            while (p < e && word) {  // trailing whitespace
                n = utf8_dec(p, e, &cp);
                if (cjk(cp) || !is_space(cp)) break;
                p += n;
            }
        }
        sv w(s, (size_t)(p - s));
        Unit u = {str(), cwidth(w), nullptr};
        if (*style) { u.esc = style; u.esc += w; u.esc += RESET; u.esc += base; }
        else u.esc = w;
        us.push_back(std::move(u));
    }
}

// One source line -> units; display formulas become block units.
void tokenize(Units& us, sv line, const std::vector<Formula>& fs, const char* base) {
    size_t pos = 0, i = 0, n = line.size();
    while (i < n) {
        char c = line[i];
        size_t end = 0;
        int kind = 0;
        if (c == '\0') {
            size_t j = i + 1;
            while (j < n && isdigit((unsigned char)line[j])) j++;
            if (j > i + 1 && j < n && line[j] == '\0') { kind = 1; end = j + 1; }
        } else if (c == '`') {
            size_t j = line.find('`', i + 1);
            if (j != sv::npos && j > i + 1) { kind = 2; end = j + 1; }
        } else if (c == '*' && i + 1 < n && line[i + 1] == '*') {
            size_t j = i + 2;
            while (j < n && line[j] != '*' && line[j] != '\0') j++;
            if (j > i + 2 && j + 1 < n && line[j] == '*' && line[j + 1] == '*') { kind = 3; end = j + 2; }
        }
        if (!kind) { i++; continue; }
        text_units(us, line.substr(pos, i - pos), "", base);
        if (kind == 1) {
            size_t idx = (size_t)atol(str(line.substr(i + 1, end - i - 2)).c_str());
            if (idx < fs.size()) {
                const Formula& f = fs[idx];
                char st = fstatus(f.key);
                if (f.kind != 'i') {
                    us.push_back({"", 0, &f});
                } else if (st == 'o') {
                    int id = img_id(f.key);
                    const ImgInfo& im = img_info(id);
                    int cwi = (int)G.cw, cols;
                    if (im.h > G.ch * 1.15)  // taller than a row (e.g. an inline fraction): shrink to one row
                        cols = (int)nearbyint((double)im.w / im.h * G.ch / G.cw);
                    else
                        cols = cwi >= 1 ? (im.w + cwi - 1) / cwi : 1;
                    if (cols < 1) cols = 1;
                    if (cols > G.cols - 2) cols = G.cols - 2;
                    Unit u = {"\x1eI", cols, nullptr};
                    append_int(u.esc, id); u.esc += ','; append_int(u.esc, cols); u.esc += '\x1f';
                    us.push_back(std::move(u));
                } else {
                    Unit u = {st == 'e' ? RED : DIM, cwidth(f.tex) + 2, nullptr};
                    u.esc += '$'; u.esc += f.tex; u.esc += "$" RESET; u.esc += base;
                    us.push_back(std::move(u));
                }
            }
        } else if (kind == 2) {
            text_units(us, line.substr(i + 1, end - i - 2), CODE, base);
        } else {
            text_units(us, line.substr(i + 2, end - i - 4), BOLD, base);
        }
        pos = i = end;
    }
    text_units(us, line.substr(pos), "", base);
}

str block_line(const Formula& f, int indent) {
    char st = fstatus(f.key);
    str o((size_t)indent, ' ');
    if (st == 'o') {
        int id = img_id(f.key);
        const ImgInfo& im = img_info(id);
        int avail = G.cols - indent - 1, cwi = (int)G.cw < 1 ? 1 : (int)G.cw, chi = (int)G.ch < 1 ? 1 : (int)G.ch;
        if (avail < 4) avail = 4;
        int c = (im.w + cwi - 1) / cwi, r;
        if (c <= avail) {  // native size
            r = (im.h + chi - 1) / chi;
        } else {           // too wide: scale down to the available width
            c = avail;
            r = (int)nearbyint(im.h * (c * G.cw / im.w) / G.ch);
        }
        if (r < 1) r = 1;
        o += "\x1e" "B";
        append_int(o, id); o += ','; append_int(o, c); o += ','; append_int(o, r); o += '\x1f';
        return o;
    }
    o += st == 'e' ? T(RED "[TeX error] ", RED "[编译失败] ") : DIM "⋯ ";
    o += short_text(f.tex, G.cols - indent - 4 - (st == 'e' ? 10 : 0));
    o += RESET;
    return o;
}

void layout(std::vector<str>& out, const Units& us, sv first_prefix, sv cont_prefix, const char* base) {
    size_t n0 = out.size();
    str cur = base;
    cur += first_prefix;
    int curw = cwidth(first_prefix), pw = cwidth(cont_prefix);
    auto fresh = [&] {
        cur = base;
        cur += cont_prefix;
        curw = pw;
    };
    for (const Unit& u : us) {
        if (u.block) {
            if (curw > pw) out.push_back(cur + RESET);
            out.push_back(block_line(*u.block, pw + 2));
            fresh();
            continue;
        }
        if (curw + u.w > G.cols - 1 && curw > pw) {
            out.push_back(cur + RESET);
            fresh();
            if (blank(u.esc)) continue;
        }
        cur += u.esc;
        curw += u.w;
    }
    if (curw > pw || out.size() == n0) out.push_back(cur + RESET);
}

typedef std::vector<std::pair<str, int>> CellLines;

CellLines wrap_cell(const Units& us, int width) {
    CellLines lines;
    str cur;
    int curw = 0;
    for (const Unit& u0 : us) {
        str esc = u0.esc;
        int w = u0.w;
        if (u0.block) {  // display formula inside a table cell: show its source
            str t = "$" + u0.block->tex + "$";
            w = cwidth(t);
            esc = CODE + t + RESET;
        }
        while (w > width && esc.find('\x1e') == str::npos) {  // hard-split an over-long word
            str plain = strip_ansi(esc);
            const char *p = plain.data(), *e = p + plain.size();
            int acc = 0;
            while (p < e) {
                uint32_t cp;
                int n = utf8_dec(p, e, &cp), cwid = cp_width(cp);
                if (acc + cwid > width - curw && (p > plain.data() || curw > 0)) break;
                acc += cwid;
                p += n;
            }
            size_t k = (size_t)(p - plain.data());
            lines.emplace_back(cur + plain.substr(0, k), curw + acc);
            cur.clear();
            curw = 0;
            esc = plain.substr(k);
            w = cwidth(esc);
        }
        if (curw + w > width && curw > 0) {
            lines.emplace_back(cur, curw);
            cur.clear();
            curw = 0;
            if (blank(esc)) continue;
        }
        cur += esc;
        curw += w;
    }
    lines.emplace_back(cur, curw);
    return lines;
}

void render_table(std::vector<str>& out, const std::vector<sv>& rows, const std::vector<Formula>& fs) {
    std::vector<std::vector<str>> cells;
    for (sv r : rows) {
        r = trim(r);
        while (!r.empty() && r.front() == '|') r.remove_prefix(1);
        while (!r.empty() && r.back() == '|') r.remove_suffix(1);
        cells.emplace_back();
        size_t s = 0;
        for (size_t i = 0; i <= r.size(); i++)
            if (i == r.size() || (r[i] == '|' && (i == 0 || r[i - 1] != '\\'))) {
                cells.back().emplace_back(trim(r.substr(s, i - s)));
                s = i + 1;
            }
    }
    bool head = cells.size() > 1;
    if (head)
        for (const str& c : cells[1]) {  // separator row: :?-+:?
            if (c.empty()) continue;
            sv d = c;
            if (d.front() == ':') d.remove_prefix(1);
            if (!d.empty() && d.back() == ':') d.remove_suffix(1);
            if (d.empty() || d.find_first_not_of('-') != sv::npos) head = false;
        }
    if (head) cells.erase(cells.begin() + 1);
    size_t n = 0;
    for (auto& r : cells) n = r.size() > n ? r.size() : n;
    std::vector<std::vector<Units>> units(cells.size(), std::vector<Units>(n));
    std::vector<int> widths(n, 3);
    for (size_t i = 0; i < cells.size(); i++)
        for (size_t j = 0; j < cells[i].size(); j++) {
            tokenize(units[i][j], cells[i][j], fs, "");
            int nat = 0;
            for (const Unit& u : units[i][j]) nat += u.block ? cwidth(u.block->tex) + 2 : u.w;
            if (nat > widths[j]) widths[j] = nat;
        }
    for (;;) {  // shrink the widest column until the table fits
        int sum = 0;
        size_t mx = 0;
        for (size_t j = 0; j < n; j++) {
            sum += widths[j];
            if (widths[j] > widths[mx]) mx = j;
        }
        if (sum <= G.cols - 2 - 3 * (int)n || widths[mx] <= 6) break;
        widths[mx]--;
    }
    auto bar = [&](const char* l, const char* m, const char* r) {
        str s = DIM;
        s += l;
        for (size_t j = 0; j < n; j++) {
            if (j) s += m;
            for (int k = 0; k < widths[j] + 2; k++) s += "─";
        }
        s += r;
        s += RESET;
        out.push_back(std::move(s));
    };
    bar("┌", "┬", "┐");
    for (size_t i = 0; i < units.size(); i++) {
        std::vector<CellLines> wrapped;
        size_t h = 0;
        for (size_t j = 0; j < n; j++) {
            wrapped.push_back(wrap_cell(units[i][j], widths[j]));
            if (wrapped[j].size() > h) h = wrapped[j].size();
        }
        for (size_t k = 0; k < h; k++) {
            str line = DIM "│" RESET;
            for (size_t j = 0; j < n; j++) {
                int w = 0;
                line += ' ';
                if (head && i == 0) line += BOLD;
                if (k < wrapped[j].size()) { line += wrapped[j][k].first; w = wrapped[j][k].second; }
                line += RESET;
                line.append((size_t)(widths[j] - w + 1 > 0 ? widths[j] - w + 1 : 1), ' ');
                line += DIM "│" RESET;
            }
            out.push_back(std::move(line));
        }
        if (i + 1 < units.size()) bar("├", "┼", "┤");
    }
    bar("└", "┴", "┘");
}

inline bool sp(char c) { return c == ' ' || (c >= 9 && c <= 13); }

// markdown (with formula markers) -> lines
void render_doc(std::vector<str>& out, const str& text, const std::vector<Formula>& fs) {
    std::vector<sv> lines;
    for (size_t i = 0;;) {
        size_t j = text.find('\n', i);
        lines.push_back(sv(text).substr(i, j == str::npos ? str::npos : j - i));
        if (j == str::npos) break;
        i = j + 1;
    }
    bool in_code = false;
    Units us;
    for (size_t i = 0; i < lines.size();) {
        sv line = lines[i], st = trim(line);
        if (!in_code && !st.empty() && st[0] == '|') {
            size_t j = i;
            while (j < lines.size() && !trim(lines[j]).empty() && trim(lines[j])[0] == '|') j++;
            render_table(out, std::vector<sv>(lines.begin() + (long)i, lines.begin() + (long)j), fs);
            i = j;
            continue;
        }
        i++;
        if (st.compare(0, 3, "```") == 0) {
            in_code = !in_code;
            out.push_back(str(DIM "  ") + str(st) + RESET);
            continue;
        }
        if (in_code) {
            out.push_back(str(DIM "  ") + str(line) + RESET);
            continue;
        }
        sv s = line;
        while (!s.empty() && sp(s.back())) s.remove_suffix(1);
        us.clear();
        size_t ind = 0;
        while (ind < s.size() && sp(s[ind])) ind++;
        sv body = s.substr(ind);
        size_t hashes = 0, digits = 0;
        while (hashes < s.size() && s[hashes] == '#') hashes++;
        while (digits < body.size() && isdigit((unsigned char)body[digits])) digits++;
        // list marker length (0 if none): "-", "*", "+", "12.", "12)" followed by whitespace
        size_t mark = 0;
        if (!body.empty() && strchr("-*+", body[0])) mark = 1;
        else if (digits && digits < body.size() && (body[digits] == '.' || body[digits] == ')')) mark = digits + 1;
        if (mark && !(mark < body.size() && sp(body[mark]))) mark = 0;
        if (s.empty()) {
            out.emplace_back();
        } else if (body.size() >= 3 && strchr("-*_", body[0]) && body.find_first_not_of(body[0]) == sv::npos) {
            str hr = DIM;
            for (int k = 0; k < G.cols - 1; k++) hr += "─";
            out.push_back(hr + RESET);
        } else if (hashes >= 1 && hashes <= 6 && hashes < s.size() && sp(s[hashes])) {
            tokenize(us, trim(s.substr(hashes)), fs, HEAD);
            layout(out, us, "", "", HEAD);
        } else if (mark) {
            str first(s.substr(0, ind));
            first += mark == 1 ? sv("•") : body.substr(0, mark);
            first += ' ';
            sv rest = body.substr(mark);
            while (!rest.empty() && sp(rest.front())) rest.remove_prefix(1);
            tokenize(us, rest, fs, "");
            layout(out, us, first, str((size_t)cwidth(first), ' '), "");
        } else if (s[0] == '>') {
            sv rest = s.substr(1);
            if (!rest.empty() && sp(rest[0])) rest.remove_prefix(1);
            tokenize(us, rest, fs, DIM);
            layout(out, us, "│ ", "│ ", DIM);
        } else {
            tokenize(us, body, fs, "");
            layout(out, us, s.substr(0, ind), s.substr(0, ind), "");
        }
    }
}

str local_time(const str& ts) {  // "2026-01-02T03:04:05.678Z" -> "01-02 11:04" in local time
    struct tm tm = {};
    if (sscanf(ts.c_str(), "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
        return "";
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    time_t t = timegm(&tm);
    char b[32];
    localtime_r(&t, &tm);
    strftime(b, sizeof b, "%m-%d %H:%M", &tm);
    return b;
}
}  // namespace

void turn_lines(Turn& t, std::vector<str>* outp) {
    std::vector<str>& out = *outp;
    static const std::vector<Formula> none;
    str rule = DIM;
    for (int k = 0; k < G.cols - 1; k++) rule += "━";
    out.push_back(rule + RESET);
    out.push_back(DIM + local_time(t.ts) + RESET);
    Units us;
    size_t i = 0, nlines = 0;
    for (;; nlines++) {
        size_t j = t.prompt.find('\n', i);
        if (nlines < 4) {
            us.clear();
            tokenize(us, sv(t.prompt).substr(i, j == str::npos ? str::npos : j - i), none, BOLD);
            layout(out, us, nlines ? "  " : "❯ ", "  ", BOLD);
        }
        if (j == str::npos) break;
        i = j + 1;
    }
    if (++nlines > 4) {
        str more = DIM;
        more += T("  …(", "  …(提问还有 ");
        append_int(more, (long)nlines - 4);
        more += T(" more prompt lines)", " 行)");
        out.push_back(more + RESET);
    }
    out.emplace_back();
    extract(t);
    render_doc(out, t.marked, t.fs);
    out.emplace_back();
}

// Kitty placement options: native pixel size; inline images sit on the text baseline, display images
// are centred in their rows; k / vis describe the visible slice when partly scrolled out.
str placement(int id, int c, int r, char kind, int k, int vis) {
    const ImgInfo& im = img_info(id);
    char b[96];
    int chi = (int)G.ch, cwi = (int)G.cw;
    if (kind == 'I') {
        if (im.h > G.ch * 1.15) {
            snprintf(b, sizeof b, "c=%d,r=1", c);
            return b;
        }
        int x = (int)((c * G.cw - im.w) / 2), y = (int)nearbyint(BASELINE * G.ch - im.ht);
        x = x < 0 ? 0 : x > cwi - 1 ? cwi - 1 : x;
        y = y < 0 ? 0 : y > chi - 1 ? chi - 1 : y;
        snprintf(b, sizeof b, "X=%d,Y=%d", x, y);
        return b;
    }
    bool whole = k == 0 && (vis < 0 || vis >= r);
    if (!(c * G.cw >= im.w - 1)) {  // a wide formula that was scaled down
        if (whole) {
            snprintf(b, sizeof b, "c=%d,r=%d", c, r);
            return b;
        }
        int y0 = (int)((double)im.h * k / r), hh = (int)((double)im.h * vis / r);
        if (hh < 1) hh = 1;
        if (hh > im.h - y0) hh = im.h - y0;
        if (hh <= 0) return "";
        snprintf(b, sizeof b, "c=%d,r=%d,y=%d,h=%d", c, vis, y0, hh);
        return b;
    }
    int off = (int)((r * G.ch - im.h) / 2);
    off = off < 0 ? 0 : off > chi - 1 ? chi - 1 : off;
    if (whole) {
        snprintf(b, sizeof b, "Y=%d", off);
        return b;
    }
    int y0 = (int)(k * G.ch - off);
    if (y0 < 0) y0 = 0;
    int hh = (int)(vis * G.ch - (k == 0 ? off : 0));
    if (hh > im.h - y0) hh = im.h - y0;
    if (hh <= 0) return "";
    if (k == 0) snprintf(b, sizeof b, "Y=%d,y=%d,h=%d", off, y0, hh);
    else snprintf(b, sizeof b, "y=%d,h=%d", y0, hh);
    return b;
}
