# cc-tex 使用教程

[English](GUIDE.md) | 中文

**省事的办法:** 如果你在用 Claude Code 或别的编程 agent,直接把这句话发给它:`按照 https://raw.githubusercontent.com/Kevin16437/cc-tex/main/docs/AGENT_SETUP.md 帮我在这台电脑上装好 cc-tex`。它会完成第 3–5 步,其余需要你同意的地方会先问你。下面的内容是给想自己动手的人看的。

这篇教程假设你只有一台 Mac,别的什么都没装(Linux / Windows 用户请结合文末的 [Linux 和 Windows(WSL)](#linux-和-windowswsl) 一起看),大概十分钟能走完。已经在用 Ghostty 和 Homebrew 的话,直接跳到[第 3 步](#3-安装-cc-tex)。

- [1. 安装 Homebrew](#1-安装-homebrew)
- [2. 安装终端:Ghostty](#2-安装终端ghostty)
- [3. 安装 cc-tex](#3-安装-cc-tex)
- [4. 安装 TeX 引擎](#4-安装-tex-引擎)
- [5. 接入 Claude Code(hook)](#5-接入-claude-codehook)
- [6. 第一次运行](#6-第一次运行)
- [7. 阅读和翻页](#7-阅读和翻页)
- [8. 切换会话](#8-切换会话)
- [9. 让 Claude 用 LaTeX 写公式](#9-让-claude-用-latex-写公式)
- [10. 配置](#10-配置)
- [11. kitty 和 WezTerm](#11-kitty-和-wezterm)
- [12. 排错](#12-排错)
- [13. 卸载](#13-卸载)
- [Linux 和 Windows(WSL)](#linux-和-windowswsl)

## 1. 安装 Homebrew

Homebrew 是 macOS 上常用的包管理器。先看看有没有装:

```sh
brew --version
```

提示找不到命令的话,去 [brew.sh](https://brew.sh) 复制那一行安装命令执行(会要求输入开机密码),装完重新开一个终端窗口。

## 2. 安装终端:Ghostty

cc-tex 用 **Kitty 图形协议**把公式画成图片。macOS 自带的"终端"和 iTerm2 都不支持;Ghostty、kitty、WezTerm 支持。推荐 Ghostty:原生、速度快、自带分屏。

```sh
brew install --cask ghostty
```

打开 Ghostty。改几项设置能让侧边栏更好看。Ghostty 的配置文件是 `~/.config/ghostty/config`(没有就新建):

```ini
# ~/.config/ghostty/config
font-family = JetBrains Mono     # 换成你喜欢的等宽字体
font-size = 13
foreground = d0d0d0              # cc-tex 默认的公式颜色就是这个灰
window-padding-x = 6
```

按 <kbd>Cmd</kbd>+<kbd>Shift</kbd>+<kbd>,</kbd> 重新加载配置,或者重启 Ghostty。

常用的分屏操作:

| 按键 | 作用 |
|---|---|
| <kbd>Cmd</kbd>+<kbd>D</kbd> | 向右分屏 |
| <kbd>Cmd</kbd>+<kbd>Shift</kbd>+<kbd>D</kbd> | 向下分屏 |
| <kbd>Cmd</kbd>+<kbd>[</kbd> / <kbd>Cmd</kbd>+<kbd>]</kbd> | 在分屏之间切换 |
| 拖动中间的分隔线 | 调整宽度 |

## 3. 安装 cc-tex

三种方式任选一种。

**一行命令**(推荐),把 universal 二进制下载到 `~/.local/bin`:

```sh
curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh
```

**下载发布包**:在 [Releases 页面](https://github.com/Kevin16437/cc-tex/releases) 下载 `cctex-macos-universal.tar.gz`,然后:

```sh
tar xzf cctex-macos-universal.tar.gz
mkdir -p ~/.local/bin && mv cctex ~/.local/bin/
```

**从源码编译**,需要 Xcode 命令行工具(`xcode-select --install`):

```sh
git clone https://github.com/Kevin16437/cc-tex.git
cd cc-tex
make
make install
```

确认 `~/.local/bin` 在 `PATH` 里。如果 `cctex --version` 提示 "command not found",在 `~/.zshrc` 里加一行,然后新开一个标签页:

```sh
export PATH="$HOME/.local/bin:$PATH"
```

顺手加个短别名,少打几个字:

```sh
alias t=cctex
```

(别把它别名成 `view`,这个名字已经被 vim 占了。)

## 4. 安装 TeX 引擎

cc-tex 需要一个能把 LaTeX 变成图片的东西,但**不需要** MacTeX(好几个 GB)。

- 已经装过 TeX(`which latex dvipng` 能打印出两个路径),什么都不用做,cc-tex 会直接用。
- 否则 cc-tex 会用 **Tectonic**,一个单文件、无依赖的 TeX 引擎。第 3 步运行过 `install.sh` 的话,它已经下载到 `~/.local/bin` 了。想手动装:从 [Tectonic 发布页](https://github.com/tectonic-typesetting/tectonic/releases) 下载适合你 Mac 的 `tectonic-*-apple-darwin.tar.gz`,把 `tectonic` 放进 `~/.local/bin`;或者 `brew install tectonic`(会多装一些库)。

  cc-tex 第一次渲染公式时,Tectonic 会下载用到的宏包,约 45 MB,只有这一次。视网络情况从不到一分钟到几分钟不等,期间正文照常可读。走代理的话设置 `HTTPS_PROXY`。之后全部在本地(总共约 100 MB)。

装完检查一下:

```sh
cctex doctor
```

它会列出当前终端、找到的 TeX 引擎、hook 有没有装,以及公式缓存放在哪里。

## 5. 接入 Claude Code(hook)

这一步可选,但推荐做。装上之后,任何一个会话里 Claude 一回复完,cc-tex 就能立刻知道,于是能自动跟随当前活跃的会话,别的会话有新回复时也会提示你。

```sh
cctex install
```

它会在 `~/.claude/settings.json` 里添加一个 **Stop hook**(原文件会先备份在旁边)。这个 hook 只往一个小日志文件里追加一行:会话 ID 和时间。它不渲染任何东西,耗时约 3 ms,不会拖慢 Claude Code。写进去的内容大致是:

```json
{
  "hooks": {
    "Stop": [
      { "hooks": [ { "type": "command", "command": "/Users/you/.local/bin/cctex hook" } ] }
    ]
  }
}
```

新开的 Claude Code 会话才会读到新的 hook,已经在跑的会话需要重启一下。

不装 hook 也能用,cc-tex 会直接盯着会话记录文件。

## 6. 第一次运行

1. 打开 Ghostty,照常启动 Claude Code(`claude`)。
2. 按 <kbd>Cmd</kbd>+<kbd>D</kbd> 分屏,右边会开一个新的 shell。
3. 输入 `cctex`(或者 `t`),回车。
4. 问 Claude 一个带公式的问题,比如"讲一下 scaled dot-product attention,把关键公式写出来"。

右边会跟着对话走,把公式排好版,Claude 还在输出时就会开始更新。左右各一半比较合适;右边至少留 70 列,表格才放得下。

## 7. 阅读和翻页

右边是一个全屏的翻页器,按键和 vim 一样。随时按 <kbd>?</kbd> 查看。

| 按键 | 作用 |
|---|---|
| `j` / `k`、`↓` / `↑`、触控板或滚轮 | 滚动一行 |
| `Ctrl-d` / `Ctrl-u` | 下 / 上半页 |
| `Space` / `b` | 下 / 上一页 |
| `gg` / `G` | 会话顶部 / 底部 |
| `n` / `N` | 下一轮 / 上一轮 |
| `y` | 把这一轮的原文(Markdown + LaTeX)复制到剪贴板 |
| `q` | 退出 |

停在底部时,新的输出会自动滚进来;如果你往上翻着在看别的内容,cc-tex 不会把你拉回去。

## 8. 切换会话

cc-tex 能打开任何一个 Claude Code 会话,包括以前的。

- `H` / `L`(或 `←` / `→`)切到上一个 / 下一个会话。
- `p` 或 `s` 打开**会话列表**。名字和 Claude Code 里看到的一致:用 `/rename` 起过名字就用这个名字,否则用 Claude Code 自动生成的标题,再没有就用第一句提问。列表里 `j` / `k` 移动,`Enter` 打开,`1`–`9` 直达,`/` 搜索,`Esc` 返回。
- 状态栏出现圆点,说明别的会话有新回复。

命令行里也可以直接指定:

```sh
cctex -p                 # 先进会话列表
cctex 注意力             # 打开名字里带"注意力"的会话
cctex 5f0c2a             # 或者用 ID 前缀
cctex --stream -n 3      # 追加输出当前会话,先回放最近 3 轮
cctex -a                 # 追加输出所有会话的新回复
```

只有屏幕上这个会话会被渲染。公式按内容缓存,重新打开一个会话、或者遇到以前出现过的公式,都是即时显示。

## 9. 让 Claude 用 LaTeX 写公式

Claude 有时会用纯文本(`x^2 + y^2`)或 Unicode 写数学。cc-tex 只能排版 LaTeX,所以要告诉 Claude。在 `~/.claude/CLAUDE.md`(对所有项目生效)或者项目里的 `CLAUDE.md` 加一句:

```markdown
讲解数学时,公式用 LaTeX 写(行内 $…$,行间 $$…$$ 或 align),旁边的分屏会渲染。
```

## 10. 配置

用环境变量配置,写进 `~/.zshrc`:

| 环境变量 | 默认值 | 说明 |
|---|---|---|
| `CCTEX_SCALE` | `1.1` | 公式相对终端字号的大小。`1.1` 时 newtx 字体和中文最接近;纯英文可以试 `1.0` |
| `CCTEX_DPI` | 自动 | 渲染分辨率。默认按终端格子高度推算,公式按像素精确显示 |
| `CCTEX_FG` | `rgb 0.82 0.82 0.82` | 公式颜色,TeX 颜色写法。和终端前景色一致最好(`d0d0d0` 就是 0.82) |
| `CCTEX_ENGINE` | `auto` | `auto` 优先 `latex`+`dvipng`,没有再用 Tectonic;也可以强制 `latex` 或 `tectonic` |

浅色主题的例子:

```sh
export CCTEX_FG="rgb 0.15 0.15 0.18"
```

改了这些参数,缓存键也会变,公式会按新设置重新渲染。

## 11. kitty 和 WezTerm

这两个终端也支持 Kitty 图形协议,用法完全一样,只是分屏快捷键不同。

**kitty**:在 `~/.config/kitty/kitty.conf` 里启用 splits 布局并绑定按键:

```conf
enabled_layouts splits,stack
map cmd+d launch --location=vsplit --cwd=current
```

**WezTerm**:在 `~/.wezterm.lua` 里:

```lua
local wezterm = require 'wezterm'
local config = wezterm.config_builder()
config.keys = {
  { key = 'd', mods = 'CMD', action = wezterm.action.SplitHorizontal { domain = 'CurrentPaneDomain' } },
}
return config
```

然后分屏,在新窗格里运行 `cctex`。

## 12. 排错

先跑 `cctex doctor`,大部分问题它都能查出来。

**完全没有图片,只有文字。**
多半是在 tmux / screen 里,或者终端不支持 Kitty 图形协议("终端"、iTerm2、VS Code 内置终端)。请在 Ghostty / kitty / WezTerm 的原生分屏里运行。暂时不支持 tmux。

**公式显示成灰色的 LaTeX 源码。**
灰色表示还没渲染:要么 Tectonic 第一次运行还在下载宏包(状态栏会提示),要么没找到 TeX 引擎。后者运行 `cctex doctor`,按第 4 步装好引擎,再重开 cctex。

**某个公式显示成红色。**
它编译失败了:公式本身有错,或者用了 cc-tex 没加载的宏包(比如 `\text{}` 里写中文)。失败会被记住,不会每次重绘都重新编译,其余内容不受影响。

**第一次渲染要等一会儿。**
Tectonic 在下载宏包(只有第一次,约 45 MB)。之后都走缓存。

**公式太大、太小或者发虚。**
调 `CCTEX_SCALE`(比如 `1.0`)。公式大小跟随终端字号,如果 cctex 运行期间改过字号,退出再重新打开。没有特别需要不要手动设 `CCTEX_DPI`,自动值是像素精确的。

**浅色背景下公式看不清。**
把 `CCTEX_FG` 设成深色(见[配置](#10-配置))。

**右边没有跟随当前对话。**
装上 hook(`cctex install`)并重启那个 Claude Code 会话,或者按 `p` 手动选。

**`cctex: command not found`。**
`~/.local/bin` 不在 `PATH` 里,见[第 3 步](#3-安装-cc-tex)。

## 13. 卸载

```sh
cctex uninstall            # 从 ~/.claude/settings.json 移除 Stop hook
rm ~/.local/bin/cctex      # 或者你放二进制的位置
```

公式缓存的位置可以用 `cctex doctor` 查到,想清干净就把那个目录也删掉。如果 Tectonic 只是为 cc-tex 装的:

```sh
brew uninstall tectonic
rm -rf ~/Library/Caches/Tectonic
```

cc-tex 从不修改你的 Claude Code 会话记录。

## Linux 和 Windows(WSL)

上面 macOS 的步骤在 Linux 上一一对应,只是工具不同。

1. **终端。** 装 [kitty](https://sw.kovidgoyal.net/kitty/binary/)(`curl -L https://sw.kovidgoyal.net/kitty/installer.sh | sh /dev/stdin`,不需要 root)、[WezTerm](https://wezterm.org) 或 Ghostty。GNOME Terminal、Konsole、Alacritty 显示不了公式。kitty 里分屏是 <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Enter</kbd>。
2. **cc-tex。** 用同一行命令安装:`curl -fsSL https://raw.githubusercontent.com/Kevin16437/cc-tex/main/install.sh | sh`。脚本会选 x86_64 或 arm64 的静态二进制;现有 TeX 用不了时下载 Tectonic;再接好 hook。
3. **pdftoppm。** 用 Tectonic 时,页面由 `pdftoppm` 转成图片。大多数桌面系统自带;没有的话:`sudo apt install poppler-utils`(Debian/Ubuntu)、`sudo dnf install poppler-utils`(Fedora)、`sudo pacman -S poppler`(Arch)。`cctex doctor` 会提示。
4. **已有的 TeX Live** 只有带 newtx、mathtools、bm、preview 时才会用(Debian 上分别在 `texlive-fonts-extra`、`texlive-latex-extra` 里)。只装了 `texlive-latex-base` 的话会改用 Tectonic,比补装这些包小得多。
5. **剪贴板。** `y` 会依次尝试 `wl-copy`、`xclip`、`xsel`;都没有时通过终端自己的剪贴板转义序列(OSC 52)写入,kitty、WezTerm、Ghostty 都支持。

**Windows。** 在 WSL(Ubuntu)里装 Claude Code,用同一行命令在 WSL 里装 cc-tex,终端用 WezTerm(Windows Terminal 显示不了图片)。用 <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Alt</kbd>+<kbd>%</kbd> 分屏后运行 `cctex`。如果 Claude Code 装在 Windows 本体而不是 WSL 里,让 cc-tex 去读它的会话记录:`CCTEX_PROJECTS=/mnt/c/Users/<用户名>/.claude/projects cctex`。

卸载和 macOS 一样;Linux 上 Tectonic 的宏包缓存在 `~/.cache/Tectonic`。
