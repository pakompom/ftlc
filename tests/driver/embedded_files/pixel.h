#pragma once
#if __has_embed("pixel.bin")
static unsigned char pixel[] = {
#embed "pixel.bin"
};
#else
static unsigned char pixel[] = {0};
#endif
