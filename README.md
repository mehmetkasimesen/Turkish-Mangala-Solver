# Turkish Mangala Solver (Türk Mangalası Tam Çözücü)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25576070.svg)](https://doi.org/10.5281/zenodo.25576070) ![C++](https://img.shields.io/badge/C%2B%2B-00599C?logo=cplusplus&logoColor=white)
![Oyun](https://img.shields.io/badge/Oyun-T%C3%BCrk%20Mangalas%C4%B1-8B4513) ![Lisans](https://img.shields.io/github/license/mehmetkasimesen/Turkish-Mangala-Solver)
![Son commit](https://img.shields.io/github/last-commit/mehmetkasimesen/Turkish-Mangala-Solver) ![Kod boyutu](https://img.shields.io/github/languages/code-size/mehmetkasimesen/Turkish-Mangala-Solver)
![Yıldız](https://img.shields.io/github/stars/mehmetkasimesen/Turkish-Mangala-Solver?style=social)

**Author / Geliştirici:** Mehmet Kasım Esen  
**Language:** C++17 (Multi-threaded Lazy SMP Solver)

## Overview / Genel Bakış
This project provides a complete mathematical proof (weak solution) and full opening book evaluation for **Traditional Turkish Mangala** (48 stones, 6+6 pits, official Turkish Mangala Federation rules) using a high-performance multi-threaded C++ solver.

## Complete Opening Table (48 Stones / Official Rules)
Solved on an **AMD Ryzen 5 3600X (6 Cores / 12 Threads)** at **40.8 Million nodes/sec** (51,221,052,875 nodes in 1254.5 seconds):

| Opening Pit (Left to Right) | Exact Score (P1 - P2) | Final Treasures | Game-Theoretic Outcome |
| :---: | :---: | :---: | :--- |
| **Pit 1** | **-8** | 20 - 28 | 2nd Player Wins |
| **Pit 2** | **-8** | 20 - 28 | 2nd Player Wins |
| **Pit 3** *(Most common human opening)* | **-8** | 20 - 28 | 2nd Player Wins |
| **Pit 4** | **-2** | 23 - 25 | 2nd Player Wins |
| **Pit 5** *(Only drawing move)* | **+0** | **24 - 24** | **DRAW (Optimal Opening)** |
| **Pit 6** *(Adjacent to treasure)* | **-2** | 23 - 25 | 2nd Player Wins |

## Variant Summary
* **2-Stone Variant (24 Stones):** 1st Player Wins (+2 / 13-11) — Optimal: Pit 3 & Pit 6 (0.7s)
* **3-Stone Variant (36 Stones):** 1st Player Wins (+2 / 19-17) — Optimal: Pit 1 & Pit 5 (19.8s)
* **Official 4-Stone Turkish Mangala (48 Stones):** **Draw (+0 / 24-24)** — Only valid opening: **Pit 5** (1254.5s)

## Download & Usage / İndirme ve Kullanım

### Option 1: Ready-to-Run Windows Executable (No Coding Required)
1. Go to the **[Releases](https://github.com/mehmetkasimesen/Turkish-Mangala-Solver/releases)** section and download `mangala.exe` (**v1.1**).
2. Double-click `mangala.exe` to launch the **Interactive Mode**.
3. Press **Enter** 3 times to run with default settings (`8 GB RAM`, `4 stones/pit`, `12 threads`), or enter custom values for your hardware.

### Option 2: Compile from Source (CLI Mode)
```bash
g++ -O3 -march=native -std=c++17 -pthread -static mangala.cpp -o mangala.exe
./mangala.exe 8 4 12
```
*Parameters:* `[TT_Size_GB] [Stones_Per_Pit] [Thread_Count]`

---
*Developed and solved by **Mehmet Kasım Esen**.*

## Execution Proof
![Solver Results](results.png)

