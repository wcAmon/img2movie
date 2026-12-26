// 和 engine/core/math.h 的 hash32／hashf 同一套
uint hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float hash1(uint x) { return float(hash(x) >> 8) * (1.0 / 16777216.0); }
