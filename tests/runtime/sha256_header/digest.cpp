#include <bits/stdc++.h>

int main() {
    ftl::sha256_state state;
    auto digest = state.update("a").update("bc").finish();
    if (digest != ftl::sha256("abc")) return 1;
    return ftl::sha256_hex("abc") != "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
}
