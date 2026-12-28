# FM-1 客製韌體開發紀錄

用途：記錄每次嘗試的做法、結果與失敗原因，之後修正時從這裡接續。新的紀錄加在「嘗試紀錄」最後。

## 目前狀態（2026-12-28）

- 可行性：可行。Fune 是 FM-1 的開源韌體，可修改、可重編。
- 已完成：杰理（JieLi）編譯器與 AC79 SDK 已取得；**未修改的 Fune 已編出安裝檔 `kreisel.fwsc`**（見嘗試 11）。
- **實機刷入：成功（使用者 2026-12-28 回報）**，刷入的是未修改版 Fune（`fm1-unmodified.fwsc`）。聲音、按鍵細節與 flash 晶片型號未回報。
- GitHub：https://github.com/erichuang2013/Fune 的 `fm1-custom` 分支（見嘗試 12、13）。
- 目前目標：「基礎和弦練習」獨立韌體。第三版依實機回饋調整完成，電腦版通過，**實機待測**。
- 機器現況：基礎和弦練習第二版（`basic-chords-v2.fwsc`）。
- 驗證方式（使用者 2026-12-27 決定）：之後的修改都用電腦版模擬檢查（截圖、錄影、錄音量測），不編關閉 bootloader 檢查的版本。
- 鋼琴入門練習：**已放棄，未實作**（使用者 2026-12-28 決定）。

## 基準版本

| 專案 | commit | 日期 |
| --- | --- | --- |
| hugelton/Fune（0.0.4 Alpha） | 7f9386df2dd4f05f29d579cffad910728881e714 | 2026-12-22 |
| hugelton/fune-plugins（子模組） | 5537b33f4354f5a61b63b1441ef0a6159621f199 | 2026-11-29 |
| hugelton/Felucca（前身，只參考工具鏈腳本） | b8e9fde1197b7491d96a0f1cd992a5b0729f3ff4 | 2026-12-22 |
| 杰理編譯器（clang 4.0.1，pi32v2） | jieli-linux-toolchains-20260730.1 | — |
| 杰理 AC79 SDK（V1.2.1） | d179b4484759423312073f5fbb232501aa491047 | 2023-12-13 |

電腦端環境：Linux x86-64、GCC 13.3.0、CMake 3.28.3。

## 硬體與韌體重點（讀原始碼與文件所得）

- 晶片為杰理 AC79 系列（wl82），指令集 pi32v2，**沒有 FPU**：DSP 要用整數運算。
- 螢幕 240x240（ST7789）；14 顆按鈕、7 個編碼器、MASTER 旋鈕、27 鍵。
- 音訊 44.1 kHz；Fune 在 FM-1 上為 4 軌，全部軌道合計 16 聲部；沒有取樣器。
- 程式空間上限 0x8DFBC（581,564 bytes）。未修改版用掉 548,392 bytes，**只剩 33,172 bytes** 可加功能。
- RAM（.data+.bss）：未修改版用掉 375,820 / 442,368 bytes，剩 66,548 bytes。
- 外掛區：flash 0x097000–0x0DFFFF（292 KiB）；所有外掛共用 2 KiB RAM。
- 歌曲與音色區：0xEA000–0xFC000，更新 Fune 時保留；安裝原廠或 Felucca 會覆寫。
- CPU 有勘誤：64 位元乘法不可緊鄰 16 位元讀取，建置腳本會檢查。

## 兩種客製方式

1. **外掛（.kpl）**：新增合成引擎或效果，不動主韌體，風險較低。
2. **改主韌體（.fwsc）**：改介面、按鍵、音序器、內建音色等。

主要檔案：
- 按鍵、旋鈕、LED：`platforms/fm1hw/fm1_main.c`
- 介面：`src/ui/`；配色：`src/theme.c`
- 內建音色：`src/presets_factory.c`
- 音序器：`src/kreisel_step.c`、`src/kreisel_seqtool.c`
- 外掛範例：`plugins/beep/beep.c`；說明：`docs/PLUGIN_SDK.md`
- 裝置設定：`platforms/targets/fm1.toml`

## 安全與還原

- 只能搭配原廠 bootloader；偵測到改過的 bootloader，Fune 會拒絕寫入。
- README 說只在較早的 flash 晶片（Puya P25Q80，id 856014）的機器測過；較新的 UC25HQ80（id B36014）應可用但未測。
- 連續兩次開機沒撐到正常狀態（2 秒），會進入 UBOOT 更新模式。
- 開機時按住 HOME：安全啟動，不載入歌曲、外掛與聲音。
- 還原：用 M-VAVE 官方更新程式裝回原廠韌體。
- 專案另有 `fm1_rescue.sh`（僅 macOS），使用前先讀檔頭說明；它對新晶片的寫入尚未在實機試過。
- 刷機前先備份原本的歌曲與音色。

## 授權

- 主程式 MPL-2.0：若散布修改版，改過的檔案要公開原始碼。自用不受此影響。
- 不可用 Fune 名稱與標誌發布自己的版本，要另取名稱；可寫「based on Fune」。

## 編譯方法（已驗證可用）

網路需放行：`pkgman.jieliapp.com`、`jl-update.oss-cn-shenzhen.aliyuncs.com`、`gitee.com`。

```
pip install pillow fonttools
git submodule update --init --depth 1
# 在 Felucca 目錄：編譯器裝到 ~/.jieli/toolchain
tools/get_toolchain.sh
# 以下在本專案目錄：SDK 裝到 ~/.jieli/ac79-sdk，並核對檔案雜湊
SDK_URL=https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git third_party/felucca-bsp/tools/get_sdk.sh
platforms/fm1hw/build.sh
```

產物：`build/fm1/kreisel.fwsc`。

## 嘗試紀錄

### 1. 取得原始碼：成功
- `git clone --depth 1 https://github.com/hugelton/fune`
- `git submodule update --init --depth 1`（少了這步，FM-1 版會缺內建外掛）

### 2. 編譯共用核心：成功
```
pip install pillow fonttools
cmake -S . -B build -DKREISEL_BUILD_SDL=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```
- 關閉了 SDL，所以沒有編桌面視窗版，也沒跑它的面板測試。

### 3. 執行測試：成功
- `ctest --test-dir build -j4`：44/44 通過。
- 限制：這是在電腦上測的，不能證明 FM-1 上的時序、音訊或刷機沒問題。

### 4. 杰理編譯器（第一次）：失敗，已於嘗試 11 解決
- 來源：Felucca 的 `tools/get_toolchain.sh`，下載自 `https://pkgman.jieliapp.com/s/linux-toolchain`。
- HTTP 403：工作環境的網路設定不允許這個網域，不是該網站拒絕。
- 系統內建的 clang 18 不支援 pi32v2，不能代替。

### 5. 杰理 AC79 SDK（第一次）：失敗，已於嘗試 11 解決
- 來源：`https://github.com/Jieli-Tech/fw-AC79_AIoT_SDK`。`git ls-remote` 被要求登入；加入儲存庫時回覆需要先連結 GitHub 帳號。
- 影響：缺 SDK 仍可編出程式本體，但無法打包成 `.fwsc`。

### 6. Docker：無法使用，但不影響
- 有 Docker 指令，但服務沒有執行。Linux x86-64 可直接跑杰理編譯器，不需要 Docker。

### 7. 查詢 GitHub 最新發行頁：失敗
- 讀取服務當時達到流量上限，沒有讀到，因此未確認最新發行版內容。

### 8. 杰理編譯器（第二次）：失敗，已於嘗試 11 解決
- `pkgman.jieliapp.com` 已可連線，但會 302 轉址到 `jl-update.oss-cn-shenzhen.aliyuncs.com`，該網域當時未放行。

### 9. 杰理 SDK（第二次）：失敗，已於嘗試 11 解決
- GitHub 版本讀不到（可能下架、改名或私有，無法確定），改用 Gitee；`gitee.com` 當時未放行。
- 打包只用到 SDK 的三個檔案（都在 `cpu/wl82/tools/`）。SHA-256 出自 `get_sdk.sh`：
  - `uboot.boot`：4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4
  - `cfg_tool.bin`：276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b
  - `cfg/eq_cfg_hw.bin`：41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d

### 10. FM-1 建置的前置步驟：成功
- 4 個標頭檔都能產生；47 個原始檔與 4 個內建外掛都齊全。

### 11. 編出未修改的 Fune：成功（2026-12-27）
- 基準：Fune 7f9386d、fune-plugins 5537b33，原始碼未修改。
- 使用者放行另外兩個網域後，編譯器（24.8 MB）與 SDK 都下載成功，SDK 檔案雜湊核對通過。
- `platforms/fm1hw/build.sh`：約 21 秒完成，0 個警告；內建的 CPU 勘誤、浮點、RAM 程式檢查都通過。
- 產物（SHA-256）：
  - `kreisel.fwsc`，612,223 bytes，識別 FM-1_1300：b76fb2f0ab80de63187d7f182ceaee58913a72dc967f065fb7295519f85d058a
  - `kreisel.bin`，548,392 bytes：7a8eba8e7d3c82171f1619c747418cff4ef3c23184adefa7c38c00749a4f6baa
  - `loader/ota.bin`，9,067 bytes：2fb524631f0f9b4ab08389b25bc7eecc38d7ce7c06a7070288d1ecf6481d7194
- 實機結果：**尚未刷入，未測試**。

### 12. 用 API 建立 GitHub 儲存庫：失敗，改用嘗試 13
- 工作環境的 GitHub 權限只限已存在的儲存庫，用 API 建立新的回覆 403。
- 改由使用者自行建立。

### 13. 推送到使用者的 fork（2026-12-27）
- 使用者已 fork Fune：https://github.com/erichuang2013/Fune
- 客製內容放在 `fm1-custom` 分支；`main` 不動，保持與原專案一致，方便同步更新。
- 紀錄與安裝檔在 `fm1-custom/`；未修改版安裝檔在 `fm1-custom/builds/0001-unmodified/`。
- 編譯器與 SDK 不放入儲存庫，依「編譯方法」下載。

### 14. 端到端流程測試版 e2e-1：電腦端成功，實機待測（2026-12-27）
- 想達成什麼：用最小的修改驗證整條流程。
- 改動：只改 `src/kreisel_version.h` 的版本文字，`0.0.4 Alpha` → `0.0.4 e2e-1`；設定頁 ABOUT 會顯示。
- 編譯：成功，程式大小與未修改版相同（548,392 bytes）。
- 電腦端測試：44/44 通過；模擬安裝全部通過（只證明安裝檔與傳輸協定正確，不能代替實機）。
- `fm1-e2e-1.fwsc` SHA-256：46d798d79abdb9dd9094c84f0ed57c23246cadce1f7c309c6d99fcbb2ac3cdc7
- 安裝檔直接交給使用者，不放進公開的 fork：修改版若要公開發布，需先另取名稱（TRADEMARK.md）。
- 刷入工具用 `third_party/felucca-bsp/tools/fm1_install.py`；尚未在 Windows 搭配實機試過。
- 注意：正面螢幕下方有 M-VAVE 標誌的機器，flash 晶片可能不同（來源：Adafruit FM-1 Firmware Flasher 教學），刷入前先確認。
- 實機結果：待填。

### 15. 開 PR 檢視工作流程：PR 成功，自動測試未執行（2026-12-27）
- PR：https://github.com/erichuang2013/Fune/pull/1（`fm1-custom` → 同一個 fork 的 `main`，不是送到原專案）。
- 開 PR 約 25 秒後查詢：GitHub Actions 的工作流程數與執行數都是 0。fork 的 Actions 預設停用，推測是這個原因；需由使用者在 Actions 頁面啟用。
- `.github/workflows/ci.yml` 有 4 組工作：core、sdl、release、tracks8。都只測電腦端程式，**不會編譯 FM-1 韌體**。
- 合併到 `main` 後，`main` 就不再與原專案完全一致；同步原作者更新時需要合併。

### 16. 沒有硬體時如何驗證畫面與聲音：電腦版成功，模擬器未執行（2026-12-27）
- 電腦版（同一份介面與音訊原始碼，編成 PC 程式）：
  - 編譯：`cmake -S . -B ../sdl -DCMAKE_BUILD_TYPE=Release`（需 libsdl2-dev、libasound2-dev）
  - 畫面：`kreisel_shots DIR` 產生 205 張截圖，其中 FM-1（240x240）104 張。
  - 聲音：`kreisel_audio_meas DIR` 產生 40 個 WAV，並列出混疊、雜訊、峰值等數值，可在修改前後比較。
- 模擬器 fm1-emu（https://github.com/joakimeriksson/fm1-emu ，MIT）：依其說明可直接執行 `.fwsc`，支援截圖、錄音、操作按鍵，`FM1_STRICT=1` 會模擬實機時序。**尚未編譯或執行**：該步驟被 Claude 的自動模式擋下，等使用者決定。
  - Fune 說明模擬器要用 `KREISEL_FM1_BOOTCHECK=0` 的版本；這種版本關閉了 bootloader 檢查，**絕不可刷入實機**。
- 仍需實機確認：實際音質與雜音、螢幕色彩與可讀性、旋鈕手感、發熱與耗電、刷機。

### 17. 錄下畫面與聲音：電腦版成功；模擬器被 bootloader 檢查擋下（2026-12-27）
- fm1-emu（commit 80943d6，v0.6.1）已編譯成功：`cargo build --release -p fm1-live`。更正嘗試 16 的「尚未編譯或執行」。
- 直接執行正常的 `fm1-e2e-1.fwsc`：能開機，但停在「Unknown bootloader」，沒有聲音。原因：模擬器用的是安裝檔內附的開機檔，不是 M-VAVE 原廠 bootloader，Fune 的檢查因此正常擋下。
- 若要在模擬器跑完整韌體，要另編 `KREISEL_FM1_BOOTCHECK=0` 的模擬器專用版（使用者決定不編）。
- 電腦版錄影成功：`fm1-custom/tools/record.sh examples/coldwire.krs 45 OUT.mp4`。
  - 使用 FM-1 的編譯設定（4 軌、44.1 kHz、16 位元色彩、整數運算）與同一份介面、音訊原始碼。
  - 45 秒，示範曲 COLDWIRE；峰值 0.446，沒有削波。
  - 不包含：真實 CPU 速度、螢幕更新速度、喇叭與 DAC 的音色。

### 18. 調查 FM-1 的和弦專案：完成，未安裝或執行（2026-12-27）
- 結果見專案文件「FM-1_和弦專案調查」。最接近的是 PERILCROSSER 與 CHORD RUN；讀過的專案中，沒有一個同時包含和弦組成檢查、進行、旋律練習。
- 限制：目錄網站只讀到前段；功能都出自作者說明，沒有實際驗證。

### 19. 「基礎和弦練習」需求草案：討論中，未實作（2026-12-28）
- 使用者要求：單機版；可選音色、拍速、每小節次數；五種基本進行；先聽再跟練（輪奏、同時按、節奏）；自由彈奏時亮燈的鍵都好聽；保留 USB MIDI 送出。
- 已核對：五組進行共 5 個和弦，原位都在 F3–G5 內且全是白鍵；琴鍵燈可做全亮與微亮兩級；程式空間剩 33,172 bytes。
- 原本的節拍器只在錄音待命時發聲，跟拍練習要另外處理。
- v0.2：使用者決定做成獨立韌體（不保留 Fune 原功能）、可選拍數、加入古典歌曲欣賞、沒亮的鍵不發聲、一次做完。仍未實作。

### 20. 「基礎和弦練習」第一版：電腦版成功，實機待測（2026-12-28）
- 做法：程式放在 `fm1-custom/chords/`，以 `BC_CHORDS` 編譯設定接入 `fm1_main.c`；開機直接進入練習，Fune 的頁面不再出現。音訊、USB、開機保護與更新沿用。不加此設定時編出的 Fune 與之前逐位元相同。
- 不讀寫 flash 的歌曲、設定與外掛區。
- 編譯：0 警告；程式 441,544 / 581,564 bytes（剩 140,020），RAM 369,824 / 442,368 bytes。
- 測試：和弦核心 13,059,890 次檢查、0 失敗；原有 44/44 通過；模擬安裝通過。
- 做的過程中修正：
  - 音色「撥弦」太小聲，換成「合成鍵盤」，並調平 8 種音色（平均音量差約 3 dB 內）。
  - 手彈比示範大聲約三倍，已調近。
  - 「完成幾輪」文字擠到指法數字，已移位。
- `basic-chords-v1.fwsc` SHA-256：93c74db442673988bfef027c809443a65e87b74e5870b08464aaad1ae36aebe3
- 已知限制：示範的發聲時間由主迴圈決定，實機上可能有輕微早晚；程式會在發聲前 30 ms 暫停重畫來減少影響，需實機確認。第二版的跟拍應改用音訊時鐘。
- 實機結果：使用者下載試玩，基本功能都正確（2026-12-28）。燈光亮度、節奏穩定度、音色未個別回報。
- 分支：`basic-chords`（使用者 2026-12-28 指定），之後和弦練習的開發都在這裡。

### 21. 「基礎和弦練習」第二版：電腦版成功，實機待測（2026-12-29）
- 內容：跟拍、節奏型、自由彈奏、六首歌曲、模式選單、記住設定。
- 編譯：0 警告；程式 476,516 / 581,564 bytes（剩 105,048），RAM 370,068 / 442,368 bytes。
- 測試：和弦核心 16,396,234 次檢查、0 失敗（含 40 萬次隨機操作、寫入中斷電、別人的資料不覆寫）；原有 44/44；模擬安裝通過；一般 Fune 編譯不變。
- 樂譜：對照 Mutopia 的公有領域譜（給愛麗絲、前奏曲、小步舞曲、搖籃曲為 CC0 或 Public Domain）逐音核對；卡農旋律也對過 Mutopia 的譜，音符自行輸入；歡樂頌為自行輸入，沒有對照譜。伴奏和弦多為自行簡化。
- 設定儲存位置：flash 0xDF000（外掛區最後一個磁區）。只在空白或已是本程式資料時寫入，否則不儲存。不碰 Fune 的歌曲、音色、設定區。
- 做的過程中修正：自由彈奏換和弦時前一個低音沒有放掉；節拍器太小聲（峰值 0.04 → 0.16），換成木魚聲。
- 與原計畫不同：發聲時間仍由主迴圈控制，沒有改用音訊時鐘；改為發聲前 45 ms 不重畫（原 30 ms）。若實機節奏不穩，再改音訊時鐘。
- 一次指令因清除舊截圖的寫法（含變數的 rm）被安全檢查擋下，改用新的輸出資料夾。
- `basic-chords-v2.fwsc` SHA-256：d8dad636aea103f3077bc56e95f5fb3212671855075d1165cf83091f540b08ff
- 實機結果：可用；回饋見嘗試 22。

### 22. 第三版：依實機回饋調整，電腦版成功，實機待測（2026-12-29）
- 使用者對第二版的實機回饋：跟拍判定還行；節拍器幾乎聽不到；設定保留尚未確認；歌曲像只有單音，希望有和弦配合、顯示和弦英文、主旋律大聲一點；自由彈奏時伴奏和自己彈的一樣大聲。另要求進行由五種擴充為十種。
- 原因（模擬小喇叭、只量約 300 Hz 以上的能量）：自由彈奏的旋律與伴奏只差 −1.9 到 +1.2 dB；歌曲伴奏多在低音域，小喇叭放不出來。
- 修正：
  - 節拍器：木魚聲改為 LOFI 音色的嗶聲（小節首拍 A6，其他拍 D6，約 45 ms），峰值 0.16 → 0.49。
  - 自由彈奏：手彈比伴奏大 10–11 dB。
  - 歌曲：六首都加上中音域和弦（G3–A4），畫面顯示目前與下一個和弦英文名；琴鍵燈全亮＝旋律、微亮＝和弦；旋律比和弦大 5–8 dB。
  - ALGORITHM 旋鈕依模式調整：示範／節拍器／伴奏／和弦音量，轉動時畫面顯示數值。
  - 新增進行：6 C–Am–Dm–G、7 F–G–Em–Am、8 C–Em–F–G、9 C–F–Am–G、10 Am–G–F–G；新增和弦 Em。
- 歌曲和弦由和聲自行整理（給愛麗絲第 1、5 小節原曲沒有左手，這裡配 E7）；七和弦省略一個音。
- 編譯：0 警告；程式 488,680 / 581,564 bytes。
- 測試：和弦核心 32,353,784 次檢查、0 失敗；原有 44/44；模擬安裝通過；一般 Fune 編譯不變。
- `basic-chords-v3.fwsc` SHA-256：4a5a7d2152757dd4ce12fdd7f589453c137c127fcf119ada81244ef26e4afeec
- 實機結果：待填。

## 下一步

1. 使用者在實機測試第三版，回報節拍器、歌曲和弦、自由彈奏的音量比例，以及設定是否保留。
2. 每次只改一項：改程式碼 → 編譯 FM-1 韌體（確認大小與內建檢查）→ 44 項測試 → 電腦版截圖或錄音，附修改前後對照 → 記錄 → 推送。
3. 刷入實機的步驟在 `fm1-custom/E2E_TEST.md`。電腦版通過不代表實機的速度、音質與燈光沒問題。

## 之後每次嘗試的紀錄格式

- 日期／版本／基準 commit：
- 想達成什麼：
- 改了哪些檔案與內容：
- 編譯與測試結果：
- 實機結果（畫面、聲音、按鍵、錯誤訊息）：
- 失敗原因與下一步：
