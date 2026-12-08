// tui.cc: Kitty graphics output, the full-screen pager, and the append-only stream mode.
#include "cctex.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <poll.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#define BOLD "\033[1m"
#define DIM "\033[2m"
#define CODE "\033[36m"
#define REV "\033[7m"
#define RESET "\033[0m"

static void flush(str& o) {
    const char* p = o.data();
    size_t n = o.size();
    while (n) {
        ssize_t w = write(STDOUT_FILENO, p, n);
        if (w > 0) { p += w; n -= (size_t)w; continue; }
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && errno == EAGAIN) {
            struct pollfd pf = {STDOUT_FILENO, POLLOUT, 0};
            poll(&pf, 1, 1000);
            continue;
        }
        break;
    }
    o.clear();
}

// ---------------------------------------------------------------- Kitty graphics
// Send a cached PNG: base64 in chunks of 4096, the control keys only on the first chunk.
static void kitty_transmit(str& o, uint64_t key, sv ctrl) {
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    str png;
    read_file(fpng(key), &png);
    const unsigned char* p = (const unsigned char*)png.data();
    size_t n = png.size(), i = 0;
    o.reserve(o.size() + n * 4 / 3 + 64 + n / 3072 * 16);
    do {
        size_t take = n - i > 3072 ? 3072 : n - i;
        o += "\033_G";
        if (i == 0) { o += ctrl; o += ','; }
        o += i + take < n ? "m=1;" : "m=0;";
        for (size_t e = i + take; i < e; i += 3) {
            unsigned v = (unsigned)p[i] << 16 | (i + 1 < e ? (unsigned)p[i + 1] << 8 : 0) | (i + 2 < e ? p[i + 2] : 0);
            o += B64[v >> 18];
            o += B64[(v >> 12) & 63];
            o += i + 1 < e ? B64[(v >> 6) & 63] : '=';
            o += i + 2 < e ? B64[v & 63] : '=';
        }
        if (i > n) i = n;
        o += "\033\\";
    } while (i < n);
}

static void cursor_right(str& o, int c) {
    o += "\033[";
    append_int(o, c);
    o += 'C';
}

// ---------------------------------------------------------------- rows
// A display formula of r rows becomes r Row entries (k = 0..r-1) so it can be scrolled through.
static void build_rows(Turn& t) {
    std::vector<str> lines;
    turn_lines(t, &lines);
    t.rows.clear();
    t.rows.reserve(lines.size() + 8);
    for (str& line : lines) {
        size_t b, e;
        char kind;
        Row row;
        if (parse_mark(line, 0, &b, &e, &kind, &row.img, &row.c, &row.r) && kind == 'B') {
            row.ind = (int)b;
            for (int k = 0; k < row.r; k++) {
                row.k = k;
                t.rows.push_back(row);
            }
        } else {
            row.img = 0;
            row.text = std::move(line);
            t.rows.push_back(std::move(row));
        }
    }
}

static int ready_count(const Turn& t) {
    int n = 0;
    for (const Formula& f : t.fs) {
        char s = fstatus(f.key);
        n += s == 'o' || s == 'e';
    }
    return n;
}

static void ensure_rows(Turn& t) {
    extract(t);
    int ready = ready_count(t);
    if (t.lay_n == (int)t.texts.size() && t.lay_cols == G.cols && t.lay_cw == G.cw && t.lay_ch == G.ch && t.lay_ready == ready)
        return;
    build_rows(t);
    t.lay_n = (int)t.texts.size();
    t.lay_cols = G.cols;
    t.lay_cw = G.cw;
    t.lay_ch = G.ch;
    t.lay_ready = ready;
}

// ---------------------------------------------------------------- stream mode (-a / --stream)
static off_t events_size() {
    off_t s = file_size(events_path());
    return s < 0 ? 0 : s;
}

// Read the events appended since *pos -> session ids.
static std::vector<str> new_events(off_t* pos) {
    std::vector<str> out;
    off_t size = events_size();
    if (size < *pos) *pos = size;  // the hook trimmed the log
    if (size == *pos) return out;
    int fd = open(events_path().c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return out;
    str data((size_t)(size - *pos), '\0');
    ssize_t n = pread(fd, &data[0], data.size(), *pos);
    close(fd);
    if (n <= 0) return out;
    data.resize((size_t)n);
    size_t last = data.rfind('\n');
    if (last == str::npos) return out;  // incomplete line: next time
    *pos += (off_t)last + 1;
    JVal e;
    for (size_t i = 0; i <= last;) {
        size_t j = data.find('\n', i);
        if (json_parse(sv(data).substr(i, j - i), &e)) {
            str sid = e["session"].s();
            if (!sid.empty()) out.push_back(std::move(sid));
        }
        i = j + 1;
    }
    return out;
}

static void stream_show(str& o, const str& path, Turn& t) {
    extract(t);
    render_formulas(t.fs);
    o += "\n" DIM;
    o += session_info(path).title;
    o += RESET "\n";
    std::vector<str> lines;
    turn_lines(t, &lines);
    for (const str& line : lines) {
        size_t pos = 0, b, e;
        char kind;
        int id, c, r, extra = 0;
        while (parse_mark(line, pos, &b, &e, &kind, &id, &c, &r)) {
            o.append(line, pos, b - pos);
            str ctrl = "a=T,f=100,q=2,C=1," + placement(id, c, r, kind);
            kitty_transmit(o, img_info(id).key, ctrl);
            if (kind == 'I') cursor_right(o, c);
            else extra = r - 1;
            pos = e;
        }
        o.append(line, pos, str::npos);
        o.append((size_t)extra + 1, '\n');  // a display formula occupies r rows
    }
    flush(o);
}

int run_stream(const str& path, int n, bool all) {
    read_geom();
    std::vector<Transcript*> trs;
    str o;
    o += DIM;
    if (!all) {
        Transcript* tr = new Transcript;
        tr->path = path;
        tr->update();
        trs.push_back(tr);
        o += T("cctex: following \"", "cctex:跟随「");
        o += session_info(path).title;
        o += T("\" (Ctrl-C to quit)", "」(Ctrl-C 退出)");
        o += RESET "\n";
        std::vector<Turn*> replied;
        for (Turn& t : tr->turns)
            if (!t.texts.empty()) replied.push_back(&t);
        size_t from = n > 0 && replied.size() > (size_t)n ? replied.size() - (size_t)n : 0;
        for (size_t i = from; i < replied.size(); i++) stream_show(o, path, *replied[i]);
    } else {
        o += T("cctex: showing new replies from all sessions (Ctrl-C to quit)", "cctex:显示所有会话的新回复 (Ctrl-C 退出)");
        o += RESET "\n";
    }
    flush(o);
    off_t pos = events_size();
    for (;;) {
        sleep(1);
        for (const str& sid : new_events(&pos)) {
            str p = transcript_path(sid);
            if (p.empty() || (!all && p != path)) continue;
            Transcript* tr = nullptr;
            for (Transcript* x : trs)
                if (x->path == p) tr = x;
            if (!tr) {
                tr = new Transcript;
                tr->path = p;
                off_t size = file_size(p);
                tr->pos = size > 512 * 1024 ? size - 512 * 1024 : 0;  // a new session: only its tail
                trs.push_back(tr);
            }
            usleep(800000);  // the last block may not be on disk yet when the hook fires
            tr->update();
            for (size_t i = tr->turns.size(); i-- > 0;)
                if (!tr->turns[i].texts.empty()) {
                    stream_show(o, p, tr->turns[i]);
                    break;
                }
        }
    }
}

// ---------------------------------------------------------------- pager
namespace {
enum { K_ESC = 27, K_UP = 0x200000, K_DOWN, K_RIGHT, K_LEFT, K_PGUP, K_PGDN, K_HOME, K_END };
enum { DOC, LIST, HELP };

// Clipboard: pbcopy on macOS; on Linux wl-copy / xclip / xsel, else OSC 52 through the terminal.
static bool copy_text(const str& text) {
#ifdef __APPLE__
    return run({"/usr/bin/pbcopy"}, "", nullptr, text, 5) == 0;
#else
    if (getenv("WAYLAND_DISPLAY") && run({"wl-copy"}, "", nullptr, text, 5) == 0) return true;
    if (getenv("DISPLAY") && (run({"xclip", "-selection", "clipboard"}, "", nullptr, text, 5) == 0 ||
                              run({"xsel", "-b", "-i"}, "", nullptr, text, 5) == 0)) return true;
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    str o = "\033]52;c;";
    for (size_t i = 0; i < text.size(); i += 3) {
        unsigned v = (unsigned char)text[i] << 16;
        if (i + 1 < text.size()) v |= (unsigned char)text[i + 1] << 8;
        if (i + 2 < text.size()) v |= (unsigned char)text[i + 2];
        o += b64[v >> 18 & 63];
        o += b64[v >> 12 & 63];
        o += i + 1 < text.size() ? b64[v >> 6 & 63] : '=';
        o += i + 2 < text.size() ? b64[v & 63] : '=';
    }
    o += "\a";
    return write(STDOUT_FILENO, o.data(), o.size()) == (ssize_t)o.size();
#endif
}

struct Pager {
    Transcript tr;
    str title, session;
    std::vector<Turn*> turns;   // turns that have a reply
    std::vector<int> starts;    // first row of each turn
    int total = 0, top = 0;
    std::vector<char> sent;     // image id -> already transmitted to the terminal
    int mode = DOC;
    std::vector<SessInfo> sessions;
    std::vector<const SessInfo*> items;  // sessions matching the search
    int sel = 0;
    str query, notice;
    bool searching = false, g = false, drop_images = false;
    std::vector<str> other_new; // sessions with a reply we have not looked at
    size_t pending = 0;         // formulas queued for rendering
    double pending_since = 0;
    bool slow = false;
    str o;                      // output buffer, reused between frames

    // ---------- data
    int body_h() const { return G.rows > 1 ? G.rows - 1 : 1; }
    int max_top() const { return total > body_h() ? total - body_h() : 0; }
    int turn_at(int row) const {  // index of the turn containing a row
        if (starts.empty()) return -1;
        auto it = std::upper_bound(starts.begin(), starts.end(), row);
        return it == starts.begin() ? 0 : (int)(it - starts.begin()) - 1;
    }

    void relayout(bool to_bottom = false) {
        read_geom();
        bool bottom = to_bottom || top >= max_top();
        int ti = turn_at(top), off = ti < 0 ? 0 : top - starts[(size_t)ti];
        turns.clear();
        starts.clear();
        total = 0;
        for (Turn& t : tr.turns) {
            if (t.texts.empty()) continue;
            ensure_rows(t);
            turns.push_back(&t);
            starts.push_back(total);
            total += (int)t.rows.size();
        }
        if (bottom) top = max_top();
        else if (ti >= 0 && ti < (int)starts.size()) top = std::min(starts[(size_t)ti] + off, max_top());
        top = std::max(0, std::min(top, max_top()));
    }

    // Hand every formula of this session that is not cached yet to the render thread, in one go.
    void request() {
        size_t before = pending;
        std::vector<const Formula*> fs;
        for (Turn* t : turns)
            for (const Formula& f : t->fs) fs.push_back(&f);
        pending += request_render(fs);
        if (!before && pending) pending_since = now();
    }

    void open(const str& path) {
        tr = Transcript();
        tr.path = path;
        tr.update();
        const SessInfo& si = session_info(path);
        title = si.title;
        session = si.session;
        other_new.erase(std::remove(other_new.begin(), other_new.end(), session), other_new.end());
        drop_images = true;  // the terminal only keeps the images of the session on screen
        top = 0;
        relayout(true);
        request();
    }

    // ---------- drawing
    void place(int id, int c, int r, char kind, int k = 0, int vis = -1) {
        if ((size_t)id >= sent.size()) sent.resize((size_t)id + 64);
        if (!sent[(size_t)id]) {  // every image is transmitted once, then only placed
            str ctrl = "a=t,f=100,q=2,i=";
            append_int(ctrl, id);
            kitty_transmit(o, img_info(id).key, ctrl);
            sent[(size_t)id] = 1;
        }
        str opts = placement(id, c, r, kind, k, vis);
        if (opts.empty()) return;
        o += "\033_Ga=p,i=";
        append_int(o, id);
        o += ",C=1,q=2,";
        o += opts;
        o += "\033\\";
    }

    void move_to(int y) {
        o += "\033[";
        append_int(o, y);
        o += ";1H\033[2K";
    }

    void draw_doc() {
        int bh = body_h(), ti = turn_at(top);
        for (int y = 0; y < bh; y++) {
            move_to(y + 1);
            int idx = top + y;
            if (idx >= total) continue;
            while (ti + 1 < (int)starts.size() && starts[(size_t)ti + 1] <= idx) ti++;
            const Row& row = turns[(size_t)ti]->rows[(size_t)(idx - starts[(size_t)ti])];
            if (!row.img) {
                size_t pos = 0, b, e;
                char kind;
                int id, c, r;
                while (parse_mark(row.text, pos, &b, &e, &kind, &id, &c, &r)) {
                    o.append(row.text, pos, b - pos);
                    place(id, c, 1, 'I');
                    cursor_right(o, c);
                    pos = e;
                }
                o.append(row.text, pos, str::npos);
                o += RESET;
            } else if (row.k == 0 || y == 0) {  // first row of an image, or its lower part at the top edge
                o.append((size_t)row.ind, ' ');
                place(row.img, row.c, row.r, 'B', row.k, std::min(row.r - row.k, bh - y));
            }
        }
    }

    void draw_list() {
        o += "\033[2J\033[H" BOLD;
        o += T(" Sessions", " 选择会话");
        o += RESET DIM;
        o += T("  j/k move · Enter open · 1-9 jump · / search · Esc back", "  j/k 移动 · Enter 打开 · 1-9 直达 · / 搜索 · Esc 返回");
        o += RESET;
        if (searching || !query.empty()) {
            o += T("  search: ", "  搜索: ");
            o += query;
            o += "▏";
        }
        o += "\r\n\r\n";
        int per = std::max(1, (G.rows - 4) / 2), first = sel >= per ? sel - per + 1 : 0;
        for (int n = first; n < (int)items.size() && n < first + per; n++) {
            const SessInfo& x = *items[(size_t)n];
            char tm[32];
            time_t mt = (time_t)x.mtime;
            struct tm lt;
            localtime_r(&mt, &lt);
            strftime(tm, sizeof tm, "%m-%d %H:%M", &lt);
            bool fresh = std::find(other_new.begin(), other_new.end(), x.session) != other_new.end();
            str head = " ";
            head += fresh ? "●" : x.path == tr.path ? "▶" : " ";
            head += ' ';
            head += n - first < 9 ? (char)('1' + n - first) : ' ';
            head += "  ";
            head += short_text(x.named ? x.title : T("(untitled) ", "(未命名) ") + x.title, G.cols - 30);
            head.append((size_t)std::max(1, G.cols - 18 - cwidth(head)), ' ');
            head += tm;
            o += n == sel ? REV : BOLD;
            o += head;
            o += RESET "\033[K\r\n" DIM "      ❯ ";
            str cwd = x.cwd;
            if (!home().empty() && cwd.compare(0, home().size(), home()) == 0) cwd = "~" + cwd.substr(home().size());
            o += short_text(x.last, std::max(8, G.cols - 12 - cwidth(cwd)));
            o += "  ";
            o += cwd;
            o += RESET "\033[K\r\n";
        }
    }

    void draw_help() {
        static const char* const HELP[][3] = {
            {"j / k   ↓ / ↑", "scroll one line (wheel and trackpad too)", "滚动一行(触控板也行)"},
            {"Ctrl-d / Ctrl-u", "half a page", "半页"},
            {"Space / b", "a full page (also Ctrl-f / Ctrl-b)", "整页(Ctrl-f / Ctrl-b 同)"},
            {"gg / G", "top / bottom (Home / End)", "顶部 / 底部(Home / End 同)"},
            {"n / N   } / {", "next / previous turn", "下一轮 / 上一轮"},
            {"H / L   [ / ]   ← / →", "previous / next session", "上一个 / 下一个会话"},
            {"p or s", "session picker (/ searches)", "选会话(列表里 / 搜索)"},
            {"y", "copy this turn's raw reply (with LaTeX)", "复制当前这轮回复原文(含 LaTeX)"},
            {"?", "this help", "本帮助"},
            {"q", "quit", "退出"},
        };
        o += "\033[2J\033[H" BOLD;
        o += T(" Keys", " 按键");
        o += RESET "\r\n\r\n";
        for (auto& h : HELP) {
            o += "  " CODE;
            o += h[0];
            o.append((size_t)std::max(1, 24 - cwidth(h[0])), ' ');
            o += RESET;
            o += T(h[1], h[2]);
            o += "\r\n";
        }
        o += "\r\n" DIM;
        o += T("  cctex " CCTEX_VERSION " · any key to return", "  cctex " CCTEX_VERSION " · 任意键返回");
        o += RESET;
    }

    void draw() {
        o += "\033[?2026h";  // synchronized output: the terminal shows the frame in one go
        if (drop_images) {   // free the previous session's images in the terminal
            o += "\033_Ga=d,d=A,q=2\033\\";
            sent.assign(sent.size(), 0);
            drop_images = false;
        } else {
            o += "\033_Ga=d,d=a,q=2\033\\";
        }
        o += "\033[H";
        if (mode == DOC) draw_doc();
        else if (mode == LIST) draw_list();
        else draw_help();
        // status bar
        str left;
        if (!turns.empty()) {
            int ti = turn_at(top);
            left += T("  turn ", "  第 ");
            append_int(left, ti + 1);
            left += '/';
            append_int(left, (long)turns.size());
            left += T("  ", " 轮  ");
            append_int(left, max_top() ? 100L * top / max_top() : 100);
            left += '%';
        } else {
            left += T("  (no replies yet)", "  (还没有回复)");
        }
        if (pending) {
            left += T("  rendering…", "  渲染公式…");
            // Tectonic fetches its packages the first time; say so instead of looking stuck
            if (slow) left += T(" (first run downloads TeX packages)", "(首次要下载 TeX 包)");
        }
        str right = !notice.empty() ? notice
                    : !other_new.empty() ? T("● another session has a new reply · p", "● 其他会话有新回复,按 p")
                    : T("p sessions  ? help  q quit", "p 选会话  ? 帮助  q 退出");
        // the title gets what is left, at most half the width
        int room = G.cols - cwidth(left) - cwidth(right) - 3;
        left = " " + short_text(title, std::max(8, std::min(G.cols / 2, room))) + left;
        if (cwidth(left) + cwidth(right) + 2 > G.cols) right = short_text(right, std::max(0, G.cols - cwidth(left) - 2));
        o += "\033[";
        append_int(o, G.rows);
        o += ";1H\033[2K" REV;
        o += left;
        o.append((size_t)std::max(1, G.cols - cwidth(left) - cwidth(right) - 1), ' ');
        o += right;
        o += " " RESET "\033[?2026l";
        flush(o);
        notice.clear();
    }

    // ---------- session list
    void load_sessions() {
        sessions.clear();
        for (const str& f : recent_transcripts(30)) sessions.push_back(session_info(f));
    }
    void filter() {
        items.clear();
        str q = lower(query);
        for (const SessInfo& x : sessions)
            if (q.empty() || lower(x.title + " " + x.last).find(q) != str::npos) items.push_back(&x);
    }
    int current_index() const {
        for (size_t i = 0; i < sessions.size(); i++)
            if (sessions[i].path == tr.path) return (int)i;
        return -1;
    }
    void open_list() {
        load_sessions();
        query.clear();
        searching = false;
        filter();
        sel = std::max(0, current_index());
        mode = LIST;
    }
    void open_item(int i) {
        str path = items[(size_t)i]->path;
        mode = DOC;
        open(path);
    }

    void list_key(int k) {
        if (searching) {
            if (k == '\r' || k == '\n') searching = false;
            else if (k == K_ESC) { searching = false; query.clear(); }
            else if (k == 0x7f || k == 8) {
                while (!query.empty() && ((unsigned char)query.back() & 0xC0) == 0x80) query.pop_back();
                if (!query.empty()) query.pop_back();
            } else if (k >= 0x20 && k < K_UP) put_utf8(query, (uint32_t)k);
            filter();
            sel = 0;
            return;
        }
        int n = (int)items.size(), per = std::max(1, (G.rows - 4) / 2), first = sel >= per ? sel - per + 1 : 0;
        if (k == '/') searching = true;
        else if (k == 'j' || k == K_DOWN) sel = std::min(sel + 1, std::max(0, n - 1));
        else if (k == 'k' || k == K_UP) sel = std::max(sel - 1, 0);
        else if ((k == '\r' || k == '\n' || k == 'l' || k == K_RIGHT) && sel < n) open_item(sel);
        else if (k >= '1' && k <= '9' && first + k - '1' < n) open_item(first + k - '1');
        else if (k == K_ESC || k == 'q' || k == 'h' || k == K_LEFT || k == 'p' || k == 's') mode = DOC;
    }

    // ---------- keys (false = quit)
    bool key(int k) {
        int bh = body_h();
        if (k == 3) return false;
        if (mode == HELP) { mode = DOC; return true; }
        if (mode == LIST) { list_key(k); return true; }
        bool was_g = g;
        g = false;
        switch (k) {
            case 'g': if (was_g) top = 0; else g = true; break;
            case 'j': case K_DOWN: case 5: top++; break;
            case 'k': case K_UP: case 25: top--; break;
            case 4: top += bh / 2; break;
            case 21: top -= bh / 2; break;
            case ' ': case 6: case K_PGDN: top += bh - 1; break;
            case 'b': case 2: case K_PGUP: top -= bh - 1; break;
            case 'G': case K_END: top = max_top(); break;
            case K_HOME: top = 0; break;
            case 'n': case '}': {
                auto it = std::upper_bound(starts.begin(), starts.end(), top);
                top = it == starts.end() ? max_top() : *it;
                break;
            }
            case 'N': case '{': {
                auto it = std::lower_bound(starts.begin(), starts.end(), top);
                top = it == starts.begin() ? 0 : it[-1];
                break;
            }
            case 'H': case 'L': case '[': case ']': case K_LEFT: case K_RIGHT: {
                if (sessions.empty()) load_sessions();
                bool prev = k == 'H' || k == '[' || k == K_LEFT;
                int nxt = current_index() + (prev ? -1 : 1);
                if (nxt >= 0 && nxt < (int)sessions.size()) {
                    str path = sessions[(size_t)nxt].path;
                    open(path);
                    append_int(notice, nxt + 1);
                    notice += '/';
                    append_int(notice, (long)sessions.size());
                } else {
                    notice = prev ? T("already at the newest session", "已经是最新的会话") : T("already at the oldest session", "已经是最旧的会话");
                }
                break;
            }
            case 'p': case 's': open_list(); break;
            case '?': mode = HELP; break;
            case 'y':
                if (!turns.empty()) {
                    int ti = turn_at(top);
                    bool ok = copy_text(turns[(size_t)ti]->reply());
                    notice = ok ? T("copied turn ", "已复制第 ") : T("copy failed, turn ", "复制失败,第 ");
                    append_int(notice, ti + 1);
                    notice += T("", " 轮");
                }
                break;
            case 'q': return false;
        }
        top = std::max(0, std::min(top, max_top()));
        return true;
    }
};

// Decode the bytes read from the terminal into keys.
struct Keys {
    unsigned char buf[512];
    size_t n = 0, i = 0;
    bool fill(int fd) {
        ssize_t r = read(fd, buf, sizeof buf);
        if (r <= 0) return r < 0 && (errno == EINTR || errno == EAGAIN);
        n = (size_t)r;
        i = 0;
        return true;
    }
    bool more() const { return i < n; }
    int next(int fd) {
        unsigned char c = buf[i++];
        if (c != 27) {
            if (c < 0xC0) return c;
            uint32_t cp;
            int len = utf8_dec((const char*)buf + i - 1, (const char*)buf + n, &cp);
            i += (size_t)len - 1;
            return (int)cp;
        }
        if (i >= n) {  // a lone ESC, or the rest of an escape sequence still on its way
            struct pollfd pf = {fd, POLLIN, 0};
            if (poll(&pf, 1, 30) <= 0 || !fill(fd) || n == 0) { n = i = 0; return K_ESC; }
        }
        if (buf[i] != '[' && buf[i] != 'O') return K_ESC;
        size_t s = ++i;
        while (i < n && !(buf[i] >= 0x40 && buf[i] <= 0x7E)) i++;  // parameters, then one final byte
        if (i >= n) return K_ESC;
        unsigned char fin = buf[i++];
        int num = atoi((const char*)buf + s);
        switch (fin) {
            case 'A': return K_UP;
            case 'B': return K_DOWN;
            case 'C': return K_RIGHT;
            case 'D': return K_LEFT;
            case 'H': return K_HOME;
            case 'F': return K_END;
            case '~': return num == 5 ? K_PGUP : num == 6 ? K_PGDN : num == 1 || num == 7 ? K_HOME : num == 4 || num == 8 ? K_END : K_ESC;
        }
        return K_ESC;
    }
};

int sig_fd = -1;
void on_signal(int sig) {
    int e = errno;
    char c = sig == SIGWINCH ? 'w' : 'q';
    (void)!write(sig_fd, &c, 1);
    errno = e;
}
}  // namespace

int run_tui(const str& path, bool pick) {
    int fd = STDIN_FILENO, wake[2];
    struct termios old, raw;
    if (tcgetattr(fd, &old) != 0 || pipe(wake) != 0) return 1;
    for (int p : wake) {
        fcntl(p, F_SETFD, FD_CLOEXEC);
        fcntl(p, F_SETFL, O_NONBLOCK);
    }
    worker_start(wake[1]);
    sig_fd = wake[1];
    struct sigaction sa = {};
    sa.sa_handler = on_signal;
    for (int s : {SIGWINCH, SIGINT, SIGTERM, SIGHUP}) sigaction(s, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    raw = old;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(fd, TCSADRAIN, &raw);

    static Pager pg;
    pg.o = "\033[?1049h\033[?25l\033[?1007h";  // alternate screen, hide the cursor, wheel -> arrow keys
    pg.open(path);
    if (pick) pg.open_list();
    pg.draw();
    off_t epos = events_size();
    double next_check = now() + 1.0;
    Keys keys;
    for (bool running = true; running;) {
        double left = next_check - now();
        if (left < 0) left = 0;
        struct timeval tv = {(time_t)left, (suseconds_t)((left - (time_t)left) * 1e6)};
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(fd, &rd);
        FD_SET(wake[0], &rd);
        int r = select(wake[0] + 1, &rd, nullptr, nullptr, &tv);  // idle: asleep here
        bool dirty = false;
        if (r > 0 && FD_ISSET(wake[0], &rd)) {
            char b[256];
            ssize_t n = read(wake[0], b, sizeof b);
            bool resized = false, rendered = false;
            for (ssize_t i = 0; i < n; i++) {
                if (b[i] == 'w') resized = true;
                else if (b[i] == '.') rendered = true;
                else running = false;
            }
            if (rendered) {
                bool trouble = false;
                size_t done = worker_drain(&trouble);
                pg.pending -= std::min(done, pg.pending);
                if (trouble) pg.notice = T("TeX could not run (offline on the first run?); see cctex doctor", "TeX 没跑起来(首次运行没网?),见 cctex doctor");
                if (!pg.pending) pg.slow = false;
            }
            if (resized || rendered) {
                pg.relayout();
                dirty = true;
            }
        }
        if (r > 0 && FD_ISSET(fd, &rd)) {
            if (!keys.fill(fd)) break;  // the terminal went away
            while (running && keys.more()) running = pg.key(keys.next(fd));
            dirty = true;
        }
        if (now() >= next_check) {  // once a second: two stat() calls, nothing else unless something changed
            next_check = now() + 1.0;
            if (pg.tr.update()) {
                pg.relayout();
                pg.request();
                dirty = true;
            }
            if (pg.pending && !pg.slow && g_engine == ENGINE_TECTONIC && now() - pg.pending_since > 5) pg.slow = dirty = true;
            for (const str& sid : new_events(&epos))
                if (sid != pg.session && std::find(pg.other_new.begin(), pg.other_new.end(), sid) == pg.other_new.end()) {
                    pg.other_new.push_back(sid);
                    dirty = true;
                }
        }
        if (dirty && running) pg.draw();
    }
    tcsetattr(fd, TCSADRAIN, &old);
    pg.o = "\033_Ga=d,d=A,q=2\033\\\033[?1007l\033[?25h\033[?1049l";
    flush(pg.o);
    return 0;
}
