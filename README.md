# Enhanced Gore

A gore overhaul for GTA VI (Xbox build 1.0.2.1) on PC: bodies dent where they are hit, open up with the organs inside, lose any limb, and leave flesh on the ground.

[中文說明在下面](#中文說明)

## Current limitations

- **Only vodka-rdna 1.4.2, with the modified `vodka.exe` from here.** A plugin can tell who was hit and where, but it cannot change the shape of a body. That happens inside `vodka.exe`, which translates the game's shaders.
- **Not VODKA, ReVIctory or other versions.** Each has a program of its own, and the same change has to be made and tested in every one of them. **Compatibility with VODKA and ReVIctory is planned.**
- **Only AMD Radeon cards**, because vodka-rdna is made for them.
- **Only the Xbox 1.0.2.1 build of the game**, because the mod uses places in the game's code that differ in every build.
- **Only tested on one PC:** Radeon RX 9070 XT, Ryzen 7 7800X3D, 64 GB DDR5-6000.

## Download

| File | What it is |
|---|---|
| [EnhancedGore-1.0-mods.zip](download/EnhancedGore-1.0-mods.zip) | The `mods` folder: a modified Kerosene menu with Enhanced Gore, and ViceHook |
| [vodka-1.4.2-enhanced-gore.zip](download/vodka-1.4.2-enhanced-gore.zip) | The modified `vodka.exe` (vodka-rdna 1.4.2 with wounds, nothing else changed) |

You need both. The checksums are in [SHA256SUMS.txt](download/SHA256SUMS.txt).

## What you need first

1. Your own copy of the game, Xbox build 1.0.2.1. It is not here, and neither is any file from it.
2. An AMD Radeon card with hardware ray tracing (RX 6000 series or newer). Only tested on an RX 9070 XT.
3. [vodka-rdna 1.4.2](https://github.com/VGLALALA/vodka-rdna/releases), installed and already running the game.

ViceHook and Kerosene are in the download.

## Installation

1. Close the game.
2. In your vodka-rdna folder, rename `vodka.exe` to `vodka-original.exe` and put the modified `vodka.exe` in its place.
3. Copy the `mods` folder from the other zip into the same folder. Overwrite the files if asked.
4. Start the game. The first start takes several minutes longer than usual, because all shaders are prepared again once. You can also run **Prepare Shaders** in the launcher first.
5. Press **F4** (controller: RB + D-pad Left) and open **Sandbox → Enhanced Gore**. "People With Wounds" should show `0 / 40`.

Stay on vodka-rdna 1.4.2: if it updates itself, it replaces the modified `vodka.exe`.

To remove it, put `vodka-original.exe` back and delete `Kerosene.asi` and the `Kerosene` folder from `mods`.

## How it works

- **The plugin** (in the modified Kerosene) sees who is shot, stabbed or caught in a blast, keeps a table of hollows in people's bodies, puts the organs into the open ones, throws flesh about and takes limbs off with the game's own routine.
- **vodka.exe** takes that table and gives it to the 21 programs of the game that shape people. They get a few extra instructions when they are translated, which move the points of a body that lie in a hollow. Those instructions are ours and are in the source. We add no shader and no file of the game. (vodka-rdna itself comes with twelve replacement shaders from VODKA, as its own README says; they are unchanged.)

## Source

| Folder | What is in it |
|---|---|
| [source/kerosene](source/kerosene) | Our own files, and the patch against Kerosene 0.14.1-alpha (commit `94fc572`) |
| [source/vicehook](source/vicehook) | Three fixes to ViceHook 0.27.0 |
| [source](source) | The complete source of the modified vodka-rdna, and the patch against 1.4.2 (commit `955226b`) |

`vodka.exe` was built with the settings of vodka-rdna's own release script (`scripts/build-release.ps1`): `cargo build --release --locked -p larp --target x86_64-pc-windows-msvc` with `RUSTFLAGS=-C target-cpu=x86-64-v3` and `CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1`.

## Who and what is left out

- Children never get wounds. That is intentional and cannot be turned on.
- Real people who appear as themselves in the game are left out on purpose. So are you, your bodyguards, animals, mannequins and a few special characters.
- Only the torso opens. Heads and limbs come off instead.
- Up to 40 people can have wounds at the same time.
- While somebody with an open wound is being shocked by a stun gun, the organs look far too big.
- With many open bodies about, less flesh stays on the ground. The game stops itself when it has too many objects.

## Credits and licences

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors, MIT
- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich, MIT
- [vodka-rdna](https://github.com/VGLALALA/vodka-rdna) by VGLALALA, based on [VODKA](https://github.com/skuza-oss/vodka) by skuza, GPL v3

The changes to each project are under that project's licence. The full texts are in [licences](licences). This is an unofficial modification: please report problems here, not to those projects. Not affiliated with Rockstar Games or Take-Two.

---

# 中文說明

GTA VI（Xbox 版 1.0.2.1）的血腥效果模組：中彈的地方會凹進去，傷口會打開並看得到內臟，四肢和頭都能打斷，肉塊會留在地上。

## 目前的限制

- **只支援 vodka-rdna 1.4.2，而且要用這裡改過的 `vodka.exe`。** 外掛只知道誰在哪裡中彈，不能改變身體的形狀。那是在 `vodka.exe` 裡面做的，它負責翻譯遊戲的 shader。
- **不支援 VODKA、ReVIctory 或其他版本。** 每個版本都有自己的程式，同樣的修改要一個一個做、一個一個測。**計畫相容 VODKA 和 ReVIctory。**
- **只支援 AMD 顯卡**，因為 vodka-rdna 就是為 AMD 做的。
- **只支援遊戲的 Xbox 1.0.2.1 版**，因為模組用到的程式位置每一版都不同。
- **只在一台電腦上測試過：** Radeon RX 9070 XT、Ryzen 7 7800X3D、64 GB DDR5-6000。

## 下載

兩個都要：

- [EnhancedGore-1.0-mods.zip](download/EnhancedGore-1.0-mods.zip)：`mods` 資料夾，裡面是改過的 Kerosene 菜單和 ViceHook。
- [vodka-1.4.2-enhanced-gore.zip](download/vodka-1.4.2-enhanced-gore.zip)：改過的 `vodka.exe`，是官方 1.4.2 只加上傷口功能。

## 需要先有

1. 自己的遊戲，Xbox 版 1.0.2.1。這裡不提供任何遊戲檔案。
2. 有硬體光追的 AMD 顯卡，RX 6000 系列以上。只在 RX 9070 XT 上測試過。
3. [vodka-rdna 1.4.2](https://github.com/VGLALALA/vodka-rdna/releases)，而且已經能正常玩。

ViceHook 和 Kerosene 已經包在下載檔裡，不用另外裝。

## 安裝

1. 關掉遊戲。
2. 在 vodka-rdna 資料夾裡，把 `vodka.exe` 改名成 `vodka-original.exe`，再放進改過的 `vodka.exe`。
3. 把另一個壓縮檔裡的 `mods` 資料夾複製進同一個資料夾，問到就選覆蓋。
4. 開遊戲。第一次啟動會比平常多花幾分鐘，因為所有 shader 要重新準備一次。也可以先在啟動器按 **Prepare Shaders**。
5. 按 **F4**（手把：RB + 十字鍵左），進 **沙盒 → 血腥增強**。看到「有傷口的人數」是 `0 / 40` 就是裝好了。

請留在 vodka-rdna 1.4.2：它自動更新時會把改過的 `vodka.exe` 換掉。

要移除的話，把 `vodka-original.exe` 改回來，再刪掉 `mods` 裡的 `Kerosene.asi` 和 `Kerosene` 資料夾。

## 模組限制

- 小孩不會有傷口，這是故意的，也不能打開。
- 在遊戲裡演自己的真實名人故意排除。你自己、你的保鑣、動物、假人和少數特殊角色也不會有。
- 只有身體會打開，頭和四肢是直接斷掉。
- 同時最多 40 個人有傷口。
- 傷口打開的人被電擊槍電到時，內臟會變得很大。
- 很多人同時被打開時，地上的肉塊會變少，因為物件太多遊戲會自己關掉。

## Support / 贊助

If you enjoy this mod, you can support me here / 喜歡這個模組的話，可以請我喝杯咖啡：  
[☕ Ko-fi](https://ko-fi.com/howardtw)
