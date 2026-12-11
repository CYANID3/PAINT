#include "engine.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "stb_image.h"
#include "stb_image_write.h"

const char* kBlendNames[B_COUNT] = {"Обычный", "Умножение", "Экран", "Перекрытие", "Мягкий свет",
                                    "Осветление основы", "Затемнение основы", "Яркость"};

static const size_t kUndoBudget = size_t(1536) * 1024 * 1024;  // 1.5 ГБ на историю

// ---------------------------------------------------------------- шейдеры
static const char* QUAD_VS = R"(#version 330 core
layout(location=0) in vec2 aP; out vec2 vUV;
void main(){ vUV=aP; gl_Position=vec4(aP*2.0-1.0,0.0,1.0); })";

static const char* COPY_FS = R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uSrc;
void main(){ o=texture(uSrc,vUV); })";

static const char* COMMIT_FS = R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uStroke; uniform float uOp;
void main(){ o=texture(uStroke,vUV)*uOp; })";

static const char* LAYER_FS = R"(#version 330 core
in vec2 vUV; out vec4 o;
uniform sampler2D uBack, uLayer, uStroke;
uniform int uHasBack, uUseStroke, uErase, uMode;
uniform float uSOp, uLOp;
float lum(vec3 c){ return dot(c, vec3(0.3,0.59,0.11)); }
vec3 clipC(vec3 c){ float l=lum(c); float n=min(min(c.r,c.g),c.b); float x=max(max(c.r,c.g),c.b);
  if(n<0.0) c=l+(c-l)*l/max(l-n,1e-5); if(x>1.0) c=l+(c-l)*(1.0-l)/max(x-l,1e-5); return c; }
vec3 setLum(vec3 c,float l){ return clipC(c+(l-lum(c))); }
vec3 softL(vec3 b, vec3 s){ vec3 d=mix(sqrt(b), ((16.0*b-12.0)*b+4.0)*b, step(b,vec3(0.25)));
  return mix(b+(2.0*s-1.0)*(d-b), b-(1.0-2.0*s)*b*(1.0-b), step(s,vec3(0.5))); }
void main(){
  vec4 L=texture(uLayer,vUV);
  if(uUseStroke==1){ vec4 S=texture(uStroke,vUV)*uSOp; L = (uErase==1) ? L*(1.0-S.a) : S+L*(1.0-S.a); }
  L*=uLOp;
  vec4 B = (uHasBack==1) ? texture(uBack,vUV) : vec4(0.0);
  vec3 cb = B.a>0.0 ? B.rgb/B.a : vec3(0.0);
  vec3 cs = L.a>0.0 ? L.rgb/L.a : vec3(0.0);
  vec3 m;
  if(uMode==0) m=cs;
  else if(uMode==1) m=cb*cs;
  else if(uMode==2) m=cb+cs-cb*cs;
  else if(uMode==3) m=mix(1.0-2.0*(1.0-cb)*(1.0-cs), 2.0*cb*cs, step(cb,vec3(0.5)));
  else if(uMode==4) m=softL(cb,cs);
  else if(uMode==5){ m=min(vec3(1.0), cb/max(1.0-cs,vec3(1e-5))); m=mix(m, vec3(0.0), step(cb,vec3(0.0))); }
  else if(uMode==6){ m=1.0-min(vec3(1.0),(1.0-cb)/max(cs,vec3(1e-5))); m=mix(m, vec3(1.0), step(vec3(1.0),cb)); }
  else m=setLum(cb,lum(cs));
  m=clamp(m,0.0,1.0);
  o=vec4((1.0-B.a)*L.rgb + L.a*B.a*m + (1.0-L.a)*B.rgb, L.a + B.a*(1.0-L.a));
})";

static const char* THUMB_FS = R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uSrc; uniform vec2 uStep;
void main(){ vec4 acc=vec4(0.0); for(int i=0;i<6;i++) for(int j=0;j<6;j++){ vec2 q=(vec2(i,j)+0.5)/6.0-0.5; acc+=texture(uSrc, vUV+q*uStep); } o=acc/36.0; })";

static const char* DAB_VS = R"(#version 330 core
layout(location=0) in vec2 aP; layout(location=1) in vec4 aD; layout(location=2) in float aR;
uniform vec2 uSize; out vec2 vC; flat out float vA;
void main(){ vC=aP*2.0-1.0; float c=cos(aR), s=sin(aR);
  vec2 o=vec2(vC.x*c-vC.y*s, vC.x*s+vC.y*c);
  vec2 p=aD.xy+o*aD.z*0.5; vA=aD.w; gl_Position=vec4(p/uSize*2.0-1.0,0.0,1.0); })";

static const char* DAB_FS = R"(#version 330 core
in vec2 vC; flat in float vA; out vec4 o;
uniform vec3 uCol; uniform float uHard; uniform int uTip, uKeep; uniform sampler2D uTipTex, uTipCol;
void main(){
  float a;
  if(uTip==1 && uKeep==1){ o=texture(uTipCol, vC*0.5+0.5)*vA; return; }
  if(uTip==1){ a=texture(uTipTex, vC*0.5+0.5).a; }
  else { float d=length(vC); float fw=max(fwidth(d)*1.2, 0.0001); float e=min(uHard, 1.0-fw); a=1.0-smoothstep(e,1.0,d); }
  a*=vA; o=vec4(uCol*a,a);
})";

static const char* VIEW_VS = R"(#version 330 core
layout(location=0) in vec2 aP; uniform mat3 uM; uniform vec2 uDoc; uniform float uMargin; out vec2 vD;
void main(){ vD=mix(vec2(-uMargin), uDoc+vec2(uMargin), aP); vec3 s=uM*vec3(vD,1.0); gl_Position=vec4(s.xy,0.0,1.0); })";

static const char* VIEW_FS = R"(#version 330 core
in vec2 vD; out vec4 o; uniform sampler2D uComp; uniform vec2 uDoc; uniform float uZoom; uniform int uDark;
void main(){
  vec2 q=max(max(-vD, vD-uDoc), vec2(0.0));
  if(q.x>0.0 || q.y>0.0){
    vec2 sd=vD-vec2(0.0,5.0/uZoom); vec2 q2=max(max(-sd, sd-uDoc), vec2(0.0));
    float d=length(q2)*uZoom; float a=(uDark==1?0.55:0.20)*(1.0-smoothstep(0.0,24.0,d));
    o=vec4(0.0,0.0,0.0,a); return;
  }
  vec4 c;
  if(uZoom>=1.0) c=texture(uComp, vD/uDoc);
  else { // уменьшение без мип-карт: усредняем след пикселя экрана
    float fp=1.0/uZoom; int n=int(clamp(ceil(fp*0.5),1.0,6.0)); vec4 acc=vec4(0.0);
    for(int i=0;i<n;i++) for(int j=0;j<n;j++){ vec2 o=(vec2(i,j)+0.5)/float(n)-0.5; acc+=texture(uComp,(vD+o*fp)/uDoc); }
    c=acc/float(n*n);
  }
  vec2 cell=floor(vD*uZoom/8.0); float k=mod(cell.x+cell.y,2.0);
  vec3 chk=mix(vec3(1.0), vec3(0.89), k);
  o=vec4(c.rgb+chk*(1.0-c.a), 1.0);
})";

// ---------------------------------------------------------------- GL утилиты
GLuint makeProgram(const char* vs, const char* fs) {
    auto sh = [](GLenum t, const char* src) {
        GLuint s = glCreateShader(t);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[2048]; glGetShaderInfoLog(s, 2048, nullptr, log); SDL_Log("Шейдер: %s", log); }
        return s;
    };
    GLuint v = sh(GL_VERTEX_SHADER, vs), f = sh(GL_FRAGMENT_SHADER, fs), p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; glGetProgramInfoLog(p, 2048, nullptr, log); SDL_Log("Программа: %s", log); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

Tex makeTex(int w, int h, bool mip, const void* rgba) {
    Tex t; t.w = w; t.h = h; t.mip = mip;
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) SDL_Log("FBO не готов (%dx%d)", w, h);
    if (!rgba) { glDisable(GL_SCISSOR_TEST); glViewport(0, 0, w, h); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
    if (mip) { glBindTexture(GL_TEXTURE_2D, t.tex); glGenerateMipmap(GL_TEXTURE_2D); }
    return t;
}

void freeTex(Tex& t) {
    if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
    if (t.tex) glDeleteTextures(1, &t.tex);
    t = Tex{};
}

static void target(const Tex& t) { glBindFramebuffer(GL_FRAMEBUFFER, t.fbo); glViewport(0, 0, t.w, t.h); }
static void remip(const Tex& t) { if (t.mip) { glBindTexture(GL_TEXTURE_2D, t.tex); glGenerateMipmap(GL_TEXTURE_2D); } }
static void bindTex(int unit, GLuint tex) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, tex); }
static void scissor(const Rect& r) { glEnable(GL_SCISSOR_TEST); glScissor(r.x0, r.y0, r.w(), r.h()); }

size_t UndoE::bytes() const {
    size_t n = b.size() + a.size() + sizeof(UndoE);
    for (auto& i : items) n += i.bytes();
    if (L && (t == ADD || t == DEL)) n += size_t(L->t.w) * L->t.h * 4;
    return n;
}

// ---------------------------------------------------------------- холст
bool Canvas::init() {
    progCopy = makeProgram(QUAD_VS, COPY_FS);
    progCommit = makeProgram(QUAD_VS, COMMIT_FS);
    progLayer = makeProgram(QUAD_VS, LAYER_FS);
    progDab = makeProgram(DAB_VS, DAB_FS);
    progView = makeProgram(VIEW_VS, VIEW_FS);
    progThumb = makeProgram(QUAD_VS, THUMB_FS);
    const float q[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    glGenBuffers(1, &vboQuad);
    glBindBuffer(GL_ARRAY_BUFFER, vboQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    glGenVertexArrays(1, &vaoQuad);
    glBindVertexArray(vaoQuad);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, nullptr);
    glGenBuffers(1, &vboDab);
    glGenVertexArrays(1, &vaoDab);
    glBindVertexArray(vaoDab);
    glBindBuffer(GL_ARRAY_BUFFER, vboQuad);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, vboDab);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, 0, sizeof(Dab), nullptr);
    glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, 0, sizeof(Dab), (const void*)(4 * sizeof(float)));
    glVertexAttribDivisor(2, 1);
    glBindVertexArray(0);
    GLint mt = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt);
    maxTex = std::min(mt > 0 ? mt : 4096, 10000);
    return progLayer && progDab && progView;
}

static void freeHist(std::vector<UndoE>& v) {
    for (auto& e : v) { if (e.L) { freeTex(e.L->t); freeTex(e.L->thumb); } freeHist(e.items); }
}

void Canvas::freeAll() {
    for (auto& L : layers) { freeTex(L->t); freeTex(L->thumb); }
    freeHist(hist); freeHist(redoS);
    layers.clear();
    hist.clear(); redoS.clear();
    freeTex(stroke); freeTex(below); freeTex(comp); freeTex(scratch[0]); freeTex(scratch[1]);
}

LayerP Canvas::makeLayer(const std::string& name, bool white) {
    auto L = std::make_shared<Layer>();
    L->id = ++uid; L->name = name;
    L->t = makeTex(w, h, false);
    L->thumb = makeTex(kThumbW, kThumbH, false);
    thumbsDirty = true;
    if (white) { target(L->t); glDisable(GL_SCISSOR_TEST); glClearColor(1, 1, 1, 1); glClear(GL_COLOR_BUFFER_BIT); }
    return L;
}

void Canvas::newDoc(int nw, int nh, bool whiteBg) {
    if (drawing) cancelStroke();
    freeAll();
    w = std::clamp(nw, 16, maxTex); h = std::clamp(nh, 16, maxTex);
    stroke = makeTex(w, h, false); below = makeTex(w, h, false); comp = makeTex(w, h, false);
    scratch[0] = makeTex(w, h, false); scratch[1] = makeTex(w, h, false);
    uid = 0; layerN = 1;
    layers.push_back(makeLayer("Фон", whiteBg));
    layers.push_back(makeLayer("Слой 1"));
    ai = 1; fullDirty = true; modified = false;
}

// ---------------------------------------------------------------- кисть
void Canvas::dab(float x, float y, float pr) {
    float s = std::max(.5f, sb.size * (sb.ps ? std::max(.04f, pr) : 1.f));
    float a = std::clamp(sb.flow * (sb.po ? pr : 1.f), 0.f, 1.f);
    if (a <= 0) return;
    if (s < 1.5f) { a *= s / 1.5f; s = 1.5f; }
    const float D2R = 3.14159265f / 180.f;
    float rot = sb.angle * D2R + (sb.follow ? dir : 0.f) + (sb.jitter > 0 ? (rnd() * 2 - 1) * sb.jitter * 3.14159265f : 0.f);
    if (sb.scatter > 0) {
        float ang = rnd() * 6.2831853f, rad = std::sqrt(rnd()) * sb.scatter * s;
        x += std::cos(ang) * rad; y += std::sin(ang) * rad;
    }
    pending.push_back({x, y, s, a, rot});
    float r = s * .7072f + 2;   // с запасом на поворот квадрата
    box.add(x - r, y - r, x + r, y + r);
    dirty.add(x - r, y - r, x + r, y + r);
}

void Canvas::seg(Pt to) {
    float dx = to.x - last.x, dy = to.y - last.y, d = std::hypot(dx, dy);
    if (d < 1e-4f) { last = to; return; }
    if (sb.single) { last = to; return; }
    dir = std::atan2(dy, dx);
    Pt a = last;
    float pos = 0;
    for (int guard = 0; guard < 100000; ++guard) {
        float pr = a.p + (to.p - a.p) * (pos / d);
        float step = std::max(.3f, sb.size * (sb.ps ? std::max(.04f, pr) : 1.f) * sb.sp);
        float need = step - acc;
        if (pos + need > d) { acc += d - pos; break; }
        pos += need; acc = 0;
        float f = pos / d;
        dab(a.x + dx * f, a.y + dy * f, a.p + (to.p - a.p) * f);
    }
    last = to;
}

void Canvas::beginStroke(const Brush& b, Pt p, const float col[3], TipTex tipTex) {
    if (drawing || layers.empty() || !active().vis) return;
    sb = b; serase = b.erase; stip = tipTex;
    std::memcpy(scol, col, sizeof scol);
    last = sm = raw = p; acc = 0; box = FRect{}; dir = 0;
    target(stroke); glDisable(GL_SCISSOR_TEST); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    drawing = true;
    dab(p.x, p.y, p.p);
}

void Canvas::moveStroke(Pt r) {
    if (!drawing) return;
    raw = r;
    if (sb.stab > 0) {
        float k = 1.f / (1.f + sb.stab * 1.4f);
        sm = {sm.x + (r.x - sm.x) * k, sm.y + (r.y - sm.y) * k, sm.p + (r.p - sm.p) * std::min(1.f, k * 2)};
    } else sm = r;
    seg(sm);
}

void Canvas::flushDabs() {
    if (pending.empty()) return;
    target(stroke);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progDab);
    glUniform2f(glGetUniformLocation(progDab, "uSize"), (float)w, (float)h);
    glUniform3f(glGetUniformLocation(progDab, "uCol"), scol[0], scol[1], scol[2]);
    glUniform1f(glGetUniformLocation(progDab, "uHard"), std::clamp(sb.hard, 0.f, .99f));
    glUniform1i(glGetUniformLocation(progDab, "uTip"), stip.mask ? 1 : 0);
    glUniform1i(glGetUniformLocation(progDab, "uKeep"), (sb.keep && stip.color && !serase) ? 1 : 0);
    glUniform1i(glGetUniformLocation(progDab, "uTipTex"), 0);
    glUniform1i(glGetUniformLocation(progDab, "uTipCol"), 1);
    bindTex(0, stip.mask);
    bindTex(1, stip.color);
    glBindVertexArray(vaoDab);
    glBindBuffer(GL_ARRAY_BUFFER, vboDab);
    glBufferData(GL_ARRAY_BUFFER, pending.size() * sizeof(Dab), pending.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)pending.size());
    glDisable(GL_BLEND);
    pending.clear();
}

Rect Canvas::clampR(const FRect& f) const {
    if (!f.set) return {};
    Rect r{(int)std::floor(f.x0), (int)std::floor(f.y0), (int)std::ceil(f.x1), (int)std::ceil(f.y1)};
    r.x0 = std::clamp(r.x0, 0, w); r.x1 = std::clamp(r.x1, 0, w);
    r.y0 = std::clamp(r.y0, 0, h); r.y1 = std::clamp(r.y1, 0, h);
    return r;
}

void Canvas::endStroke() {
    if (!drawing) return;
    if (sb.stab > 0) seg(raw);
    flushDabs();
    drawing = false;
    Rect r = clampR(box);
    if (r.empty()) return;
    Layer& L = active();
    UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = r;
    e.b = read(L.t, r);
    target(L.t);
    scissor(r);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    if (serase) glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
    else glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progCommit);
    glUniform1i(glGetUniformLocation(progCommit, "uStroke"), 0);
    glUniform1f(glGetUniformLocation(progCommit, "uOp"), sb.op);
    bindTex(0, stroke.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    remip(L.t);
    e.a = read(L.t, r);
    push(std::move(e));
    dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
    modified = true;
}

void Canvas::cancelStroke() {
    if (!drawing) return;
    pending.clear(); drawing = false;
    if (box.set) dirty.add(box.x0, box.y0, box.x1, box.y1);
}

// ---------------------------------------------------------------- композит
void Canvas::copyPass(const Tex& src, Tex& dst) {
    target(dst);
    glUseProgram(progCopy);
    glUniform1i(glGetUniformLocation(progCopy, "uSrc"), 0);
    bindTex(0, src.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Canvas::layerPass(const Tex* back, const Layer& L, Tex& dst, bool withStroke) {
    target(dst);
    glUseProgram(progLayer);
    glUniform1i(glGetUniformLocation(progLayer, "uBack"), 0);
    glUniform1i(glGetUniformLocation(progLayer, "uLayer"), 1);
    glUniform1i(glGetUniformLocation(progLayer, "uStroke"), 2);
    glUniform1i(glGetUniformLocation(progLayer, "uHasBack"), back ? 1 : 0);
    glUniform1i(glGetUniformLocation(progLayer, "uUseStroke"), withStroke ? 1 : 0);
    glUniform1i(glGetUniformLocation(progLayer, "uErase"), serase ? 1 : 0);
    glUniform1i(glGetUniformLocation(progLayer, "uMode"), L.blend);
    glUniform1f(glGetUniformLocation(progLayer, "uSOp"), sb.op);
    glUniform1f(glGetUniformLocation(progLayer, "uLOp"), L.vis ? L.op : 0.f);
    bindTex(0, back ? back->tex : 0);
    bindTex(1, L.t.tex);
    bindTex(2, stroke.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Canvas::compose(int lo, int hi, Tex& dst, const Rect& r) {
    std::vector<int> list;
    for (int i = lo; i < hi; ++i) if (layers[i]->vis) list.push_back(i);
    scissor(r);
    if (list.empty()) { target(dst); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
    const Tex* src = nullptr;
    for (size_t k = 0; k < list.size(); ++k) {
        Tex& out = (k + 1 == list.size()) ? dst : scratch[k & 1];
        layerPass(src, *layers[list[k]], out, false);
        src = &out;
    }
    glDisable(GL_SCISSOR_TEST);
}

void Canvas::composeTop(const Rect& r) {
    std::vector<int> list;
    for (int i = ai; i < (int)layers.size(); ++i) if (layers[i]->vis) list.push_back(i);
    scissor(r);
    if (list.empty()) copyPass(below, comp);
    const Tex* src = &below;
    for (size_t k = 0; k < list.size(); ++k) {
        Tex& out = (k + 1 == list.size()) ? comp : scratch[k & 1];
        layerPass(src, *layers[list[k]], out, drawing && list[k] == ai);
        src = &out;
    }
    glDisable(GL_SCISSOR_TEST);
}

void Canvas::update() {
    if (layers.empty()) return;
    flushDabs();
    glDisable(GL_BLEND);
    bool changed = false;
    if (fullDirty) {
        Rect all{0, 0, w, h};
        compose(0, ai, below, all);
        composeTop(all);
        fullDirty = false; changed = true;
    } else if (dirty.set) {
        Rect r = clampR(dirty);
        if (!r.empty()) { composeTop(r); changed = true; }
    }
    dirty = FRect{};
    if (changed && !drawing) thumbsDirty = true;
    if (thumbsDirty && !drawing) {
        thumbsDirty = false;
        glUseProgram(progThumb);
        glUniform1i(glGetUniformLocation(progThumb, "uSrc"), 0);
        glUniform2f(glGetUniformLocation(progThumb, "uStep"), 1.f / kThumbW, 1.f / kThumbH);
        glBindVertexArray(vaoQuad);
        for (auto& L : layers) { target(L->thumb); bindTex(0, L->t.tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Canvas::drawView(const float m[9], int fbw, int fbh, float zoom, bool dark) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbw, fbh);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progView);
    glUniformMatrix3fv(glGetUniformLocation(progView, "uM"), 1, 1, m);
    glUniform2f(glGetUniformLocation(progView, "uDoc"), (float)w, (float)h);
    glUniform1f(glGetUniformLocation(progView, "uMargin"), 40.f / zoom);
    glUniform1f(glGetUniformLocation(progView, "uZoom"), zoom);
    glUniform1i(glGetUniformLocation(progView, "uDark"), dark ? 1 : 0);
    glUniform1i(glGetUniformLocation(progView, "uComp"), 0);
    bindTex(0, comp.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, zoom >= 2.f ? GL_NEAREST : GL_LINEAR);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
}

bool Canvas::pick(float x, float y, float rgb[3]) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    if (ix < 0 || iy < 0 || ix >= w || iy >= h) return false;
    update();
    auto px = read(comp, Rect{ix, iy, ix + 1, iy + 1});
    if (px[3] == 0) return false;
    for (int i = 0; i < 3; ++i) rgb[i] = std::min(1.f, px[i] / (float)px[3]);
    return true;
}

// ---------------------------------------------------------------- заливка
long Canvas::fill(float fx, float fy, const float rgb[3], float tol, bool all, int grow, float opacity) {
    int sx = (int)std::floor(fx), sy = (int)std::floor(fy);
    if (sx < 0 || sy < 0 || sx >= w || sy >= h || drawing) return 0;
    Layer& L = active();
    if (!L.vis) return 0;
    update();
    Rect full{0, 0, w, h};
    std::vector<uint8_t> src = read(all ? comp : L.t, full);
    const size_t N = size_t(w) * h;
    auto px = [&](size_t i) { return &src[i * 4]; };
    const uint8_t* seed = px(size_t(sy) * w + sx);
    uint8_t s0 = seed[0], s1 = seed[1], s2 = seed[2], s3 = seed[3];
    int lim = (int)std::lround(std::clamp(tol, 0.f, 1.f) * 255);
    auto same = [&](size_t i) {
        const uint8_t* p = px(i);
        return std::abs(p[0] - s0) <= lim && std::abs(p[1] - s1) <= lim && std::abs(p[2] - s2) <= lim && std::abs(p[3] - s3) <= lim;
    };
    std::vector<uint8_t> mask(N, 0);
    std::vector<std::pair<int, int>> st;
    st.push_back({sx, sy});
    int x0 = sx, x1 = sx, y0 = sy, y1 = sy;
    long count = 0;
    while (!st.empty()) {   // построчная заливка
        auto [x, y] = st.back(); st.pop_back();
        size_t row = size_t(y) * w;
        if (mask[row + x] || !same(row + x)) continue;
        int l = x, r = x;
        while (l > 0 && !mask[row + l - 1] && same(row + l - 1)) --l;
        while (r < w - 1 && !mask[row + r + 1] && same(row + r + 1)) ++r;
        for (int i = l; i <= r; ++i) mask[row + i] = 1;
        count += r - l + 1;
        x0 = std::min(x0, l); x1 = std::max(x1, r); y0 = std::min(y0, y); y1 = std::max(y1, y);
        for (int dy : {-1, 1}) {
            int ny = y + dy;
            if (ny < 0 || ny >= h) continue;
            size_t nrow = size_t(ny) * w;
            bool in = false;
            for (int i = l; i <= r; ++i) {
                bool ok = !mask[nrow + i] && same(nrow + i);
                if (ok && !in) st.push_back({i, ny});
                in = ok;
            }
        }
    }
    if (!count) return 0;
    for (int g = 0; g < grow; ++g) {   // расширяем край, чтобы не было светлой каймы у сглаженных линий
        std::vector<uint8_t> m2 = mask;
        int gx0 = std::max(0, x0 - 1), gx1 = std::min(w - 1, x1 + 1), gy0 = std::max(0, y0 - 1), gy1 = std::min(h - 1, y1 + 1);
        for (int y = gy0; y <= gy1; ++y) for (int x = gx0; x <= gx1; ++x) {
            if (mask[size_t(y) * w + x]) continue;
            bool nb = (x > 0 && mask[size_t(y) * w + x - 1]) || (x < w - 1 && mask[size_t(y) * w + x + 1]) ||
                      (y > 0 && mask[size_t(y - 1) * w + x]) || (y < h - 1 && mask[size_t(y + 1) * w + x]);
            if (nb) m2[size_t(y) * w + x] = 1;
        }
        mask.swap(m2);
        x0 = gx0; x1 = gx1; y0 = gy0; y1 = gy1;
    }
    Rect r{x0, y0, x1 + 1, y1 + 1};
    UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = r;
    e.b = read(L.t, r);
    std::vector<uint8_t> out = e.b;
    float a = std::clamp(opacity, 0.f, 1.f);
    float cp[4] = {rgb[0] * a * 255, rgb[1] * a * 255, rgb[2] * a * 255, a * 255};
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        if (!mask[size_t(y) * w + x]) continue;
        uint8_t* d = &out[(size_t(y - y0) * r.w() + (x - x0)) * 4];
        for (int k = 0; k < 4; ++k) d[k] = (uint8_t)std::lround(cp[k] + d[k] * (1 - a));   // «поверх» с учётом прозрачности
    }
    write(L.t, r, out);
    e.a = std::move(out);
    push(std::move(e));
    dirty.add((float)x0, (float)y0, (float)x1 + 1, (float)y1 + 1);
    thumbsDirty = true;
    modified = true;
    return count;
}

// ---------------------------------------------------------------- пиксели
std::vector<uint8_t> Canvas::read(const Tex& t, const Rect& r) {
    std::vector<uint8_t> px(size_t(r.w()) * r.h() * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(r.x0, r.y0, r.w(), r.h(), GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return px;
}

void Canvas::write(Tex& t, const Rect& r, const std::vector<uint8_t>& px) {
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, r.x0, r.y0, r.w(), r.h(), GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    remip(t);
}

static void premul(std::vector<uint8_t>& p) {
    for (size_t i = 0; i < p.size(); i += 4) { unsigned a = p[i + 3]; for (int k = 0; k < 3; ++k) p[i + k] = (uint8_t)((p[i + k] * a + 127) / 255); }
}
static void unpremul(std::vector<uint8_t>& p) {
    for (size_t i = 0; i < p.size(); i += 4) { unsigned a = p[i + 3]; if (a && a < 255) for (int k = 0; k < 3; ++k) p[i + k] = (uint8_t)std::min(255u, (p[i + k] * 255 + a / 2) / a); }
}

// ---------------------------------------------------------------- история
void Canvas::push(UndoE&& e) {
    hist.push_back(std::move(e));
    for (auto& r : redoS) {   // отменённое добавление слоя больше не вернуть
        std::vector<UndoE*> st{&r};
        while (!st.empty()) { UndoE* x = st.back(); st.pop_back();
            if (x->t == UndoE::ADD && x->L && std::find(layers.begin(), layers.end(), x->L) == layers.end() && x->L.use_count() == 1) { freeTex(x->L->t); freeTex(x->L->thumb); }
            for (auto& i : x->items) st.push_back(&i); }
    }
    redoS.clear();
    size_t total = 0;
    for (auto& x : hist) total += x.bytes();
    while (hist.size() > 1 && total > kUndoBudget) {
        total -= hist.front().bytes();
        std::vector<UndoE> gone; gone.push_back(std::move(hist.front()));
        hist.erase(hist.begin());
        // удалённый из истории слой больше не вернётся (если его нет на холсте)
        std::vector<UndoE*> st{&gone[0]};
        while (!st.empty()) { UndoE* x = st.back(); st.pop_back();
            if (x->t == UndoE::DEL && x->L && std::find(layers.begin(), layers.end(), x->L) == layers.end() && x->L.use_count() == 1) { freeTex(x->L->t); freeTex(x->L->thumb); }
            for (auto& i : x->items) st.push_back(&i); }
    }
}

LayerP Canvas::byId(int id) { for (auto& L : layers) if (L->id == id) return L; return nullptr; }
void Canvas::insLayer(LayerP L, int i) { i = std::clamp(i, 0, (int)layers.size()); layers.insert(layers.begin() + i, L); ai = i; }
void Canvas::rmLayer(const LayerP& L) {
    auto it = std::find(layers.begin(), layers.end(), L);
    if (it == layers.end()) return;
    int i = int(it - layers.begin());
    layers.erase(it);
    ai = std::clamp(i - 1, 0, (int)layers.size() - 1);
}

void Canvas::apply(const UndoE& e, bool u) {
    switch (e.t) {
    case UndoE::PX: { auto L = byId(e.id); if (L) { write(L->t, e.r, u ? e.b : e.a); } break; }
    case UndoE::ADD: if (u) rmLayer(e.L); else insLayer(e.L, e.i); break;
    case UndoE::DEL: if (u) insLayer(e.L, e.i); else rmLayer(e.L); break;
    case UndoE::MOVE: {
        int a = u ? e.to : e.from, b = u ? e.from : e.to;
        auto L = layers[a]; layers.erase(layers.begin() + a); layers.insert(layers.begin() + b, L); ai = b; break;
    }
    case UndoE::GROUP:
        if (u) for (auto it = e.items.rbegin(); it != e.items.rend(); ++it) apply(*it, true);
        else for (auto& x : e.items) apply(x, false);
        break;
    }
}

void Canvas::undo() { if (drawing || hist.empty()) return; UndoE e = std::move(hist.back()); hist.pop_back(); apply(e, true); redoS.push_back(std::move(e)); touched(); }
void Canvas::redo() { if (drawing || redoS.empty()) return; UndoE e = std::move(redoS.back()); redoS.pop_back(); apply(e, false); hist.push_back(std::move(e)); touched(); }

// ---------------------------------------------------------------- слои
void Canvas::addLayer(LayerP L) {
    if (!L) L = makeLayer("Слой " + std::to_string(++layerN));
    int i = ai + 1;
    insLayer(L, i);
    UndoE e; e.t = UndoE::ADD; e.L = L; e.i = i; push(std::move(e));
    touched();
}

void Canvas::duplicateLayer() {
    Layer& s = active();
    auto L = makeLayer(s.name + " копия");
    copyPass(s.t, L->t); remip(L->t);
    L->op = s.op; L->blend = s.blend; L->vis = s.vis;
    addLayer(L);
}

void Canvas::deleteLayer() {
    if (layers.size() < 2) return;
    auto L = layers[ai]; int i = ai;
    rmLayer(L);
    UndoE e; e.t = UndoE::DEL; e.L = L; e.i = i; push(std::move(e));
    touched();
}

void Canvas::moveLayer(int d) {
    int from = ai, to = ai + d;
    if (to < 0 || to >= (int)layers.size()) return;
    UndoE e; e.t = UndoE::MOVE; e.from = from; e.to = to;
    apply(e, false); push(std::move(e));
    touched();
}

void Canvas::mergeDown() {
    if (ai < 1) return;
    int i = ai;
    auto U = layers[i], D = layers[i - 1];
    Rect all{0, 0, w, h};
    UndoE px; px.t = UndoE::PX; px.id = D->id; px.r = all; px.b = read(D->t, all);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    bool sd = drawing; drawing = false;
    layerPass(&D->t, *U, scratch[0], false);
    drawing = sd;
    copyPass(scratch[0], D->t); remip(D->t);
    px.a = read(D->t, all);
    rmLayer(U); ai = i - 1;
    UndoE del; del.t = UndoE::DEL; del.L = U; del.i = i;
    UndoE g; g.t = UndoE::GROUP; g.items.push_back(std::move(px)); g.items.push_back(std::move(del));
    push(std::move(g));
    touched();
}

void Canvas::clearLayer() {
    Layer& L = active();
    Rect all{0, 0, w, h};
    UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = all; e.b = read(L.t, all);
    target(L.t); glDisable(GL_SCISSOR_TEST); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); remip(L.t);
    e.a.assign(e.b.size(), 0);
    push(std::move(e));
    touched();
}

// ---------------------------------------------------------------- файлы
std::vector<uint8_t> Canvas::exportRGBA() {
    update();
    auto px = read(comp, Rect{0, 0, w, h});
    unpremul(px);
    return px;
}

static void toVec(void* ctx, void* data, int size) {
    auto* v = (std::vector<uint8_t>*)ctx;
    v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
}

// ---------------------------------------------------------------- экспорт
static void flatten(std::vector<uint8_t>& px) {   // подложить белый фон
    for (size_t i = 0; i < px.size(); i += 4) {
        unsigned a = px[i + 3];
        for (int k = 0; k < 3; ++k) px[i + k] = (uint8_t)((px[i + k] * a + 255 * (255 - a) + 127) / 255);
        px[i + 3] = 255;
    }
}

// PSD: заголовок, слои снизу вверх (без сжатия), имена в Юникоде, общий слой.
struct BE {
    std::vector<uint8_t> v;
    void u8(uint8_t x) { v.push_back(x); }
    void u16(uint16_t x) { u8(x >> 8); u8(x & 255); }
    void u32(uint32_t x) { u16(x >> 16); u16(x & 0xFFFF); }
    void str(const char* s, size_t n) { v.insert(v.end(), s, s + n); }
    void at32(size_t pos, uint32_t x) { v[pos] = x >> 24; v[pos + 1] = (x >> 16) & 255; v[pos + 2] = (x >> 8) & 255; v[pos + 3] = x & 255; }
};

static std::u16string utf16(const std::string& s) {
    std::u16string o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else { cp = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 63);
        i += n;
        if (cp < 0x10000) o.push_back((char16_t)cp);
        else { cp -= 0x10000; o.push_back((char16_t)(0xD800 + (cp >> 10))); o.push_back((char16_t)(0xDC00 + (cp & 1023))); }
    }
    return o;
}

static bool writePSD(const std::string& path, int w, int h, const std::vector<std::vector<uint8_t>>& px, const std::vector<LayerP>& layers,
                     const std::vector<uint8_t>& merged) {
    static const char* keys[B_COUNT] = {"norm", "mul ", "scrn", "over", "sLit", "div ", "idiv", "lum "};
    const size_t plane = size_t(w) * h;
    BE o;
    o.str("8BPS", 4); o.u16(1); for (int i = 0; i < 6; ++i) o.u8(0);
    o.u16(4); o.u32(h); o.u32(w); o.u16(8); o.u16(3);
    o.u32(0);   // палитра
    o.u32(0);   // ресурсы
    size_t lmPos = o.v.size(); o.u32(0);   // длина секции слоёв и масок
    size_t liPos = o.v.size(); o.u32(0);   // длина информации о слоях
    o.u16((uint16_t)layers.size());
    for (size_t li = 0; li < layers.size(); ++li) {
        const Layer& L = *layers[li];
        o.u32(0); o.u32(0); o.u32(h); o.u32(w);
        o.u16(4);
        const int16_t ids[4] = {-1, 0, 1, 2};
        for (int16_t id : ids) { o.u16((uint16_t)id); o.u32((uint32_t)(2 + plane)); }
        o.str("8BIM", 4); o.str(keys[std::clamp(L.blend, 0, B_COUNT - 1)], 4);
        o.u8((uint8_t)std::lround(L.op * 255)); o.u8(0); o.u8(L.vis ? 0 : 2); o.u8(0);
        size_t exPos = o.v.size(); o.u32(0);
        o.u32(0); o.u32(0);   // маска, диапазоны наложения
        std::string ascii;
        for (unsigned char ch : L.name) if (ch < 128) ascii += (char)ch;
        if (ascii.empty()) ascii = "Layer " + std::to_string(li + 1);
        if (ascii.size() > 255) ascii.resize(255);
        o.u8((uint8_t)ascii.size()); o.str(ascii.data(), ascii.size());
        while ((ascii.size() + 1) % 4) { o.u8(0); ascii.push_back(0); }
        std::u16string u = utf16(L.name);
        o.str("8BIM", 4); o.str("luni", 4);
        uint32_t ulen = 4 + 2 * (uint32_t)u.size(); uint32_t upad = (4 - ulen % 4) % 4;
        o.u32(ulen + upad); o.u32((uint32_t)u.size()); for (char16_t ch : u) o.u16(ch); for (uint32_t i = 0; i < upad; ++i) o.u8(0);
        o.at32(exPos, (uint32_t)(o.v.size() - exPos - 4));
    }
    for (size_t li = 0; li < layers.size(); ++li) {
        const auto& p = px[li];
        const int order[4] = {3, 0, 1, 2};
        for (int ch : order) { o.u16(0); for (size_t i = 0; i < plane; ++i) o.u8(p[i * 4 + ch]); }
    }
    if ((o.v.size() - liPos - 4) % 2) o.u8(0);
    o.at32(liPos, (uint32_t)(o.v.size() - liPos - 4));
    o.u32(0);   // глобальная маска
    o.at32(lmPos, (uint32_t)(o.v.size() - lmPos - 4));
    o.u16(0);
    for (int ch : {0, 1, 2, 3}) for (size_t i = 0; i < plane; ++i) o.u8(merged[i * 4 + ch]);
    return SDL_SaveFile(path.c_str(), o.v.data(), o.v.size());
}

bool Canvas::saveImage(const std::string& path, int fmt, int quality, bool whiteBg) {
    auto px = exportRGBA();
    std::vector<uint8_t> out;
    int ok = 0;
    if (fmt == 4) {
        std::vector<std::vector<uint8_t>> lp;
        for (auto& L : layers) { auto v = read(L->t, Rect{0, 0, w, h}); unpremul(v); lp.push_back(std::move(v)); }
        if (whiteBg) flatten(px);
        return writePSD(path, w, h, lp, layers, px);
    }
    if (fmt == 1 || whiteBg) flatten(px);   // у JPEG и BMP нет прозрачности
    switch (fmt) {
    case 0: stbi_write_png_compression_level = 6; ok = stbi_write_png_to_func(toVec, &out, w, h, 4, px.data(), w * 4); break;
    case 1: ok = stbi_write_jpg_to_func(toVec, &out, w, h, 4, px.data(), std::clamp(quality, 1, 100)); break;
    case 2: flatten(px); ok = stbi_write_bmp_to_func(toVec, &out, w, h, 4, px.data()); break;
    case 3: ok = stbi_write_tga_to_func(toVec, &out, w, h, 4, px.data()); break;
    }
    return ok && SDL_SaveFile(path.c_str(), out.data(), out.size());
}

bool Canvas::savePNG(const std::string& path) { return saveImage(path, 0, 92, false); }

template <class T> static void putv(std::vector<uint8_t>& o, T v) { o.insert(o.end(), (uint8_t*)&v, (uint8_t*)&v + sizeof v); }

bool Canvas::saveProject(const std::string& path) {
    std::vector<uint8_t> o;
    const char magic[8] = {'M', 'O', 'L', 'B', 'E', 'R', 'T', '1'};
    o.insert(o.end(), magic, magic + 8);
    putv<int32_t>(o, w); putv<int32_t>(o, h); putv<int32_t>(o, (int32_t)layers.size()); putv<int32_t>(o, ai);
    stbi_write_png_compression_level = 4;
    for (auto& L : layers) {
        putv<int32_t>(o, (int32_t)L->name.size());
        o.insert(o.end(), L->name.begin(), L->name.end());
        putv<uint8_t>(o, L->vis); putv<float>(o, L->op); putv<int32_t>(o, L->blend);
        auto px = read(L->t, Rect{0, 0, w, h});
        unpremul(px);
        std::vector<uint8_t> png;
        stbi_write_png_to_func(toVec, &png, w, h, 4, px.data(), w * 4);
        putv<uint32_t>(o, (uint32_t)png.size());
        o.insert(o.end(), png.begin(), png.end());
    }
    if (!SDL_SaveFile(path.c_str(), o.data(), o.size())) return false;
    modified = false;
    return true;
}

bool Canvas::loadProject(const std::string& path) {
    size_t n = 0;
    auto* data = (uint8_t*)SDL_LoadFile(path.c_str(), &n);
    if (!data) return false;
    size_t p = 0;
    bool ok = true;
    auto get = [&](void* dst, size_t sz) { if (p + sz > n) { ok = false; return; } std::memcpy(dst, data + p, sz); p += sz; };
    char magic[8]; get(magic, 8);
    if (!ok || std::memcmp(magic, "MOLBERT1", 8) != 0) { SDL_free(data); return false; }
    int32_t W, H, N, A; get(&W, 4); get(&H, 4); get(&N, 4); get(&A, 4);
    if (!ok || W < 1 || H < 1 || W > maxTex || H > maxTex || N < 1 || N > 1000) { SDL_free(data); return false; }
    newDoc(W, H);
    for (auto& L : layers) { freeTex(L->t); freeTex(L->thumb); }
    layers.clear();
    for (int i = 0; i < N && ok; ++i) {
        int32_t nl; get(&nl, 4);
        if (!ok || nl < 0 || nl > 4096 || p + nl > n) { ok = false; break; }
        std::string name((char*)data + p, nl); p += nl;
        uint8_t vis; float op; int32_t bl; uint32_t ps;
        get(&vis, 1); get(&op, 4); get(&bl, 4); get(&ps, 4);
        if (!ok || p + ps > n) { ok = false; break; }
        int iw, ih, ic;
        uint8_t* img = stbi_load_from_memory(data + p, (int)ps, &iw, &ih, &ic, 4);
        p += ps;
        auto L = std::make_shared<Layer>();
        L->id = ++uid; L->name = name; L->vis = vis; L->op = std::clamp(op, 0.f, 1.f); L->blend = std::clamp<int>(bl, 0, B_COUNT - 1);
        if (img && iw == W && ih == H) {
            std::vector<uint8_t> px(img, img + size_t(W) * H * 4);
            premul(px);
            L->t = makeTex(W, H, false, px.data());
        } else L->t = makeTex(W, H, false);
        L->thumb = makeTex(kThumbW, kThumbH, false);
        if (img) stbi_image_free(img);
        layers.push_back(L);
    }
    SDL_free(data);
    if (layers.empty()) { newDoc(W, H); return false; }
    layerN = (int)layers.size();
    ai = std::clamp<int>(A, 0, (int)layers.size() - 1);
    hist.clear(); redoS.clear();
    fullDirty = true; modified = false;
    return ok;
}

static uint8_t* loadImg(const std::string& path, int& iw, int& ih) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) return nullptr;
    int c;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &iw, &ih, &c, 4);
    SDL_free(d);
    return img;
}

bool Canvas::importImage(const std::string& path) {
    int iw, ih;
    uint8_t* img = loadImg(path, iw, ih);
    if (!img) return false;
    std::vector<uint8_t> src(img, img + size_t(iw) * ih * 4);
    stbi_image_free(img);
    premul(src);
    float s = std::min({1.f, (float)w / iw, (float)h / ih});
    int tw = std::max(1, (int)std::lround(iw * s)), th = std::max(1, (int)std::lround(ih * s));
    int ox = (w - tw) / 2, oy = (h - th) / 2;
    std::vector<uint8_t> dst(size_t(tw) * th * 4);
    for (int y = 0; y < th; ++y) for (int x = 0; x < tw; ++x) {   // билинейное уменьшение
        float fx = (x + .5f) / s - .5f, fy = (y + .5f) / s - .5f;
        int x0 = std::clamp((int)std::floor(fx), 0, iw - 1), y0 = std::clamp((int)std::floor(fy), 0, ih - 1);
        int x1 = std::min(x0 + 1, iw - 1), y1 = std::min(y0 + 1, ih - 1);
        float ax = std::clamp(fx - x0, 0.f, 1.f), ay = std::clamp(fy - y0, 0.f, 1.f);
        for (int k = 0; k < 4; ++k) {
            float a = src[(size_t(y0) * iw + x0) * 4 + k] * (1 - ax) + src[(size_t(y0) * iw + x1) * 4 + k] * ax;
            float b = src[(size_t(y1) * iw + x0) * 4 + k] * (1 - ax) + src[(size_t(y1) * iw + x1) * 4 + k] * ax;
            dst[(size_t(y) * tw + x) * 4 + k] = (uint8_t)std::lround(a * (1 - ay) + b * ay);
        }
    }
    const char* slash = std::max(std::strrchr(path.c_str(), '/'), std::strrchr(path.c_str(), '\\'));
    std::string name = slash ? slash + 1 : path;
    auto dot = name.rfind('.'); if (dot != std::string::npos) name.resize(dot);
    auto L = makeLayer(name.empty() ? "Картинка" : name);
    write(L->t, Rect{ox, oy, ox + tw, oy + th}, dst);
    addLayer(L);
    return true;
}

bool Canvas::openImageAsDoc(const std::string& path) {
    int iw, ih;
    uint8_t* img = loadImg(path, iw, ih);
    if (!img) return false;
    stbi_image_free(img);
    if (iw > maxTex || ih > maxTex) return false;
    newDoc(iw, ih);
    for (auto& L : layers) { freeTex(L->t); freeTex(L->thumb); }
    layers.clear(); uid = 0;
    layers.push_back(makeLayer("Фон", true));
    ai = 0;
    bool ok = importImage(path);
    hist.clear(); redoS.clear(); modified = false;
    return ok;
}
