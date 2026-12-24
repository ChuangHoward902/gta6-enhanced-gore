# Enhanced Gore

A gore overhaul for GTA VI (Xbox build 1.0.2.1) on PC: bodies dent where they are hit, open at the belly with the organs inside, lose any limb, and leave limbs and flesh on the ground.

**New in 1.2: what you shoot off stays.** Arms, legs, hands, feet and whole heads fly the way the bullet went and lie there, in their own clothes. Copy one folder and start the game.

[中文說明在下面](#中文說明)

## Download

**[EnhancedGore-1.2.zip](https://github.com/ChuangHoward902/gta6-enhanced-gore/releases/download/v1.2/EnhancedGore-1.2.zip)** (8.9 MB): the `mods` folder with a modified Kerosene menu, which has Enhanced Gore in it, and ViceHook. The checksums are in [SHA256SUMS.txt](download/SHA256SUMS.txt).

The mod is also on [gta6-mods.fr](https://gta6-mods.fr/en/enhanced-gore-open-bodies-visible-organs-real-dismemberment/).

## What you need first

1. Your own copy of the game, Xbox build 1.0.2.1. It is not here, and neither is any file from it.
2. An AMD Radeon card with hardware ray tracing (RX 6000 series or newer). Only tested on an RX 9070 XT.
3. vodka-rdna 1.4.2, installed and already running the game.

ViceHook and Kerosene are in the download.

## Installation

1. Close the game.
2. Copy the `mods` folder from the zip into your vodka-rdna folder. Overwrite the files if asked.
3. Start the game.
4. Press **F4** (controller: RB + D-pad Left) and open **Sandbox → Enhanced Gore**. "People With Wounds" should show `0 / 40`. If it says "Restart the game: bodies open then", close the game and start it again.

**Coming from version 1.1?** Copy the new `mods` folder over the old one. Your settings stay.

**Coming from version 1.0?** Delete the modified `vodka.exe` first and rename `vodka-original.exe` back to `vodka.exe`.

Already using Kerosene? Your settings stay. Do not run Kerosene's own updater, or it replaces this build with the original.

To remove the mod, delete `Kerosene.asi` and the `Kerosene` folder from `mods`, and `ViceHook.dll` too if no other mod uses it.

## Current limitations

- **Tested with vodka-rdna 1.4.2 only.** The mod changes 21 of the game's own programs, the ones that shape bodies, while the game starts. That does not depend on one version of the launcher, so others may work as well, but they have not been tried yet.
- **VODKA and ReVIctory have to be tested first.** Compatibility with both is planned.
- **AMD Radeon cards**, because vodka-rdna is made for them.
- **Only the Xbox 1.0.2.1 build of the game**, because the mod uses places in the game's code that differ in every build.
- **It has to be there when the game starts.** Those programs are made only once, at the start.
- **Only tested on one PC:** Radeon RX 9070 XT, Ryzen 7 7800X3D, 64 GB DDR5-6000.

## What it does

- **Dents:** every hit to the torso pushes flesh and clothing inward, deeper with every shot.
- **Open bellies:** shotguns, rifles, machine guns, sniper rifles and revolvers tear the belly open, from the front or from behind. Only hits in the belly or the lower back do it; the chest and shoulders keep their bullet holes.
- **Organs:** open wounds show soft tissue, muscle, kidneys and guts, level with the clothing around them, and they move with the body.
- **People who are down** and lie on the open side can be opened from the other side as well, with a smaller wound.
- **Limbs:** powerful weapons take off the arm or leg they hit after a few shots: three hits of a rifle, or two bullets of any gun for a hand or a foot, and you choose how many it takes. What comes off flies the way the bullet went, stops at bodies and walls, and lies there in its own sleeve, trouser leg or shoe. Shots through the neck make the whole head fall, shots in the head itself burst it. The game's wet sound is left out, unless you switch it on.
- **Down to the bone:** now and then the flesh is shot off instead, and only the bare bone is left on the body.
- **A lost leg** doesn't kill: they fall and never get up again, but live, writhe and cry out. A switch makes it deadly.
- **Blades and explosives:** the second stab opens the belly, and so do grenades and other blasts.
- **Flesh** flies out and stays on the ground for two minutes by default, or up to ten.
- **Settings:** choose in the menu which weapons open wounds, how many hits a wound and a limb take, what is inside, how much flesh (up to 1,000 pieces) and how many limbs lie around, how far limbs fly, and how often only the bone is left.

This build of Kerosene also has **NPC Health** (2 to 20 times), bodyguards that react faster and can be told to attack everyone, and **Often Spawned**, a menu entry for the characters you spawn most.

## Who and what is left out

- Children never get wounds. That is intentional and cannot be turned on.
- Real people who appear as themselves in the game are left out on purpose. So are you, your bodyguards, animals, mannequins and a few special characters.
- People who are shot hold their belly or fall on it, so the wound is not always visible.
- Story characters heal one minute after the last hit while they are alive, so the story can go on.
- Up to 40 people can have wounds at the same time.
- With many open bodies about, less flesh stays on the ground. The game stops itself when it has too many objects.
- Eight limbs can lie around by default, 24 at the most: each is one more person for the game to draw.
- Of people in vehicles, and when an explosion takes off more at once than the mod has ready, only the bone is left.
- The limb of somebody you didn't aim at comes off about a tenth of a second after the hit.
- Limbs and flesh on the ground have no physics: they can't be kicked or shot.
- While somebody with an open wound is being shocked by a stun gun, the organs look far too big.
- Other mods that change dismemberment may overlap with this one.
- Single-player only.

## How it works

- **The wounds.** The plugin, inside the modified Kerosene, sees who is shot, stabbed or caught in a blast. It keeps a table of the hollows in people's bodies, puts the organs into the open ones, throws flesh about, and takes limbs off with the game's own routine.
- **The limbs.** That routine only hides what comes off. So while you aim at somebody, an unseen stand-in puts on their look; in the frame of the hit it takes the place of their arm, leg or head, and nothing else of it is ever drawn. See [limbs.cpp](source/kerosene/limbs.cpp).
- **The bodies.** 21 compute programs of the game shape people, for the picture and for its ray tracing. While the game starts and hands them over, the plugin adds a few instructions to each, which move the points of a body that lie in a hollow. Those instructions are ours: see [goreskin.cpp](source/kerosene/goreskin.cpp) and [gore_programs.h](source/kerosene/gore_programs.h). Where somebody's hollows are is written into fields of that person's record that none of the game's programs read.
- No file of the game is changed on disk, and none is in here. The way to reach those programs is the one that [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) found.

## Source

| Folder | What is in it |
|---|---|
| [source/kerosene](source/kerosene) | Our own files, and the patch with all changes against Kerosene 0.14.1-alpha (commit `94fc572`) |
| [source/vicehook](source/vicehook) | Four fixes to ViceHook 0.27.0 |

## Changes

**1.2**

- **Limbs and heads stay.** They fly off the way the bullet went and lie there, in their own sleeve, trouser leg or shoe, instead of vanishing
- The limb of whoever you aim at comes off in the very moment the bullet hits
- Choose how many hits an arm, a leg, a hand or a foot takes
- Shots through the neck make the whole head fall
- Now and then only the bare bone is left on the body
- Whoever loses a leg or a foot goes down for good, but stays alive
- Up to 1,000 pieces of flesh on the ground instead of 240: the plugin gives the game's own lists of objects more room while it starts ([places.cpp](source/kerosene/places.cpp))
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

- [Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and the Kerosene contributors, MIT
- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich, MIT
- [VI-Ultrawide](https://github.com/outcome/VI-Ultrawide) by outcome, MIT, whose method of reaching the game's shader programs this mod follows
- Leonida Continued by Project Leonida, for its notes on how the game's character models are built
- vodka-rdna by VGLALALA, based on VODKA by skuza, runs the game. It is needed, but not included.

The changes to each project are under that project's licence. The full texts are in [licences](licences). This is an unofficial modification: please report problems here, not to those projects. Not affiliated with Rockstar Games or Take-Two.

---

# 中文說明

GTA VI（Xbox 版 1.0.2.1）的血腥效果模組：中彈的地方會凹進去，肚子會打開並看得到內臟，四肢和頭都能打斷，斷肢和肉塊會留在地上。

**1.2 新增：打斷的部位會留下來。** 手臂、腿、手掌、腳掌和整顆頭會順著子彈的方向飛出去，連著衣服掉在地上。複製一個資料夾，開遊戲就好。

## 下載

**[EnhancedGore-1.2.zip](https://github.com/ChuangHoward902/gta6-enhanced-gore/releases/download/v1.2/EnhancedGore-1.2.zip)**（8.9 MB）：`mods` 資料夾，裡面是改過的 Kerosene 菜單（血腥增強就在菜單裡）和 ViceHook。

[gta6-mods.fr](https://gta6-mods.fr/en/enhanced-gore-open-bodies-visible-organs-real-dismemberment/) 上也有這個模組。

## 需要先有

1. 自己的遊戲，Xbox 版 1.0.2.1。這裡不提供任何遊戲檔案。
2. 有硬體光追的 AMD 顯示卡，RX 6000 系列以上。只在 RX 9070 XT 上測試過。
3. vodka-rdna 1.4.2，而且已經能正常玩。

ViceHook 和 Kerosene 已經包在下載檔裡，不用另外裝。

## 安裝

1. 關掉遊戲。
2. 把壓縮檔裡的 `mods` 資料夾複製進 vodka-rdna 資料夾，問到就選覆蓋。
3. 開遊戲。
4. 按 **F4**（手把：RB + 十字鍵左），進 **沙盒 → 血腥增強**。看到「有傷口的人數」是 `0 / 40` 就是裝好了。如果寫著「重開遊戲後身體才會打開」，就再重開一次遊戲。

**從 1.1 升級？** 把新的 `mods` 資料夾直接覆蓋上去就好，設定會保留。

**從 1.0 升級？** 先刪掉改過的 `vodka.exe`，把 `vodka-original.exe` 改名回 `vodka.exe`。

本來就有裝 Kerosene 的話，設定會保留。不要用 Kerosene 自己的更新功能，不然會換回原版。

要移除的話，刪掉 `mods` 裡的 `Kerosene.asi` 和 `Kerosene` 資料夾。沒有其他模組要用 ViceHook 的話，`ViceHook.dll` 也可以刪。

## 目前的限制

- **只在 vodka-rdna 1.4.2 測試過。** 模組在遊戲啟動時，修改遊戲自己 21 個決定身體形狀的程式。這跟啟動器的版本無關，所以其他版本可能也能用，但還沒試過。
- **VODKA 和 ReVIctory 還要先測試。** 計畫兩個都相容。
- **只支援 AMD 顯示卡**，因為 vodka-rdna 就是為 AMD 做的。
- **只支援遊戲的 Xbox 1.0.2.1 版**，因為模組用到的程式位置每一版都不同。
- **遊戲啟動時模組就要在。** 那些程式只在啟動時建立一次。
- **只在一台電腦上測試過：** Radeon RX 9070 XT、Ryzen 7 7800X3D、64 GB DDR5-6000。

## 功能

- **凹陷：** 打到軀幹，皮肉和衣服會往內凹，越打越深。
- **打開肚子：** 霰彈槍、步槍、機槍、狙擊槍和左輪會把肚子打開，正面背面都可以。只有打到肚子或後腰才會開，胸口和肩膀只留彈孔。
- **內臟：** 看得到軟組織、肌肉、腎臟和腸子，跟旁邊的衣服齊平，會跟著身體動。
- **倒地的人** 如果壓住傷口，從另一面打也會開，但比較小。
- **斷肢：** 強力武器打中手臂或腿幾下就會斷（步槍 3 槍），手掌和腳掌任何槍 2 槍就斷，要幾槍可以自己調。斷掉的部位會順著子彈的方向飛，撞到身體或牆會停下來，連著袖子、褲管或鞋子留在地上。打中脖子時整顆頭會掉下來，直接打頭會爆掉。遊戲原本斷肢的濕黏聲已經拿掉，想要可以開回來。
- **只剩骨頭：** 有時候是肉被打掉，只剩骨頭留在身上。
- **斷腿不會死：** 會倒地、再也站不起來，但還活著，會掙扎和喊叫。想要斷腿就死的話有開關。
- **刀和爆炸：** 第二刀會打開肚子，手榴彈和其他爆炸也會。
- **肉塊** 會噴出來留在地上，預設兩分鐘，最多十分鐘，最多 1000 塊。
- **設定：** 哪些武器會開、打開和斷肢各要打幾下、裡面有什麼、肉塊和斷肢多少、斷肢飛多遠、多常只剩骨頭，都可以在菜單裡調。

這個版本的 Kerosene 還多了 **NPC 生命值**（2 到 20 倍）、反應更快而且可以叫去攻擊所有人的保鑣，和 **常用角色** 欄位。

## 模組限制

- 小孩不會有傷口，這是故意的，也不能打開。
- 在遊戲裡演自己的真實名人故意排除。你自己、你的保鑣、動物、假人和少數特殊角色也不會有。
- 中彈的人會抱著肚子或趴倒，所以傷口不一定看得到。
- 劇情角色活著的時候，最後一次中彈一分鐘後會復原，劇情才能繼續。
- 同時最多 40 個人有傷口。
- 地上的肉塊預設 160 塊，最多 1000 塊。畫面裡有幾百塊時會少幾張 fps。
- 地上的斷肢預設 8 個，最多 24 個，每個都等於讓遊戲多畫一個人。
- 人在車裡，或爆炸一次炸斷太多時，只會剩骨頭，不會有斷肢掉出來。
- 沒瞄準就打到的人，斷肢大約會晚 0.1 秒。
- 地上的斷肢和肉塊沒有物理效果，踢不動也打不動。
- 傷口打開的人被電擊槍電到時，內臟會變得很大。
- 其他會改斷肢的模組可能會跟這個衝突。
- 只能用在單人模式。

## 更新紀錄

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

<p align="center"><img src="pictures/cat.jpg" alt="A tortoiseshell cat sitting on a blue blanket, wide-eyed" width="360"></p>
