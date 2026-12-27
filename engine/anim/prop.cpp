// 會動的物件：整塊移動、不變形的東西。車沿路線開（輪子跟著轉）、門打開、船隨波晃、拿在手上的杯子、風扇。
// 位置用模型座標（公尺，Y 上，-Z 是前面），和 place 一樣；turn 是角度，數字＝繞 Y，[x,y,z]＝三軸。
#include "rig.h"

namespace i2m {
namespace {
Vec3 turnOf(const Json& j) { return j.isNum() ? Vec3(0, j.f(), 0) : j.vec3(Vec3()); }
Quat quatOf(Vec3 d) { return qy(d.y * DEG) * qx(d.x * DEG) * qz(d.z * DEG); }

struct PropActor : Actor {
    struct Key { f32 t; Vec3 at, turn, sc; };
    struct Track {                                                            // 位置、角度、大小隨時間變
        std::vector<Key> k; f32 smooth = 1;
        Key at(f32 t) const {
            if (k.size() == 1 || t <= k[0].t) return k[0]; if (t >= k.back().t) return k.back(); size_t i = 0; while (i + 2 < k.size() && t >= k[i + 1].t) i++; const Key &a = k[i], &b = k[i + 1]; f32 u = (t - a.t) / mmax(1e-4f, b.t - a.t); u = mlerp(u, ease(u), smooth); Key o;
            if (smooth < 0.5f && k.size() > 2) { const Key &p = k[i ? i - 1 : 0], &n = k[mmin(i + 2, k.size() - 1)]; o.at = catmull(p.at, a.at, b.at, n.at, u); o.turn = catmull(p.turn, a.turn, b.turn, n.turn, u); } else { o.at = lerp(a.at, b.at, u); o.turn = lerp(a.turn, b.turn, u); }
            o.sc = lerp(a.sc, b.sc, u); o.t = t; return o;
        }
    };
    struct Piece { std::string id; const Model* model = nullptr; int up = -1, node = -1; Track tr; f32 roll = 0, spin = 0, steer = 0; Vec3 axis{1, 0, 0}; Vec3 tint{1, 1, 1}; u32 seed = 1; u8 mask = 7; };
    struct State { Mat34 cur; std::vector<Mat34> now, node; };                // 某一刻：主體、每一塊、GLB 每個節點各在哪裡
    std::vector<Piece> pc; Track body; const World* W = nullptr; GenCtx* C = nullptr; Follow path; bool onPath = false; std::string on, holdOf, holdMark; Vec3 hAt, hTurn; f32 h0 = -1e9f, h1 = 1e9f, hBlend = 0.25f, upright = 0; const Actor *base = nullptr, *holder = nullptr; f32 bobUp = 0, bobRoll = 0, bobPitch = 0, bobT = 4; State st; bool fly = false; std::vector<f32> trav;      // trav：沒有路線、用關鍵格移動時，往前走了幾公尺（輪子要轉多少），每 1/60 秒一格
    std::shared_ptr<Gltf> glb; int clip = -1; f32 clipSpeed = 1, clipFrom = 0; bool clipLoop = true; Model skinned; std::vector<std::pair<int, Mat34>> bones; std::vector<Mat34> boneW;      // Blender 做的動畫：節點各自動，或帶骨架

    int order() const override { return holdOf.empty() ? -1 : 3; }
    Track track(GenCtx& c, const Json& j, const World& w, const std::string& at_) const {
        auto pos = [&](const Json& a, Vec3 d) { if (a.isArr() && a.size() == 2) { Vec3 p(a[0].f(), 0, a[1].f()); p.y = w.ground ? w.ground->height(p.x, p.z) : 0; return p; } return a.vec3(d); };
        Track T; T.smooth = j.f("ease", 1); Key b{0, pos(j["at"], Vec3()), turnOf(j["turn"]), j["scale"].isNum() ? Vec3(j["scale"].f(1)) : j["scale"].vec3(Vec3(1))};
        for (auto& k : j["keys"].a) { Key q = b; q.t = k.f("t", 0); if (k.has("at")) q.at = pos(k["at"], q.at); if (k.has("turn")) q.turn = turnOf(k["turn"]); if (k.has("scale")) q.sc = k["scale"].isNum() ? Vec3(k["scale"].f(1)) : k["scale"].vec3(q.sc); T.k.push_back(q); b = q; }
        if (T.k.empty()) T.k.push_back(b); for (size_t i = 1; i < T.k.size(); i++) if (T.k[i].t < T.k[i - 1].t) { c.error(at_ + strf(".keys[%zu].t", i), "時間要由小到大"); break; } return T;
    }
    bool init(GenCtx& c, const Json& j, World& w, const std::string& where) override {
        W = &w; C = &c; body = track(c, j, w, where); auto mk = [&](const Json& q, const std::string& at) { Piece p; p.model = c.model ? c.model(q["model"], at + ".model") : nullptr; p.tint = q.color("tint", Vec3(1)); p.seed = (u32)q.i("seed", 1); if (!q.boolean("camera", true)) p.mask &= (u8)~1; if (!q.boolean("shadow", true)) p.mask &= (u8)~2; if (!q.boolean("bounce", true)) p.mask &= (u8)~4; return p; };
        if (j.has("model")) { Piece p = mk(j, where); if (!p.model) return false; p.tr.k.push_back({0, Vec3(), Vec3(), Vec3(1)}); pc.push_back(p); }
        for (size_t i = 0; i < j["parts"].size(); i++) {
            const Json& q = j["parts"][i]; std::string at = where + strf(".parts[%zu]", i); Piece p = mk(q, at); if (!p.model) return false; p.id = q.str("id", ""); p.tr = track(c, q, World(), at); p.roll = q.f("roll", 0); p.spin = q.f("spin", 0); p.steer = q.boolean("steer", false) ? 1.0f : q.f("steer", 0);
            std::string ax = q.str("axis", "x"); p.axis = q["axis"].isArr() ? norm(q["axis"].vec3()) : ax == "y" ? Vec3(0, 1, 0) : ax == "z" ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
            if (q.has("on")) { std::string u = q.str("on", ""); for (size_t e = 0; e < pc.size(); e++) if (pc[e].id == u && !u.empty()) p.up = (int)e; if (p.up < 0) c.error(at + ".on", "前面的 parts 沒有叫「" + u + "」的"); } pc.push_back(p);
        }
        if (j.has("glb")) {
            const std::string f = j.str("glb", ""); std::string err; glb = std::make_shared<Gltf>(); const Json none; if (!glb->load(joinPath(w.dir, f), &err, true, &c, &j)) { c.error(where + ".glb", err); return false; } for (auto& n : glb->notes) VLOG("· %s：%s", f.c_str(), n.c_str()); j["materials"].markAll();
            std::string cn = j.str("clip", ""); clip = cn.empty() ? -1 : glb->clip(cn); if (!cn.empty() && clip < 0) { std::string all; for (auto& a : glb->anim) all += (all.empty() ? "" : "、") + a.name; c.error(where + ".clip", "檔案裡沒有這段動畫；有：" + (all.empty() ? "（沒有）" : all)); return false; } clipSpeed = j.f("clipSpeed", 1); clipFrom = j.f("clipFrom", 0); clipLoop = j.boolean("loop", true);
            skinned.mats = glb->mats; skinned.matNames = glb->matNames;
            for (int i : glb->order) { const auto& n = glb->node[(size_t)i]; if (n.mesh < 0 || (size_t)n.mesh >= glb->mesh.size() || glb->mesh[(size_t)n.mesh].idx.empty()) continue; const Mesh& m = glb->mesh[(size_t)n.mesh];
                if (n.skin >= 0 && (size_t)n.skin < glb->skin.size() && !m.skin.empty()) { const auto& s = glb->skin[(size_t)n.skin]; u32 b0 = (u32)bones.size(); for (size_t k = 0; k < s.joint.size(); k++) bones.push_back({s.joint[k], s.inv[k]}); if (bones.size() > 60000) { c.error(where + ".glb", "骨頭太多"); return false; } Mesh q = m; for (auto& k : q.skin) for (int e = 0; e < 4; e++) k.j[e] = (u16)(b0 + mmin<u32>(k.j[e], (u32)s.joint.size() - 1)); skinned.mesh.append(q); }
                else { Json d = Json::obj(); d.set("make", "glb"); d.set("file", f); d.set("mesh", n.mesh); if (j.has("materials")) d.set("materials", j["materials"]); if (j.has("ownMaterials")) d.set("ownMaterials", j["ownMaterials"]); if (j.has("texDetail")) d.set("texDetail", j["texDetail"]); Piece p; p.id = n.name; p.node = i; p.model = c.model ? c.model(d, where + ".glb") : nullptr; if (!p.model) return false; p.tint = j.color("tint", Vec3(1)); p.seed = (u32)i + 1; p.tr.k.push_back({0, Vec3(), Vec3(), Vec3(1)}); pc.push_back(p); } }
            mats = skinned.mats; if (pc.empty() && skinned.mesh.idx.empty()) { c.error(where + ".glb", "檔案裡沒有網格"); return false; }
        }
        if (pc.empty() && skinned.mesh.idx.empty()) { c.error(where, "要寫 model（主體）、parts（一塊一塊各自會動的），或 glb（Blender 做的動畫）"); return false; }
        if (j.has("path")) { auto it = w.paths.find(j.str("path", "")); if (it == w.paths.end()) { c.error(where + ".path", "paths 裡沒有這條路線"); return false; } onPath = true; path.line = &it->second; path.start = j.f("start", 0); path.side = j.f("side", 0); path.speed = j.has("speed") && !j["speed"].isNum() ? j["speed"].curve() : std::vector<Vec2>{{0, j.f("speed", 1)}}; fly = j.boolean("fly", false); }
        on = j.str("on", ""); if (j.has("hold")) { const Json& h = j["hold"]; std::string s = h.isStr() ? h.str() : h.str("of", ""); size_t d = s.find('.'); holdOf = s.substr(0, d); holdMark = d == std::string::npos ? "hand.R" : s.substr(d + 1); if (h.isObj()) { hAt = h.vec3("at", Vec3()); hAt.z = -hAt.z; /* [右, 上, 前]，和其他「相對於角色」的位置一樣 */ hTurn = turnOf(h["turn"]); h0 = h.f("from", h0); h1 = h.f("to", h1); hBlend = h.f("blend", hBlend); upright = h["upright"].isNum() ? msat(h.f("upright", 0)) : h.boolean("upright", false) ? 1.0f : 0.0f; } }
        if (j.has("bob")) { const Json& b = j["bob"]; bobUp = b.f("up", 0.04f); bobRoll = b.f("roll", 2) * DEG; bobPitch = b.f("pitch", 1.5f) * DEG; bobT = mmax(0.2f, b.f("period", 4)); } j.str("note", ""); return true;
    }
    void link(const std::vector<std::unique_ptr<Actor>>& all) override {
        for (auto& a : all) { if (!base && !on.empty() && a->id == on) base = a.get(); if (!holder && !holdOf.empty() && a->id == holdOf) holder = a.get(); }
        if (!onPath && body.k.size() > 1) for (auto& p : pc) if (p.roll > 0) { trav.assign(1, 0); f32 d = 0; for (int i = 1; i <= (int)(body.k.back().t * 60) + 1; i++) { Key a = body.at((i - 1) / 60.0f), b = body.at(i / 60.0f); d += dot(b.at - a.at, rot(quatOf(a.turn), Vec3(0, 0, -1))); trav.push_back(d); } break; }
        if (W->partial) return; if (!on.empty() && !base) C->note(id, "on 找不到角色「" + on + "」"); if (!holdOf.empty() && !holder) C->note(id, "hold 找不到角色「" + holdOf + "」");
    }
    void leans(std::vector<const Actor*>& o) const override { if (base) o.push_back(base); if (holder) o.push_back(holder); }
    void aim(bool) override { Xf x; if (holder && !holder->where(holdMark, 0, &x)) { C->note(id, "hold 找不到「" + holdOf + "." + holdMark + "」這個點"); holder = nullptr; } }
    Mat34 place(f32 t) const {                                                // 主體在哪裡（不含拿在手上）
        Key k = body.at(t); if (base) k.at.z = -k.at.z; /* 相對別的角色：[右, 高, 前] */ Mat34 m = mtrs(k.at, quatOf(k.turn), k.sc);
        if (bobT > 0 && (bobUp != 0 || bobRoll != 0 || bobPitch != 0)) { f32 w = TAU / bobT; m = m * mtrs(Vec3(0, bobUp * (0.7f * sinf(t * w) + 0.3f * sinf(t * w * 1.73f + 1)), 0), qx(bobPitch * (0.7f * sinf(t * w * 0.83f + 0.6f) + 0.3f * sinf(t * w * 1.9f))) * qz(bobRoll * (0.75f * sinf(t * w * 0.71f + 2) + 0.25f * sinf(t * w * 1.6f)))); }
        if (onPath) { f32 d = path.dist(t); Xf x = path.at(*W, d, 1.0f); if (fly) { Vec3 p = path.line->at(d), f = path.line->at(d + 0.2f) - path.line->at(d - 0.2f); Vec3 g = path.dir(d); x = Xf(p + cross(g, Vec3(0, 1, 0)) * path.side, qlook(g) * qx(atan2f(f.y, mmax(1e-4f, len(xz(f)))))); } m = mtrs(x.p, x.q) * m; }
        if (base) { Xf b = base->root(t); m = mtrs(b.p, b.q) * m; }
        return m;
    }
    // ask：拿著的人那個點在哪裡（eval 的時候對方已經算好了，直接拿；其他時候從骨架算）
    template <class Ask> void state(f32 t, State& s, Ask&& ask) const {
        Mat34& cur = s.cur; cur = place(t); if (holder) { Xf h; f32 k = ease((t - h0) / hBlend + 1) * ease((h1 - t) / hBlend + 1); if (h0 < -1e8f && h1 > 1e8f) k = 1; if (k > 0 && ask(&h)) { if (upright > 0) h.q = slerp(h.q, holder->root(t).q, upright);      /* 傘、杯子、提燈：保持直立，只跟著人轉向 */ Mat34 m = mtrs(h.p, h.q) * mtrs(hAt, quatOf(hTurn), body.at(t).sc); if (k >= 1) cur = m; else for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) cur.m[r][c] = mlerp(cur.m[r][c], m.m[r][c], k); } }
        if (glb) { f32 u = clipFrom + t * clipSpeed, L = clip < 0 ? glb->togetherLen : glb->anim[(size_t)clip].len; if (clipLoop && L > 0) { u = fmodf(u, L); if (u < 0) u += L; } glb->pose(clip, u, s.node); } s.now.clear();
        f32 d = onPath ? path.dist(t) : 0, turn = 0; if (!trav.empty()) { f32 x = mclamp(t * 60, 0.0f, (f32)trav.size() - 1.001f); size_t i = (size_t)x; d = mlerp(trav[i], trav[mmin(i + 1, trav.size() - 1)], x - i); } if (onPath) { Vec3 a = path.dir(d - 0.6f), b = path.dir(d + 1.4f); turn = atan2f(cross(a, b).y, dot(a, b)); }
        for (auto& p : pc) {
            Key k = p.tr.at(t); Mat34 m = mtrs(k.at, quatOf(k.turn), k.sc); if (p.steer != 0) m = m * mtrs(Vec3(), qy(mclamp(turn * p.steer * 1.4f, -0.7f, 0.7f)));
            f32 a = p.spin * DEG * t; if (p.roll > 0) a -= d / p.roll; if (a != 0) m = m * mtrs(Vec3(), qaxis(p.axis, fmodf(a, TAU))); s.now.push_back(p.node >= 0 ? cur * s.node[(size_t)p.node] : (p.up >= 0 ? s.now[(size_t)p.up] : cur) * m);
        }
    }
    void eval(f32 t) override { state(t, st, [&](Xf* h) { return holder->frame(holdMark, h); }); boneW.resize(bones.size()); for (size_t i = 0; i < bones.size(); i++) boneW[i] = st.cur * st.node[(size_t)bones[i].first] * bones[i].second; }
    std::vector<DynPart> parts() const override { if (skinned.mesh.idx.empty()) return {}; DynPart d; d.verts = skinned.mesh.p.size(); d.rest = &skinned.mesh; return {d}; }
    void write(int, SkinOut o) override { skinMesh(skinned, boneW, o); }
    void skinBones(std::vector<Mat34>& M) const override { M = boneW; }
    std::vector<Rigid> rigids() const override { std::vector<Rigid> o; for (auto& p : pc) o.push_back({p.model, p.seed, p.tint, p.mask}); return o; }
    Mat34 rigid(int i) const override { return st.now[(size_t)i]; }
    bool given() const override { return true; }
    bool find(const State& s, const std::string& n, Mat34* m) const { if (n.empty() || n == "body") { *m = s.cur; return true; } for (size_t i = 0; i < pc.size(); i++) if (pc[i].id == n && i < s.now.size()) { *m = s.now[i]; return true; } if (glb) for (size_t i = 0; i < glb->node.size(); i++) if (glb->node[i].name == n && i < s.node.size()) { *m = s.cur * s.node[i]; return true; } return false; }
    bool mark(const std::string& n, Vec3* p) const override { Mat34 m; if (!find(st, n, &m)) return false; *p = m.col(3); return true; }
    bool frame(const std::string& n, Xf* x) const override { Mat34 m; if (!find(st, n, &m)) return false; *x = toXf(m); return true; }
    bool where(const std::string& n, f32 t, Xf* x) const override { State s; state(t, s, [&](Xf* h) { return holder->where(holdMark, t, h); }); Mat34 m; if (!find(s, n, &m)) return false; *x = toXf(m); return true; }
    Xf root(f32 t) const override { if (!holder || t < h0 || t > h1) return toXf(place(t)); Xf x; where("", t, &x); return Xf(x.p, holder->root(t).q); }      // 拿在手上：位置是東西自己，方向跟著人
};
ActorReg r1("prop", []() -> std::unique_ptr<Actor> { return std::make_unique<PropActor>(); }, "整塊會動的物件：model、at、turn、scale、keys [{ t, at, turn, scale }]、ease；或 path＋speed（fly 可離地）；parts：輪子（roll 半徑、steer）、風扇（spin 度／秒）、門（keys），各自可寫 id、on、axis；hold「角色.hand.R」拿在手上（{ of, at, turn, upright, from, to }）；on 放在別的角色上；bob 隨波晃動；glb「檔案.glb」＋clip 播放 Blender 做的動畫（物件動畫或骨架動畫）");
}  // namespace
}  // namespace i2m
