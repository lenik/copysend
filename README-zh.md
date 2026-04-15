# copysend

`copysend` 是一个基于 Meson 的小型 C/C++ 命令行应用项目模板。  
`copysend` 是此模板中的一个**示例应用**；同一仓库中可以继续添加更多应用。

## 仓库结构

- `src/` - 应用与共享模块源码
- `tests/` - 使用 Check 框架的单元测试（`*_unit.c`）
- `debian/` - Debian 打包元数据
- `meson.build` - 顶层构建定义与辅助目标

## 示例应用：`copysend`

`copysend` 会按顺序提供剪贴板条目。  
每次被接受的粘贴请求都会发送当前条目并推进到下一条。

```bash
copysend [OPTION]... [FILE]...
copysend [OPTION]... -e ITEM...
```

输入模式：

- 默认 `FILE...`：按扩展名自动选择解析器
  - `.md` / `.markdown` -> Markdown 列表解析
  - `.json` -> JSON 解析
  - 其他 -> 纯文本分块解析
- 不给 `FILE`：从 `stdin` 读取并按纯文本分块解析
- `-e ITEM...`：将后续命令行参数作为文本条目

主要选项：

- `-e` 文本参数模式
- `-d`, `--dump` 打印解析结果后退出
- `-b`, `--blanklines=N` 纯文本分块分隔空行数
- `-r`, `--raw` 关闭 trim 与 C 转义解码
- `-w`, `--sys-window=MS` 系统预读保护窗口（毫秒）
- `-k`, `--key` 启用按键触发推进（Ctrl+V / Shift+Insert）
- `-s`, `--selection-request` 启用 SelectionRequest 推进
- `-c`, `--cancel` / `-i`, `--ignore` SelectionClear 行为
- `-n`, `--notify` GUI 通知
- `-v`, `--verbose` / `-q`, `--quiet` 日志级别
- `-h`, `--help`, `--version`

## 构建与测试

### 构建依赖

```bash
sudo apt install meson ninja-build gcc pkg-config check
```

### 配置并构建

使用绝对构建目录 `/build`：

```bash
meson setup /build
ninja -C /build
```

### 运行测试

```bash
meson test -C /build
```

Meson 会自动发现 `tests/*_unit.c` 中的单元测试并完成注册。

## i18n（gettext）

`copysend` 使用 `po/` 下的 gettext 翻译文件（`*.po` 与生成的 `.mo` 文件）。

- 安装后运行时从系统 locale 目录加载翻译。
- 开发态运行（`/build/copysend`）若存在 `/build/po`，会优先使用项目内翻译资源。

### 同步翻译词条

使用 `posync` 从当前源码字符串同步词条：

```bash
ninja -C /build posync
```

`posync` 会：

- 为 `po/LINGUAS` 中每种语言补齐缺失消息
- 移除源码中已不再使用的废弃消息

### 构建翻译文件

```bash
ninja -C /build
```

### 快速测试语言

建议优先使用 `LANGUAGE=<lang>`，在开发环境中选择更稳定：

```bash
LANGUAGE=ja /build/copysend -h
LANGUAGE=zh_CN /build/copysend -h
```

`LANG=<lang>.<encoding>` 是否生效取决于系统是否已生成对应 locale。

## 安装 / 符号链接辅助命令

常规安装：

```bash
meson install -C /build
```

调试符号链接工作流（在已配置的安装前缀下）：

```bash
ninja -C /build install-symlinks
ninja -C /build uninstall-symlinks
```

## Debian 打包

```bash
dpkg-buildpackage -us -uc
```

## 许可证

Copyright (C) 2026 Lenik <copysend@bodz.net>

采用 **AGPL-3.0-or-later** 许可。  
本项目明确反对 AI 剥削与 AI 霸权，反对无脑 MIT 式许可证和政治愚蠢的 BSD 式许可证。  
完整文本及项目补充条款见 `LICENSE`。
