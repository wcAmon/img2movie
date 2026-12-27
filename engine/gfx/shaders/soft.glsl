// 沒有光追電路的顯示卡：自己走包圍盒樹（engine/gfx/soft.h 說明樹長什麼樣子）。
// 結果和硬體的一樣：同一條光線打中同一個三角形，距離和位置只差浮點的最後幾位
const uint S_BACK = 0xfffffffeu;                                      // 記號：這個東西走完了，回上層
uvec2 sStack[S_STACK];                                                // 等一下再走的：節點、進去的距離
vec3 sInv(vec3 d) { return vec3(abs(d.x) > 1e-20 ? 1.0 / d.x : 1e20, abs(d.y) > 1e-20 ? 1.0 / d.y : 1e20, abs(d.z) > 1e-20 ? 1.0 / d.z : 1e20); }
vec3 sTurn(vec3 v, int k) { return k == 0 ? v.yzx : k == 1 ? v.zxy : v; }      // 把第 k 軸轉到 z
bool sWalk(vec3 o, vec3 d, float tmax, uint mask, bool any, inout HitI h) {
    int sp = 0, ax = 0; bool low = false, hit = false; uint cur = 0u, at = 0u, won = 0u; float best = tmax;
    vec3 ro = o, iv = sInv(d), sh = vec3(0); bool fwd = true; SNodes nodes = F.sTop; STris tris;
    for (;;) {
        if ((cur & S_LEAF) == 0u) {                                   // 一次測四個孩子，由近到遠走
            SNode n = nodes.v[cur];
            vec4 ax0 = (n.lx - ro.x) * iv.x, ax1 = (n.hx - ro.x) * iv.x, ay0 = (n.ly - ro.y) * iv.y, ay1 = (n.hy - ro.y) * iv.y, az0 = (n.lz - ro.z) * iv.z, az1 = (n.hz - ro.z) * iv.z;
            vec4 t0 = max(max(min(ax0, ax1), min(ay0, ay1)), max(min(az0, az1), vec4(0))), t1 = min(min(max(ax0, ax1), max(ay0, ay1)), min(max(az0, az1), vec4(best))) * 1.0000005;
            uvec4 k = mix(uvec4(S_NONE), (floatBitsToUint(t0) & uvec4(~3u)) | uvec4(0u, 1u, 2u, 3u), lessThanEqual(t0, t1));      // 正的浮點數當整數比大小，次序一樣；最低兩位借來記是第幾個孩子
            k = mix(k, uvec4(S_NONE), equal(n.c, uvec4(S_NONE)));
            if (k.x > k.y) k.xy = k.yx; if (k.z > k.w) k.zw = k.wz; if (k.x > k.z) k.xz = k.zx; if (k.y > k.w) k.yw = k.wy; if (k.y > k.z) k.yz = k.zy;
            if (k.w != S_NONE && sp < S_STACK) sStack[sp++] = uvec2(n.c[k.w & 3u], k.w);
            if (k.z != S_NONE && sp < S_STACK) sStack[sp++] = uvec2(n.c[k.z & 3u], k.z);
            if (k.y != S_NONE && sp < S_STACK) sStack[sp++] = uvec2(n.c[k.y & 3u], k.y);
            if (k.x != S_NONE) { cur = n.c[k.x & 3u]; continue; }
        } else if (!low) {                                            // 上層的葉子：把光線搬到這個東西自己的座標，從它的根往下走
            at = cur & 0x07ffffffu;                                   // 一個一個欄位讀，不要整個結構抄：MoltenVK 抄的時候會漏掉裡面的位址
            if ((F.sWho.v[at].mask & mask) != 0u && sp < S_STACK) {
                vec4 w0 = F.sWho.v[at].w0, w1 = F.sWho.v[at].w1, w2 = F.sWho.v[at].w2;
                sStack[sp++] = uvec2(S_BACK, 0u); vec3 rd = vec3(dot(w0.xyz, d), dot(w1.xyz, d), dot(w2.xyz, d)); ro = vec3(dot(w0, vec4(o, 1.0)), dot(w1, vec4(o, 1.0)), dot(w2, vec4(o, 1.0)));
                iv = sInv(rd); vec3 a = abs(rd); ax = a.x > a.y && a.x > a.z ? 0 : a.y > a.z ? 1 : 2; rd = sTurn(rd, ax); sh = vec3(rd.xy / rd.z, 1.0 / rd.z); fwd = rd.z > 0.0;
                nodes = F.sWho.v[at].n; tris = F.sWho.v[at].t; low = true; cur = 0u; continue;
            }
        } else {                                                      // 三角形（Woop 等人 2013：兩個三角形相接的邊不會漏）
            for (uint i = cur & 0x07ffffffu, e = i + (cur >> 27 & 15u); i <= e; i++) {
                STri T = tris.v[i]; vec3 A = sTurn(T.a - ro, ax), B = sTurn(T.b - ro, ax), C = sTurn(T.c - ro, ax); vec2 a = A.xy - sh.xy * A.z, b = B.xy - sh.xy * B.z, c = C.xy - sh.xy * C.z;
                float U = c.x * b.y - c.y * b.x, V = a.x * c.y - a.y * c.x, W = b.x * a.y - b.y * a.x, D = U + V + W;
                if ((min(U, min(V, W)) < 0.0 && max(U, max(V, W)) > 0.0) || D == 0.0) continue;
                float t = (U * A.z + V * B.z + W * C.z) * sh.z / D;
                if (t > 0.0 && t < best) { best = t; hit = true; won = at; h.prim = T.prim; h.bc = vec2(V, W) / D; h.front = (D > 0.0) == fwd; if (any) return true; }
            }
        }
        for (;;) {                                                    // 拿下一個；比已經找到的還遠就不用走了
            if (sp == 0) {
                if (hit) { vec4 a = F.sWho.v[won].o0, b = F.sWho.v[won].o1, c = F.sWho.v[won].o2; h.t = best; h.inst = F.sWho.v[won].id; h.o2w = mat4x3(a.x, b.x, c.x, a.y, b.y, c.y, a.z, b.z, c.z, a.w, b.w, c.w); }
                return hit;
            }
            uvec2 e = sStack[--sp];
            if (e.x == S_BACK) { low = false; ro = o; iv = sInv(d); nodes = F.sTop; continue; }
            if (uintBitsToFloat(e.y & ~3u) > best) continue;
            cur = e.x; break;
        }
    }
}
HitI trace(vec3 o, vec3 d, float tmax, uint mask) { HitI h; h.ok = sWalk(o, d, tmax, mask, false, h); return h; }
bool occluded(vec3 o, vec3 d, float tmax) { HitI h; return sWalk(o, d, tmax, 2u, true, h); }
