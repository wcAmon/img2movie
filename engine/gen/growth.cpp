#include "growth.h"

namespace i2m {
namespace {

// 每個部位在幾歲的時候是大人的千分之幾（大人＝成年男女的平均）。
// 出處：美國商務部標準局的 AnthroKids 資料（Snyder 等人 1977 年的調查，3900 個 2–18 歲的人；公開資料），取各年齡的中位數再對年齡磨平。10 歲以前男女幾乎一樣，用同一份
enum Size { STATURE, HEAD, HEADW, HEADL, NECK, TRUNK, SHOULDERS, CHEST, CHESTW, WAIST, WAISTW, HIPS, HIPSW, UPPERL, UPPERARM, FOREL, FOREARM, WRIST, HAND, HANDW, THIGHL, THIGH, SHINL, CALF, ANKLE, ANKLEH, FOOT, FOOTW, PARTS };
const i16 GROWTH[PARTS][13] = {
    // 3、4、6、8、10 歲          男 12、14、16、18 歲       女 12、14、16、18 歲
    {555, 596, 673, 746, 809,  868, 940, 1017, 1040,  881, 933, 949, 960},      // 身高
    {822, 844, 869, 897, 923,  944, 985, 1034, 1040,  940, 958, 969, 960},      // 頭高（頭頂到下巴）
    {888, 902, 922, 937, 950,  973, 990, 1011, 1020,  960, 974, 981, 980},      // 頭寬
    {907, 919, 933, 952, 954,  975, 990, 1017, 1028,  954, 973, 961, 972},      // 頭的前後
    {711, 720, 756, 794, 827,  869, 938, 1030, 1083,  855, 887, 912, 917},      // 頸圍
    {585, 611, 666, 744, 791,  851, 908, 1000, 1021,  867, 919, 956, 979},      // 軀幹長（胸骨上緣到大轉子）
    {576, 613, 684, 745, 804,  853, 923, 1006, 1047,  864, 912, 948, 953},      // 肩寬
    {576, 599, 647, 705, 763,  813, 906, 1009, 1068,  827, 887, 925, 932},      // 胸圍
    {578, 602, 642, 706, 751,  787, 883, 996, 1048,  819, 904, 938, 952},       // 胸寬
    {656, 671, 706, 755, 807,  857, 923, 989, 1048,  870, 923, 960, 952},       // 腰圍
    {582, 614, 654, 724, 774,  817, 893, 970, 1025,  853, 943, 975, 975},       // 腰寬
    {563, 579, 632, 696, 757,  804, 893, 974, 1006,  847, 936, 981, 994},       // 臀圍
    {552, 578, 625, 688, 747,  800, 901, 983, 1006,  842, 928, 996, 994},       // 臀寬
    {531, 572, 653, 729, 813,  896, 977, 1043, 1062,  871, 932, 947, 938},      // 上臂長
    {587, 599, 635, 692, 743,  805, 896, 1019, 1086,  806, 871, 905, 914},      // 上臂圍
    {534, 580, 665, 735, 807,  899, 980, 1046, 1074,  866, 922, 928, 926},      // 前臂長
    {621, 636, 674, 730, 776,  839, 930, 1033, 1093,  824, 877, 908, 907},      // 前臂圍
    {706, 716, 757, 800, 835,  882, 961, 1037, 1056,  880, 918, 944, 944},      // 腕圍
    {587, 626, 696, 759, 823,  891, 972, 1032, 1052,  896, 936, 948, 948},      // 手長
    {616, 648, 711, 768, 823,  891, 989, 1056, 1084,  871, 903, 905, 916},      // 手寬
    {486, 553, 654, 740, 838,  889, 990, 1064, 1053,  905, 966, 957, 947},      // 大腿長
    {535, 563, 618, 690, 761,  799, 887, 958, 1010,  853, 937, 977, 990},       // 大腿圍
    {498, 536, 640, 740, 822,  898, 971, 1029, 1053,  897, 939, 945, 947},      // 小腿長
    {589, 605, 656, 724, 785,  843, 930, 1009, 1043,  850, 916, 950, 957},      // 小腿圍
    {680, 686, 733, 795, 846,  901, 978, 1032, 1046,  893, 955, 963, 954},      // 踝圍
    {548, 596, 699, 771, 819,  920, 984, 1046, 1045,  848, 882, 956, 955},      // 腳踝離地
    {590, 633, 708, 786, 855,  926, 996, 1048, 1065,  909, 930, 935, 935},      // 腳長
    {631, 666, 728, 796, 853,  932, 1007, 1060, 1067,  898, 930, 934, 933}};    // 腳寬
f32 partAt(Size p, f32 age, f32 male) {
    static const f32 A[9] = {3, 4, 6, 8, 10, 12, 14, 16, 18}; int i = 0; while (i < 7 && age > A[i + 1]) i++; const i16* g = GROWTH[p];
    auto v = [&](int k) { return k < 5 ? (f32)g[k] : mlerp((f32)g[k + 4], (f32)g[k], male); }; return mlerp(v(i), v(i + 1), msat((age - A[i]) / (A[i + 1] - A[i]))) * 0.001f;
}
void stretch(Vec3* m, Vec3 a, f32 along, f32 across) { for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) m[r][c] = (r == c ? across : 0.0f) + (along - across) * a[r] * a[c]; }      // 沿著 a 乘 along、橫著乘 across
void diag(Vec3* m, f32 x, f32 y, f32 z) { m[0] = Vec3(x, 0, 0); m[1] = Vec3(0, y, 0); m[2] = Vec3(0, 0, z); }
Vec3 mul(const Vec3* m, Vec3 v) { return {dot(m[0], v), dot(m[1], v), dot(m[2], v)}; }

}  // namespace

void Grow::set(const BodyBase& B, const Vec3* J, f32 age, f32 male) {
    teen = msmooth(10, 18, age); auto R = [&](Size p) { return partAt(p, age, male) / mlerp(1.0f, partAt(p, 18, male), teen); };      // 底子從「男女各半的大人」漸漸換成這個性別的大人，倍率也跟著換基準，18 歲剛好是 1
    tall = R(STATURE); head = R(HEAD); neckW_ = R(NECK); k_ = 1; const f32 tr = R(TRUNK); auto deep = [&](Size round, Size wide) { return 2 * R(round) - R(wide); };      // 只有圍和寬的資料，前後照橢圓推回來
    const f32 cw = R(CHESTW), cz = deep(CHEST, CHESTW), ww = R(WAISTW), wz = deep(WAIST, WAISTW); diag(m[HB_HIPS], R(HIPSW), tr, deep(HIPS, HIPSW)); diag(m[HB_SPINE1], ww, tr, wz); diag(m[HB_SPINE2], (ww + cw) / 2, tr, (wz + cz) / 2); diag(m[HB_CHEST], cw, tr, cz);
    for (int b : {HB_HEAD, HB_JAW, HB_EYEL, HB_EYER}) diag(m[b], head, head, head);
    for (int s = 0; s < 2; s++) {
        const int S = s ? HB_SHOULDERR : HB_SHOULDERL, A = S + 1, F = S + 2, H = S + 3, f = s ? HB_FINGERR : HB_FINGERL, L = s ? HB_LEGR : HB_LEGL, K = L + 1, T = L + 2; auto to = [&](int a, int b) { return norm(J[b] - J[a]); };
        const f32 ax = fabsf(J[A].x), sx = fabsf(J[S].x); stretch(m[S], to(S, A), (R(SHOULDERS) * ax - cw * sx) / mmax(0.01f, ax - sx), cz); const f32 fa = R(FOREARM), wr = R(WRIST), th = R(THIGH), ca = R(CALF), an = R(ANKLE), kn = (th + ca) / 2; stretch(m[A], to(A, F), R(UPPERL), R(UPPERARM)); stretch(m[F], to(F, H), R(FOREL), fa);
        const Vec3 pd = to(H, f + 6); for (int i = 0; i < 18; i++) stretch(m[i < 15 ? f + i : H + (i - 15)], pd, R(HAND), R(HANDW));      // 整隻手同一個倍率，手指才不會歪
        stretch(m[L], to(L, K), R(THIGHL), th); stretch(m[K], to(K, T), R(SHINL), kn); const Vec3 t = J[T + 1] - J[T], d = norm(Vec3(t.x, 0, t.z)); for (int b : {T, T + 1}) { stretch(m[b], d, R(FOOT), R(FOOTW)); m[b][1] = Vec3(0, R(ANKLEH), 0); }
        const int tw = HB_TWIST + (s ? 6 : 0), lw = HB_TWIST + (s ? 18 : 12); static const f32 TO[3] = {0.1f, 0.5f, 0.92f}; for (int i = 0; i < 3; i++) { stretch(m[tw + i], to(A, F), R(UPPERL), mlerp(R(UPPERARM), fa, 0.25f * i)); stretch(m[tw + 3 + i], to(F, H), R(FOREL), mlerp(fa, wr, TO[i])); stretch(m[lw + i], to(L, K), R(THIGHL), mlerp(th, kn, 0.5f * i)); stretch(m[lw + 3 + i], to(K, T), R(SHINL), i ? mlerp(ca, an, i == 1 ? 0.35f : 0.9f) : ca); }      // 粗細沿著手腳漸漸換
    }
    neck(1);
    // 頭：整顆照「頭高」縮小以後，兩側和後腦還要再寬一點、長一點（臉長得慢，腦殼早就快跟大人一樣大了）
    const f32 ex = R(HEADW) / head - 1, ez = (R(HEADL) / head - 1) * 1.7f; const Vec3 e = (B.joint[HB_EYEL] + B.joint[HB_EYER]) * 0.5f; const f32 z0 = e.z + 0.0728f; skull.resize((size_t)B.nh);      // 前後只有後半邊能長，所以多給一點
    for (size_t h = 0; h < skull.size(); h++) { const Vec3 p = B.mean[B.head[h]]; const f32 y = p.y - e.y, fr = z0 - p.z, up = msmooth(-0.045f, 0.025f, y); skull[h] = Vec3(ex * up * msmooth(0.072f, 0.015f, fr), 0, ez * up * msmooth(0.035f, -0.035f, fr)); }
}
void Grow::neck(f32 along) { for (int b : {HB_NECK1, HB_NECK2}) diag(m[b], neckW_ * k_, along * k_, neckW_ * k_); }
void Grow::scale(f32 k) { k_ *= k; head *= k; for (auto& b : m) for (auto& r : b) r *= k; }
void Grow::joints(const Vec3* J, Vec3* O) const { O[0] = J[0]; for (int i = 1; i < 60; i++) { const int p = boneParent(i); O[i] = O[p] + mul(m[p], J[i] - J[p]); } }
Vec3 Grow::pt(const BodyBase& B, u32 v, Vec3 p, const Vec3* J, const Vec3* O) const {
    Vec3 q; const Skin4& s = B.skin[v]; for (int n = 0; n < 4; n++) if (s.w[n] > 0) { const int j = s.j[n], r = j < 60 ? j : boneParent(j); q += (O[r] + mul(m[j], p - J[r])) * s.w[n]; }
    const int h = B.headOf[v]; if (h >= 0) { const Vec3 &k = skull[(size_t)h], d = q - O[HB_HEAD]; q += Vec3(d.x * k.x, 0, d.z * k.z); } return q;
}

}  // namespace i2m
