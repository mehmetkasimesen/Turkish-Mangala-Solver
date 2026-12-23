// mangala.cpp - Türk Mangalası çözücü (Lazy SMP, tüm açılışlar)
// Gelistirici: Mehmet Kasim Esen
// Derleme : g++ -O3 -std=c++17 -pthread mangala.cpp -o mangala
// Kullanım: ./mangala                  (etkileşimli)
//           ./mangala [TT_GB] [kuyu_basina_tas] [thread]
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <thread>
#include <vector>

// 0..5: sıradaki oyuncunun kuyuları, 6..11: rakibin kuyuları.
// Hazineler konumda tutulmaz: gelecekteki taş farkı onlardan bağımsızdır.
struct Pos { uint8_t p[12]; };

struct Move {
    Pos child;
    int gain;    // bu hamlenin hazine farkına katkısı
    int order;
    uint8_t pit;
    bool extra, over;
};

static bool makeMove(const Pos& s, int i, Move& m) {
    int n = s.p[i];
    if (n == 0) return false;

    int b[13];                       // 0..5 kendi, 6 hazinem, 7..12 rakip
    for (int k = 0; k < 6; ++k) { b[k] = s.p[k]; b[7 + k] = s.p[6 + k]; }
    b[6] = 0;                        // rakip hazinesi dizide yok, yani atlanır

    int last;
    if (n == 1) {
        b[i] = 0;
        last = i + 1;
        ++b[last];
    } else {
        b[i] = 1;
        last = i;
        for (int k = 1; k < n; ++k) {
            last = (last == 12) ? 0 : last + 1;
            ++b[last];
        }
    }

    m.pit = (uint8_t)i;
    m.extra = (last == 6);

    if (last > 6 && b[last] % 2 == 0) {                        // çiftleme
        b[6] += b[last];
        b[last] = 0;
    } else if (last < 6 && b[last] == 1 && b[12 - last] > 0) { // boş kuyu
        b[6] += b[12 - last] + 1;
        b[12 - last] = 0;
        b[last] = 0;
    }

    int own = 0, opp = 0;
    for (int k = 0; k < 6; ++k) { own += b[k]; opp += b[7 + k]; }

    m.gain = b[6];
    m.over = (own == 0 || opp == 0);
    if (own == 0)      m.gain += opp;
    else if (opp == 0) m.gain -= own;

    if (!m.over) {
        int me = m.extra ? 0 : 7, other = m.extra ? 7 : 0;
        for (int k = 0; k < 6; ++k) {
            m.child.p[k]     = (uint8_t)b[me + k];
            m.child.p[6 + k] = (uint8_t)b[other + k];
        }
    }
    return true;
}

// ---------------- Hash ----------------
static uint64_t Z[12][49];

static inline uint64_t mix(uint64_t z) {
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static inline uint64_t zobrist(const Pos& s) {
    uint64_t h = 0;
    for (int i = 0; i < 12; ++i) h ^= Z[i][s.p[i]];
    return h;
}

// Konumun çakışmasız kodu (unary), en fazla 61 bit, asla 0 değil
static inline uint64_t exactKey(const Pos& s) {
    uint64_t k = 1;
    for (int i = 0; i < 12; ++i) {
        int c = s.p[i];
        k = (k << (c + 1)) | (((1ULL << c) - 1) << 1);
    }
    return k;
}

// ---------------- Beklemesiz Transposition Table ----------------
// Girdi başına sürüm sayacı (seqlock). Tüm alanlar atomiktir: veri yarışı yok.
struct Entry {
    std::atomic<uint32_t> seq;    // tek sayı = yazılıyor
    std::atomic<uint32_t> data;   // lo, hi, hamle, emek
    std::atomic<uint64_t> key;
};
struct alignas(64) Bucket { Entry e[4]; };

static Bucket*  table = nullptr;
static uint64_t mask  = 0;

static inline uint32_t pack(int lo, int hi, int move, int work) {
    return uint32_t(lo + 64) | uint32_t(hi + 64) << 8 |
           uint32_t(move) << 16 | uint32_t(work) << 24;
}
static inline int dLo(uint32_t d)   { return int(d & 255) - 64; }
static inline int dHi(uint32_t d)   { return int(d >> 8 & 255) - 64; }
static inline int dMove(uint32_t d) { return d >> 16 & 255; }
static inline int dWork(uint32_t d) { return d >> 24; }

static bool probe(const Bucket& bk, uint64_t key, uint32_t& out) {
    for (const Entry& e : bk.e) {
        uint32_t s1 = e.seq.load(std::memory_order_acquire);
        if (s1 & 1) continue;
        uint64_t k = e.key.load(std::memory_order_relaxed);
        uint32_t d = e.data.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (e.seq.load(std::memory_order_relaxed) != s1 || k != key) continue;
        out = d;
        return true;
    }
    return false;
}

static void save(Bucket& bk, uint64_t key, int lo, int hi, int move, int work) {
    Entry* slot = &bk.e[0];
    int least = 1000;
    for (Entry& e : bk.e) {
        if (e.key.load(std::memory_order_relaxed) == key) { slot = &e; break; }
        int w = dWork(e.data.load(std::memory_order_relaxed));
        if (w < least) { least = w; slot = &e; }
    }
    uint32_t s = slot->seq.load(std::memory_order_relaxed);
    if (s & 1) return;
    if (!slot->seq.compare_exchange_strong(s, s + 1, std::memory_order_acquire,
                                           std::memory_order_relaxed)) return;
    std::atomic_thread_fence(std::memory_order_release);
    if (slot->key.load(std::memory_order_relaxed) == key) {
        uint32_t old = slot->data.load(std::memory_order_relaxed);
        lo = std::max(lo, dLo(old));
        hi = std::min(hi, dHi(old));
    }
    slot->key.store(key, std::memory_order_relaxed);
    slot->data.store(pack(lo, hi, move, work), std::memory_order_relaxed);
    slot->seq.store(s + 2, std::memory_order_release);
}

static void initTable(double gb) {
    uint64_t want = (uint64_t)(gb * (1ULL << 30)) / sizeof(Bucket);
    uint64_t count = 1;
    while (count * 2 <= want) count *= 2;
    while (count >= 1024 && !(table = new (std::nothrow) Bucket[count]()))
        count /= 2;
    if (!table) { std::fprintf(stderr, "Bellek ayrilamadi.\n"); std::exit(1); }
    mask = count - 1;
    std::printf("TT: %.2f GB\n", count * sizeof(Bucket) / double(1ULL << 30));
}

// ---------------- Arama ----------------
static std::atomic<bool> stopSearch{false};
static std::atomic<uint64_t> totalNodes{0};
static auto startTime = std::chrono::steady_clock::now();

static double elapsed() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
}

static double mnps() {            // ortalama hiz: milyon dugum / saniye
    double t = elapsed();
    return t > 0 ? totalNodes.load() / 1e6 / t : 0.0;
}
static double lastReport = 0;     // yalnizca 0 numarali thread kullanir

struct Worker { int id; uint64_t nodes; };
constexpr uint64_t FLUSH = 1ULL << 20;

static int generate(const Pos& s, Move* list, int ttMove, int id, int ply, uint64_t key) {
    int n = 0;
    for (int i = 5; i >= 0; --i) {
        Move m;
        if (!makeMove(s, i, m)) continue;
        if (i == ttMove)  m.order = 100000;
        else if (m.extra) m.order = 10000 + i;
        else              m.order = m.gain * 16 + i;
        if (id > 0 && ply < 24 && i != ttMove)   // Lazy SMP çeşitlemesi
            m.order += int(mix(key ^ (uint64_t(id) << 56) ^ uint64_t(i)) & 63);
        int j = n++;
        while (j > 0 && list[j - 1].order < m.order) { list[j] = list[j - 1]; --j; }
        list[j] = m;
    }
    return n;
}

static int search(Worker& w, const Pos& s, int alpha, int beta, int ply);

static inline int evaluate(Worker& w, const Move& m, int alpha, int beta, int ply) {
    if (m.over)  return m.gain;
    if (m.extra) return m.gain + search(w, m.child, alpha - m.gain, beta - m.gain, ply + 1);
    return m.gain - search(w, m.child, m.gain - beta, m.gain - alpha, ply + 1);
}

static int search(Worker& w, const Pos& s, int alpha, int beta, int ply) {
    if (stopSearch.load(std::memory_order_relaxed)) return 0;
    if ((++w.nodes & (FLUSH - 1)) == 0) {
        totalNodes.fetch_add(FLUSH, std::memory_order_relaxed);
        if (w.id == 0 && elapsed() - lastReport >= 5.0) {   // 5 saniyede bir
            lastReport = elapsed();
            std::fprintf(stderr, "  %.2f milyar dugum, %.0f sn, hiz: %.1f M dugum/sn\n",
                         totalNodes.load() / 1e9, lastReport, mnps());
        }
    }

    int rest = 0;
    for (int i = 0; i < 12; ++i) rest += s.p[i];
    if (alpha >= rest)  return rest;
    if (beta  <= -rest) return -rest;

    const uint64_t key = exactKey(s);
    Bucket& bk = table[zobrist(s) & mask];
    int lo = -rest, hi = rest, ttMove = -1;
    uint32_t d;
    if (probe(bk, key, d)) {
        lo = dLo(d); hi = dHi(d); ttMove = dMove(d);
        if (lo >= beta)  return lo;
        if (hi <= alpha) return hi;
        if (lo == hi)    return lo;
        alpha = std::max(alpha, lo);
        beta  = std::min(beta, hi);
    }

    const uint64_t before = w.nodes;
    Move list[6];
    const int n = generate(s, list, ttMove, w.id, ply, key);

    int best = -127, bestMove = 0, a = alpha;
    for (int i = 0; i < n; ++i) {
        int v = evaluate(w, list[i], a, beta, ply);
        if (stopSearch.load(std::memory_order_relaxed)) return 0;  // yarım sonuç yazılmaz
        if (v > best) { best = v; bestMove = list[i].pit; }
        a = std::max(a, v);
        if (a >= beta) break;
    }

    if (best <= alpha)     hi = best;
    else if (best >= beta) lo = best;
    else                   lo = hi = best;

    int work = 64 - __builtin_clzll(w.nodes - before + 1);
    save(bk, key, lo, hi, bestMove, work);
    return best;
}

// Tüm threadler aynı pencereyi arar; ilk bitiren diğerlerini durdurur
static int parallelSearch(const Pos& s, int alpha, int beta, int threads) {
    stopSearch.store(false);
    int result = 0;
    std::vector<std::thread> pool;
    for (int id = 0; id < threads; ++id)
        pool.emplace_back([&, id] {
            Worker w{id, 0};
            int v = search(w, s, alpha, beta, 0);
            if (!stopSearch.exchange(true)) result = v;
            totalNodes.fetch_add(w.nodes & (FLUSH - 1));
        });
    for (auto& t : pool) t.join();
    return result;
}

// Bir konumun kesin değeri (MTD(f))
static int solve(const Pos& s, int threads) {
    int rest = 0;
    for (int i = 0; i < 12; ++i) rest += s.p[i];
    int lo = -rest, hi = rest, g = 0;
    while (lo < hi) {
        int beta = std::max(g, lo + 1);
        g = parallelSearch(s, beta - 1, beta, threads);
        if (g < beta) hi = g; else lo = g;
        std::fprintf(stderr, "  aralik: [%d, %d]  (%.1f sn, %.1f M dugum/sn)\n",
                     lo, hi, elapsed(), mnps());
    }
    return lo;
}

static const char* outcome(int score) {
    return score > 0 ? "1. oyuncu kazanir" : score < 0 ? "2. oyuncu kazanir" : "berabere";
}

// ---------------- Ana program ----------------
// Bir satır okuyup [minv, maxv] aralığında sayı döndürür; boş Enter = varsayılan
static double askValue(const char* label, double def, double minv, double maxv,
                       bool integer) {
    char line[128];
    for (;;) {
        std::printf("%s [%g]: ", label, def);
        std::fflush(stdout);
        if (!std::fgets(line, sizeof line, stdin)) return def;

        // Satır tampona sığmadıysa kalanını at
        bool full = false;
        const char* q = line;
        while (*q && *q != '\n') ++q;
        if (*q != '\n') {
            int c;
            while ((c = std::getchar()) != '\n' && c != EOF) full = true;
        }

        const char* p = line;
        while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
        if (!full && (*p == '\n' || *p == '\0')) return def;

        char* end = nullptr;
        double v = std::strtod(p, &end);
        bool ok = !full && end != p;
        while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
        ok = ok && *end == '\0' && v >= minv && v <= maxv;
        if (ok && integer) ok = (v == static_cast<int>(v));
        if (ok) return v;

        std::printf("Gecersiz deger. Aralik: %g - %g\n", minv, maxv);
    }
}

static void waitForEnter() {
    std::printf("\nCikmak icin Enter'a basin...");
    std::fflush(stdout);
    int c;
    while ((c = std::getchar()) != '\n' && c != EOF) {}
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IOLBF, 1 << 12);
    std::printf("Gelistirici: Mehmet Kasim Esen\n\n");

    const bool interactive = (argc == 1);
    double gb   = 8.0;
    int stones  = 4;
    int threads = 12;

    if (interactive) {
        gb      = askValue("TT boyutu (GB)", gb, 0.001, 1024, false);
        stones  = (int)askValue("Kuyu basina tas (1-4)", stones, 1, 4, true);
        threads = (int)askValue("Thread sayisi (1-128)", threads, 1, 128, true);
        std::printf("\n");
    } else {
        gb = std::atof(argv[1]);
        if (argc > 2) stones  = std::atoi(argv[2]);
        if (argc > 3) threads = std::atoi(argv[3]);
    }

    if (gb <= 0 || stones < 1 || stones > 4 || threads < 1 || threads > 128) {
        std::fprintf(stderr, "Kullanim: %s [GB>0] [tas 1..4] [thread 1..128]\n", argv[0]);
        std::printf("\nGelistirici: Mehmet Kasim Esen\n");
        return 1;
    }

    for (int i = 0; i < 12; ++i)
        for (int c = 0; c < 49; ++c) Z[i][c] = mix(uint64_t(i) * 49 + c);
    initTable(gb);
    std::printf("Thread: %d\n\n", threads);
    std::fflush(stdout);
    startTime = std::chrono::steady_clock::now();   // soru ve bellek suresi sayilmaz

    Pos root;
    for (auto& c : root.p) c = (uint8_t)stones;
    const int total = 12 * stones;

    int scores[6], best = -127;
    for (int pit = 0; pit < 6; ++pit) {
        Move m;
        makeMove(root, pit, m);        // açılışta tüm kuyular dolu
        std::fprintf(stderr, "%d. kuyu cozuluyor...\n", pit + 1);
        int v = m.gain;
        if (!m.over)
            v += m.extra ? solve(m.child, threads) : -solve(m.child, threads);
        scores[pit] = v;
        best = std::max(best, v);
        std::printf("%d. kuyu bitti: %+d\n", pit + 1, v);
        std::fflush(stdout);
    }

    std::printf("\n=== TUM ACILISLARIN KESIN SKORLARI ===\n");
    std::printf("(skor = 1. oyuncu - 2. oyuncu; 6. kuyu hazineye bitisik)\n\n");
    for (int pit = 0; pit < 6; ++pit) {
        int v = scores[pit];
        std::printf("%d. kuyu: %+3d  | hazineler %2d - %2d | %s%s\n",
                    pit + 1, v, (total + v) / 2, (total - v) / 2,
                    outcome(v), v == best ? "  <-- en iyi" : "");
    }
    std::printf("\nDugum: %llu, sure: %.1f sn, ortalama hiz: %.1f M dugum/sn\n",
                (unsigned long long)totalNodes.load(), elapsed(), mnps());
    std::printf("\nGelistirici: Mehmet Kasim Esen\n");
    std::fflush(stdout);
    delete[] table;

    if (interactive) waitForEnter();
    return 0;
}
