// MIT License, see LICENSE
R"pas(
// Baseline sequential JPEG with three full-resolution components. The
// caller receives the finished file before touching its output stream.
struct PsJpeg {
    PsStr data;
    intptr_t used = 0;
    unsigned pending = 0;
    int count = 0;
    unsigned char quant[2][64];
    double basis[8][8];
    int previous[3] = {};
    struct Code { unsigned bits; int length; };
    Code codes[2][256] = {};

    void byte(int value) {
        if (used == data.size()) data.resize(used ? used * 2 : 4096);
        data.data()[used++] = char(value);
    }
    void word(int value) { byte(value >> 8); byte(value); }
    void bits(unsigned value, int n) {
        pending = (pending << n) | (value & ((1u << n) - 1));
        count += n;
        while (count >= 8) {
            count -= 8;
            int b = (pending >> count) & 255;
            byte(b);
            if (b == 255) byte(0);
        }
    }
    void symbol(int ac, int id) {
        Code c = codes[ac][id];
        bits(c.bits, c.length);
    }
    void amplitude(int ac, int zeros, int value) {
        unsigned mag = value < 0 ? -value : value;
        int n = 0;
        for (; mag; mag >>= 1) ++n;
        symbol(ac, zeros * 16 + n);
        if (n) bits(value < 0 ? value - 1 : value, n);
    }

    // Annex K luminance Huffman tables work for all components. Assign
    // canonical codes in exactly the same order as the DHT payload.
    void huffman(int ac) {
        static const unsigned char lengths[2][16] = {
            {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0},
            {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125}
        };
        static const unsigned char common[] = {
            1,2,3,0,4,17,5,18,33,49,65,6,19,81,97,7,34,113,20,50,
            129,145,161,8,35,66,177,193,21,82,209,240,36,51,98,114,130
        };
        byte(ac << 4);
        for (int i = 0; i < 16; ++i) byte(lengths[ac][i]);
        unsigned code = 0;
        int index = 0, tail = 1;
        for (int n = 1; n <= 16; ++n) {
            code <<= 1;
            for (int j = 0; j < lengths[ac][n-1]; ++j) {
                int id = index;
                if (ac) {
                    if (index < int(sizeof(common))) id = common[index];
                    else {
                        while ((tail & 15) == 0 || (tail & 15) > 10 || codes[1][tail].length) ++tail;
                        id = tail++;
                    }
                }
                ++index;
                byte(id);
                codes[ac][id] = Code{code++, n};
            }
        }
    }
    void header(int w, int h, int quality, const unsigned char* order) {
        static const unsigned char base[2][64] = {
            {16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,
             14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,
             18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,
             49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99},
            {17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,
             24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,
             99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,
             99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99}
        };
        if (quality < 1) quality = 1;
        if (quality > 100) quality = 100;
        int scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
        word(0xffd8);
        word(0xffe0); word(16);
        byte('J'); byte('F'); byte('I'); byte('F'); byte(0);
        word(0x0101); byte(0); word(1); word(1); word(0);
        word(0xffdb); word(132);
        for (int t = 0; t < 2; ++t) {
            byte(t);
            for (int i = 0; i < 64; ++i) {
                int q = (base[t][order[i]] * scale + 50) / 100;
                quant[t][i] = q < 1 ? 1 : q > 255 ? 255 : q;
                byte(quant[t][i]);
            }
        }
        word(0xffc0); word(17); byte(8); word(h); word(w); byte(3);
        for (int c = 0; c < 3; ++c) { byte(c+1); byte(0x11); byte(c ? 1 : 0); }
        word(0xffc4); word(210);
        huffman(0); huffman(1);
        word(0xffda); word(12); byte(3);
        for (int c = 1; c <= 3; ++c) { byte(c); byte(0); }
        byte(0); byte(63); byte(0);
    }
    void block(int component, const double* samples, const unsigned char* order) {
        // Orthogonal DCT in two passes. Quantize in zigzag order and emit
        // DC differences and zero-run coded AC coefficients immediately.
        double rows[8][8];
        for (int y = 0; y < 8; ++y) for (int u = 0; u < 8; ++u) {
            double sum = 0;
            for (int x = 0; x < 8; ++x) sum += samples[y*8+x] * basis[u][x];
            rows[y][u] = sum;
        }
        int run = 0;
        for (int i = 0; i < 64; ++i) {
            int u = order[i] & 7, v = order[i] >> 3;
            double sum = 0;
            for (int y = 0; y < 8; ++y) sum += rows[y][u] * basis[v][y];
            int q = int(sum / quant[component != 0][i] + (sum < 0 ? -0.5 : 0.5));
            if (i == 0) {
                amplitude(0, 0, q - previous[component]);
                previous[component] = q;
            } else if (!q) ++run;
            else {
                while (run >= 16) { symbol(1, 240); run -= 16; }
                amplitude(1, run, q);
                run = 0;
            }
        }
        if (run) symbol(1, 0);
    }
    PsStr encode(const unsigned char* pixels, int w, int h, int quality) {
        static const unsigned char order[] = {
             0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
            12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
            35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
            58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
        };
        header(w,h,quality,order);
        for (int k = 0; k < 8; ++k) for (int x = 0; x < 8; ++x)
            basis[k][x] = k ? 0.5 * cos(0.19634954084936208 * k * (2*x+1)) : 0.35355339059327376;
        for (int top = 0; top < h; top += 8) for (int left = 0; left < w; left += 8) {
            double samples[3][64];
            for (int i = 0; i < 64; ++i) {
                int x = left + (i & 7), y = top + (i >> 3);
                if (x >= w) x = w - 1;
                if (y >= h) y = h - 1;
                // TFPColor uses four native-endian words. JPEG drops alpha.
                uint16_t color[4];
                memcpy(color, pixels + (intptr_t(y) * w + x) * 8, sizeof(color));
                int r = color[0] >> 8, g = color[1] >> 8, b = color[2] >> 8;
                samples[0][i] = 0.299*r + 0.587*g + 0.114*b - 128;
                samples[1][i] = -0.168736*r - 0.331264*g + 0.5*b;
                samples[2][i] = 0.5*r - 0.418688*g - 0.081312*b;
            }
            for (int c = 0; c < 3; ++c) block(c, samples[c], order);
        }
        if (count) bits(255, 8-count);
        word(0xffd9);
        data.resize(used);
        return data;
    }
};
PS_LOCAL PsStr ps_encode_jpeg(void* pixels, int w, int h, int quality) {
    if (!pixels || w < 1 || h < 1 || w > 65535 || h > 65535) return {};
    PsJpeg writer;
    return writer.encode((const unsigned char*)pixels, w,h,quality);
}
)pas"
