// 一個點的材質。KIND：這個程式畫哪一種（0、11 是幾種少見的放一起，看材質表）。和電影版 material.glsl 的 evalSurf 同一套
// po：花紋跟著走的座標；gx、gy：畫面上挪一個像素，表面的位置差多少（布的織紋要知道哪邊是橫、哪邊是直）
void surfKind(inout Surf s, Mat m, vec3 po, vec4 vc, vec4 ax, uint sd, float fp, mat3 nm, vec3 gx, vec3 gy) {
#if KIND == 1
    mStone(s, m, po, s.N, vc, ax, sd, fp, nm);
#elif KIND == 2
    mGround(s, m, s.P, s.N, vc, ax, sd, fp, nm);
#elif KIND == 3
    mBark(s, m, po, s.N, vc, ax, sd, fp, nm);
#elif KIND == 4
    if (s.kind == K_LEAF) mLeaf(s, m, po, vc, ax, sd, fp, nm); else { float t = s.uv.y, r = fract(ax.y + float(sd & 255u) / 255.0); vec3 c = mix(m.base2.rgb, m.base.rgb, smoothstep(0.0, 0.7, t)); c = mix(c, m.c3.rgb, smoothstep(0.72, 1.0, r) * 0.75 + 0.25 * smoothstep(0.7, 1.0, t)); s.diff = c * vc.rgb * (0.8 + 0.4 * r) * (1.0 - 0.4 * m.a.w); s.trans = c * vc.rgb * vec3(1.25, 1.2, 0.5) * m.a.w; s.rough = 0.5; s.F0 = vec3(0.035); }
#elif KIND == 6
    mSkin(s, m, po, vc, ax, sd, fp, nm);
#elif KIND == 8
    s.T = normalize(nm * octDec(s.uv)); mCoat(s, m, po, vc, ax, sd, fp, nm);
#elif KIND == 9
    vec2 dx = dFdx(s.uv), dy = dFdy(s.uv); float det = dx.x * dy.y - dx.y * dy.x; vec3 Tu = vec3(0), Tv = vec3(0); if (abs(det) > 1e-14) { Tu = (gx * dy.y - gy * dx.y) * sign(det); Tv = (gy * dx.x - gx * dy.x) * sign(det); Tu = normalize(Tu - s.N * dot(Tu, s.N) + 1e-12); Tv = normalize(Tv - s.N * dot(Tv, s.N) + 1e-12); }
    mCloth(s, m, vc, ax, sd, fp, Tu, Tv);
#elif KIND == 12
    s.uv = vec2(asin(min(length(s.uv), 1.0)), fract(atan(s.uv.y, s.uv.x) / (2.0 * PI))); mEye(s, m, po, vc, ax);
#elif KIND == 16
    mWood(s, m, po, vc, ax, sd, fp, nm);
#elif KIND == 17
    mTile(s, m, po, s.N, vc, sd, fp, nm);
#else
    if (s.kind == K_LEATHER) mLeather(s, m, po, vc, ax, sd, fp, nm); else if (s.kind == K_METAL) mMetal(s, m, po, vc, fp, nm); else if (s.kind == K_HOOF) mHoof(s, m, po, vc, fp, nm); else if (s.kind == K_HAIR) { s.T = normalize(nm * octDec(s.uv)); mStrand(s, m, vc, ax); }
    else if (s.kind == K_LIGHT) { s.sheenCol = m.base.rgb * vc.rgb * (m.b.z > 0.0 ? m.b.z : 1.0); s.diff = vec3(0); s.F0 = vec3(0); } else if (s.kind == K_PETAL) { s.trans = s.diff * m.a.w; s.diff *= 1.0 - 0.4 * m.a.w; }
    else if (s.kind == K_MOSS) { float l0 = log2(max(fp * 16.0, 1e-6)); vec4 n0 = nz(po * 6.0, max(0.0, l0 + 2.6)), n1 = nz(po * 60.0, max(0.0, l0 + 5.9)), n2 = nz(po * 210.0, max(0.0, l0 + 7.7)); s.diff = mix(m.base.rgb, m.base2.rgb, sat(0.5 + n0.x + n1.x * 0.5)) * vc.rgb * (1.0 + 0.5 * n2.x); s.N = bumpN(s.N, nm * (n1.yzw + n2.yzw), 0.35 * m.a.x); s.rough = 1.0; s.F0 = vec3(0.02); s.sheen = 0.4; s.sheenCol = m.base2.rgb * 1.5; }
    else { if (m.b.z > 0.0) mPlain(s, m, po, vc, sd, fp, nm); if (m.base2.a > 0.0) { s.F0 = mix(s.F0, s.diff, m.base2.a); s.diff *= 1.0 - m.base2.a; } }
#endif
}
// 照得出周圍的樣子嗎（是的話反光交給光照那一道）：整個材質一起決定，和 source.h 的 liveGloss 同一條規則。逐像素看粗糙度的話，花紋剛好在門檻上下的材質會切出一塊一塊的邊
bool glossy(uint k, Mat m) { return k == K_METAL || (k == K_PLAIN && m.base2.a > 0.0) || ((k == K_PLAIN || k == K_LEATHER || k == K_HOOF || k == K_WOOD || k == K_TILE) && m.base.a < 0.4); }
