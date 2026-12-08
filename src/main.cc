// main.cc: command line, the Stop hook, install / uninstall, doctor.
#include "cctex.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <dirent.h>
#include <fcntl.h>
#include <list>
#include <sys/stat.h>
#include <unistd.h>

// ---------------------------------------------------------------- hook
// Claude Code's Stop hook: append one line to the events log and leave.  Nothing is rendered here.
static int hook_main() {
    str in;
    char buf[8192];
    ssize_t n;
    while ((n = read(STDIN_FILENO, buf, sizeof buf)) > 0) in.append(buf, (size_t)n);
    JVal e;
    if (!json_parse(trim(in), &e)) return 0;
    str sid = e["session_id"].s();
    if (sid.empty()) return 0;
    str line = "{\"session\": " + json_quote(sid) + ", \"t\": ";
    line.append(buf, (size_t)snprintf(buf, sizeof buf, "%.3f}\n", now()));
    int fd = open(events_path().c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (fd < 0) {
        mkdirs(base_dir());
        fd = open(events_path().c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (fd < 0) return 0;
    }
    (void)!write(fd, line.data(), line.size());
    off_t size = lseek(fd, 0, SEEK_END);
    close(fd);
    if (size > 256 * 1024) {  // keep the last 1000 lines
        str all;
        if (read_file(events_path(), &all)) {
            size_t p = all.size();
            for (int k = 0; k <= 1000 && p != str::npos && p > 0; k++) p = all.rfind('\n', p - 1);
            if (p != str::npos && write_file(events_path() + ".tmp", sv(all).substr(p + 1)))
                rename((events_path() + ".tmp").c_str(), events_path().c_str());
        }
    }
    return 0;
}

// ---------------------------------------------------------------- settings.json
static str settings_path() { return home() + "/.claude/settings.json"; }

// The hook entry is ours if it runs "<something>cctex hook".
static bool ours(const JVal& h) {
    str c = h["command"].s();
    size_t n = c.size();
    while (n && c[n - 1] == ' ') n--;
    if (n < 10 || c.compare(n - 5, 5, " hook") != 0) return false;
    n -= 5;
    while (n && (c[n - 1] == ' ' || c[n - 1] == '"' || c[n - 1] == '\'')) n--;
    return n >= 5 && c.compare(n - 5, 5, "cctex") == 0;
}

static JVal* member(JVal& o, sv key) {
    for (JVal& c : o.kids)
        if (c.key_is(key)) return &c;
    return nullptr;
}

// 1 installed, 0 not, -1 settings unreadable.  *cmd receives the installed command.
static int hook_state(str* cmd = nullptr) {
    str text;
    JVal root;
    if (!read_file(settings_path(), &text)) return 0;
    if (!json_parse(trim(text), &root)) return -1;
    for (const JVal& g : root["hooks"]["Stop"].kids)
        for (const JVal& h : g["hooks"].kids)
            if (ours(h)) {
                if (cmd) *cmd = h["command"].s();
                return 1;
            }
    return 0;
}

// Add or remove the Stop hook.  Everything else in the file keeps its content and key order.
static int settings_hook(bool install) {
    char real[4096];
    str path = settings_path(), text;
    if (realpath(path.c_str(), real)) path = real;  // keep a symlinked settings file a symlink
    bool have = read_file(path, &text);
    std::list<str> arena;  // backing storage for the tokens we add
    auto keep = [&](str s) -> sv { arena.push_back(std::move(s)); return arena.back(); };
    JVal root;
    if (!have || trim(text).empty()) {
        root.t = 'o';
    } else if (!json_parse(trim(text), &root) || root.t != 'o') {
        fprintf(stderr, T("cctex: %s is not valid JSON; left untouched\n", "cctex:%s 不是合法 JSON,未改动\n"), path.c_str());
        return 1;
    }
    auto obtain = [&](JVal& o, const char* key, char type) -> JVal* {
        if (JVal* m = member(o, key)) return m->t == type ? m : nullptr;
        o.kids.emplace_back();
        o.kids.back().key = keep(json_quote(key));
        o.kids.back().t = type;
        return &o.kids.back();
    };
    str self = self_path(), cmd = (self.find(' ') == str::npos ? self : "\"" + self + "\"") + " hook";
    bool changed = false;
    if (install) {
        JVal* hooks = obtain(root, "hooks", 'o');
        JVal* stop = hooks ? obtain(*hooks, "Stop", 'a') : nullptr;
        if (!stop) {
            fprintf(stderr, T("cctex: unexpected \"hooks\" layout in %s; left untouched\n", "cctex:%s 里 hooks 结构异常,未改动\n"), path.c_str());
            return 1;
        }
        bool found = false;
        for (JVal& g : stop->kids)
            if (JVal* hs = member(g, "hooks"))
                for (JVal& h : hs->kids)
                    if (ours(h)) {
                        found = true;
                        JVal* c = member(h, "command");
                        if (c->s() != cmd) {  // the binary moved: point the hook at the new place
                            c->raw = keep(json_quote(cmd));
                            changed = true;
                        }
                    }
        if (!found) {
            JVal entry;
            json_parse(keep("{\"hooks\":[{\"type\":\"command\",\"command\":" + json_quote(cmd) + "}]}"), &entry);
            stop->kids.push_back(std::move(entry));
            changed = true;
        }
    } else if (JVal* hooks = member(root, "hooks")) {
        if (JVal* stop = member(*hooks, "Stop")) {
            for (size_t i = stop->kids.size(); i-- > 0;) {
                JVal* hs = member(stop->kids[i], "hooks");
                if (!hs) continue;
                for (size_t j = hs->kids.size(); j-- > 0;)
                    if (ours(hs->kids[j])) {
                        hs->kids.erase(hs->kids.begin() + (long)j);
                        changed = true;
                    }
                if (changed && hs->kids.empty()) stop->kids.erase(stop->kids.begin() + (long)i);
            }
            if (changed && stop->kids.empty()) {
                hooks->kids.erase(hooks->kids.begin() + (stop - hooks->kids.data()));
                if (hooks->kids.empty()) root.kids.erase(root.kids.begin() + (hooks - root.kids.data()));
            }
        }
    }
    if (!changed) {
        puts(install ? T("hook already installed", "hook 已经装好了") : T("hook not installed; nothing to do", "hook 本来就没装"));
        return 0;
    }
    str out;
    json_dump(root, out);
    out += '\n';
    struct stat st;
    mode_t mode = stat(path.c_str(), &st) == 0 ? st.st_mode & 0777 : 0644;
    if (have && !write_file(path + ".bak-cctex", text)) {
        fprintf(stderr, T("cctex: cannot write the backup %s.bak-cctex\n", "cctex:写不了备份 %s.bak-cctex\n"), path.c_str());
        return 1;
    }
    mkdirs(path.substr(0, path.rfind('/')));
    str tmp = path + ".tmp-cctex";
    if (!write_file(tmp, out) || chmod(tmp.c_str(), mode) != 0 || rename(tmp.c_str(), path.c_str()) != 0) {
        unlink(tmp.c_str());
        fprintf(stderr, T("cctex: cannot write %s\n", "cctex:写不了 %s\n"), path.c_str());
        return 1;
    }
    if (install) printf(T("Stop hook added to %s\n  command: %s\n", "已把 Stop hook 加进 %s\n  命令:%s\n"), path.c_str(), cmd.c_str());
    else printf(T("Stop hook removed from %s\n", "已从 %s 移除 Stop hook\n"), path.c_str());
    if (have) printf(T("  backup:  %s.bak-cctex\n", "  备份:%s.bak-cctex\n"), path.c_str());
    if (install) puts(T("Restart running Claude Code sessions to pick it up.", "已经在跑的 Claude Code 会话要重启才生效。"));
    return 0;
}

// ---------------------------------------------------------------- doctor
static int doctor() {
    engine_init();
    const char* term = getenv("TERM") ? getenv("TERM") : "";
    const char* prog = getenv("TERM_PROGRAM") ? getenv("TERM_PROGRAM") : "";
    str l = engine_path(ENGINE_LATEX), t = engine_path(ENGINE_TECTONIC);
    const char* forced = getenv("CCTEX_ENGINE");
    if (g_engine == ENGINE_LATEX) printf("engine:   latex + dvipng (%s): ok\n", l.c_str());
    else if (g_engine == ENGINE_TECTONIC) printf("engine:   tectonic (%s): ok\n", t.c_str());
    else if (forced && !strcmp(forced, "none")) puts("engine:   turned off by CCTEX_ENGINE=none: unset it to typeset formulas");
    else if (forced && *forced && strcmp(forced, "auto")) printf("engine:   CCTEX_ENGINE=%s but it was not found: unset it, or rerun install.sh\n", forced);
    else if (!g_latex_missing.empty()) printf("engine:   latex lacks %s and no Tectonic: rerun install.sh (downloads Tectonic)\n", g_latex_missing.c_str());
    else puts("engine:   none found: rerun install.sh (downloads Tectonic, no MacTeX needed)");
    if (!g_latex_missing.empty() && g_engine == ENGINE_TECTONIC)
        printf("          (latex found but lacks %s, so Tectonic is used)\n", g_latex_missing.c_str());
#ifndef __APPLE__
    if (g_engine == ENGINE_TECTONIC) {
        str p = which("pdftoppm", nullptr);
        if (p.empty()) puts("pdftoppm: not found, Tectonic output cannot be rasterized: install poppler-utils (apt) / poppler (dnf, pacman)");
        else printf("pdftoppm: %s: ok\n", p.c_str());
    }
#endif
    auto set = [](const char* k) { return getenv(k) && *getenv(k); };
    bool kitty = strstr(term, "kitty") || strstr(term, "ghostty") || !strcasecmp(prog, "ghostty") || !strcmp(prog, "WezTerm") ||
                 set("KITTY_WINDOW_ID") || set("GHOSTTY_RESOURCES_DIR") || set("WEZTERM_PANE");
    if (kitty) printf("terminal: %s (Kitty graphics): ok\n", *prog ? prog : term);
    else printf("terminal: %s has no Kitty graphics: run cctex in Ghostty, kitty or WezTerm\n", *prog ? prog : *term ? term : "unknown");
    if (getenv("TMUX")) puts("tmux:     inside tmux, images are not passed through: run cctex in a plain terminal split");
    else puts("tmux:     not inside tmux: ok");
    str cmd;
    int hs = hook_state(&cmd);
    if (hs == 1) {
        str bin = cmd.substr(0, cmd.rfind(" hook"));
        if (bin.size() > 1 && bin[0] == '"') bin = bin.substr(1, bin.size() - 2);
        if (bin[0] != '/' || access(bin.c_str(), X_OK) == 0) printf("hook:     %s: ok\n", cmd.c_str());
        else printf("hook:     points at a missing binary (%s): run cctex install\n", bin.c_str());
    } else if (hs == 0) puts("hook:     not installed: run cctex install");
    else puts("hook:     ~/.claude/settings.json is not valid JSON: fix it, then run cctex install");
    long files = 0;
    long long bytes = 0;
    if (DIR* d = opendir(fcache_dir().c_str())) {
        struct stat st;
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.' && fstatat(dirfd(d), e->d_name, &st, 0) == 0) {
                files += strstr(e->d_name, ".png") != nullptr;
                bytes += (long long)st.st_blocks * 512;
            }
        closedir(d);
    }
    printf("cache:    %s (%ld formulas, %.1f MB): ok\n", fcache_dir().c_str(), files, bytes / 1048576.0);
    return 0;
}

// ---------------------------------------------------------------- entry
static const char USAGE_EN[] =
    "cctex " CCTEX_VERSION ": a featherweight LaTeX side pane for Claude Code\n\n"
    "  cctex                    full-screen pager, follows the most recently active session (? for keys)\n"
    "  cctex -p                 pick a session first\n"
    "  cctex <name|id-prefix>   open a specific session (partial name match)\n"
    "  cctex -a                 append mode: print new replies from all sessions\n"
    "  cctex --stream [-n N]    append mode for the current session (replay the last N turns, default 5)\n"
    "  cctex install            add the Stop hook to ~/.claude/settings.json (a backup is made)\n"
    "  cctex uninstall          remove the hook\n"
    "  cctex doctor             check terminal, TeX engine, hook and cache\n"
    "  cctex --version\n\n"
    "Environment: CCTEX_SCALE (1.1), CCTEX_DPI (auto), CCTEX_FG (\"rgb 0.82 0.82 0.82\"),\n"
    "             CCTEX_ENGINE (auto | latex | tectonic)\n"
    "Transcripts are read from ~/.claude/projects; formulas are cached in ~/.cache/cc-tex.\n";
static const char USAGE_ZH[] =
    "cctex " CCTEX_VERSION ":给 Claude Code 配的轻量 LaTeX 侧栏\n\n"
    "  cctex                    全屏界面,跟随最近有回复的会话(按 ? 看按键)\n"
    "  cctex -p                 先选会话再进界面\n"
    "  cctex <名字|ID前缀>       打开指定会话(名字部分匹配)\n"
    "  cctex -a                 追加输出模式:显示所有会话的新回复\n"
    "  cctex --stream [-n N]    追加输出模式,只看当前会话(先回放最近 N 轮,默认 5)\n"
    "  cctex install            把 Stop hook 加进 ~/.claude/settings.json(会先备份)\n"
    "  cctex uninstall          移除 hook\n"
    "  cctex doctor             检查终端、TeX 引擎、hook 和缓存\n"
    "  cctex --version\n\n"
    "环境变量:CCTEX_SCALE (1.1)、CCTEX_DPI (自动)、CCTEX_FG (\"rgb 0.82 0.82 0.82\")、\n"
    "          CCTEX_ENGINE (auto | latex | tectonic)\n"
    "会话记录读自 ~/.claude/projects;公式缓存在 ~/.cache/cc-tex。\n";

// Hidden: cctex __dump <transcript> [cols]: the laid-out rows of every turn, for tests.
static int dump(int argc, char** argv) {
    if (argc < 3) return 2;
    engine_init();
    read_geom();
    if (argc > 3) G.cols = atoi(argv[3]);
    Transcript tr;
    tr.path = argv[2];
    tr.update();
    std::vector<str> lines;
    for (Turn& t : tr.turns)
        if (!t.texts.empty()) {
            extract(t);
            if (argc > 4) render_formulas(t.fs);
            turn_lines(t, &lines);
        }
    for (const str& l : lines) printf("%s\n", l.c_str());
    return 0;
}

int main(int argc, char** argv) {
    const char* a1 = argc > 1 ? argv[1] : "";
    if (!strcmp(a1, "hook")) return hook_main();
    if (!strcmp(a1, "__raster")) return raster_main(argc, argv);
    const char* lang = getenv("LANG");
    ZH = lang && !strncmp(lang, "zh", 2);
    if (!strcmp(a1, "-h") || !strcmp(a1, "--help") || !strcmp(a1, "help")) return fputs(T(USAGE_EN, USAGE_ZH), stdout), 0;
    if (!strcmp(a1, "--version") || !strcmp(a1, "-V")) return puts("cctex " CCTEX_VERSION), 0;
    if (!strcmp(a1, "install")) return settings_hook(true);
    if (!strcmp(a1, "uninstall")) return settings_hook(false);
    if (!strcmp(a1, "doctor")) return doctor();
    if (!strcmp(a1, "__dump")) return dump(argc, argv);

    int n = 5;
    bool pick = false, all = false, stream = false;
    str query;
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        if (!strcmp(a, "-n")) n = i + 1 < argc ? atoi(argv[++i]) : 5;
        else if (!strcmp(a, "-p")) pick = true;
        else if (!strcmp(a, "-a")) all = true;
        else if (!strcmp(a, "--stream")) stream = true;
        else if (a[0] == '-') {
            fprintf(stderr, T("cctex: unknown option %s (see cctex -h)\n", "cctex:不认识的选项 %s(见 cctex -h)\n"), a);
            return 2;
        } else {
            if (!query.empty()) query += ' ';
            query += a;
        }
    }
    engine_init();
    cache_cleanup();
    if (all) return run_stream("", n, true);
    str path;
    if (!query.empty()) {
        path = find_session(query);
        if (path.empty()) {
            fprintf(stderr, T("cctex: no session matches \"%s\"\n", "cctex:找不到会话「%s」\n"), query.c_str());
            return 1;
        }
    } else {
        path = last_event_session();
        if (path.empty()) {
            std::vector<str> r = recent_transcripts(1);
            if (!r.empty()) path = r[0];
        }
    }
    if (path.empty()) {
        fputs(T("cctex: no Claude Code sessions found yet (~/.claude/projects is empty)\n", "cctex:还没有任何会话记录\n"), stderr);
        return 1;
    }
    if (stream || !isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return run_stream(path, n, false);
    return run_tui(path, pick);
}
