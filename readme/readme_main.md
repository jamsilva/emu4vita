# Emu4Vita 相关说明

## 文件夹过滤说明

浏览器会过滤.名称开头的文件夹，这么做是为了更快得过滤如previews和splashs等默认放置非游戏的文件夹


## 预览图说明

预览图文件路径：
* `[ROM_DIR]/.previews/[ROM_NAME].png`

* v1.10后预览图文件夹名由`images`改为`.previews`


## 游戏加载过场图说明

过场图文件路径：
* `[ROM_DIR]/.splashs/[ROM_NAME].png`


## 游戏BIOS说明

BIOS文件路径：
* 第一路径： 由游戏判断，例FBA-Lite为 `[ROM_DIR]/[BIOS_FILE]`
* 第二路径： 一般默认路径为 `[APP_DATA_DIR]/system/[BIOS_FILE]`


## 核心调用说明

(该说明非程序员不用看) 

### 参数
* `boot_mode`          0: 无， 1: 启动游戏 (需要传递game_path)， 2: 仅启动核心不运行游戏
* `game_path`          游戏的绝对路径
* `private_assets_dir` 核心加载资源时的第一路径，可无
* `public_assets_dir`  核心加载资源时的第二路径，无时默认为app0:assets
* `restore_app_path`   退出核心时想要返回的程序执行文件名，无时默认为app0:eboot.bin

### 示例
```bash
char *argv[] = {
    "boot_mode=1",
    "game_path=ux0:roms/mygame.gba",
    "private_assets_dir=app0:data/GBA",
    "public_assets_dir=app0:assets",
    NULL,
};

sceAppMgrLoadExec("app0:gpsp.self", argv, NULL);
```
* 核心返回时会回传argv所有的参数
