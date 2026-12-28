# 基礎和弦練習（FM-1 獨立韌體，based on Fune）

- `chords.c` / `chords.h`：練習的全部邏輯與畫面，不含硬體
- `gen_songs.py`：六首曲子的音符，逐小節檢查長度後產生資料表
- `bc_store.h`：設定儲存（flash 0xDF000 一個磁區，只在空白或本來就是自己的資料時寫入）
- `gen_font.py`：把用到的中文字做成點陣字（Noto Sans CJK TC，SIL OFL 1.1）
- `host.sh test`：自動測試；`host.sh rec DIR demo|levels|shots|songs`：錄影、量音量、截圖
- 編譯韌體：`BC_CHORDS=1 platforms/fm1hw/build.sh` → `build/fm1_chords/kreisel.fwsc`
- 接入點：`platforms/fm1hw/fm1_main.c` 的 `#ifdef BC_CHORDS`；不加此設定時，編出的 Fune 完全不變
