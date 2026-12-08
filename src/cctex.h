// cc-tex: a featherweight LaTeX side pane for Claude Code.  Shared declarations.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <vector>

#define CCTEX_VERSION "0.1.0"

typedef std::string str;
typedef std::string_view sv;

// ---------------------------------------------------------------- util.cc
extern bool ZH;                         // UI language: LANG starts with "zh"
#define T(en, zh) (ZH ? (zh) : (en))

const str& home();                      // $HOME
const str& base_dir();                  // ~/.cache/cc-tex
const str& fcache_dir();                // ~/.cache/cc-tex/formulas
const str& events_path();               // ~/.cache/cc-tex/events.log
const str& projects_dir();              // ~/.claude/projects
void put_utf8(str& o, uint32_t cp);
void mkdirs(const str& path);
bool read_file(const str& path, str* out);
bool write_file(const str& path, sv data);
off_t file_size(const str& path);       // -1 if missing
bool exists(const str& path);
double now();
void rm_rf(const str& path);

int utf8_dec(const char* p, const char* e, uint32_t* cp);  // bytes consumed (>=1)
int cp_width(uint32_t cp);              // 0 combining, 2 East Asian Wide/Fullwidth, else 1
int cwidth(sv s);
bool is_space(uint32_t cp);
sv trim(sv s);
str strip_ansi(sv s);
str short_text(sv s, int w);            // one line, at most w columns, "…" when cut
str lower(sv s);
void append_int(str& s, long v);
uint64_t sha1_key(sv data);             // first 64 bits of SHA-1
str key_hex(uint64_t key);              // 16 hex chars

// Run argv[0] (searched in `path_env` if given) with cwd; capture stdout(+stderr) if out != null.
// Returns exit code, or -1 on spawn failure / timeout.
int run(const std::vector<str>& argv, const str& cwd, str* out, sv input = {}, int timeout_s = 120);
str which(const char* name, const char* extra_dirs = nullptr);  // "" if not found
str self_path();                        // absolute path of this executable

// ---- minimal JSON: a DOM of raw token slices pointing into the parsed text
struct JVal {
    char t = 0;                         // 0 missing, 'n' null, 'b' bool, '0' number, 's' string, 'a' array, 'o' object
    sv key, raw;                        // raw token text (strings keep their quotes); key likewise
    std::vector<JVal> kids;
    const JVal& operator[](sv k) const; // object member, or a missing value
    str s() const;                      // decoded string ("" if not a string)
    bool truthy() const;
    bool key_is(sv k) const { return key.size() == k.size() + 2 && key.substr(1, k.size()) == k; }
};
bool json_parse(sv text, JVal* out);
str json_unescape(sv quoted);
str json_quote(sv s);
void json_dump(const JVal& v, str& out, int depth = 0);  // 2-space indent, JSON.stringify style

// ---------------------------------------------------------------- transcript.cc
struct Formula {
    char kind;                          // 'i' inline, 'd' display, 'e' environment
    str tex;
    uint64_t key;
};
struct Row {                            // one screen row: text, or part k of an r-row block image
    str text;
    int img = 0, c = 0, r = 0, ind = 0, k = 0;
};
struct Turn {
    str id, ts, prompt;
    std::vector<str> texts;
    // caches (extraction per text count; layout per geometry + ready formulas)
    int ex_n = -1;
    str marked;
    std::vector<Formula> fs;
    int lay_n = -1, lay_cols = 0, lay_ready = -1;
    double lay_cw = 0, lay_ch = 0;
    std::vector<Row> rows;
    str reply() const;
};
struct Transcript {
    str path;
    off_t pos = 0;
    std::vector<Turn> turns;
    bool update();                      // read appended bytes only; true if anything changed
};
struct SessInfo {
    str session, title, cwd, last, path;
    bool named = false;
    double mtime = 0;
    off_t size = 0;
};
const SessInfo& session_info(const str& path);         // cached by (mtime, size)
str transcript_path(sv session_id);                    // "" if not found
std::vector<str> recent_transcripts(size_t limit);     // newest first
str find_session(sv query);                            // id prefix, else title substring
str last_event_session();

// ---------------------------------------------------------------- formula.cc
enum { ENGINE_NONE, ENGINE_LATEX, ENGINE_TECTONIC };
extern int g_engine, g_dpi;
extern double g_scale;
extern str g_fg;                        // "rrggbb"
#ifdef __APPLE__
#define ST_MTIME(st) (st).st_mtimespec.tv_sec + (st).st_mtimespec.tv_nsec / 1e9
#else
#define ST_MTIME(st) (st).st_mtim.tv_sec + (st).st_mtim.tv_nsec / 1e9
#endif
extern str g_latex_missing;
void engine_init();                     // pick the engine (CCTEX_ENGINE) and colour/scale from env
const char* engine_name(int e);
str engine_path(int e);                 // main executable of an engine, "" if absent
void extract(Turn& t);                  // fill t.marked / t.fs (cached)
void extract_text(const str& text, str* marked, std::vector<Formula>* fs);
// 'o' ready, 'e' does not compile, 't' todo, 'q' queued, 'x' could not be rendered this time (retried next start)
char fstatus(uint64_t key);
str fpng(uint64_t key);
void render_formulas(const std::vector<Formula>& fs);  // synchronous (stream mode / worker)
void worker_start(int wake_fd);
size_t request_render(const std::vector<const Formula*>& fs);  // queue those still 'todo' as one batch
size_t worker_drain(bool* trouble);     // merge finished results; returns how many finished
void cache_cleanup();

// ---------------------------------------------------------------- layout.cc
struct Geom {
    int cols = 80, rows = 24;
    double cw = 10, ch = 20;
};
extern Geom G;
void read_geom();                       // TIOCGWINSZ; also fixes the DPI the first time
struct ImgInfo {
    uint64_t key;
    int w, h, ht, dp;
};
int img_id(uint64_t key);               // 1-based id of a ready formula image
const ImgInfo& img_info(int id);
void turn_lines(Turn& t, std::vector<str>* out);
str placement(int id, int c, int r, char kind, int k = 0, int vis = -1);  // "" = nothing visible
bool parse_mark(const str& line, size_t from, size_t* b, size_t* e, char* kind, int* id, int* c, int* r);

// ---------------------------------------------------------------- tui.cc
int run_tui(const str& path, bool pick);
int run_stream(const str& path, int n, bool all);

// ---------------------------------------------------------------- raster.cc
int raster_main(int argc, char** argv); // hidden: cctex __raster <dir> <dpi> <rrggbb>
