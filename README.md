# Enhanced Gore

A gore overhaul for GTA VI (Xbox build 1.0.2.1) on PC: bodies dent where they are hit, open at the belly with the organs inside, lose any limb, and leave limbs and flesh on the ground.

**New since 1.3: one small file with a menu of its own.** `EnhancedGore.asi` needs nothing but the original ViceHook or VISE and replaces no other mod. It works on LARP and LarpMoreBetter, too.

[中文說明在下面](#中文說明)

## Download

**[EnhancedGore-1.5.3.zip](https://github.com/ChuangHoward902/gta6-enhanced-gore/releases/download/v1.5.3/EnhancedGore-1.5.3.zip)** (12.6 MB): the plugin, its updater, a short readme and the licences. The checksums are in [SHA256SUMS.txt](download/SHA256SUMS.txt).

The mod is also on [gta6-mods.fr](https://gta6-mods.fr/en/enhanced-gore-open-bodies-visible-organs-real-dismemberment/). My LibertyCity profile: [Howardtw](https://libertycity.net/user/Howardtw/).

## What you need first

1. Your own copy of the game, Xbox build 1.0.2.1. It is not here, and neither is any file from it.
2. A launcher that already runs the game: see the table below.
3. [ViceHook](https://github.com/0x000NULL/vicehook), the original one. [Kerosene](https://github.com/ACDevkit/Kerosene) brings it along. Or [VISE](https://github.com/letilav0/VISE).

That is all: the mod has its own menu. Kerosene and ViceMenu are not needed, but work beside it.

| Launcher | |
|---|---|
| LARP 1.3.1 for AMD | Tested, works |
| LarpMoreBetter 0.8.1 | Tested, works |
| LarpMoreBetter 0.9.1, native | Tested, works. Bodies only dent and open if it is allowed to compile shaders while you play; otherwise limbs and flesh |
| Darner 2026.12.26.01 | Tested. Bodies open and limbs come off, but the new intestines do not show: it cannot take in the pictures of a mod, so the former pieces of flesh are inside. The first start has limbs and flesh only; from the second start on, bodies dent and open too |
| Tequila 1.1.0, native | Tested with ViceHook, works, intestines included (1.0.0 or later). The first start has limbs and flesh only; from the second start on, bodies dent and open too. The launcher may warn that `EnhancedGore.pack` is missing: you do not need that file |
| VISE instead of ViceHook | Tested on LarpMoreBetter with a build of its source from December 25, 2026, works |
| vodka-rdna | No longer tested. Version 1.4.4 worked on 1.4.2 |
| VODKA and others of that family | Should work: the mod does everything inside the game itself. Not tried |
| ReVIctory | No longer supported or tested |

**Only the newest version of each launcher, of ViceHook and of VISE is supported.** If something does not work, please update first.

Tested with ViceHook 0.29.2 and 0.33.0, Kerosene 0.14.5-alpha and ViceMenu 0.33.0, on one PC: Radeon RX 9070 XT, Ryzen 7 7800X3D, 64 GB DDR5-6000. Nothing in it is made for AMD only, but NVIDIA and Intel cards have not been tried, on the native versions neither.

## Installation

1. Close the game.
2. Put `EnhancedGore.asi` into the `mods` folder where `ViceHook.dll` is. With VISE, put it into the `plugins` folder beside `vise_core.dll` instead.
3. Start the game.

**Updating, from 1.5.1 on:** put `EnhancedGore-update.cmd` from the download beside `EnhancedGore.asi`. To update, close the game and double-click it. It asks before it changes anything, checks the download and keeps the old file as `EnhancedGore.asi.old`. By hand: replace `EnhancedGore.asi`. Your settings stay either way.

**To check that it works:** press **Delete** in the game. "People With Wounds" should show `0 / 40`.

**The menu:** **Delete** (controller: RB + D-pad Down) opens and closes it, the arrow keys choose and change, Enter selects. You can walk and shoot while it is open. Another key and another language can be chosen at its end, under "This Menu".

**Other places for the same settings:** Kerosene under **F4** (controller: RB + D-pad Left) **→ Addons → Enhanced Gore**, ViceMenu under **Plugins → Enhanced Gore**, and `mods\EnhancedGore.ini`, which is written at the first start. Changes count at once, also those in the file.

<p align="center"><img src="pictures/menu.jpg" alt="Enhanced Gore's own menu in the game" width="720"></p>

**Coming from version 1.0, 1.1 or 1.2?** Those came with a changed Kerosene and a changed ViceHook, which are not needed any more. Close the game, install the original Kerosene over them (it brings the original ViceHook along), then add `EnhancedGore.asi`. Your gore settings are taken over at the first start. If the old Kerosene stays, the gore inside it goes on running and the new file does nothing.

To remove the mod, delete `EnhancedGore.asi` and `EnhancedGore.ini` from `mods`.

## What it does

- **Dents:** every hit to the torso pushes flesh and clothing inward, deeper with every shot.
- **Open bellies:** shotguns, rifles, machine guns, sniper rifles and revolvers tear the belly open, from the front or from behind. Only hits in the belly or the lower back do it; the chest and shoulders keep their bullet holes.
- **Intestines:** open bellies are filled with small and large bowel made for this mod, with a kidney and torn flesh between, in several arrangements. Some loops hang out: they swing while a person moves, and lie still on the clothes of who is down or dead.
- **Bit by bit:** the first hit shows a little, the next one more, the third all of it. A switch opens everything at once.
- **Blood** lies in a ring on the clothes all around an open wound.
- **People who are down** and lie on the open side can be opened from the other side as well, with a smaller wound.
- **Limbs:** powerful weapons take off the arm or leg they hit after a few shots: three hits of a rifle, or two bullets of any gun for a hand or a foot, and you choose how many it takes. What comes off flies the way the bullet went, stops at bodies and walls, and lies there in its own sleeve, trouser leg or shoe. Shots through the neck make the whole head fall, shots in the head itself burst it. The game's wet sound is left out, unless you switch it on.
- **Down to the bone:** now and then the flesh is shot off instead, and only the bare bone is left on the body.
- **A lost leg** doesn't kill: they fall and never get up again, but live, writhe and cry out. A switch makes it deadly.
- **Vehicles:** at 60 km/h or more they take arms and legs off whoever they hit, yours or anybody else's. The faster, the more. You choose the speed.
- **Blades and explosives:** the second stab opens a small cut with a loop of bowel hanging out, on the dead as well. Grenades and other blasts tear the belly open and take arms and legs off whoever is close, who may live on.
- **No stomping:** with a knife, a machete, a hammer or another one-handed tool in your hand you strike whoever lies on the ground. A switch brings the stomping back.
- **Flesh** flies out and stays on the ground for two minutes by default, or up to ten.
- **NPC Health:** people around you can have 2 to 20 times their health.
- **A menu** for all of it, in ten languages.

## Who and what is left out

- Children never get wounds. That is intentional and cannot be turned on.
- Real people who appear as themselves in the game are left out on purpose. So are you, your bodyguards, animals, mannequins and a few special characters.
- People who are shot hold their belly or fall on it, so the wound is not always visible.
- Story characters heal one minute after the last hit while they are alive, so the story can go on.
- Up to 40 people can have wounds at the same time.
- 160 pieces of flesh can lie around by default, 1,000 at the most. The game stops itself when it has too many objects, so the plugin gives its lists more room while it starts. On some PCs the game is faster than ViceHook, and then about 250 is the most for that run.
- Eight limbs can lie around by default, 24 at the most: each is one more person for the game to draw.
- Of people in vehicles, and when an explosion takes off more at once than the mod has ready, only the bone is left.
- The limb of somebody you didn't aim at is off at once, but you see it flying about a fifth of a second later.
- Without a weapon in your hand, you still stomp.
- Limbs and flesh on the ground have no physics: they can't be kicked or shot.
- While somebody with an open wound is being shocked by a stun gun, the organs look far too big.
- Other mods that change dismemberment may overlap with this one.
- Single-player only.

## How it works

- **The wounds.** The plugin sees who is shot, stabbed or caught in a blast. It keeps a table of the hollows in people's bodies, puts the organs into the open ones, throws flesh about, and takes limbs off with the game's own routine.
- **The limbs.** That routine only hides what comes off. So while you aim at somebody, an unseen stand-in puts on their look; in the frame of the hit it takes the place of their arm, leg or head, and nothing else of it is ever drawn. See [limbs.cpp](source/src/limbs.cpp).
- **The bodies.** 21 compute programs of the game shape people, for the picture and for its ray tracing. The plugin adds a few instructions to each, which move the points of a body that lie in a hollow. Those instructions are ours: see [goreskin.cpp](source/src/goreskin.cpp) and [gore_programs.h](source/src/gore_programs.h). Where somebody's hollows are is written into a corner of their own record that no other program reads.
- **The intestines.** Their shapes and pictures were made for this mod and are inside the plugin ([source/standalone/guts](source/standalone/guts)). They go straight to the graphics card as new models and textures. The loops that hang are swung by the plugin itself, not by the game. See [gibs.cpp](source/src/gibs.cpp) and [guttex.h](source/src/guttex.h).
- **Not in a hurry.** The game makes those programs in its first two seconds, and ViceHook loads plugins after three. When the plugin comes too late, it has the game make the 21 once more. That takes 17 ms in all, spread over 21 frames.
- **Native versions** draw from shaders they translated beforehand. Darner writes down the ones it lacks and translates them at its next start, so the plugin shows it the 21 first and only has people drawn with them once all are there. Where a version can't draw with a mod's shaders, the game's own stay.
- No file of the game is changed on disk, and none is in here. The way to reach those programs is the one that [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) found.

## Source

Everything the plugin is made of is in [source](source). To build it, install Visual Studio 2022 or newer with "Desktop development with C++" and double-click `source\standalone\build.bat`. The same source always gives the same file, byte for byte.

| Folder | What is in it |
|---|---|
| [source/standalone](source/standalone) | The plugin's start, its menu, its settings file, its pages in other menus, and the small parts of Kerosene it needs |
| [source/src](source/src) | The gore itself, and the files of Kerosene it stands on |
| [source/sdk/vicehook](source/sdk/vicehook) | ViceHook's headers |

The changed Kerosene of versions 1.0 to 1.2 is at the tag [v1.2](https://github.com/ChuangHoward902/gta6-enhanced-gore/tree/v1.2).

## Changes

Enhanced Gore now does what I set out to make, so updates will come a bit more slowly from here on. The mod isn't abandoned: I'll still fix serious bugs when I can. Thank you all for the feedback and support :)

**1.5.3**

**Fixed**

- Clothes, hats and glasses no longer hang in the air above you after you land from a fall. 1.5.1 fixed this only while you were falling

**1.5.2**

**Fixed**

- **A crash** when the game unloads a file the intestines were using, for example while you shoot a lot of people. Thanks to ThetaSygma and jfmmm on GitHub, who found it
- Two heads for a moment when a head comes off
- A dead body on a pickup no longer loses limbs while you drive
- People who lost a leg keep writhing for 90 seconds at most, then they lie still

**New: Tequila native**

- On **Tequila 1.0.0 and later** bodies dent and open too, with the intestines inside. Start the game twice: the first time you get limbs and flesh, from the second start on everything

**Menu**

- If you use my other mod, **Enhanced Airliners**, Delete opens one menu for both
- "Opens Bit by Bit" stands with the other wound settings now

**Only the newest versions are supported**

- From now on I test and fix only for the newest version of each launcher, of ViceHook and of VISE. If something does not work, please update first

**1.5.1**

**Fixed**

- **LarpMoreBetter 0.9.1**: the game did not start when the mod was in the `mods` folder together with VISE
- Clothes, hats and glasses no longer float beside you in free fall

**New: an updater**

- `EnhancedGore-update.cmd` is in the download. Put it beside `EnhancedGore.asi`, and later double-click it with the game closed: it gets the newest version from GitHub, checks it and replaces the plugin. The old file and your settings stay. It is optional
- To get this version you still have to download it by hand

**No longer supported**

- **ReVIctory** and **vodka-rdna**: I do not test there any more

**1.5.0**

**New: real intestines**

- Open bellies are filled with intestines made for this mod, instead of pieces of the game's own flesh. There are several ways they lie, so not everybody looks the same
- Some of them hang out. They swing while a person moves, and lie still on the clothes when somebody is down or dead
- Sometimes the large bowel is torn through and its end hangs loose
- A wound in the back shows small bowel only

**New: wounds open bit by bit**

- The first hit shows a little of what is inside, the next one more, the third all of it, whatever the gun. Every place that is hit shows a little of its own. The switch is "Opens Bit by Bit"
- A stab with a blade leaves a small cut with one loop of bowel hanging out

**New: explosions tear living people apart**

- Grenades and other blasts take arms and legs off whoever is close, also when they survive. Before, only those who died lost any
- Within 1.5 m of the blast it is at least one limb, up to three. Up to 3 m it is one time in two, farther away none
- Whoever loses an arm can still run. Whoever loses a leg lies there alive

**Better**

- A ring of blood on the clothes, all around an open wound, and the insides lie deeper in the body

**Where the intestines don't show**

- **Darner**: bodies open, but with the former pieces of flesh inside. It cannot take in the pictures of a mod
- **Tequila native**: limbs and flesh only, as before
- **vodka-rdna**: no longer tested. 1.4.4 was the last version I tried there

**1.4.4**

**New: works on native versions of the game**

- **Darner** (tested on 2026.12.26.01): everything works. Start the game twice: the first time you only get limbs and flesh, from the second start on bodies open too
- **LarpMoreBetter 0.9.1**: works. Bodies only open if it is allowed to compile shaders while you play. Otherwise you get limbs and flesh
- **Tequila native** (tested on 0.7.2): limbs and flesh only, no dents or open bodies

**Fixed**

- Limbs come off the moment they are hit, also on people who are moving
- People who have been dead for more than 10 seconds can lose limbs too, and explosions tear limbs off dead bodies
- Severed limbs can no longer be picked up and carried on your shoulder
- No more piece of flesh hanging next to you in the air
- Slightly less work for the CPU in the slowest frames

**1.4.3**

- Fixed big frame drops on VISE while shooting and driving fast. Every shot that hit somebody new, a car or a wall took 50 to 110 ms there, and so did a fast vehicle, several times a second
- Nothing changes with the original ViceHook, which never had this problem

**1.4.2**

- Fixed regular frame spikes while people are near. The mod looked at everybody around you at once, five times a second. Now it looks at a few of them in every frame
- Takes less time while you hold a blade, and while fast vehicles are around
- What the game cannot make ready at the moment is no longer tried again without a pause

**1.4.1**

- Works on VISE as well, tested on LarpMoreBetter. There the file goes into the `plugins` folder
- On VISE, the sound of limbs coming off can be switched off, and the mod now handles limbs the game takes off by itself, too
- Nothing changes with the original ViceHook

**1.4.0**

- Vehicles take arms and legs off whoever they hit at 60 km/h or more. The speed can be changed, and there is a switch
- With a knife, a machete, a hammer or another one-handed tool, you strike people on the ground instead of stomping on them. There is a switch for this as well
- Stabs into somebody already dead open the belly, too
- Some people never got any wounds, whatever hit them. They get them now

**1.3.1**

- Tested on LarpMoreBetter 0.8.1. There, the room for up to 1,000 pieces of flesh is now ready at every start
- An arm or a leg on the ground no longer ends up hanging in the air

**1.3**

- One plugin file: Kerosene and ViceHook stay as their authors made them
- A menu of its own: press Delete. No other menu mod is needed
- Works on LARP, too
- It no longer matters how late the plugin is loaded: "Restart the game: bodies open then" is gone
- Heads on the ground no longer blink, look around or talk
- The settings are also in Kerosene, in ViceMenu and in a file, whichever you have
- Texts in Traditional Chinese
- A new licence: free to use, share and change, but not to sell

**1.2**

- **Limbs and heads stay.** They fly off the way the bullet went and lie there, in their own sleeve, trouser leg or shoe, instead of vanishing
- The limb of whoever you aim at comes off in the very moment the bullet hits
- Choose how many hits an arm, a leg, a hand or a foot takes
- Shots through the neck make the whole head fall
- Now and then only the bare bone is left on the body
- Whoever loses a leg or a foot goes down for good, but stays alive
- Up to 1,000 pieces of flesh on the ground instead of 240: the plugin gives the game's own lists of objects more room while it starts ([places.cpp](source/src/places.cpp))
- The wet sound when something comes off is left out, unless you switch it on
- Flesh no longer hangs in the air beside lamp posts and machines
- New settings: Limbs Come Off After, Limbs Stay, Limbs at Once, Limbs Fly, Down to the Bone, A Lost Leg Kills, Flesh Sounds

**1.1**

- No modified `vodka.exe` any more: the mod does everything by itself
- Only hits in the belly or the lower back open a body, and it opens in one place
- What is inside sits level with the clothing, loose shirts included
- People who are down can be opened from the other side too
- Much less stutter when many people are shot
- Fixed a crash when a lot of bodies lay open at once

**1.0**

- First release. It needed a modified `vodka.exe`, which is not offered any more.

## Credits and licences

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors, MIT. The plugin is built from parts of it, with the translations of its contributors
- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich, MIT
- [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) by outcome, MIT, whose method of reaching the game's shader programs this mod follows
- Leonida Continued by Project Leonida, for its notes on how the game's character models are built

**Using the code in your own mod? Please credit Enhanced Gore by ChuangHoward902 and link to this page.**

**Enhanced Gore itself is free to use, share and change, but not to sell.** From version 1.3 on, its own files are under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). Earlier versions stay under the MIT licence they came with. What comes from Kerosene and ViceHook stays under MIT, too: [THIRD-PARTY.txt](licences/THIRD-PARTY.txt) says which files those are, and the full texts are in [licences](licences).

Please report problems here, not to those projects. Not affiliated with Rockstar Games or Take-Two.

---

# 中文說明

GTA VI（Xbox 版 1.0.2.1）的血腥效果模組：中彈的地方會凹進去，肚子會打開並看得到內臟，四肢和頭都能打斷，斷肢和肉塊會留在地上。

**1.3 開始：只剩一個小檔案，而且有自己的選單。** `EnhancedGore.asi` 只需要原版 ViceHook 或 VISE，不用換掉任何別的模組，LARP 和 LarpMoreBetter 也能用了。

## 下載

**[EnhancedGore-1.5.3.zip](https://github.com/ChuangHoward902/gta6-enhanced-gore/releases/download/v1.5.3/EnhancedGore-1.5.3.zip)**（12.6 MB）：外掛、更新工具、簡短說明和授權條款。

[gta6-mods.fr](https://gta6-mods.fr/en/enhanced-gore-open-bodies-visible-organs-real-dismemberment/) 上也有這個模組。我在 LibertyCity 的帳號是 [Howardtw](https://libertycity.net/user/Howardtw/)。

## 需要先有

1. 自己的遊戲，Xbox 版 1.0.2.1。這裡不提供任何遊戲檔案。
2. 已經能跑遊戲的啟動器，看下面的表。
3. [ViceHook](https://github.com/0x000NULL/vicehook)，原版就好。[Kerosene](https://github.com/ACDevkit/Kerosene) 會附。用 [VISE](https://github.com/letilav0/VISE) 也可以。

這樣就夠了，模組有自己的選單。Kerosene 和 ViceMenu 不是必要的，但一起裝也沒問題。

| 啟動器 | |
|---|---|
| LARP 1.3.1（AMD 版） | 測過，可以用 |
| LarpMoreBetter 0.8.1 | 測過，可以用 |
| LarpMoreBetter 0.9.1（原生版） | 測過，可以用。要允許它邊玩邊編譯著色器才有凹陷和開腹，否則只有斷肢和血肉 |
| Darner 2026.12.26.01 | 測過。會開腹和斷肢，但看不到新的腸子：它沒辦法讀取模組的貼圖，所以裡面還是以前的肉塊。第一次啟動只有斷肢和血肉，第二次起才有凹陷和開腹 |
| Tequila 1.1.0（原生版） | 用 ViceHook 測過，可以用，也看得到腸子（要 1.0.0 以後）。第一次啟動只有斷肢和血肉，第二次起才有凹陷和開腹。啟動器可能會警告少了 `EnhancedGore.pack`，那個檔案不需要 |
| 用 VISE 代替 ViceHook | 在 LarpMoreBetter 上用 2026 年 12 月 25 日的原始碼編譯測過，可以用 |
| vodka-rdna | 不再測試。1.4.4 在 1.4.2 上可以用 |
| VODKA 和同系列 | 應該可以，因為模組都在遊戲裡面做事。沒有試過 |
| ReVIctory | 不再支援，也不再測試 |

**只支援啟動器、ViceHook 和 VISE 的最新版。** 有問題的話，請先更新。

用 ViceHook 0.29.2 和 0.33.0、Kerosene 0.14.5-alpha、ViceMenu 0.33.0 測過，都在同一台電腦：Radeon RX 9070 XT、Ryzen 7 7800X3D、64 GB DDR5-6000。沒有只給 AMD 用的東西，但 NVIDIA 和 Intel 沒有試過，原生版也一樣。

## 安裝

1. 關掉遊戲。
2. 把 `EnhancedGore.asi` 放進 `mods` 資料夾，就是 `ViceHook.dll` 在的那個。用 VISE 的話，改放進 `vise_core.dll` 旁邊的 `plugins` 資料夾。
3. 開遊戲。

**以後更新：** 把下載檔案裡的 `EnhancedGore-update.cmd` 放在 `EnhancedGore.asi` 旁邊，關掉遊戲點兩下就會更新。它會先問你，也會保留舊檔案。也可以自己下載後換掉 `EnhancedGore.asi`。

**確認有沒有成功：** 在遊戲裡按 **Delete**，「People With Wounds」要顯示 `0 / 40`。

**選單：** **Delete**（手把：RB + 十字鍵下）打開和關閉，上下鍵選，左右鍵調，Enter 確定。開著選單也能走路和開槍。選單一開始是英文，想換成中文或換按鍵，在最下面的「This Menu」裡改。

**同樣的設定也在這些地方：** Kerosene 的 **F4**（手把：RB + 十字鍵左）**→ Addons → Enhanced Gore**、ViceMenu 的 **Plugins → Enhanced Gore**，還有 `mods\EnhancedGore.ini`（第一次啟動時會產生）。改完馬上生效，改檔案也一樣。

<p align="center"><img src="pictures/menu-zh.jpg" alt="遊戲裡的 Enhanced Gore 選單" width="720"></p>

**從 1.0、1.1、1.2 升級：** 那些版本附的是改過的 Kerosene 和 ViceHook，現在不需要了。關掉遊戲，把原版 Kerosene 裝上去蓋掉（它會附原版 ViceHook），再放入 `EnhancedGore.asi`。血腥的設定第一次啟動時會自動帶過來。舊的 Kerosene 如果留著，就由它裡面的血腥功能繼續跑，新檔案不做事。

移除：從 `mods` 刪掉 `EnhancedGore.asi` 和 `EnhancedGore.ini`。

## 功能

- **凹陷：** 打到軀幹，皮肉和衣服會往內凹，越打越深。
- **打開肚子：** 霰彈槍、步槍、機槍、狙擊槍和左輪會把肚子打開，正面背面都可以。只有打到肚子或後腰才會開，胸口和肩膀只留彈孔。
- **腸子：** 肚子裡是專門為這個模組做的小腸和大腸，中間有腎臟和撕開的肉，有好幾種排法。有些會垂在外面：人在動的時候會晃，倒地或死掉後就貼在衣服上不動。
- **一點一點打開：** 第一槍露出一點，第二槍多一點，第三槍才全部露出來。有開關可以改成一次全開。
- **血圈：** 打開的傷口周圍，衣服上有一圈血。
- **倒地的人** 如果壓住傷口，從另一面打也會開，但比較小。
- **斷肢：** 強力武器打中手臂或腿幾下就會斷（步槍 3 槍），手掌和腳掌任何槍 2 槍就斷，要幾槍可以自己調。斷掉的部位會順著子彈的方向飛，撞到身體或牆會停下來，連著袖子、褲管或鞋子留在地上。打中脖子時整顆頭會掉下來，直接打頭會爆掉。遊戲原本斷肢的濕黏聲已經拿掉，想要可以開回來。
- **只剩骨頭：** 有時候是肉被打掉，只剩骨頭留在身上。
- **斷腿不會死：** 會倒地、再也站不起來，但還活著，會掙扎和喊叫。想要斷腿就死的話有開關。
- **車輛：** 時速 60 公里以上撞到人會斷手斷腳，越快斷越多，別人的車也算。速度可以自己調。
- **刀和爆炸：** 第二刀會打開一個小傷口，垂出一條小腸，死掉的人也可以。手榴彈和其他爆炸會炸開肚子，也會炸斷附近的人的手腳，人不一定會死。
- **不再踩踏：** 手上拿刀、開山刀、鐵鎚或其他單手工具時，會直接打倒在地上的人。想要踩踏可以開回來。
- **肉塊** 會噴出來留在地上，預設兩分鐘，最多十分鐘，最多 1000 塊。
- **設定：** 哪些武器會開、打開和斷肢各要打幾下、裡面有什麼、肉塊和斷肢多少、斷肢飛多遠、多常只剩骨頭，都可以調。
- **NPC 生命值：** 附近的人血量可以調成 2 到 20 倍。
- 設定文字有十種語言，中文是繁體。

## 模組限制

- 小孩不會有傷口，這是故意的，也不能打開。
- 在遊戲裡演自己的真實名人故意排除。你自己、你的保鑣、動物、假人和少數特殊角色也不會有。
- 中彈的人會抱著肚子或趴倒，所以傷口不一定看得到。
- 劇情角色活著的時候，最後一次中彈一分鐘後會復原，劇情才能繼續。
- 同時最多 40 個人有傷口。
- 地上的肉塊預設 160 塊，最多 1000 塊。畫面裡有幾百塊時會少幾張 fps。有些電腦遊戲跑得比 ViceHook 快，那一次最多大約 250 塊。
- 地上的斷肢預設 8 個，最多 24 個，每個都等於讓遊戲多畫一個人。
- 人在車裡，或爆炸一次炸斷太多時，只會剩骨頭，不會有斷肢掉出來。
- 沒瞄準就打到的人，肢體當下就斷，但飛出去的那一截大約晚 0.2 秒才看得到。
- 空手時還是會踩。
- 地上的斷肢和肉塊沒有物理效果，踢不動也打不動。
- 傷口打開的人被電擊槍電到時，內臟會變得很大。
- 其他會改斷肢的模組可能會跟這個衝突。
- 只能用在單人模式。

## 更新紀錄

這個模組已經達到我想要的目標，之後更新會慢一點。不是棄坑，有嚴重的問題我還是會盡量修。謝謝大家的回饋和支持 :)

**1.5.3**

**修正**

- 從高處落地後，衣服、帽子和眼鏡不會再飄在你頭上的空中。1.5.1 只修好了下墜中的情況

**1.5.2**

**修正**

- **閃退**：遊戲把腸子正在用的一個檔案卸載時會當掉，例如打了很多人的時候。感謝 GitHub 上的 ThetaSygma 和 jfmmm 找到原因
- 頭掉下來時，有一瞬間會看到兩顆頭
- 屍體放在皮卡上，開車時不會再斷手斷腳
- 斷腿的人最多掙扎 90 秒，之後就躺著不動

**新增：Tequila 原生版**

- **Tequila 1.0.0 以後**的版本也有凹陷和開腹，看得到腸子。要啟動兩次：第一次只有斷肢和血肉，第二次起全部都有

**選單**

- 如果也有裝我的另一個模組 **Enhanced Airliners**，按 Delete 會打開同一個選單
- 「一點一點打開」移到其他傷口設定旁邊

**只支援最新版**

- 以後我只測試和修正啟動器、ViceHook 和 VISE 的最新版。有問題的話，請先更新

**1.5.1**

**修正**

- **LarpMoreBetter 0.9.1**：模組和 VISE 一起放在 `mods` 資料夾時，遊戲開不起來
- 自由落體時，衣服、帽子和眼鏡不會再飄在你旁邊

**新增：更新工具**

- 下載的檔案裡有 `EnhancedGore-update.cmd`。把它放在 `EnhancedGore.asi` 旁邊，以後關掉遊戲點兩下，就會從 GitHub 抓最新版，檢查後換掉外掛。舊檔案和你的設定都會留著。不用它也可以
- 這一版還是要自己下載

**不再支援**

- **ReVIctory** 和 **vodka-rdna**：我不會再測試

**1.5.0**

**新增：真正的腸子**

- 打開的肚子裡是專門為這個模組做的腸子，不再是遊戲原本的肉塊。有好幾種排法，不會每個人都一樣
- 有些會垂在外面：人在動的時候會晃，倒地或死掉後就貼在衣服上不動
- 有時候大腸會斷掉，斷的那一頭垂在外面
- 背後的傷口只看得到小腸

**新增：傷口一點一點打開**

- 第一槍只露出一點，第二槍多一點，第三槍才全部露出來，不管用什麼槍。打到別的位置，那裡也會露出一點。開關是「一點一點打開」
- 刀子只會留下小傷口，垂出一條小腸

**新增：爆炸會炸斷活人的手腳**

- 手榴彈和其他爆炸會炸斷附近的人的手腳，沒死的人也會。以前只有被炸死的人才會斷
- 離爆炸 1.5 公尺內至少斷一肢，最多三肢；3 公尺內有一半機率；更遠就不會斷
- 斷手的人還能跑，斷腿的人會活著倒在地上

**改進**

- 打開的傷口周圍，衣服上有一圈血，裡面的東西也比以前深

**看不到腸子的版本**

- **Darner**：肚子會打開，但裡面還是以前的肉塊。它沒辦法讀取模組的貼圖
- **Tequila 原生版**：跟以前一樣只有斷肢和血肉
- **vodka-rdna**：不再測試，最後測過的是 1.4.4

**1.4.4**

**新增：支援原生版遊戲**

- **Darner**（用 2026.12.26.01 測過）：全部功能都能用。要啟動兩次：第一次只有斷肢和血肉，第二次起才有開腹
- **LarpMoreBetter 0.9.1**：可以用。要允許它邊玩邊編譯著色器才有開腹，否則只有斷肢和血肉
- **Tequila 原生版**（用 0.7.2 測過）：只有斷肢和血肉，沒有凹陷和開腹

**修正**

- 打中的瞬間肢體就斷，移動中的人也一樣
- 死超過 10 秒的人也能斷肢，爆炸也會炸斷屍體的肢體
- 斷肢不能再撿起來扛在肩上
- 在空中時，旁邊不會再多一塊肉
- 最慢的那些畫面，CPU 負擔稍微減少

**1.4.3**

- 修好 VISE 上開槍和開快車時的嚴重掉幀。以前每一槍打到新的人、車或牆，在 VISE 上都要花 50 到 110 毫秒；開快車時每秒也會發生好幾次
- 用原版 ViceHook 的話沒有差別，本來就沒有這個問題

**1.4.2**

- 修好附近有人時規律的卡頓。以前模組每秒五次、一次看完所有人，現在改成每一幀只看幾個
- 手上拿刀、附近有快車時，模組花的時間變少
- 遊戲當下做不出來的東西，不再一直重試

**1.4.1**

- VISE 也可以用了，在 LarpMoreBetter 上測過。檔案要放進 `plugins` 資料夾
- 在 VISE 上也能關掉斷肢的聲音，遊戲自己弄斷的手腳也會由模組處理
- 用原版 ViceHook 的人沒有任何改變

**1.4.0**

- 車子以時速 60 公里以上撞到人會斷手斷腳，速度可以調，也有開關
- 手上拿刀、開山刀、鐵鎚或其他單手工具時，會直接打倒在地上的人，不再踩踏，也有開關
- 用刀刺已經死掉的人，肚子也會打開
- 有些人以前怎麼打都不會有傷口，現在會有了

**1.3.1**

- 在 LarpMoreBetter 0.8.1 測過。在那裡每次啟動都能放到 1000 塊肉
- 地上的手腳不會再飄到空中

**1.3**

- 只有一個外掛檔案，Kerosene 和 ViceHook 都維持原版
- 有自己的選單，按 Delete 打開，不需要別的選單模組
- LARP 可以用了
- 外掛多晚載入都沒關係，不會再叫你重開遊戲
- 地上的頭不會再眨眼、張望或講話
- 設定在 Kerosene、ViceMenu 和檔案裡也能改
- 加了繁體中文
- 新的授權：可以免費使用、分享和修改，但不能拿去賣

**1.2**

- **斷肢和頭會留下來。** 順著子彈的方向飛出去，連著自己的袖子、褲管或鞋子掉在地上，不再憑空消失
- 瞄準的人一打中就斷，沒有延遲
- 手臂、腿、手掌、腳掌要打幾下才斷，可以自己調
- 打中脖子時整顆頭會掉下來
- 有時候只剩骨頭留在身上
- 失去腿或腳的人會倒地站不起來，但還活著
- 地上的肉塊上限從 240 提高到 1000
- 斷肢的濕黏聲拿掉了，想要可以開回來
- 肉塊不會再浮在燈桿和機器旁邊
- 新設定：幾槍後斷肢、斷肢留在地上、斷肢上限、斷肢飛多遠、只剩骨頭、斷腿會死、肉的聲音

**1.1**

- 不用再換 `vodka.exe`，全部由模組自己處理
- 只有打到肚子或後腰才會打開，而且只開一處
- 內臟跟衣服齊平，寬鬆的襯衫也一樣
- 倒地的人可以從另一面打開
- 很多人中彈時，卡頓少很多
- 修好很多人同時被打開時的崩潰

**1.0**

- 第一版。需要改過的 `vodka.exe`，現在已經不提供。

## Support / 贊助

If you enjoy this mod, you can support me here / 喜歡這個模組的話，可以請我喝杯咖啡：  
[☕ Ko-fi](https://ko-fi.com/howardtw)

Crypto / 加密貨幣：

- **USDT (BNB Smart Chain):** `0x3714b024edee0868265581AdF2f049fd2418B508`
- **ETH:** `0x3714b024edee0868265581AdF2f049fd2418B508`
- **BTC:** `bc1q662mffprwuyg2wsj8lkj854dngwcgq5vu3p050`

## 授權

**想把這裡的程式用在你自己的模組？請註明出處：Enhanced Gore，作者 ChuangHoward902，並附上這頁的連結。**

**Enhanced Gore 可以免費使用、分享和修改，但不能拿去賣。** 從 1.3 開始，它自己的檔案使用 [PolyForm Noncommercial License 1.0.0](LICENSE.md)。之前的版本維持當時的 MIT 授權。來自 Kerosene 和 ViceHook 的部分也維持 MIT，清單在 [THIRD-PARTY.txt](licences/THIRD-PARTY.txt)，完整條文在 [licences](licences)。

<p align="center"><img src="pictures/cat.jpg" alt="A tortoiseshell cat sitting on a blue blanket, wide-eyed" width="360"></p>

<p align="center">《天淨沙·秋思》<br>「枯藤老樹昏鴉，小橋流水人家，古道西風瘦馬。夕陽西下，斷腸人在天涯。」</p>
