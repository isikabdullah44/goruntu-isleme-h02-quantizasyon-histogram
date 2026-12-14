// Goruntu Isleme - Lab 2: Quantizasyon ve Histogram
//
// Derleme:
//   g++ -O2 -std=c++17 -pthread main.cpp -o lab2 `pkg-config --cflags --libs opencv4`
// Calistirma:
//   ./lab2 resim.jpg
//   Resim verilmezse goruntu.png kullanilir; o da yoksa yumusak gecisli bir test resmi uretilir.
// Sonuc resimleri "sonuclar" klasorune kaydedilir, sureler ve sayisal karsilastirmalar ekrana yazdirilir.
// OpenCV sadece resim okuma/yazma, yeniden boyutlandirma ve cizim icin kullanildi;
// nicemleme, parlaklik ve histogram islemleri piksel piksel kendi kodumuz.

#include <opencv2/opencv.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

using namespace cv;
using namespace std;

// ---------------------------------------------------------------- yardimci fonksiyonlar

uchar doyur(int x) { return (uchar)(x < 0 ? 0 : (x > 255 ? 255 : x)); }

// resmi 4 ceyrege boler: sol ust, sag ust, sol alt, sag alt (tek sayili boyutlarda kalan satir/sutun sag ve alt parcaya gider)
vector<Rect> dortParca(Size s) {
    int w2 = s.width / 2, h2 = s.height / 2;
    return {Rect(0, 0, w2, h2), Rect(w2, 0, s.width - w2, h2), Rect(0, h2, w2, s.height - h2),
            Rect(w2, h2, s.width - w2, s.height - h2)};
}

// bir islemi once bir kez isinma icin, sonra 'tekrar' kez calistirip medyan sureyi (ms) dondurur
double medyanSure(const function<void()>& f, int tekrar = 21) {
    f();
    vector<double> sureler;
    for (int i = 0; i < tekrar; i++) {
        auto t0 = chrono::steady_clock::now();
        f();
        auto t1 = chrono::steady_clock::now();
        sureler.push_back(chrono::duration<double, milli>(t1 - t0).count());
    }
    nth_element(sureler.begin(), sureler.begin() + sureler.size() / 2, sureler.end());
    return sureler[sureler.size() / 2];
}

// 256 kutulu histogrami beyaz zemine cizer
Mat histogramCiz(const int hist[256], const string& baslik) {
    int W = 512, H = 200;
    Mat out(H, W, CV_8UC3, Scalar(255, 255, 255));
    int enBuyuk = 1;
    for (int i = 0; i < 256; i++) enBuyuk = max(enBuyuk, hist[i]);
    for (int i = 0; i < 256; i++) {
        if (hist[i] == 0) continue;
        int y = (int)((double)hist[i] / enBuyuk * (H - 30));
        rectangle(out, Point(i * 2, H - 1 - y), Point(i * 2 + 1, H - 1), Scalar(80, 80, 80), FILLED);
    }
    putText(out, baslik, Point(8, 18), FONT_HERSHEY_SIMPLEX, 0.5, Scalar(0, 0, 0), 1, LINE_AA);
    return out;
}

Mat etiketle(const Mat& gri, const string& yazi) {
    Mat out;
    cvtColor(gri, out, COLOR_GRAY2BGR);
    rectangle(out, Point(0, 0), Point(out.cols - 1, 26), Scalar(0, 0, 0), FILLED);
    putText(out, yazi, Point(6, 19), FONT_HERSHEY_SIMPLEX, 0.6, Scalar(255, 255, 255), 1, LINE_AA);
    return out;
}

// paylasilan gorsel yoksa: yatay ve dikey yumusak gecis + iki daire.
// Yumusak gecisler nicemlemede olusan basamaklari (banding) gormek icin uygun.
Mat testResmi() {
    Mat r(768, 1024, CV_8U);
    for (int y = 0; y < r.rows; y++)
        for (int x = 0; x < r.cols; x++) r.at<uchar>(y, x) = (uchar)(0.7 * x * 255 / (r.cols - 1) + 0.3 * y * 255 / (r.rows - 1));
    circle(r, Point(300, 384), 150, Scalar(220), FILLED);
    circle(r, Point(724, 384), 150, Scalar(40), FILLED);
    return r;
}

// ---------------------------------------------------------------- 1) 8 bit -> 6 bit nicemleme

// 'bit' bitlik nicemleme. Ham deger v = p >> (8 - bit) (6 bitte 0-63).
// Gostermek icin her seviye kendi araliginin ortasina geri tasinir: v * adim + adim / 2 (6 bitte adim = 4)
Mat nicemle(const Mat& gri, int bit, Mat* ham = nullptr) {
    int kaydir = 8 - bit, adim = 1 << kaydir;
    Mat out(gri.size(), CV_8U);
    if (ham) ham->create(gri.size(), CV_8U);
    for (int y = 0; y < gri.rows; y++) {
        const uchar* p = gri.ptr<uchar>(y);
        uchar* o = out.ptr<uchar>(y);
        uchar* h = ham ? ham->ptr<uchar>(y) : nullptr;
        for (int x = 0; x < gri.cols; x++) {
            int v = p[x] >> kaydir;
            if (h) h[x] = (uchar)v;
            o[x] = doyur(v * adim + adim / 2);
        }
    }
    return out;
}

int seviyeSayisi(const Mat& img) {
    bool var[256] = {false};
    for (int y = 0; y < img.rows; y++) {
        const uchar* p = img.ptr<uchar>(y);
        for (int x = 0; x < img.cols; x++) var[p[x]] = true;
    }
    return (int)count(var, var + 256, true);
}

void madde1(const Mat& gri) {
    Mat ham6;
    Mat q6 = nicemle(gri, 6, &ham6);
    imwrite("sonuclar/m1_orijinal.png", gri);
    imwrite("sonuclar/m1_6bit.png", q6);

    // hata: orijinal ile 6 bitlik goruntu arasindaki fark (en fazla 2), gorunsun diye 60 ile carpildi
    Mat fark(gri.size(), CV_8U);
    double hataKare = 0;
    int enBuyuk = 0;
    for (int y = 0; y < gri.rows; y++)
        for (int x = 0; x < gri.cols; x++) {
            int d = abs(gri.at<uchar>(y, x) - q6.at<uchar>(y, x));
            fark.at<uchar>(y, x) = doyur(d * 60);
            hataKare += d * d;
            enBuyuk = max(enBuyuk, d);
        }
    imwrite("sonuclar/m1_fark_x60.png", fark);
    double mse = hataKare / (gri.rows * gri.cols);
    double psnr = mse > 0 ? 10 * log10(255.0 * 255.0 / mse) : INFINITY;
    printf("[1] 8 bit -> 6 bit: seviye sayisi %d -> %d (ham 6 bit degerler 0-63 araliginda, resimde %d farkli deger), "
           "MSE %.3f, PSNR %.2f dB, en buyuk hata %d\n",
           seviyeSayisi(gri), seviyeSayisi(q6), seviyeSayisi(ham6), mse, psnr, enBuyuk);

    // karsilastirma icin 4 ve 2 bit: 6 bitte gozle fark gorulmez, bit azaldikca basamaklar belirginlesir
    Mat q4 = nicemle(gri, 4), q2 = nicemle(gri, 2);
    imwrite("sonuclar/m1_4bit.png", q4);
    imwrite("sonuclar/m1_2bit.png", q2);
    Mat panel;
    hconcat(vector<Mat>{etiketle(gri, "8 bit (256 seviye)"), etiketle(q6, "6 bit (64 seviye)"), etiketle(q4, "4 bit (16 seviye)"),
                        etiketle(q2, "2 bit (4 seviye)")},
            panel);
    imwrite("sonuclar/m1_panel.png", panel);
}

// ---------------------------------------------------------------- 2-3) 4 parcada farkli parlaklik, 1 thread / 4 thread

const int OFSET[4] = {-60, -20, 20, 60};  // sol ust, sag ust, sol alt, sag alt

// bir parcanin parlakligini degistirir. Her thread sadece kendi dikdortgenine yazar,
// parcalar ortusmedigi icin kilit (mutex) gerekmez
void parlaklikParca(const Mat& src, Mat& dst, Rect r, int ofset) {
    for (int y = r.y; y < r.y + r.height; y++) {
        const uchar* p = src.ptr<uchar>(y);
        uchar* o = dst.ptr<uchar>(y);
        for (int x = r.x; x < r.x + r.width; x++) o[x] = doyur(p[x] + ofset);
    }
}

void parlaklik1Thread(const Mat& src, Mat& dst) {
    vector<Rect> p = dortParca(src.size());
    for (int i = 0; i < 4; i++) parlaklikParca(src, dst, p[i], OFSET[i]);
}

void parlaklik4Thread(const Mat& src, Mat& dst) {
    vector<Rect> p = dortParca(src.size());
    vector<thread> t;
    for (int i = 0; i < 4; i++) t.emplace_back(parlaklikParca, cref(src), ref(dst), p[i], OFSET[i]);
    for (auto& th : t) th.join();
}

void madde2(const Mat& gri) {
    Mat tek(gri.size(), CV_8U), dort(gri.size(), CV_8U);
    parlaklik1Thread(gri, tek);
    parlaklik4Thread(gri, dort);
    imwrite("sonuclar/m2_parlaklik_4thread.png", dort);
    Mat fark;
    absdiff(tek, dort, fark);
    printf("[2] 4 parca, ofsetler %d / %d / %d / %d: 1 thread ve 4 thread sonucunda farkli piksel sayisi %d\n", OFSET[0],
           OFSET[1], OFSET[2], OFSET[3], countNonZero(fark));
}

void madde3(const Mat& gri, const Mat& buyuk) {
    printf("[3] parlaklik degistirme suresi (21 tekrarin medyani, bilgisayarda %u cekirdek):\n", thread::hardware_concurrency());
    for (const Mat* m : {&gri, &buyuk}) {
        Mat dst(m->size(), CV_8U);
        double s1 = medyanSure([&] { parlaklik1Thread(*m, dst); });
        double s4 = medyanSure([&] { parlaklik4Thread(*m, dst); });
        printf("    %5dx%-5d: 1 thread %8.3f ms | 4 thread %8.3f ms | hizlanma %.2fx\n", m->cols, m->rows, s1, s4, s1 / s4);
    }
}

// ---------------------------------------------------------------- 4-5) histogram, 1 thread / 4 thread

// bir parcanin histogrami. Her thread kendi dizisine yazar, ortak diziye yazmadigi icin kilit gerekmez
void histogramParca(const Mat& img, Rect r, int* hist) {
    for (int i = 0; i < 256; i++) hist[i] = 0;
    for (int y = r.y; y < r.y + r.height; y++) {
        const uchar* p = img.ptr<uchar>(y);
        for (int x = r.x; x < r.x + r.width; x++) hist[p[x]]++;
    }
}

void histogram1Thread(const Mat& img, int hist[256]) { histogramParca(img, Rect(0, 0, img.cols, img.rows), hist); }

// 4 parcanin histogrami paralel hesaplanir, sonra kutu kutu toplanarak ana histogram elde edilir
void histogram4Thread(const Mat& img, int hist[256]) {
    vector<Rect> p = dortParca(img.size());
    int yerel[4][256];
    vector<thread> t;
    for (int i = 0; i < 4; i++) t.emplace_back(histogramParca, cref(img), p[i], yerel[i]);
    for (auto& th : t) th.join();
    for (int k = 0; k < 256; k++) hist[k] = yerel[0][k] + yerel[1][k] + yerel[2][k] + yerel[3][k];
}

void madde4(const Mat& gri) {
    int h1[256], h4[256];
    histogram1Thread(gri, h1);
    histogram4Thread(gri, h4);
    long long fark = 0, toplam = 0;
    for (int i = 0; i < 256; i++) {
        fark += abs(h1[i] - h4[i]);
        toplam += h4[i];
    }
    imwrite("sonuclar/m4_histogram.png", histogramCiz(h4, "4 thread ile birlestirilmis histogram"));
    printf("[4] histogram: 1 thread ile 4 thread arasindaki kutu farklari toplami %lld, 4 thread histograminin toplami %lld "
           "(resimde %d piksel)\n",
           fark, toplam, gri.rows * gri.cols);
}

void madde5(const Mat& gri, const Mat& buyuk) {
    printf("[5] histogram hesaplama suresi (21 tekrarin medyani):\n");
    int h[256];
    for (const Mat* m : {&gri, &buyuk}) {
        double s1 = medyanSure([&] { histogram1Thread(*m, h); });
        double s4 = medyanSure([&] { histogram4Thread(*m, h); });
        printf("    %5dx%-5d: 1 thread %8.3f ms | 4 thread %8.3f ms | hizlanma %.2fx\n", m->cols, m->rows, s1, s4, s1 / s4);
    }
}

// ---------------------------------------------------------------- 6) 0.75 * p + 20 ve 0.75 * p

void istatistik(const char* ad, const Mat& img) {
    double toplam = 0, kare = 0;
    int mn = 255, mx = 0;
    for (int y = 0; y < img.rows; y++)
        for (int x = 0; x < img.cols; x++) {
            int v = img.at<uchar>(y, x);
            toplam += v;
            kare += (double)v * v;
            mn = min(mn, v);
            mx = max(mx, v);
        }
    double n = img.rows * img.cols, ort = toplam / n;
    printf("    %-14s ortalama %6.2f | standart sapma %6.2f | en kucuk %3d | en buyuk %3d | seviye sayisi %3d\n", ad, ort,
           sqrt(kare / n - ort * ort), mn, mx, seviyeSayisi(img));
}

void madde6(const Mat& gri) {
    Mat sadeceCarp(gri.size(), CV_8U), carpTopla(gri.size(), CV_8U);
    for (int y = 0; y < gri.rows; y++)
        for (int x = 0; x < gri.cols; x++) {
            int p = gri.at<uchar>(y, x);
            sadeceCarp.at<uchar>(y, x) = doyur((int)lround(0.75 * p));
            carpTopla.at<uchar>(y, x) = doyur((int)lround(0.75 * p + 20));
        }
    imwrite("sonuclar/m6_075.png", sadeceCarp);
    imwrite("sonuclar/m6_075_arti20.png", carpTopla);

    Mat panel;
    hconcat(vector<Mat>{etiketle(gri, "orijinal"), etiketle(sadeceCarp, "0.75 * p"), etiketle(carpTopla, "0.75 * p + 20")}, panel);
    imwrite("sonuclar/m6_panel.png", panel);

    int h0[256], h1[256], h2[256];
    histogram1Thread(gri, h0);
    histogram1Thread(sadeceCarp, h1);
    histogram1Thread(carpTopla, h2);
    Mat histPanel;
    vconcat(vector<Mat>{histogramCiz(h0, "orijinal"), histogramCiz(h1, "0.75 * p"), histogramCiz(h2, "0.75 * p + 20")}, histPanel);
    imwrite("sonuclar/m6_histogramlar.png", histPanel);

    printf("[6] sayisal karsilastirma:\n");
    istatistik("orijinal", gri);
    istatistik("0.75 * p", sadeceCarp);
    istatistik("0.75 * p + 20", carpTopla);
    Mat fark;
    subtract(carpTopla, sadeceCarp, fark, noArray(), CV_16S);
    double fmin, fmax;
    minMaxLoc(fark, &fmin, &fmax);
    printf("    iki sonuc arasindaki fark (0.75p+20 - 0.75p): en kucuk %.0f, en buyuk %.0f\n", fmin, fmax);
}

// ----------------------------------------------------------------

int main(int argc, char** argv) {
    filesystem::create_directories("sonuclar");
    string yol = argc > 1 ? argv[1] : "goruntu.png";
    Mat gri = imread(yol, IMREAD_GRAYSCALE);
    if (gri.empty()) {
        printf("%s bulunamadi, test resmi uretildi (sonuclar/test_resmi.png)\n", yol.c_str());
        gri = testResmi();
        imwrite("sonuclar/test_resmi.png", gri);
    }
    printf("resim: %dx%d, tek kanal 8 bit\n", gri.cols, gri.rows);

    // sure olcumleri icin ayni resmin 8K'ya buyutulmus hali; kucuk resimde thread acma maliyeti baskin olur
    Mat buyuk;
    resize(gri, buyuk, Size(7680, 4320), 0, 0, INTER_LINEAR);

    madde1(gri);
    madde2(gri);
    madde3(gri, buyuk);
    madde4(gri);
    madde5(gri, buyuk);
    madde6(gri);
    return 0;
}
