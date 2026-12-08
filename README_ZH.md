<div align="center">

<img src="docs/assets/logo.svg" width="112" alt="cc-tex logo">

# cc-tex

**在终端分屏里,把 Claude Code 的公式排成真正的数学。**

[![License: MIT](https://img.shields.io/badge/license-MIT-F2B84B.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Linux-lightgrey.svg)](#环境要求)
[![Release](https://img.shields.io/github/v/release/Kevin16437/cc-tex?color=4a4e66&label=release)](https://github.com/Kevin16437/cc-tex/releases)
[![Stars](https://img.shields.io/github/stars/Kevin16437/cc-tex?style=flat&color=4a4e66)](https://github.com/Kevin16437/cc-tex/stargazers)

[English](README.md) | 中文

**[项目主页](https://kevin16437.github.io/cc-tex/) · [快速开始](#快速开始) · [使用教程](docs/GUIDE_ZH.md) · [常见问题](#常见问题) · [更新日志](CHANGELOG.md)**

</div>

<p align="center">
  <img src="docs/assets/before-after.png" alt="左:普通终端里 Claude Code 输出的原始 LaTeX;右:同一段回答在 cc-tex 里,公式已排版,表格画成表格" width="100%">
</p>

Claude Code 在终端里输出的公式是原样的 LaTeX:`$\frac{QK^\top}{\sqrt{d_k}}$`、`\begin{align}`,表格是一堆竖线和横杠。**cc-tex** 开在旁边的分屏里,把对话完整镜像过来:公式交给真正的 TeX 排版,行内公式和文字对齐在同一条基线上,表格画成表格。它不改 Claude Code 本身,只读 Claude Code 本来就会写的会话记录。

## 功能

- **真正的排版**:行内 `$…$` / `\(…\)`、行间 `$$…$$` / `\[…\]`,以及 `align`、`gather`、`multline`、`equation` 环境,都由 TeX 渲染,按原始像素尺寸显示,不是缩放出来的位图,也不是字符画。
- **行内公式贴着基线**:小公式直接嵌在句子里,和中英文正文对齐。字体用 newtx(类 Times,笔画比 Computer Modern 粗,和中文放在一起更协调)。
- **Markdown 好读**:表格用制表符画出来(按中文字宽对齐,单元格里也能放公式);标题、列表、粗体、代码都有样式。
- **实时**:Claude 还在输出时,右边就跟着更新。
- **完整历史**:vim 风格的翻页器,能看整个会话的每一轮;在轮次之间跳转、切换会话,或者从列表里选,列表名字和 Claude Code 里一致(`/rename` 的名字 > 自动标题 > 第一句提问)。按 `y` 复制这一轮的原文(Markdown + LaTeX)。
- **轻**:一个 ~400 KB 的原生二进制,空闲时内存约 3 MB,CPU 几乎为零。不需要装几个 GB 的 MacTeX(见[下文](#为什么这么轻))。

## 快速开始

**交给你的 agent 来装。** 把下面这句粘贴给 Claude Code(或任何编程 agent):

```text
按照 https://raw.githubusercontent.com/Kevin16437/cc-tex/main/docs/AGENT_SETUP.md 帮我在这台电脑上装好 cc-tex
```

它会先检查你已经有什么,只装缺的(Tectonic、cc-tex、hook),改 shell 配置前会先问你,最后用 `cctex doctor` 验证。具体步骤见 [docs/AGENT_SETUP.md](docs/AGENT_SETUP.md)。

**或者手动安装:**

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

脚本会把 `cctex` 放进 `~/.local/bin`;如果机器上完全没有 TeX,就把 Tectonic 官方单文件版下载到同一目录(加 `sh -s -- --no-tex` 可跳过);然后添加 Stop hook(`cctex install`,会先备份设置),最后运行 `cctex doctor`。它不会改你的 shell 配置。

然后在 Ghostty 里,在 Claude Code 旁边按 <kbd>Cmd</kbd>+<kbd>D</kbd> 分屏,输入 `cctex`。按 <kbd>?</kbd> 查看按键。

建议在 `~/.zshrc` 里加一个短别名:`alias t=cctex`。

第一次接触这些?[使用教程](docs/GUIDE_ZH.md)从装终端开始一步步讲,也包括排错。

## 环境要求

- macOS(Apple Silicon 和 Intel 都行,发布的二进制是 universal 的),或者 Linux(x86_64 / arm64,静态链接,任何发行版都能跑)。Windows 请在 WSL 里运行 Claude Code 和 cc-tex,终端用 WezTerm。
- 支持 **Kitty 图形协议**的终端:[Ghostty](https://ghostty.org)(macOS 推荐)、[kitty](https://sw.kovidgoyal.net/kitty/) 或 [WezTerm](https://wezterm.org)。不能在 tmux 里用。GNOME Terminal、Konsole、Alacritty、macOS 自带终端、iTerm2、Windows Terminal 只能显示文字,看不到公式。
- 一个 TeX 引擎:已经有带 newtx 和 preview 宏包的 `latex` + `dvipng`(完整的 TeX Live / MacTeX)就直接用,否则用 **Tectonic**,安装脚本会自动下载。Linux 上 Tectonic 的输出用 `pdftoppm` 转成图片(`poppler-utils` 包,大多数桌面系统自带)。
- Claude Code,cc-tex 读取的就是它写的会话记录(`~/.claude/projects/*/*.jsonl`)。

## 安装

**一行命令**(把发布版二进制装到 `~/.local/bin`):

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

**下载发布包**:在 [Releases](https://github.com/Kevin16437/cc-tex/releases) 下载 `cctex-macos-universal.tar.gz`、`cctex-linux-x86_64.tar.gz` 或 `cctex-linux-aarch64.tar.gz`,解压后把 `cctex` 放进 `PATH` 里的任意目录。

**从源码编译**(需要 C++17 编译器和 zlib:macOS 装 Xcode 命令行工具,Debian/Ubuntu 装 `build-essential zlib1g-dev`):

```sh
git clone https://github.com/Kevin16437/cc-tex.git
cd cc-tex && make && make install
```

装好后跑一下 `cctex doctor`,它会检查终端、找到的 TeX 引擎、hook 和缓存。

## 用法

```text
cctex                    全屏界面,跟随最近有回复的会话
cctex -p                 先选会话再进界面
cctex <名字|ID前缀>       打开指定会话(名字部分匹配即可)
cctex -a                 追加输出模式,显示所有会话的新回复
cctex --stream [-n N]    追加输出模式,只看当前会话(先回放最近 N 轮)
cctex install            在 ~/.claude/settings.json 里添加 Stop hook(会先备份)
cctex uninstall          移除 hook
cctex doctor             检查终端、TeX 引擎、hook 和缓存
cctex --version
```

### 按键

| 按键 | 作用 |
|---|---|
| `j` / `k`、`↓` / `↑`、滚轮 | 滚动一行 |
| `Ctrl-d` / `Ctrl-u` | 下 / 上半页 |
| `Space` / `b` | 下 / 上一页 |
| `gg` / `G` | 顶部 / 底部 |
| `n` / `N` | 下一轮 / 上一轮 |
| `H` / `L`、`←` / `→` | 上一个 / 下一个会话 |
| `p` 或 `s` | 选会话(`j`/`k`、`Enter`、`1`–`9` 直达、`/` 搜索、`Esc` 返回) |
| `y` | 复制这一轮的原文(Markdown + LaTeX) |
| `?` | 帮助 |
| `q` | 退出 |

### 配置

| 环境变量 | 默认值 | 说明 |
|---|---|---|
| `CCTEX_SCALE` | `1.1` | 公式相对终端字号的大小 |
| `CCTEX_DPI` | 自动 | 渲染分辨率,默认按终端格子高度推算 |
| `CCTEX_FG` | 浅灰,配深色主题 | 公式颜色,例如 `CCTEX_FG="rgb 0.82 0.82 0.82"` |
| `CCTEX_ENGINE` | `auto` | `auto`、`latex`(latex + dvipng)或 `tectonic` |

### 让 Claude 用 LaTeX 写公式

cc-tex 只能排版 Claude 用 LaTeX 写出来的公式。在 `~/.claude/CLAUDE.md` 里加一句,效果会稳定很多:

```markdown
讲解数学时,公式用 LaTeX 写(行内 $…$,行间 $$…$$ 或 align),旁边的分屏会渲染。
```

## 为什么这么轻

**不需要** MacTeX(好几个 GB)。cc-tex 用你机器上最省事的方案:

- 已经装了 `latex` 和 `dvipng`,就直接用。
- 否则用 **[Tectonic](https://tectonic-typesetting.github.io)**:一个单文件、无依赖的 TeX 引擎。`install.sh` 会把官方版本(下载 22 MB)放进 `~/.local/bin`,第一次使用时只下载 cc-tex 用到的宏包(约 45 MB,只下一次)。总共约 100 MB,MacTeX 则要 10 GB 左右。PDF 转 PNG 用 macOS 自带的 CoreGraphics,也不需要 Ghostscript 或 ImageMagick。

| | |
|---|---|
| 二进制 | ~400 KB,universal(arm64 + x86_64),无运行时依赖 |
| 空闲内存 | 约 3 MB |
| 空闲 CPU | 阻塞在 `select` 里,每秒一次 `stat` |
| Stop hook 开销 | 每次回复约 3 ms(只往日志追加一行) |

## 工作原理

几个设计上的取舍,让它又快又安静:

1. **hook 几乎什么都不做。** Claude Code 的 Stop hook 只往事件日志追加一行(会话 ID + 时间),不在 Claude Code 的进程里渲染任何东西,所以不会拖慢 Claude。
2. **增量读取会话记录。** 每个 `.jsonl` 记住读到的位置,只解析新追加的部分。
3. **公式按内容缓存。** 以公式源码和参数为键,渲染一次,之后跨轮次、跨会话复用。TeX 报错也会记下来,有错的公式不会每次重绘都重新编译,而是显示成红色源码。
4. **看哪个会话就只渲染哪个。** 当前会话的公式在后台线程里一次批量交给 TeX 编译;别的会话在打开之前不花任何成本。
5. **图片只发给终端一次。** 每张图通过 Kitty 图形协议只传一次,滚动时只是重新摆放位置。
6. **空闲就是真的空闲。** 主循环睡在 `select` 里,每秒查一次文件大小。
7. **基线精确。** 从 TeX 拿到每个公式的高度和深度(`dvipng --depth`,或 Tectonic 日志里的标记),行内公式才能和文字对齐。`align` 会改写成 `aligned`(侧边栏里不需要公式编号)。

更多细节见 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)。

## 相关项目

同样的问题,别人也从不同角度做过:

| 项目 | 运行位置 | 公式 | 说明 |
|---|---|---|---|
| [samox73/claude-code-latex](https://github.com/samox73/claude-code-latex) | Claude Code 内部(mod),kitty / Ghostty | 行间公式,内置 MathJax,不用 TeX | 不渲染行内公式;需要 Claude Code ≥ 2.1.287 的 mod 支持 |
| [d-weber/claude-canvas](https://github.com/d-weber/claude-canvas) | VS Code webview 画布 | KaTeX | 基于编辑器 |
| [MahammadNuriyev62/claude-code-katex](https://github.com/MahammadNuriyev62/claude-code-katex) | VS Code 扩展 | KaTeX | 基于编辑器 |
| [shivamstaq/ccview](https://github.com/shivamstaq/ccview) | 终端 | 无 | Claude Code 会话历史浏览器 |
| **cc-tex** | 终端分屏,不改 Claude Code(只有一个 hook) | 行内 + 行间 + 表格,真 TeX | 完整历史和会话切换,小巧的原生二进制 |

如果你想让公式直接在 Claude Code 里原地渲染,claude-code-latex 更合适;如果你主要在 VS Code 里工作,那几个 KaTeX 扩展更合适。cc-tex 面向的是习惯终端、想要一个单独的排版阅读窗格的人。

## 常见问题

<details>
<summary><strong>分屏里只有文字,没有公式图片</strong></summary>

图片依赖 Kitty 图形协议。请直接在 Ghostty、kitty 或 WezTerm 里运行,不要套在 tmux 或 screen 里(它们不转发图片)。Terminal.app 和 iTerm2 不支持这个协议。
</details>

<details>
<summary><strong>公式显示成灰色的 LaTeX 源码</strong></summary>

灰色表示还没渲染:要么还在渲染(Tectonic 第一次运行),要么没找到 TeX 引擎。后者运行 `cctex doctor`,再重跑 `install.sh` 或 `brew install tectonic`,然后重开 cctex。**红色**的公式是编译失败:公式本身有错,或者用了 cc-tex 没加载的宏包,其余公式不受影响。
</details>

<details>
<summary><strong>第一次渲染很慢</strong></summary>

用 Tectonic 时,第一次会下载 cc-tex 用到的宏包(约 45 MB,只有一次),视网络情况从不到一分钟到几分钟不等;期间正文照常显示,状态栏会提示。走代理的话设置 `HTTPS_PROXY`。之后公式直接走缓存,几乎是即时显示。
</details>

<details>
<summary><strong>公式太大或太小</strong></summary>

设置 `CCTEX_SCALE`(默认 `1.1`),例如 `export CCTEX_SCALE=1.0`。公式大小会自动跟随终端字号,所以直接调终端字号也行。
</details>

<details>
<summary><strong>会多花 token 或者拖慢 Claude Code 吗?</strong></summary>

不会。cc-tex 不和 Claude 通信,也不联网(只有 Tectonic 第一次下载宏包)。它只读本地的会话记录,可选的 hook 也只是往日志里写一行。
</details>

<details>
<summary><strong>同时开好几个 Claude Code 窗口怎么办?</strong></summary>

默认跟随最近回复的那个会话,其他会话有新回复时会提示;按 `p` 切换。也可以每个会话开一个分屏,用 `cctex <名字>` 分别打开。
</details>

<details>
<summary><strong>支持 Linux / Windows 吗?</strong></summary>

Linux 用法和 macOS 一样:安装脚本会自动选对应架构(x86_64 / arm64)的静态二进制;终端用 kitty、WezTerm 或 Ghostty;用 Tectonic 的话要有 `pdftoppm`。`y` 复制会依次尝试 `wl-copy`、`xclip`、`xsel`,都没有时通过终端(OSC 52)写入剪贴板。

Windows 请在 WSL 里装 Claude Code,并在 WezTerm 分屏里运行 cc-tex;Windows Terminal 显示不了图片。如果 Claude Code 装在 Windows 本体上,用 `CCTEX_PROJECTS=/mnt/c/Users/<用户名>/.claude/projects cctex` 让 cc-tex 去读它的会话记录。
</details>

## 参与贡献

欢迎提 issue 和 pull request。较大的功能请先开 issue 讨论。详见 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 许可证

[MIT](LICENSE) © 2026 Kevin16437

cc-tex 是非官方的社区项目,与 Anthropic 没有任何关联,也未获其认可或赞助。文中提到 "Claude" 和 "Claude Code" 仅用于说明兼容性。
