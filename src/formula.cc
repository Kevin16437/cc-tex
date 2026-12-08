// formula.cc: formula extraction, content-addressed cache, TeX engines, background render thread.
#include "cctex.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>

int g_engine = ENGINE_NONE, g_dpi = 0;
double g_scale = 1.1;
str g_fg = "d0d0d0";
static str g_latex, g_dvipng, g_tectonic;

// No amssymb: it clashes with newtxmath, which already covers it.
// latex + dvipng: dvipng reads the baseline from preview's tightpage specials (--depth/--height).
static const char PREAMBLE_LATEX[] =
    "\\documentclass[12pt]{article}\n"
    "\\usepackage{amsmath,mathtools}\n"
    "\\usepackage{newtxtext,newtxmath}\n"
    "\\usepackage{bm}\n"
    "\\usepackage[active,tightpage]{preview}\n"
    "\\pagestyle{empty}\n"
    "\\begin{document}\n";
// Tectonic (XeTeX -> PDF).  Same fonts, but newtxtext would pull in fontspec and expl3 under XeTeX, so
// the Type 1 newtx text family is selected directly (fewer downloads, faster runs).  One page per
// formula; a minimal `preview` writes each box size to the log as "CCTEX:<ht>,<dp>,<wd>", which tells
// the rasterizer where the baseline is.  2pt of padding keeps overshooting ink on the page.
static const char PREAMBLE_TECTONIC[] =
    "\\documentclass[12pt]{article}\n"
    "\\usepackage[T1]{fontenc}\n"
    "\\renewcommand{\\rmdefault}{ntxtlf}\n"
    "\\usepackage{amsmath,mathtools}\n"
    "\\usepackage{newtxmath}\n"
    "\\usepackage{bm}\n"
    "\\pagestyle{empty}\n"
    "\\newbox\\cctexbox\n"
    "\\newenvironment{preview}{\\setbox\\cctexbox\\hbox\\bgroup}{\\egroup\n"
    " \\immediate\\write-1{CCTEX:\\the\\ht\\cctexbox,\\the\\dp\\cctexbox,\\the\\wd\\cctexbox}%\n"
    " \\pdfpagewidth=\\dimexpr\\wd\\cctexbox+4pt\\relax\n"
    " \\pdfpageheight=\\dimexpr\\ht\\cctexbox+\\dp\\cctexbox+4pt\\relax\n"
    " \\hoffset=-1in \\voffset=-1in\n"
    " \\shipout\\vbox{\\kern2pt\\hbox{\\kern2pt\\box\\cctexbox}}}\n"
    "\\begin{document}\n";

static const char* preamble() { return g_engine == ENGINE_TECTONIC ? PREAMBLE_TECTONIC : PREAMBLE_LATEX; }

const char* engine_name(int e) { return e == ENGINE_LATEX ? "latex" : e == ENGINE_TECTONIC ? "tectonic" : "none"; }

str g_latex_missing;  // packages the latex route needs but this TeX installation lacks

// latex + dvipng, only if the TeX installation has the packages the preamble loads (small
// distributions such as BasicTeX or texlive-latex-base lack newtx/preview; then Tectonic is better).
str engine_path(int e) {
    if (e == ENGINE_LATEX) {
        str l = which("latex", "/Library/TeX/texbin"), d = which("dvipng", "/Library/TeX/texbin");
        if (l.empty() || d.empty()) return "";
        static const char* need[] = {"amsmath.sty", "mathtools.sty", "newtxmath.sty", "newtxtext.sty", "bm.sty", "preview.sty"};
        std::vector<str> argv{l.substr(0, l.rfind('/')) + "/kpsewhich"};
        for (const char* n : need) argv.push_back(n);
        // kpsewhich takes ~0.1 s, so its answer is cached until the TeX installation changes.
        struct stat st;
        str key = l + "|", memo = base_dir() + "/latex-check", old;
        append_int(key, stat(argv[0].c_str(), &st) == 0 ? (long)(ST_MTIME(st)) : 0L);
        str lsr = l.substr(0, l.rfind('/'));
        if (stat((lsr + "/../../texmf-dist/ls-R").c_str(), &st) == 0 || stat((lsr + "/../share/texmf-dist/ls-R").c_str(), &st) == 0) {
            key += "|";
            append_int(key, (long)(ST_MTIME(st)));
        }
        if (read_file(memo, &old) && old.compare(0, key.size() + 1, key + "\n") == 0) {
            g_latex_missing = old.substr(key.size() + 1);
            return g_latex_missing.empty() ? l : "";
        }
        str out;
        g_latex_missing.clear();
        if (run(argv, "", &out, {}, 20) < 0) return l;  // no kpsewhich: just try
        for (const char* n : need)
            if (out.find(str("/") + n) == str::npos) g_latex_missing += (g_latex_missing.empty() ? "" : " ") + str(n, strlen(n) - 4);
        mkdirs(base_dir());
        write_file(memo, key + "\n" + g_latex_missing);
        return g_latex_missing.empty() ? l : "";
    }
    if (e == ENGINE_TECTONIC)
        return which("tectonic", ("/opt/homebrew/bin:/usr/local/bin:" + home() + "/.local/bin").c_str());
    return "";
}

void engine_init() {
    if (const char* s = getenv("CCTEX_SCALE")) {
        double v = atof(s);
        if (v > 0.2 && v < 10) g_scale = v;
    }
    if (const char* s = getenv("CCTEX_DPI")) g_dpi = atoi(s) > 0 ? atoi(s) : 0;
    if (const char* s = getenv("CCTEX_FG")) {  // "rgb 0.82 0.82 0.82" (TeX style) or "#d0d0d0"
        double r, g, b;
        str v = lower(s[0] == '#' ? s + 1 : s);
        if (sscanf(s, "rgb %lf %lf %lf", &r, &g, &b) == 3 && r >= 0 && r <= 1 && g >= 0 && g <= 1 && b >= 0 && b <= 1) {
            char hex[8];
            snprintf(hex, sizeof hex, "%02x%02x%02x", (int)(r * 255 + .5), (int)(g * 255 + .5), (int)(b * 255 + .5));
            g_fg = hex;
        } else if (v.size() == 6 && v.find_first_not_of("0123456789abcdef") == str::npos) {
            g_fg = v;
        }
    }
    const char* want = getenv("CCTEX_ENGINE");
    bool force_latex = want && !strcmp(want, "latex"), force_tectonic = want && !strcmp(want, "tectonic");
    g_engine = ENGINE_NONE;
    if (want && !strcmp(want, "none")) return;  // text only: formulas stay as grey source
    if (!force_tectonic && !(g_latex = engine_path(ENGINE_LATEX)).empty()) {
        g_dvipng = which("dvipng", "/Library/TeX/texbin");
        g_engine = ENGINE_LATEX;
        // helpers spawned by latex/dvipng (kpsewhich, mktexpk) must be reachable too
        str path = g_latex.substr(0, g_latex.rfind('/')) + ":" + (getenv("PATH") ? getenv("PATH") : "");
        setenv("PATH", path.c_str(), 1);
    } else if (!force_latex && !(g_tectonic = engine_path(ENGINE_TECTONIC)).empty()) {
        g_engine = ENGINE_TECTONIC;
    }
}

// ---------------------------------------------------------------- extraction
static const char* kind_name(char k) { return k == 'i' ? "inline" : k == 'd' ? "display" : "env"; }

static uint64_t fkey(char kind, const str& tex) {
    str s = kind_name(kind);
    s += '|'; s += tex; s += '|';
    append_int(s, g_dpi);
    s += '|'; s += g_fg; s += '|'; s += preamble(); s += '|'; s += engine_name(g_engine);
    return sha1_key(s);
}

static const size_t npos = str::npos;

namespace {
struct Ex {
    std::vector<str> prot;
    std::vector<Formula>* fs;
    void protect(str& o, sv m) {
        o += '\x01'; append_int(o, (long)prot.size()); o += '\x01';
        prot.emplace_back(m);
    }
    void add(str& o, char kind, sv tex) {
        str t(trim(tex));
        o += '\0'; append_int(o, (long)fs->size()); o += '\0';
        uint64_t k = fkey(kind, t);
        fs->push_back({kind, std::move(t), k});
    }
};
// ```...``` (to the closing fence or the end of the text)
str pass_fences(const str& t, Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find("```", i);
        if (b == npos) break;
        size_t e = t.find("```", b + 3);
        e = e == npos ? t.size() : e + 3;
        o.append(t, i, b - i);
        x.protect(o, sv(t).substr(b, e - b));
        i = e;
    }
    o.append(t, i, npos);
    return o;
}

// `code`
str pass_code(const str& t, Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find('`', i);
        if (b == npos) break;
        size_t e = t.find('`', b + 1);
        if (e == npos) break;
        if (e == b + 1 || memchr(t.data() + b, '\n', e - b)) {
            o.append(t, i, b + 1 - i);
            i = b + 1;
            continue;
        }
        o.append(t, i, b - i);
        x.protect(o, sv(t).substr(b, e + 1 - b));
        i = e + 1;
    }
    o.append(t, i, npos);
    return o;
}

// open ... close with at least one character in between
str pass_delim(const str& t, sv open, sv close, char kind, bool multiline, Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find(open, i);
        if (b == npos) break;
        size_t cs = b + open.size();
        size_t e = cs + 1 <= t.size() ? t.find(close, cs + 1) : npos;
        if (e == npos) break;  // no closing delimiter anywhere after this point
        if (!multiline && memchr(t.data() + cs, '\n', e - cs)) {
            o.append(t, i, b + 1 - i);
            i = b + 1;
            continue;
        }
        o.append(t, i, b - i);
        x.add(o, kind, sv(t).substr(cs, e - cs));
        i = e + close.size();
    }
    o.append(t, i, npos);
    return o;
}

// \begin{equation|align|gather|multline[*]} ... \end{same}
str pass_env(const str& t, Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find("\\begin{", i);
        if (b == npos) break;
        size_t nb = b + 7, ne = t.find('}', nb);
        if (ne != npos && ne - nb <= 9) {
            sv name = sv(t).substr(nb, ne - nb), base = name;
            if (!base.empty() && base.back() == '*') base.remove_suffix(1);
            if (base == "equation" || base == "align" || base == "gather" || base == "multline") {
                str endtag = "\\end{" + str(name) + "}";
                size_t en = t.find(endtag, ne + 2);
                if (en != npos) {
                    o.append(t, i, b - i);
                    x.add(o, 'e', sv(t).substr(b, en + endtag.size() - b));
                    i = en + endtag.size();
                    continue;
                }
            }
        }
        o.append(t, i, nb - i);
        i = nb;
    }
    o.append(t, i, npos);
    return o;
}

bool space_at(const str& t, size_t i) {  // is the code point starting at byte i whitespace?
    uint32_t cp;
    utf8_dec(t.data() + i, t.data() + t.size(), &cp);
    return is_space(cp);
}

// $...$ on one line, not starting/ending with a space, not a plain number like $5.00$
str pass_dollar(const str& t, Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find('$', i);
        if (b == npos) break;
        size_t cs = b + 1, e = npos;
        bool ok = !(b > 0 && (t[b - 1] == '\\' || t[b - 1] == '$')) && cs < t.size() && t[cs] != '$' && !space_at(t, cs);
        if (ok) {
            e = t.find('$', cs);
            ok = e != npos && !memchr(t.data() + cs, '\n', e - cs) && !(e + 1 < t.size() && t[e + 1] == '$');
        }
        if (ok) {
            size_t l = e - 1;
            while (l > cs && ((unsigned char)t[l] & 0xC0) == 0x80) l--;
            ok = !space_at(t, l);
        }
        if (!ok) {
            o.append(t, i, b + 1 - i);
            i = b + 1;
            continue;
        }
        sv tex = sv(t).substr(cs, e - cs);
        if (tex.find_first_not_of("0123456789.,") == sv::npos) {
            o.append(t, i, e + 1 - i);
        } else {
            o.append(t, i, b - i);
            x.add(o, 'i', tex);
        }
        i = e + 1;
    }
    o.append(t, i, npos);
    return o;
}

str restore(const str& t, const Ex& x) {
    str o;
    size_t i = 0;
    for (;;) {
        size_t b = t.find('\x01', i);
        if (b == npos) break;
        size_t e = b + 1;
        while (e < t.size() && isdigit((unsigned char)t[e])) e++;
        o.append(t, i, b - i);
        if (e > b + 1 && e < t.size() && t[e] == '\x01') {
            size_t n = (size_t)atol(t.c_str() + b + 1);
            if (n < x.prot.size()) o += x.prot[n];
            i = e + 1;
        } else {
            o += '\x01';
            i = b + 1;
        }
    }
    o.append(t, i, npos);
    return o;
}
}  // namespace

// Formulas become \0<index>\0 markers; fenced code and code spans are left alone.
void extract_text(const str& text, str* marked, std::vector<Formula>* fs) {
    fs->clear();
    if (text.find_first_of("$\\") == npos) {  // nothing that could be a formula
        *marked = text;
        return;
    }
    Ex x;
    x.fs = fs;
    str t = pass_fences(text, x);
    t = pass_code(t, x);
    t = pass_delim(t, "$$", "$$", 'd', true, x);
    t = pass_delim(t, "\\[", "\\]", 'd', true, x);
    t = pass_env(t, x);
    t = pass_delim(t, "\\(", "\\)", 'i', false, x);
    t = pass_dollar(t, x);
    if (!x.prot.empty()) t = restore(restore(t, x), x);
    *marked = std::move(t);
}

void extract(Turn& t) {
    if (t.ex_n == (int)t.texts.size()) return;
    extract_text(t.reply(), &t.marked, &t.fs);
    t.ex_n = (int)t.texts.size();
}

// ---------------------------------------------------------------- cache status
static std::unordered_map<uint64_t, char>& status_map() {
    static std::unordered_map<uint64_t, char> m;
    return m;
}

str fpng(uint64_t key) { return fcache_dir() + "/" + key_hex(key) + ".png"; }

static char disk_status(uint64_t key) {
    str base = fcache_dir() + "/" + key_hex(key);
    if (exists(base + ".d")) return 'o';
    if (exists(base + ".err")) return 'e';
    return 't';
}

char fstatus(uint64_t key) {  // UI thread only
    auto& m = status_map();
    auto it = m.find(key);
    if (it != m.end()) return it->second;
    // "todo" is remembered too: only the render thread changes it, and its results come back through
    // worker_drain(), so a redraw never has to touch the disk again.
    return m[key] = disk_status(key);
}

// ---------------------------------------------------------------- typesetting
// One preview box per formula; display environments become their unnumbered inner forms.
static str body(const Formula& f) {
    // \mbox: preview sets its content as a paragraph, which would break a wide formula at \textwidth
    if (f.kind == 'i') return "\\begin{preview}\\mbox{$" + f.tex + "$}\\end{preview}";
    str tex = f.tex;
    size_t ne;
    if (f.kind == 'e' && tex.compare(0, 7, "\\begin{") == 0 && (ne = tex.find('}')) != npos) {
        str name = tex.substr(7, ne - 7), endtag = "\\end{" + name + "}";
        size_t en = tex.rfind(endtag);
        if (en != npos && en > ne) {
            str inner;
            for (size_t i = ne + 1; i < en;) {
                if (tex[i] == '\\') {
                    sv rest = sv(tex).substr(i, en - i);
                    size_t skip = 0;
                    for (const char* cmd : {"\\label{", "\\tag{", "\\tag*{"})
                        if (rest.compare(0, strlen(cmd), cmd) == 0) {
                            size_t c = rest.find('}');
                            if (c != sv::npos) skip = c + 1;
                        }
                    if (!skip && rest.compare(0, 6, "\\notag") == 0) skip = 6;
                    if (!skip && rest.compare(0, 9, "\\nonumber") == 0) skip = 9;
                    if (skip) { i += skip; continue; }
                }
                inner += tex[i++];
            }
            if (!name.empty() && name.back() == '*') name.pop_back();
            const char* nw = name == "equation" ? "" : name == "gather" ? "gathered" : name == "multline" ? "multlined" : "aligned";
            tex = *nw ? str("\\begin{") + nw + "}" + inner + "\\end{" + nw + "}" : inner;
        }
    }
    return "\\begin{preview}\\mbox{$\\displaystyle " + tex + "$}\\end{preview}";
}

struct Out {
    str png;
    int ht, dp;
};

// Typeset `n` bodies already written to <work>/f.tex -> one PNG + (height, depth) per formula.
// OK, a TeX error (worth isolating and remembering), or trouble that says nothing about the formulas
// (engine not runnable, packages not downloadable): those are simply tried again on the next start.
enum { TS_OK, TS_TEX_ERROR, TS_TROUBLE };

static bool missing_file(const str& log) { return log.find("not found") != npos || log.find("not loadab") != npos; }

static int typeset(const str& work, size_t n, std::vector<Out>* out) {
    str log;
    char num[16];
    snprintf(num, sizeof num, "%d", g_dpi);
    if (g_engine == ENGINE_LATEX) {
        int rc = run({g_latex, "-interaction=nonstopmode", "-halt-on-error", "f.tex"}, work, &log, {}, 60);
        if (rc != 0) return rc < 0 ? TS_TROUBLE : TS_TEX_ERROR;
        char fg[48];
        unsigned c = (unsigned)strtoul(g_fg.c_str(), nullptr, 16);
        snprintf(fg, sizeof fg, "rgb %.3f %.3f %.3f", (c >> 16) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0);
        run({g_dvipng, "-T", "tight", "-D", num, "--depth", "--height", "-bg", "Transparent", "-fg", fg, "-o",
             "p%03d.png", "f.dvi"}, work, &log, {}, 60);
        // "... depth=3 height=14 ..." once per page
        for (size_t p = 0; (p = log.find("depth=", p)) != npos; p += 6) {
            size_t h = log.find("height=", p);
            if (h == npos) break;
            out->push_back({"", atoi(log.c_str() + h + 7), atoi(log.c_str() + p + 6)});
        }
    } else if (g_engine == ENGINE_TECTONIC) {
        // Offline first (no network round trip); go online only if the bundle cache lacks a file.
        int rc = run({g_tectonic, "-C", "--keep-logs", "--reruns", "0", "--chatter", "minimal", "f.tex"}, work, &log, {}, 120);
        if (rc != 0) {
            // A real TeX error leaves a log without "not found"; anything else (no log at all, a font or
            // package that is not in the local bundle cache yet) is worth one online run.
            str tl;
            if (read_file(work + "/f.log", &tl) && !missing_file(tl)) return TS_TEX_ERROR;
            unlink((work + "/f.log").c_str());
            rc = run({g_tectonic, "--keep-logs", "--reruns", "0", "--chatter", "minimal", "f.tex"}, work, &log, {}, 900);
            if (rc != 0) return read_file(work + "/f.log", &tl) && tl.find("\n! ") != npos && !missing_file(tl) ? TS_TEX_ERROR : TS_TROUBLE;
        }
        // The rasterizer runs as a short-lived child so CoreGraphics never loads into the viewer itself.
        if (run({self_path(), "__raster", work, num, g_fg}, work, &log, {}, 120) != 0) return TS_TROUBLE;
        for (const char* p = log.c_str(); *p;) {  // "<height> <depth>\n" per page
            char* e;
            int ht = (int)strtol(p, &e, 10);
            if (e == p) break;
            int dp = (int)strtol(e, &e, 10);
            out->push_back({"", ht, dp});
            p = *e ? e + 1 : e;
        }
    } else {
        return TS_TROUBLE;
    }
    if (out->size() != n) return TS_TEX_ERROR;
    for (size_t i = 0; i < n; i++) {
        char name[32];
        snprintf(name, sizeof name, "p%03zu.png", i + 1);
        (*out)[i].png = work + "/" + name;
        if (!exists((*out)[i].png)) return TS_TEX_ERROR;
    }
    return TS_OK;
}

typedef std::vector<std::pair<uint64_t, char>> Results;

// Compile fs[lo, hi) in one TeX run; on failure split in half to isolate the broken formulas.
static void render_range(const std::vector<const Formula*>& fs, size_t lo, size_t hi, const str& work, Results* res) {
    mkdir(work.c_str(), 0755);
    str tex = preamble();
    for (size_t i = lo; i < hi; i++) { tex += body(*fs[i]); tex += '\n'; }
    tex += "\\end{document}\n";
    std::vector<Out> out;
    int rc = write_file(work + "/f.tex", tex) ? typeset(work, hi - lo, &out) : TS_TROUBLE;
    if (rc == TS_TROUBLE) {
        for (size_t i = lo; i < hi; i++) res->emplace_back(fs[i]->key, 'x');
    } else if (rc == TS_OK) {
        for (size_t i = lo; i < hi; i++) {
            str base = fcache_dir() + "/" + key_hex(fs[i]->key);
            char d[32];
            snprintf(d, sizeof d, "%d %d", out[i - lo].ht, out[i - lo].dp);
            // .d is written last: its existence marks the formula as ready
            bool ok = rename(out[i - lo].png.c_str(), (base + ".png").c_str()) == 0 && write_file(base + ".d", d);
            res->emplace_back(fs[i]->key, ok ? 'o' : 'x');
        }
    } else if (hi - lo == 1) {
        write_file(fcache_dir() + "/" + key_hex(fs[lo]->key) + ".err", "");  // never retried
        res->emplace_back(fs[lo]->key, 'e');
    } else {
        size_t mid = lo + (hi - lo) / 2;
        render_range(fs, lo, mid, work + "/a", res);
        render_range(fs, mid, hi, work + "/b", res);
    }
}

static void render_batch(const std::vector<Formula>& fs, Results* res) {
    if (g_engine == ENGINE_NONE) return;
    std::vector<const Formula*> todo;
    std::unordered_map<uint64_t, char> seen;
    for (const Formula& f : fs)
        if (seen.emplace(f.key, 1).second) {
            char s = disk_status(f.key);
            if (s == 't') todo.push_back(&f);
            else res->emplace_back(f.key, s);
        }
    if (todo.empty()) return;
    mkdirs(fcache_dir());
    str work = fcache_dir() + "/.work-XXXXXX";  // same filesystem as the cache: rename() is atomic
    if (!mkdtemp(&work[0])) return;
    render_range(todo, 0, todo.size(), work, res);
    rm_rf(work);
}

void render_formulas(const std::vector<Formula>& fs) {
    Results res;
    render_batch(fs, &res);
    for (auto& r : res) status_map()[r.first] = r.second;
}

// ---------------------------------------------------------------- background thread
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static std::vector<Formula> queue_;
static Results done_;
static int wake_fd = -1;

static void* worker(void*) {
    for (;;) {
        std::vector<Formula> batch;
        pthread_mutex_lock(&mu);
        while (queue_.empty()) pthread_cond_wait(&cv, &mu);
        // at most 96 formulas per run, so a huge session fills in progressively
        size_t n = queue_.size() < 96 ? queue_.size() : 96;
        batch.assign(queue_.begin(), queue_.begin() + (long)n);
        queue_.erase(queue_.begin(), queue_.begin() + (long)n);
        pthread_mutex_unlock(&mu);
        Results res;
        render_batch(batch, &res);
        // exactly one result per queued formula; anything unaccounted for (disk full...) is "trouble"
        std::unordered_map<uint64_t, char> got(res.begin(), res.end());
        res.clear();
        for (const Formula& f : batch) {
            auto it = got.find(f.key);
            res.emplace_back(f.key, it == got.end() ? 'x' : it->second);
        }
        pthread_mutex_lock(&mu);
        done_.insert(done_.end(), res.begin(), res.end());
        pthread_mutex_unlock(&mu);
        (void)!write(wake_fd, ".", 1);
    }
    return nullptr;
}

void worker_start(int fd) { wake_fd = fd; }

static void worker_spawn() {  // the thread is created on first use: a session without math never has one
    static bool started = false;
    if (started) return;
    started = true;
    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_create(&th, &at, worker, nullptr);
    pthread_attr_destroy(&at);
}

// Queue the formulas that are not in the cache yet (each key once), as one batch for one TeX run.
// Returns how many were queued.
size_t request_render(const std::vector<const Formula*>& fs) {
    if (g_engine == ENGINE_NONE) return 0;
    std::vector<Formula> add;
    for (const Formula* f : fs)
        if (fstatus(f->key) == 't') {
            status_map()[f->key] = 'q';
            add.push_back(*f);
        }
    if (add.empty()) return 0;
    worker_spawn();
    pthread_mutex_lock(&mu);
    queue_.insert(queue_.end(), add.begin(), add.end());
    pthread_cond_signal(&cv);
    pthread_mutex_unlock(&mu);
    return add.size();
}

size_t worker_drain(bool* trouble) {
    Results res;
    pthread_mutex_lock(&mu);
    res.swap(done_);
    pthread_mutex_unlock(&mu);
    for (auto& r : res) {
        status_map()[r.first] = r.second;
        if (r.second == 'x') *trouble = true;
    }
    return res.size();
}

// ---------------------------------------------------------------- housekeeping
// At most once a day: drop cached formulas untouched for 30 days and stale work directories.
void cache_cleanup() {
    str stamp = base_dir() + "/.cleaned";
    struct stat st;
    time_t t = time(nullptr);
    if (stat(stamp.c_str(), &st) == 0 && t - st.st_mtime < 86400) return;
    if (DIR* d = opendir(fcache_dir().c_str())) {
        while (dirent* e = readdir(d)) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            str p = fcache_dir() + "/" + e->d_name;
            if (lstat(p.c_str(), &st) != 0) continue;
            if (S_ISREG(st.st_mode) && t - st.st_mtime > 30 * 86400) unlink(p.c_str());
            else if (S_ISDIR(st.st_mode) && !strncmp(e->d_name, ".work-", 6) && t - st.st_mtime > 86400) rm_rf(p);
        }
        closedir(d);
    }
    mkdirs(base_dir());
    write_file(stamp, "");
}
