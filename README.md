# GalStudio

Galgame（视觉小说）可视化制作工具：编辑器负责编排画面、剧情、动画和音视频，导出的成品是一个独立运行的 Windows 游戏，不依赖浏览器，也不需要运行时环境。

- 编辑器：C++17 / Qt 6（Widgets + Multimedia）
- 游戏运行时：C# / .NET 10 / Avalonia 11（视频由 LibVLC 播放）
- 工程文件：`.gal`（UTF-8 JSON，素材以 data URL 内嵌，单文件即可携带全部内容）

## 直接下载运行（不需要编译）

打包好的 Windows 免安装版在 Releases 里：

**[下载 GalStudio（win64，解压即用）](../../releases/latest)**

解压后双击 `GalStudio.exe` 即可，已内置 Qt 运行库、FFmpeg 与 VC++ 运行库，目标机器不需要安装任何环境，也不需要 .NET / Qt。

仓库里只放源码，`App/`、`Export/PlayerTemplate/` 等构建产物和依赖缓存都不入库。

## 界面

编辑器（画布 / 素材库 / 图层与属性 / 剧情表）：

![编辑器](docs/screenshots/editor.png)

用同一份工程导出的独立游戏（双击即玩，自带运行时）：

![游戏画面](docs/screenshots/game-title.png)

## 目录结构

```
.
├─ Editor/                 C++ / Qt 6 编辑器
│  ├─ src/                 全部源码（画布、面板、导出器等）
│  ├─ CMakeLists.txt
│  └─ build.bat            一键编译脚本
├─ Player/                 C# / Avalonia 游戏运行时
├─ Resources/              应用图标与示例图片
├─ Samples/星屑之夏.gal      示例工程
├─ docs/screenshots/       界面截图
└─ .gitignore
```

## 功能

**画布**
- 选择/移动/缩放/旋转/多选，对齐吸附与网格
- 画笔自由绘制，矩形/椭圆/直线/文本/图片/视频/台词框等元素
- 图层列表可直接上下拖动排序、合并所选图层、上移下移
- 元素可绑定台词框，实现人物置于对话框之后

**素材与组件**
- 素材库、界面模板、组件、动画库都支持直接拖到画布指定位置，落下即添加/应用
- 对话框、按钮等外观可用外部图片替换；素材支持抠图、调色、裁剪

**剧情**
- 剧情表逐句编辑：说话人、正文、语音、音效、BGM、分支选项
- 「跳转」列单击即跳到目标场景；分支有独立的「编辑分支…」入口
- 节点流程视图：场景节点可拖动摆放，双击或右键编辑
- 场景/章节/下一句的切换转场都可自定义，同时各有默认值

**动画与转场**
- 内置动画（淡入、上升、下落、左右滑入、放大、弹出）可拖到元素上直接应用，之后在关键帧时间轴继续修改
- 关键帧支持 x / y / 宽 / 高 / 不透明度 / 旋转 / 缩放，可设时长、延迟、缓动、循环
- 转场库：淡入淡出、溶解、上下左右滑动、缩放、圆形、擦除，可自定义时长与颜色

**音频视频**
- BGM / 语音 / 音效分轨音量、淡入淡出、语音自动闪避 BGM
- 视频作为元素或背景播放（LibVLC），可设循环、静音、倍速
- 内置 TTS 生成语音：默认用 Windows 系统语音（免安装），也可接入 Breeze 本地模型提升音质

**工程与导出**
- 启动自动恢复上次工程，关闭时询问保存/不保存/取消
- 导出游戏：复制运行时 → 主程序改名为 `<游戏名>.exe` → 写入 `<游戏名>.gal` → 附带图标

## 语音合成（TTS）

「语音合成」对话框里有两种引擎，随时可切换：

| 引擎 | 需要什么 | 说明 |
| --- | --- | --- |
| Windows 系统语音（默认） | 无 | 调用系统 System.Speech，中文用 Microsoft Huihui 等已装语音包，开箱可用 |
| Breeze 本地模型 | 自备服务程序 + .gguf 模型 | 音质更好，需要自己下载 Breeze TTS，不随仓库分发 |

Breeze 的安装目录（含 `app/breeze-server.exe` 与 `*.gguf`）在对话框里用「浏览…」选择一次即可，路径写入 `settings.ini` 的 `tts/breezeDir`，也会按以下顺序自动探测：`tts/breezeDir` → 环境变量 `BREEZE_TTS_HOME` → 程序目录旁的 `Breeze-TTS-2` → `C:/D:/E:/F:/Breeze-TTS-2`。找不到模型时会明确提示，不影响其他功能，切换到系统语音即可继续工作。

合成的 WAV 会自动修正头部长度字段（部分服务返回流式 WAV，长度写成 `0xFFFFFFFF`，直接播放会没有声音）。

## 构建

### 编辑器

需要：Qt 6.5+（开发环境为 6.8.3 msvc2022_64）、Visual Studio 2022、CMake ≥ 3.21、Ninja。

`Editor/build.bat` 与 `Editor/CMakeLists.txt` 里写死了本机的 Qt 与 VS 路径，换机器需要改：

- `build.bat` 第 3~5 行的 `vcvars64.bat`、`cmake.exe`、`ninja.exe`
- `CMakeLists.txt` 第 9 行的 `F:/Qt/6.8.3/msvc2022_64`

然后执行：

```bat
cd Editor
build.bat
```

产物为 `Editor/build/GalStudio.exe`，运行时需要把 Qt 的 dll 与插件目录（platforms、imageformats、multimedia 等）放在同目录。

### 游戏运行时

需要 .NET SDK 10。首次导出时编辑器会自动编译播放器模板，也可以手动执行：

```bat
dotnet publish Player/GalPlayer.csproj -c Release -r win-x64 --self-contained true -o Export/PlayerTemplate
```

导出时会把这个目录整份复制到游戏输出目录，`GalPlayer.exe` 重命名为游戏名，并写入 `.gal`。

## 游戏端操作

| 操作 | 按键 |
| --- | --- |
| 继续 / 显示全文 | 鼠标左键、空格、回车 |
| 打开菜单 | Esc |
| 全屏 / 退出全屏 | F11 或 Alt+Enter |

菜单内提供继续游戏、存档、读档（各 3 个槽位）、设置（BGM / 语音 / 音效音量、文字速度）、全屏切换、回到标题、退出。

用户设置保存在 `%APPDATA%\GalStudio\<exe 名>-settings.json`，包括全屏状态、音量、文字速度以及窗口位置大小，下次启动自动恢复。

## 编辑器快捷键

| 功能 | 快捷键 |
| --- | --- |
| 新建 / 打开 / 保存 / 另存为 | Ctrl+N / Ctrl+O / Ctrl+S / Ctrl+Shift+S |
| 导入素材 | Ctrl+I |
| 导出游戏 | Ctrl+E |
| 撤销 / 重做 | Ctrl+Z / Ctrl+Y |
| 再制 / 合并所选图层 | Ctrl+D / Ctrl+M |
| 工具：选择 / 平移 / 画笔 / 矩形 / 椭圆 / 直线 / 文本 | V / H / B / U / O / L / T |
| 预览当前场景 | F5 |
| 放大 / 缩小 / 适应 / 100% | Ctrl+= / Ctrl+- / Ctrl+0 / Ctrl+1 |
| 网格 / 吸附 | G / S |
| 工具面板 / 属性面板 / 图层面板 | F2 / F3 / F4 |
| 命令面板 | Ctrl+P |
| 快捷键一览 | F1 |

## `.gal` 结构

```jsonc
{
  "format": "galstudio",
  "version": 1,
  "name": "星屑之夏",
  "stageW": 1920, "stageH": 1080,
  "startSceneId": "sc_xxx",
  "titleSceneId": "sc_xxx",
  "endingSceneId": "sc_xxx",
  "settings": { "textSpeed": 28, "accent": "#5b78ff", "bgmVolume": 0.65, "autoDuck": true },
  "assets":      [ { "id": "as_xxx", "type": "image", "data": "data:image/png;base64,..." } ],
  "components":  [ { "id": "cp_xxx", "name": "对话框", "elements": [ ... ] } ],
  "transitions": [ { "id": "tr_xxx", "type": "fade", "duration": 450 } ],
  "defaultSceneTransition": "builtin:fade",
  "defaultLineTransition": "builtin:none",
  "scenes": [{
    "id": "sc_xxx", "name": "序章 · 海风",
    "bg": { "type": "image", "assetId": "as_xxx", "fit": "cover", "dim": 0.04 },
    "elements": [{
      "id": "el_xxx", "type": "dialogue",   // image/text/shape/draw/dialogue/video
      "x": 120, "y": 760, "w": 1680, "h": 260,
      "anim": "fadeIn",
      "animCfg": { "duration": 700, "ease": "ease-out", "keys": { "opacity": [{ "t": 0, "v": 0 }, { "t": 1, "v": 1 }] } }
    }],
    "lines": [{
      "id": "ln_xxx", "speaker": "汐音", "text": "夏天还很长。",
      "voice": "as_xxx", "bgm": "as_xxx", "transition": "builtin:dissolve",
      "choices": [ { "text": "继续听", "gotoScene": "sc_yyy" } ]
    }]
  }]
}
```

## 说明

- 素材以内嵌 data URL 保存，`.gal` 会随素材变大，适合分发单个工程文件
- 导出的游戏必须让 `.exe` 与 `.gal` 在同一目录，程序启动时会读取同目录下的 `.gal`
- 运行时自带 .NET 与 Qt/VLC 依赖，目标机器无需安装任何环境
