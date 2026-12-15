#include "engine.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include "stb_image.h"
#include "stb_image_write.h"
#include "pigment.h"
#include "pool.h"

const char* kBlendNames[B_COUNT] = {"Обычный", "Умножение", "Экран", "Перекрытие", "Мягкий свет",
                                    "Осветление основы", "Затемнение основы", "Яркость"};

// Время точки: из события (точные метки драйвера), иначе — текущее. События одного кадра приходят пачкой,
// поэтому SDL_GetTicks() дал бы им почти одинаковое время и завысил скорость.
static double nowMs() { return (double)SDL_GetTicksNS() / 1e6; }

static const size_t kUndoBudget = size_t(1536) * 1024 * 1024;  // 1.5 ГБ на историю

// ---------------------------------------------------------------- шейдеры
static const char* QUAD_VS = R"(#version 330 core
layout(location=0) in vec2 aP; out vec2 vUV;
void main(){ vUV=aP; gl_Position=vec4(aP*2.0-1.0,0.0,1.0); })";

static const char* COPY_FS = R"(#version 330 core
in vec2 vUV; out vec4 o; uniform sampler2D uSrc;
void main(){ o=texture(uSrc,vUV); })";

// Один слой поверх подложки: мазок (с выделением и закреплённой прозрачностью), коррекция,
// обтравочная маска, непрозрачность, режим наложения.
static const char* LAYER_FS = R"(#version 330 core
in vec2 vUV; out vec4 o;
uniform sampler2D uBack, uLayer, uStroke, uClip, uSel, uGrainTex, uLut, uGm;
uniform int uHasBack, uUseStroke, uErase, uMode, uLockA, uClipOn, uAdjOn, uLutOn, uGmOn; uniform float uGmAmt;
uniform float uSOp, uLOp, uGrain, uGrainScale; uniform vec2 uDocSize; uniform float uWet, uWetR;
uniform sampler2D uDual; uniform int uDualOn, uDualMode;
float blendL(float a, float p, int m){   // наложение маски p (узор, вторая кисть) на плотность a
  if(m==1) return clamp(a-(1.0-p), 0.0, 1.0);                 // вычитание
  if(m==2) return p<=0.0 ? 0.0 : clamp(1.0-(1.0-a)/p, 0.0, 1.0); // затемнение основы (color burn)
  if(m==3) return min(a, p);                                    // замена тёмным
  if(m==4) return a<0.5 ? 2.0*a*p : 1.0-2.0*(1.0-a)*(1.0-p);    // перекрытие
  if(m==5) return p>=1.0 ? 1.0 : clamp(a/(1.0-p), 0.0, 1.0);    // осветление основы
  if(m==6) return clamp(a+p-1.0, 0.0, 1.0);                     // линейный затемнитель
  if(m==7) return a+p>=1.0 ? 1.0 : 0.0;                         // жёсткое смешение
  return a*p;                                                   // умножение
}

uniform vec4 uA1, uA2;   // оттенок, насыщенность, светлота, контраст | чёрная точка, белая точка, гамма, инверсия
float lum(vec3 c){ return dot(c, vec3(0.3,0.59,0.11)); }
vec3 clipC(vec3 c){ float l=lum(c); float n=min(min(c.r,c.g),c.b); float x=max(max(c.r,c.g),c.b);
  if(n<0.0) c=l+(c-l)*l/max(l-n,1e-5); if(x>1.0) c=l+(c-l)*(1.0-l)/max(x-l,1e-5); return c; }
vec3 setLum(vec3 c,float l){ return clipC(c+(l-lum(c))); }
vec3 softL(vec3 b, vec3 s){ vec3 d=mix(sqrt(b), ((16.0*b-12.0)*b+4.0)*b, step(b,vec3(0.25)));
  return mix(b+(2.0*s-1.0)*(d-b), b-(1.0-2.0*s)*b*(1.0-b), step(s,vec3(0.5))); }
vec3 rgb2hsv(vec3 c){ vec4 K=vec4(0.0,-1.0/3.0,2.0/3.0,-1.0); vec4 p=mix(vec4(c.bg,K.wz),vec4(c.gb,K.xy),step(c.b,c.g));
  vec4 q=mix(vec4(p.xyw,c.r),vec4(c.r,p.yzx),step(p.x,c.r)); float d=q.x-min(q.w,q.y); float e=1.0e-10;
  return vec3(abs(q.z+(q.w-q.y)/(6.0*d+e)), d/(q.x+e), q.x); }
vec3 hsv2rgb(vec3 c){ vec3 p=abs(fract(c.xxx+vec3(0.0,2.0/3.0,1.0/3.0))*6.0-3.0); return c.z*mix(vec3(1.0),clamp(p-1.0,0.0,1.0),c.y); }
vec4 adjust(vec4 L){
  if(L.a<=0.0) return L;
  vec3 c=L.rgb/L.a;
  c=clamp((c-uA2.x)/max(uA2.y-uA2.x,1e-3),0.0,1.0);
  c=pow(c, vec3(1.0/max(uA2.z,0.01)));
  if(uLutOn==1){ vec3 u=(c*255.0+0.5)/256.0; c=vec3(texture(uLut,vec2(u.r,0.5)).r, texture(uLut,vec2(u.g,0.5)).g, texture(uLut,vec2(u.b,0.5)).b); }
  vec3 h=rgb2hsv(c); h.x=fract(h.x+uA1.x+1.0); h.y=clamp(h.y*(1.0+uA1.y),0.0,1.0); c=hsv2rgb(h);
  c = uA1.z>0.0 ? mix(c,vec3(1.0),uA1.z) : c*(1.0+uA1.z);
  c=clamp((c-0.5)*(uA1.w>0.0 ? 1.0/max(1.0-uA1.w,0.02) : 1.0+uA1.w)+0.5,0.0,1.0);
  if(uA2.w>0.5) c=1.0-c;
  if(uGmOn==1){ float l=clamp(dot(c,vec3(0.299,0.587,0.114)),0.0,1.0); vec3 g=texture(uGm,vec2((l*255.0+0.5)/256.0,0.5)).rgb; c=mix(c,g,uGmAmt); }
  return vec4(c*L.a, L.a);
}
void main(){
  vec4 L=texture(uLayer,vUV);
  float sel=texture(uSel,vUV).a;
  if(uUseStroke==1){
    vec4 S=texture(uStroke,vUV)*uSOp*sel;
    if(uDualOn==1 && S.a>0.0){   // двойная кисть: мазок второй формы маскирует основной
      float k=blendL(S.a, texture(uDual,vUV).a, uDualMode)/S.a; S*=k;
    }
    if(uWet>0.0 && S.a>0.0){   // влажные края: внутри краска тоньше, у края — пигмент копится (край темнее середины)
      float acc=0.0; vec2 px=uWetR/uDocSize;
      for(int i=0;i<12;i++){ float an=float(i)*0.5236; acc+=texture(uStroke, vUV+vec2(cos(an),sin(an))*px).a; }
      float avg=acc/12.0*uSOp;
      float edge=clamp((S.a-avg)/max(S.a,1e-4)*2.0, 0.0, 1.0);
      S*=mix(1.0, 0.45+0.55*smoothstep(0.0,1.0,edge), uWet);
    }
    if(uGrain>0.0){   // зерно бумаги: привязано к холсту, а не к отпечатку — как текстура в Procreate
      float g=texture(uGrainTex, vUV*uDocSize/(256.0*uGrainScale)).r;
      S*=clamp(mix(1.0, g*1.6-0.15, uGrain), 0.0, 1.0);
    }
    vec4 N = (uErase==1) ? L*(1.0-S.a) : S+L*(1.0-S.a);
    if(uLockA==1) N = N.a>0.0 ? N*(L.a/N.a) : vec4(0.0);
    L=N;
  }
  if(uAdjOn==1) L=mix(L, adjust(L), sel);
  if(uClipOn==1) L*=texture(uClip,vUV).a;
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
layout(location=0) in vec2 aP; layout(location=1) in vec4 aD; layout(location=2) in float aR; layout(location=3) in vec3 aC; layout(location=4) in vec3 aHQ;
uniform vec2 uSize; uniform int uPix; out vec2 vC; flat out float vA; flat out vec3 vD; flat out vec3 vCol; flat out float vH; flat out float vT;
void main(){ vC=aP*2.0-1.0; float c=cos(aR), s=sin(aR); vD=aD.xyz; vCol=aC; vH=aHQ.x; vT=aHQ.z;
  vec2 q=vec2(vC.x, vC.y*aHQ.y);   // сплющенный отпечаток — плоское перо
  vec2 o=vec2(q.x*c-q.y*s, q.x*s+q.y*c);
  if(uPix==1) o=vC*(1.0+3.0/max(aD.z,1.0));   // пиксели: квадрат без поворота, с запасом под привязку к сетке
  vec2 p=aD.xy+o*aD.z*0.5; vA=aD.w; gl_Position=vec4(p/uSize*2.0-1.0,0.0,1.0); })";

static const char* DAB_FS = R"(#version 330 core
in vec2 vC; flat in float vA; flat in vec3 vD; flat in vec3 vCol; flat in float vH; flat in float vT; out vec4 o;
uniform sampler2D uPat; uniform int uPatOn, uPatMode, uPatInv; uniform vec2 uPatSize; uniform float uPatBright, uPatContrast;
float blendA(float a, float p, int m){   // наложение маски p (узор, вторая кисть) на плотность a
  if(m==1) return clamp(a-(1.0-p), 0.0, 1.0);                 // вычитание
  if(m==2) return p<=0.0 ? 0.0 : clamp(1.0-(1.0-a)/p, 0.0, 1.0); // затемнение основы (color burn)
  if(m==3) return min(a, p);                                    // замена тёмным
  if(m==4) return a<0.5 ? 2.0*a*p : 1.0-2.0*(1.0-a)*(1.0-p);    // перекрытие
  if(m==5) return p>=1.0 ? 1.0 : clamp(a/(1.0-p), 0.0, 1.0);    // осветление основы
  if(m==6) return clamp(a+p-1.0, 0.0, 1.0);                     // линейный затемнитель
  if(m==7) return a+p>=1.0 ? 1.0 : 0.0;                         // жёсткое смешение
  return a*p;                                                   // умножение
}
float texMask(float a){   // текстура кисти: узор привязан к холсту, сила — на каждый отпечаток (динамика)
  if(uPatOn==0 || vT<=0.0) return a;
  float p=texture(uPat, gl_FragCoord.xy/uPatSize).r;
  p=clamp((p-0.5)*uPatContrast+0.5+uPatBright, 0.0, 1.0);
  if(uPatInv==1) p=1.0-p;
  return mix(a, blendA(a, p, uPatMode), vT);
}
uniform int uTip, uKeep, uPix, uPixRound; uniform sampler2D uTipTex, uTipCol; uniform vec2 uFlip;
void main(){
  float a;
  vec2 tc=(vC*uFlip)*0.5+0.5;   // отражение формы отпечатка
  if(uPix==1){   // пиксель-арт: пиксель целиком или ничего — без сглаживания
    float n=max(1.0, floor(vD.z+0.5));
    vec2 c=(mod(n,2.0)==1.0) ? floor(vD.xy)+0.5 : floor(vD.xy+0.5);
    vec2 d=gl_FragCoord.xy-c;
    if(uPixRound==1){ float r=n*0.5-0.25; if(dot(d,d)>r*r+0.001) discard; }
    else if(abs(d.x)>n*0.5-0.01 || abs(d.y)>n*0.5-0.01) discard;
    o=vec4(vCol*vA, vA); return;
  }
  if(uTip==1 && uKeep==1){ vec4 t=texture(uTipCol, tc); float k=texMask(t.a)/max(t.a,1e-5); o=vec4(min(t.rgb*vCol, vec3(t.a)), t.a)*vA*k; return; }
  if(uTip==1){ a=texture(uTipTex, tc).a; }
  else { float d=length(vC); float fw=max(fwidth(d)*1.2, 0.0001); float e=min(vH, 1.0-fw); a=1.0-smoothstep(e,1.0,d);
         a=pow(a, 1.0+max(0.0,0.5-vH)*4.0); }   // сильное размытие края — мягкий спад, как у аэрографа
  a=texMask(a)*vA; o=vec4(vCol*a,a);
})";

static const char* VIEW_VS = R"(#version 330 core
layout(location=0) in vec2 aP; uniform mat3 uM; uniform vec2 uDoc; uniform float uMargin; out vec2 vD;
void main(){ vD=mix(vec2(-uMargin), uDoc+vec2(uMargin), aP); vec3 s=uM*vec3(vD,1.0); gl_Position=vec4(s.xy,0.0,1.0); })";

static const char* VIEW_FS = R"(#version 330 core
in vec2 vD; out vec4 o; uniform sampler2D uComp, uSelV; uniform vec2 uDoc; uniform float uZoom; uniform int uDark, uGray, uHatch, uTaps;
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
    float fp=1.0/uZoom; int n=int(clamp(ceil(fp*0.5),1.0,float(uTaps))); vec4 acc=vec4(0.0);
    for(int i=0;i<n;i++) for(int j=0;j<n;j++){ vec2 o=(vec2(i,j)+0.5)/float(n)-0.5; acc+=texture(uComp,(vD+o*fp)/uDoc); }
    c=acc/float(n*n);
  }
  vec2 cell=floor(vD*uZoom/8.0); float k=mod(cell.x+cell.y,2.0);
  vec3 chk=mix(vec3(1.0), vec3(0.89), k);
  vec3 r=c.rgb+chk*(1.0-c.a);
  if(uGray==1) r=vec3(dot(r, vec3(0.299,0.587,0.114)));
  if(uHatch==1){   // вне выделения — косая штриховка, как в Procreate: видно, где рисовать нельзя
    float out_=1.0-texture(uSelV, vD/uDoc).a;
    float t=fract((gl_FragCoord.x+gl_FragCoord.y)/14.0);
    float st=smoothstep(0.0,0.08,t)-smoothstep(0.42,0.5,t);
    r*=1.0-out_*(0.04+0.10*st);
  }
  o=vec4(r, 1.0);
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
    size_t n = b.size() + a.size() + sizeof(UndoE) + (ob.size() + oa.size()) * 24;
    for (auto& i : items) n += i.bytes();
    for (auto* v : {&vb, &va}) for (auto& st : *v) n += sizeof(VStroke) + st.pts.size() * sizeof(VPt);
    if (L && (t == ADD || t == DEL)) n += size_t(L->t.w) * L->t.h * 4;
    for (auto& x : texs) n += size_t(x.second.w) * x.second.h * 4;
    return n;
}

static void premul(std::vector<uint8_t>& p) {
    for (size_t i = 0; i < p.size(); i += 4) { unsigned a = p[i + 3]; for (int k = 0; k < 3; ++k) p[i + k] = (uint8_t)((p[i + k] * a + 127) / 255); }
}
static void unpremul(std::vector<uint8_t>& p) {
    for (size_t i = 0; i < p.size(); i += 4) { unsigned a = p[i + 3]; if (a && a < 255) for (int k = 0; k < 3; ++k) p[i + k] = (uint8_t)std::min(255u, (p[i + k] * 255 + a / 2) / a); }
}

// ---------------------------------------------------------------- холст
bool Canvas::init() {
    progCopy = makeProgram(QUAD_VS, COPY_FS);
    progLayer = makeProgram(QUAD_VS, LAYER_FS);
    progDab = makeProgram(DAB_VS, DAB_FS);
    {   // зерно бумаги: бесшовный фрактальный шум 256×256
        const int N = 256;
        std::vector<float> acc(N * N, 0.f);
        uint32_t seed = 1234567u;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.f; };
        float tot = 0;
        for (int per = 16; per <= 128; per *= 2) {   // октавы: немного крупных пятен, в основном мелкое зерно (зуб бумаги)
            float amp = per == 16 ? .15f : per == 32 ? .3f : per == 64 ? .7f : 1.f;
            std::vector<float> g(size_t(per) * per);
            for (auto& v : g) v = rnd();
            int cell = N / per;
            for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
                float fx = (x % cell + .5f) / cell, fy = (y % cell + .5f) / cell;
                int gx = x / cell, gy = y / cell;
                fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
                auto G = [&](int i, int j) { return g[size_t((j + per) % per) * per + (i + per) % per]; };
                float v = (G(gx, gy) * (1 - fx) + G(gx + 1, gy) * fx) * (1 - fy) + (G(gx, gy + 1) * (1 - fx) + G(gx + 1, gy + 1) * fx) * fy;
                acc[size_t(y) * N + x] += v * amp;
            }
            tot += amp;
        }
        float mn = 1e9f, mx = -1e9f;
        for (float& v : acc) { v /= tot; mn = std::min(mn, v); mx = std::max(mx, v); }
        std::vector<uint8_t> px(N * N);
        for (int i = 0; i < N * N; ++i) {   // контраст: бугорки бумаги светлые, впадины тёмные
            float t = (acc[i] - mn) / std::max(1e-5f, mx - mn);
            t = std::clamp((t - .5f) * 1.8f + .5f, 0.f, 1.f);
            px[i] = (uint8_t)std::lround(255 * t);
        }
        glGenTextures(1, &grainTex);
        glBindTexture(GL_TEXTURE_2D, grainTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, N, N, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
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
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, 0, sizeof(Dab), (const void*)(5 * sizeof(float)));
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);   // жёсткость и сплющенность — свои у каждого отпечатка (динамика)
    glVertexAttribPointer(4, 3, GL_FLOAT, 0, sizeof(Dab), (const void*)(8 * sizeof(float)));   // жёсткость, сплющенность, сила текстуры
    glVertexAttribDivisor(4, 1);
    glBindVertexArray(0);
    const uint8_t white[4] = {255, 255, 255, 255};
    Tex wt = makeTex(1, 1, false, white);
    glDeleteFramebuffers(1, &wt.fbo);
    whiteTex = wt.tex;
    GLint mt = 0; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt);
    maxTex = std::min(mt > 0 ? mt : 4096, 10000);
    return progLayer && progDab && progView;
}

static void freeLayerTex(Layer& L) { freeTex(L.t); freeTex(L.thumb); }

// Все слои, на которые ссылается запись истории.
static void entryLayers(const UndoE& e, std::map<Layer*, std::pair<LayerP, int>>& m) {
    auto add = [&](const LayerP& L) { if (!L) return; auto& x = m[L.get()]; x.first = L; x.second++; };
    add(e.L);
    for (auto& p : e.ob) add(p.first);
    for (auto& p : e.oa) add(p.first);
    for (auto& i : e.items) entryLayers(i, m);
}

// Запись истории уходит навсегда: освобождаем текстуры, которые больше нигде не нужны.
static void releaseEntry(UndoE& e, const std::vector<LayerP>& live) {
    std::map<Layer*, std::pair<LayerP, int>> m;
    entryLayers(e, m);
    std::vector<Layer*> dead;
    for (auto& [p, x] : m) {
        bool inLive = std::find(live.begin(), live.end(), x.first) != live.end();
        if (!inLive && x.first.use_count() == x.second + 1) dead.push_back(p);   // +1 — копия в карте
    }
    std::function<void(UndoE&)> texs = [&](UndoE& x) { for (auto& t : x.texs) freeTex(t.second); x.texs.clear(); for (auto& i : x.items) texs(i); };
    texs(e);
    m.clear();
    for (Layer* p : dead) freeLayerTex(*p);
}

void Canvas::freeAll() {
    std::map<Layer*, std::pair<LayerP, int>> m;
    std::function<void(UndoE&)> texs = [&](UndoE& x) { for (auto& t : x.texs) freeTex(t.second); x.texs.clear(); for (auto& i : x.items) texs(i); };
    for (auto& e : hist) { entryLayers(e, m); texs(e); }
    for (auto& e : redoS) { entryLayers(e, m); texs(e); }
    for (auto& L : layers) m[L.get()].first = L;
    for (auto& [p, x] : m) freeLayerTex(*p);
    layers.clear();
    hist.clear(); redoS.clear(); histTrimmed = false;
    freeTex(stroke); freeTex(comp); freeTex(nav); freeTex(dualTex); dualTex = Tex{}; freeTex(tlTex); freeTex(selTex);
    for (auto& t : levels) freeTex(t);
    levels.clear();
    sel.clear(); selEdges.clear(); selBox = {};
}

void Canvas::reallocBuffers() {
    freeTex(stroke); freeTex(comp); freeTex(nav);
    for (auto& t : levels) freeTex(t);
    levels.clear();
    levels.reserve(64);   // указатели на текстуры уровней не должны «уезжать» при росте
    stroke = makeTex(w, h, false); comp = makeTex(w, h, false);
    float s = std::min(220.f / w, 220.f / h);
    nav = makeTex(std::max(1, (int)std::lround(w * s)), std::max(1, (int)std::lround(h * s)), false);
    symCx = w * .5f; symCy = h * .5f;
    fullDirty = thumbsDirty = true;
}

Tex* Canvas::levelTex(int depth) {
    size_t need = size_t(depth + 1) * 2;
    if (need > levels.capacity()) need = levels.capacity() & ~size_t(1);
    if (size_t(depth) * 2 + 2 > need) depth = int(need / 2) - 1;
    while (levels.size() < need) levels.push_back(makeTex(w, h, false));
    return &levels[size_t(depth) * 2];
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
    reallocBuffers();
    uid = 0; layerN = 1; folderN = 0;
    layers.push_back(makeLayer("Фон", whiteBg));
    layers.push_back(makeLayer("Слой 1"));
    ai = 1; fullDirty = true; modified = false;
    adjPreview = false; adj = AdjP{};
    std::lock_guard<std::mutex> lk(tlMx);
    tl.clear();
}

// ---------------------------------------------------------------- папки
int Canvas::parentOf(int i) const {
    int d = layers[i]->depth;
    if (d <= 0) return -1;
    for (int j = i + 1; j < (int)layers.size(); ++j) if (layers[j]->depth < d) return j;
    return -1;
}
int Canvas::blockStart(int i) const {
    if (!layers[i]->folder) return i;
    int j = i - 1;
    while (j >= 0 && layers[j]->depth > layers[i]->depth) --j;
    return j + 1;
}
bool Canvas::hiddenByParent(int i) const {
    for (int p = parentOf(i); p >= 0; p = parentOf(p)) if (!layers[p]->vis) return true;
    return false;
}

bool Canvas::canPaint(std::string* why, bool vecOk) {
    auto say = [&](const char* s) { if (why) *why = s; return false; };
    if (layers.empty()) return say("Нет слоя");
    Layer& L = active();
    if (L.folder) return say("Выбрана папка — выберите слой внутри неё");
    if (L.locked) return say("Слой закрыт от изменений — снимите замок");
    if (fltId) return say("Сначала примените или отмените размытие");
    if (!L.vis || hiddenByParent(ai)) return say("Слой скрыт — включите его, чтобы рисовать");
    if (L.vec && !vecOk) return say("Векторный слой: здесь работают кисти, ластик и правка линий. Для остального — «Растеризовать» в меню слоя");
    return true;
}

UndoE Canvas::orderSnapshot() {
    UndoE e; e.t = UndoE::ORDER;
    for (auto& L : layers) e.ob.push_back({L, L->depth});
    e.aib = ai;
    return e;
}
void Canvas::orderCommit(UndoE&& e) {
    for (auto& L : layers) e.oa.push_back({L, L->depth});
    e.aia = ai;
    push(std::move(e));
    touched();
}

void AdjP::gmColor(float t, float out[3]) const {
    if (gn <= 0) { out[0] = out[1] = out[2] = t; return; }
    if (t <= gpos[0]) { for (int k = 0; k < 3; ++k) out[k] = gcol[0][k]; return; }
    for (int i = 0; i + 1 < gn; ++i)
        if (t <= gpos[i + 1]) {
            float u = (t - gpos[i]) / std::max(1e-5f, gpos[i + 1] - gpos[i]);
            for (int k = 0; k < 3; ++k) out[k] = gcol[i][k] + (gcol[i + 1][k] - gcol[i][k]) * u;
            return;
        }
    for (int k = 0; k < 3; ++k) out[k] = gcol[gn - 1][k];
}

// ---------------------------------------------------------------- кривые
// Монотонная кубическая интерполяция (Фритч — Карлсон): кривая проходит через точки и не даёт «волн».
float curveEval(const float* xs, const float* ys, int n, float x) {
    if (n < 2) return x;
    if (x <= xs[0]) return ys[0];
    if (x >= xs[n - 1]) return ys[n - 1];
    float d[AdjP::kMaxPts], m[AdjP::kMaxPts];
    for (int i = 0; i + 1 < n; ++i) d[i] = (ys[i + 1] - ys[i]) / std::max(1e-5f, xs[i + 1] - xs[i]);
    m[0] = d[0]; m[n - 1] = d[n - 2];
    for (int i = 1; i + 1 < n; ++i) m[i] = (d[i - 1] * d[i] <= 0) ? 0 : (d[i - 1] + d[i]) / 2;
    for (int i = 0; i + 1 < n; ++i) {
        if (d[i] == 0) { m[i] = m[i + 1] = 0; continue; }
        float a = m[i] / d[i], b = m[i + 1] / d[i], h = a * a + b * b;
        if (h > 9) { float t = 3 / std::sqrt(h); m[i] = t * a * d[i]; m[i + 1] = t * b * d[i]; }
    }
    int k = 0;
    while (k + 2 < n && x > xs[k + 1]) ++k;
    float hh = xs[k + 1] - xs[k], t = (x - xs[k]) / std::max(1e-5f, hh), t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * ys[k] + (t3 - 2 * t2 + t) * hh * m[k] + (-2 * t3 + 3 * t2) * ys[k + 1] + (t3 - t2) * hh * m[k + 1];
}

// ---------------------------------------------------------------- кисть
void Canvas::emit(float x, float y, float s, float a, float rot, float hd, float rq, float td) {
    if (td < 0) td = std::clamp(sb.texDepth, 0.f, 1.f);
    if (hd < 0) hd = std::clamp(sb.hard, 0.f, .99f);
    if (rq < 0) rq = std::clamp(sb.ratio, .02f, 1.f);
    float xs[24] = {x}, ys[24] = {y}, rs[24] = {rot};
    int n = 1;
    if (symRad >= 2) {   // лучи вокруг центра; калейдоскоп — с отражением внутри каждого луча
        int N = std::min(symRad, 12);
        float dx = x - symCx, dy = y - symCy;
        n = 0;
        for (int k = 0; k < N; ++k) {
            float t = k * 6.2831853f / N, c = std::cos(t), sn = std::sin(t);
            xs[n] = symCx + dx * c - dy * sn; ys[n] = symCy + dx * sn + dy * c; rs[n] = rot + t; ++n;
            if (symKaleido) { xs[n] = symCx - dx * c - dy * sn; ys[n] = symCy - dx * sn + dy * c; rs[n] = 3.14159265f - rot + t; ++n; }
        }
    } else if (symX) { xs[n] = 2 * symCx - x; ys[n] = y; rs[n] = 3.14159265f - rot; ++n; }
    if (symRad < 2 && symY) { xs[n] = x; ys[n] = 2 * symCy - y; rs[n] = -rot; ++n; }
    if (symRad < 2 && symX && symY) { xs[n] = 2 * symCx - x; ys[n] = 2 * symCy - y; rs[n] = rot + 3.14159265f; ++n; }
    for (int i = 0; i < n; ++i) {
        float r = s * .7072f + 2;   // с запасом на поворот квадрата
        box.add(xs[i] - r, ys[i] - r, xs[i] + r, ys[i] + r);
        dirty.add(xs[i] - r, ys[i] - r, xs[i] + r, ys[i] + r);
        if (selStroke) { selDab(xs[i], ys[i], s, a); upd.add(xs[i] - r, ys[i] - r, xs[i] + r, ys[i] + r); }
        else if (cpu) { cpuDab(xs[i], ys[i], s, a, rs[i], hd, rq, td); upd.add(xs[i] - r, ys[i] - r, xs[i] + r, ys[i] + r); }
        else pending.push_back({xs[i], ys[i], s, a, rs[i], dcol[0], dcol[1], dcol[2], hd, rq, td});
    }
}

static void rgb2hsv(const float c[3], float& h, float& s, float& v) {
    float mx = std::max({c[0], c[1], c[2]}), mn = std::min({c[0], c[1], c[2]}), d = mx - mn;
    v = mx; s = mx > 0 ? d / mx : 0; h = 0;
    if (d <= 0) return;
    if (mx == c[0]) h = std::fmod((c[1] - c[2]) / d + 6, 6.f);
    else if (mx == c[1]) h = (c[2] - c[0]) / d + 2;
    else h = (c[0] - c[1]) / d + 4;
    h /= 6;
}
static void hsv2rgb(float h, float s, float v, float o[3]) {
    float hh = std::fmod(h, 1.f) * 6, f = hh - std::floor(hh);
    float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch ((int)std::floor(hh) % 6) {
    case 0: o[0] = v; o[1] = t; o[2] = p; break;
    case 1: o[0] = q; o[1] = v; o[2] = p; break;
    case 2: o[0] = p; o[1] = v; o[2] = t; break;
    case 3: o[0] = p; o[1] = q; o[2] = v; break;
    case 4: o[0] = t; o[1] = p; o[2] = v; break;
    default: o[0] = v; o[1] = p; o[2] = q; break;
    }
}

Dynamics legacyDynamics(const Brush& b) {
    Dynamics d;
    float pc = std::clamp(b.pcurve, .2f, 5.f);
    if (b.ps) d.l[DP_SIZE][DS_PRESSURE] = {true, b.minSize, 1, pc, 1};
    if (b.speedSize != 0) d.l[DP_SIZE][DS_SPEED] = {true, 1, 1 - b.speedSize * .8f, 1, 1};
    if (b.po) d.l[DP_FLOW][DS_PRESSURE] = {true, 0, 1, pc, 1};
    if (b.follow) d.l[DP_ANGLE][DS_DIRECTION].on = true;
    if (b.spray) {   // разброс: у каждого отпечатка свой поворот, размер, яркость и оттенок
        if (b.jitter > 0) d.l[DP_ANGLE][DS_RANDOM] = {true, -b.jitter * 180, b.jitter * 180, 1, 1};
        if (b.sprSize > 0) d.l[DP_SIZE][DS_RANDOM] = {true, 1 - b.sprSize * .85f, 1 + b.sprSize * .85f, 1, 1};
        if (b.sprVal > 0) d.l[DP_VAL][DS_RANDOM] = {true, 1 - b.sprVal * .5f, 1 + b.sprVal * .5f, 1, 1};
        if (b.sprHue > 0) d.l[DP_HUE][DS_RANDOM] = {true, -b.sprHue * .25f, b.sprHue * .25f, 1, 1};
    }
    return d;
}

DynIn Canvas::dynIn(float pr) const {
    DynIn in;
    in.pressure = std::clamp(pr, 0.f, 1.f);
    in.speed = speedN;
    in.direction = dir;
    in.distance = (float)dabN;
    in.time = (SDL_GetTicks() - strokeMs) / 1000.f;
    if (pen.hasTilt) {
        in.hasTilt = true;
        in.tilt = std::min(1.f, std::hypot(pen.tiltX, pen.tiltY) / 60.f);
        in.azimuth = std::atan2(pen.tiltY, pen.tiltX);
    }
    if (pen.hasRot) { in.hasRot = true; in.rotation = pen.rot * 3.14159265f / 180.f; }
    return in;
}

// Отпечатки второй формы (двойная кисть): белые, полной плотности, с разбросом.
void Canvas::dualDabs(float x, float y, float pr) {
    float s = std::max(1.f, dabSize(pr) * std::clamp(sb.dualSize, .02f, 5.f));
    int n = std::clamp(sb.dualCount, 1, 16);
    for (int k = 0; k < n; ++k) {
        float px = x, py = y;
        if (sb.dualScatter > 0) { float an = rnd() * 6.2831853f, rr = std::sqrt(rnd()) * sb.dualScatter * s; px += std::cos(an) * rr; py += std::sin(an) * rr; }
        pendingDual.push_back({px, py, s, 1.f, 0.f, 1.f, 1.f, 1.f, .99f, 1.f, 0.f});
    }
}

// Размер без случайной части — для шага между отпечатками и рамок.
float Canvas::dabSize(float pr) const {
    DynIn in = dynIn(pr);
    float f = dynEval(sd, DP_SIZE, in, [] { return .5f; }, true);
    return std::max(.5f, sb.size * std::max(.04f, f));
}

void Canvas::dab(float x, float y, float pr) {
    if (sb.pixel && !selStroke) { pxPush((int)std::floor(x), (int)std::floor(y), pr); return; }
    DynIn in = dynIn(pr);
    ++dabN;
    auto R = [this] { return rnd(); };
    float sBase = dabSize(pr);   // размер без случайной части: от него считается разброс
    const float D2R = 3.14159265f / 180.f;
    bool keepCol = sb.keep && stip.mask && !serase;
    bool colorDyn = sd.any(DP_HUE) || sd.any(DP_SAT) || sd.any(DP_VAL) || sd.any(DP_BG);
    bool scatterOn = sb.scatter > 0 && (sd.custom || sb.spray);
    int n = sb.spray ? std::clamp(sb.sprCount, 1, 8) : 1;
    auto noR = [] { return .5f; };
    float aBase = std::clamp(sb.flow * dynEval(sd, DP_FLOW, in, noR, true) * dynEval(sd, DP_OPACITY, in, noR, true), 0.f, 1.f);
    if (aBase <= 0) return;   // нажима нет — отпечатка нет (и «случайные» числа не тратятся)
    bool aRandom = sd.l[DP_FLOW][DS_RANDOM].on || sd.l[DP_OPACITY][DS_RANDOM].on;
    for (int k = 0; k < n; ++k) {
        // порядок «случайных» чисел: угол, размер, разброс, яркость, оттенок, насыщенность, фон, поток, жёсткость, сплющенность
        float rot = sb.angle * D2R + dynEval(sd, DP_ANGLE, in, R);
        float s = std::max(.5f, sb.size * std::max(.04f, dynEval(sd, DP_SIZE, in, R)));
        float px = x, py = y;
        if (scatterOn) {
            float sf = dynEval(sd, DP_SCATTER, in, R, true);
            float ang = rnd() * 6.2831853f, rad = std::sqrt(rnd()) * sb.scatter * sf * sBase;
            px += std::cos(ang) * rad; py += std::sin(ang) * rad;
        }
        if (!colorDyn) { for (int c = 0; c < 3; ++c) dcol[c] = keepCol ? 1.f : scol[c]; }
        else {
            float vf = dynEval(sd, DP_VAL, in, R);
            if (keepCol) { for (int c = 0; c < 3; ++c) dcol[c] = std::max(0.f, vf); }   // штамп в своих цветах: только яркость
            else {
                float hd = dynEval(sd, DP_HUE, in, R), sf2 = dynEval(sd, DP_SAT, in, R), bg = dynEval(sd, DP_BG, in, R);
                float base[3];
                for (int c = 0; c < 3; ++c) base[c] = scol[c] + (scol2[c] - scol[c]) * std::clamp(bg, 0.f, 1.f);
                float hh, ss, vv;
                rgb2hsv(base, hh, ss, vv);
                hh = std::fmod(hh + hd + 2.f, 1.f);
                ss = std::clamp(ss * sf2, 0.f, 1.f);
                vv = std::clamp(vv * vf, 0.f, 1.f);
                hsv2rgb(hh, ss, vv, dcol);
            }
        }
        float a = aRandom ? std::clamp(sb.flow * dynEval(sd, DP_FLOW, in, R) * dynEval(sd, DP_OPACITY, in, R), 0.f, 1.f) : aBase;
        if (a <= 0) continue;
        float hd = sd.any(DP_HARD) ? std::clamp(sb.hard * dynEval(sd, DP_HARD, in, R), 0.f, .99f) : -1.f;
        float rq = sd.any(DP_RATIO) ? std::clamp(sb.ratio * dynEval(sd, DP_RATIO, in, R), .02f, 1.f) : -1.f;
        float td = sd.any(DP_TEXTURE) ? std::clamp(sb.texDepth * dynEval(sd, DP_TEXTURE, in, R), 0.f, 1.f) : -1.f;
        if (s < 1.5f) { a *= s / 1.5f; s = 1.5f; }
        emit(px, py, s, a, rot, hd, rq, td);
    }
}

// Смешивающая кисть, палец и размытие: работают прямо с пикселями слоя в памяти.
// Пиксели мазка — в float, чтобы слабое смешивание не «застревало» на округлении до 8 бит.
// ---------------------------------------------------------------- смешивающие кисти
// Считаются на процессоре, по ядрам. В режиме «как краски» пиксели мазка хранятся в рабочем
// пространстве красок (pigment.h) плитками 64×64: так краска не теряет точность между отпечатками.
static const int kTile = 64;

float* Canvas::wpx(int X, int Y) {
    int tx = X / kTile, ty = Y / kTile;
    auto& t = wt.find(ty * 4096 + tx)->second;   // плитка уже создана в ensureTiles (поиск без вставки — безопасно из потоков)
    return &t[((size_t)(Y - ty * kTile) * kTile + (X - tx * kTile)) * pig::W];
}

void Canvas::ensureTiles(int x0, int y0, int x1, int y1) {
    for (int ty = y0 / kTile; ty <= (y1 - 1) / kTile; ++ty)
        for (int tx = x0 / kTile; tx <= (x1 - 1) / kTile; ++tx) {
            auto it = wt.find(ty * 4096 + tx);
            if (it != wt.end()) continue;
            auto& t = wt[ty * 4096 + tx];
            t.assign((size_t)kTile * kTile * pig::W, 0.f);
            int bx = tx * kTile, by = ty * kTile, ex = std::min(w, bx + kTile), ey = std::min(h, by + kTile);
            std::vector<float>* tp = &t;
            Pool::get().run(ey - by, [&](int r0, int r1) {
                for (int y = by + r0; y < by + r1; ++y)
                    for (int x = bx; x < ex; ++x)
                        pig::enc(&fbuf[((size_t)y * w + x) * 4], &(*tp)[((size_t)(y - by) * kTile + (x - bx)) * pig::W]);
            });
        }
}

void GrayMip::build(std::vector<uint8_t> base, int w, int h) {
    lv.clear(); lw.clear(); lh.clear();
    if (w <= 0 || h <= 0 || base.size() < size_t(w) * h) return;
    lv.push_back(std::move(base)); lw.push_back(w); lh.push_back(h);
    while (lw.back() > 1 || lh.back() > 1) {   // каждый уровень — среднее 2×2 предыдущего
        int pw = lw.back(), ph = lh.back(), nw = std::max(1, pw / 2), nh = std::max(1, ph / 2);
        const auto& p = lv.back();
        std::vector<uint8_t> n(size_t(nw) * nh);
        for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
            int x0 = std::min(pw - 1, x * 2), x1 = std::min(pw - 1, x * 2 + 1), y0 = std::min(ph - 1, y * 2), y1 = std::min(ph - 1, y * 2 + 1);
            n[size_t(y) * nw + x] = (uint8_t)((p[size_t(y0) * pw + x0] + p[size_t(y0) * pw + x1] + p[size_t(y1) * pw + x0] + p[size_t(y1) * pw + x1] + 2) / 4);
        }
        lv.push_back(std::move(n)); lw.push_back(nw); lh.push_back(nh);
    }
}

float GrayMip::sample(float u, float v, float tpp, bool wrap) const {
    if (lv.empty()) return 1.f;
    int L = tpp > 1 ? std::min((int)lv.size() - 1, (int)std::floor(std::log2(tpp))) : 0;
    int W = lw[L], H = lh[L];
    const uint8_t* d = lv[L].data();
    float fx = u * W - .5f, fy = v * H - .5f;
    int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
    float tx = fx - x0, ty = fy - y0;
    auto at = [&](int x, int y) -> float {
        if (wrap) { x %= W; if (x < 0) x += W; y %= H; if (y < 0) y += H; }
        else { if (x < 0 || y < 0 || x >= W || y >= H) return 0.f; }   // за краем формы — пусто (как CLAMP_TO_EDGE у прозрачной рамки)
        return d[size_t(y) * W + x];
    };
    float a = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx;
    float b = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return (a + (b - a) * ty) / 255.f;
}

// Наложение маски p на плотность a — те же режимы, что blendA в шейдере отпечатка.
static float blendMaskA(float a, float p, int m) {
    switch (m) {
    case 1: return std::clamp(a - (1 - p), 0.f, 1.f);
    case 2: return p <= 0 ? 0.f : std::clamp(1 - (1 - a) / p, 0.f, 1.f);
    case 3: return std::min(a, p);
    case 4: return a < .5f ? 2 * a * p : 1 - 2 * (1 - a) * (1 - p);
    case 5: return p >= 1 ? 1.f : std::clamp(a / (1 - p), 0.f, 1.f);
    case 6: return std::clamp(a + p - 1, 0.f, 1.f);
    case 7: return a + p >= 1 ? 1.f : 0.f;
    default: return a * p;
    }
}

void Canvas::cpuLoad(int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(w, x1); y1 = std::min(h, y1);
    if (x1 <= x0 || y1 <= y0 || cTilesW == 0) return;
    const Tex& t = active().t;
    for (int ty = y0 / kTile; ty <= (y1 - 1) / kTile; ++ty)
        for (int tx = x0 / kTile; tx <= (x1 - 1) / kTile; ++tx) {
            uint8_t& ok = cTileOk[size_t(ty) * cTilesW + tx];
            if (ok) continue;
            ok = 1;
            int bx = tx * kTile, by = ty * kTile, ex = std::min(w, bx + kTile), ey = std::min(h, by + kTile);
            glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glPixelStorei(GL_PACK_ROW_LENGTH, w);
            glReadPixels(bx, by, ex - bx, ey - by, GL_RGBA, GL_UNSIGNED_BYTE, &corig[(size_t(by) * w + bx) * 4]);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
            for (int y = by; y < ey; ++y) {
                const uint8_t* src = &corig[(size_t(y) * w + bx) * 4];
                float* dst = &fbuf[(size_t(y) * w + bx) * 4];
                for (int i = 0; i < (ex - bx) * 4; ++i) dst[i] = src[i];
            }
        }
}

double Canvas::benchFullRead() {
    Uint64 t0 = SDL_GetTicksNS();
    std::vector<uint8_t> o = read(active().t, Rect{0, 0, w, h});
    std::vector<float> f(o.begin(), o.end());
    volatile float sink = f.empty() ? 0.f : f[f.size() / 2]; (void)sink;
    return (SDL_GetTicksNS() - t0) / 1e6;
}

void Canvas::copyCompTo(GLuint tex) const {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, comp.fbo);
    glBindTexture(GL_TEXTURE_2D, tex);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, comp.w, comp.h);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

void Canvas::cpuDab(float x, float y, float s, float a, float rot, float hd, float rq, float td) {
    float rad = s * .5f;
    if (rad < .75f) rad = .75f;
    float ratio = std::clamp(rq >= 0 ? rq : sb.ratio, .02f, 1.f);
    bool round = !ctip && ratio >= .999f;
    float ext = round ? rad : rad * 1.415f;   // повёрнутый квадрат формы выходит за круг
    int x0 = std::max(0, (int)std::floor(x - ext)), x1 = std::min(w, (int)std::ceil(x + ext));
    int y0 = std::max(0, (int)std::floor(y - ext)), y1 = std::min(h, (int)std::ceil(y + ext));
    if (x1 <= x0 || y1 <= y0) return;
    {   // слой под отпечатком (с запасом на размытие и на набор краски) — с видеокарты, если ещё не прочитан
        int m = (int)std::ceil(rad) + 2;
        cpuLoad(x0 - m, y0 - m, x1 + m, y1 + m);
    }
    const int WD = pigOn ? pig::W : 4;
    float hard = std::clamp(hd >= 0 ? hd : sb.hard, 0.f, .99f);
    float cr = std::cos(rot), sr = std::sin(rot);
    float fxS = sb.flipX ? -1.f : 1.f, fyS = sb.flipY ? -1.f : 1.f;
    float tpp = ctip ? std::max(ctip->w(), ctip->h()) / std::max(1.f, s) : 1.f;   // точек формы на пиксель холста
    bool texOn = cpat && !sb.tex.empty() && td > 0;
    float pscale = std::max(.05f, sb.texScale);
    // Форма отпечатка — как в шейдере: точка холста → координаты отпечатка (поворот, сплющивание, отражение) → форма × текстура
    auto maskAt = [&](int px, int py) {
        float dx = px + .5f - x, dy = py + .5f - y;
        float m;
        if (round) {
            float d = std::hypot(dx, dy) / rad;
            if (d >= 1) return 0.f;
            if (d <= hard) m = 1.f;
            else { float t = (d - hard) / (1 - hard); m = 1 - t * t * (3 - 2 * t); }   // смешивающим кистям мягкий спад не нужен: иначе мазок полосатит
        } else {
            float qx = (dx * cr + dy * sr) / rad, qy = (-dx * sr + dy * cr) / rad / ratio;
            if (std::fabs(qx) >= 1 || std::fabs(qy) >= 1) return 0.f;
            if (ctip) m = ctip->sample((qx * fxS) * .5f + .5f, (qy * fyS) * .5f + .5f, tpp, false);
            else {
                float d = std::hypot(qx, qy);
                if (d >= 1) return 0.f;
                if (d <= hard) m = 1.f;
                else { float t = (d - hard) / (1 - hard); m = 1 - t * t * (3 - 2 * t); }
            }
        }
        if (texOn && m > 0) {
            float p = cpat->sample((px + .5f) / (cpat->w() * pscale), (py + .5f) / (cpat->h() * pscale), 1.f / pscale, true);
            p = std::clamp((p - .5f) * sb.texContrast + .5f + sb.texBright, 0.f, 1.f);
            if (sb.texInvert) p = 1 - p;
            m = m + (blendMaskA(m, p, sb.texMode) - m) * td;
        }
        return m;
    };
    bool lockA = active().lockA;
    auto selAt = [&](size_t i) { return sel.empty() ? 1.f : sel[i] / 255.f; };
    auto px = [&](int X, int Y) { return &fbuf[(size_t(Y) * w + X) * 4]; };
    // записать рабочий вектор в пиксель: в слой (premultiplied) и в плитку красок
    auto store = [&](int X, int Y, const float* v) {
        float o[4];
        if (pigOn) pig::dec(v, o); else for (int c = 0; c < 4; ++c) o[c] = v[c];
        float* d = px(X, Y);
        float oa = d[3];
        if (lockA) {
            if (o[3] > .01f) { float k = oa / o[3]; for (int c = 0; c < 3; ++c) o[c] *= k; o[3] = oa; }
            else { o[0] = o[1] = o[2] = o[3] = 0; }
        }
        for (int c = 0; c < 4; ++c) d[c] = std::clamp(o[c], 0.f, 255.f);
        for (int c = 0; c < 3; ++c) d[c] = std::min(d[c], d[3]);
        if (pigOn) {
            float* t = wpx(X, Y);
            if (lockA) pig::enc(d, t);
            else for (int c = 0; c < pig::W; ++c) t[c] = v[c];
        }
    };
    float brushP[4] = {scol[0] * 255, scol[1] * 255, scol[2] * 255, 255};
    float brushW[pig::W];
    if (pigOn) pig::enc(brushP, brushW); else for (int c = 0; c < 4; ++c) brushW[c] = brushP[c];
    // область под кистью (с запасом на размытие) в рабочем пространстве
    std::vector<float> reg, blurBuf;
    int bx0 = 0, by0 = 0, bw = 0, bh = 0;
    auto loadRegion = [&](int rb) {
        bx0 = std::max(0, x0 - rb); int bx1 = std::min(w, x1 + rb); by0 = std::max(0, y0 - rb); int by1 = std::min(h, y1 + rb);
        bw = bx1 - bx0; bh = by1 - by0;
        reg.resize(size_t(bw) * bh * WD);
        if (pigOn) ensureTiles(bx0, by0, bx1, by1);
        Pool::get().run(bh, [&](int r0, int r1) {
            for (int py = r0; py < r1; ++py) for (int qx = 0; qx < bw; ++qx) {
                const float* src = pigOn ? wpx(bx0 + qx, by0 + py) : px(bx0 + qx, by0 + py);
                std::copy(src, src + WD, &reg[(size_t(py) * bw + qx) * WD]);
            }
        });
    };
    auto regAt = [&](int qx, int py) { return &reg[(size_t(py - by0) * bw + (qx - bx0)) * WD]; };
    auto blurRegion = [&](int rb) {   // два прохода «коробкой», строки и столбцы — по ядрам
        std::vector<float> t1(reg.size());
        blurBuf.assign(reg.size(), 0.f);
        Pool::get().run(bh, [&](int r0, int r1) {
            std::vector<float> sum(WD);
            for (int py = r0; py < r1; ++py) {
                const float* row = &reg[size_t(py) * bw * WD];
                std::fill(sum.begin(), sum.end(), 0.f);
                int cnt = 0;
                for (int k = 0; k <= std::min(rb, bw - 1); ++k) { for (int c = 0; c < WD; ++c) sum[c] += row[k * WD + c]; ++cnt; }
                for (int qx = 0; qx < bw; ++qx) {
                    float* o = &t1[(size_t(py) * bw + qx) * WD];
                    for (int c = 0; c < WD; ++c) o[c] = sum[c] / cnt;
                    int add = qx + rb + 1, rem = qx - rb;
                    if (add < bw) { for (int c = 0; c < WD; ++c) sum[c] += row[add * WD + c]; ++cnt; }
                    if (rem >= 0) { for (int c = 0; c < WD; ++c) sum[c] -= row[rem * WD + c]; --cnt; }
                }
            }
        });
        Pool::get().run(bw, [&](int c0, int c1) {
            std::vector<float> sum(WD);
            for (int qx = c0; qx < c1; ++qx) {
                std::fill(sum.begin(), sum.end(), 0.f);
                int cnt = 0;
                for (int k = 0; k <= std::min(rb, bh - 1); ++k) { for (int c = 0; c < WD; ++c) sum[c] += t1[(size_t(k) * bw + qx) * WD + c]; ++cnt; }
                for (int py = 0; py < bh; ++py) {
                    float* o = &blurBuf[(size_t(py) * bw + qx) * WD];
                    for (int c = 0; c < WD; ++c) o[c] = sum[c] / cnt;
                    int add = py + rb + 1, rem = py - rb;
                    if (add < bh) { for (int c = 0; c < WD; ++c) sum[c] += t1[(size_t(add) * bw + qx) * WD + c]; ++cnt; }
                    if (rem >= 0) { for (int c = 0; c < WD; ++c) sum[c] -= t1[(size_t(rem) * bw + qx) * WD + c]; --cnt; }
                }
            }
        });
    };
    auto blurAt = [&](int qx, int py) { return &blurBuf[(size_t(py - by0) * bw + (qx - bx0)) * WD]; };
    int N = patchN;
    auto cellOf = [&](int qx, int py) {
        int u = std::clamp((int)(((qx + .5f - x) / rad * .5f + .5f) * N), 0, N - 1);
        int v = std::clamp((int)(((py + .5f - y) / rad * .5f + .5f) * N), 0, N - 1);
        return (size_t(v) * N + u) * WD;
    };
    auto cellCenter = [&](int u, int v, int& qx, int& py) {
        qx = std::clamp((int)std::floor(x + ((u + .5f) / N * 2 - 1) * rad), bx0, bx0 + bw - 1);
        py = std::clamp((int)std::floor(y + ((v + .5f) / N * 2 - 1) * rad), by0, by0 + bh - 1);
    };
    // по пикселям отпечатка: T(qx, py, out) даёт цель смешивания, сила — маска × нажим × выделение
    auto applyAll = [&](float strength, const std::function<void(int, int, float*)>& target, const std::function<const float*(int, int)>& base) {
        Pool::get().run(y1 - y0, [&](int r0, int r1) {
            float Tv[pig::W], n[pig::W];
            for (int py = y0 + r0; py < y0 + r1; ++py) for (int qx = x0; qx < x1; ++qx) {
                float m = maskAt(qx, py) * a * strength * selAt(size_t(py) * w + qx);
                if (m <= 0) continue;
                target(qx, py, Tv);
                const float* D = base(qx, py);
                for (int c = 0; c < WD; ++c) n[c] = D[c] * (1 - m) + Tv[c] * m;
                store(qx, py, n);
            }
        });
    };
    if (sb.kind == K_MIX) {
        // Смешивание: краски под кистью сливаются и немного тянутся за кистью. «Своя краска» — доля цвета кисти.
        int rb = std::max(2, (int)(rad * .45f));
        loadRegion(rb);
        blurRegion(rb);
        float drag = std::clamp(sb.persist, 0.f, .97f) * .6f, q = std::clamp(sb.mix, 0.f, 1.f);
        if (!hasCarried) {
            for (int v = 0; v < N; ++v) for (int u = 0; u < N; ++u) {
                int qx, py; cellCenter(u, v, qx, py);
                std::copy(blurAt(qx, py), blurAt(qx, py) + WD, &patch[(size_t(v) * N + u) * WD]);
            }
            hasCarried = true;
        }
        applyAll(1, [&](int qx, int py, float* T) {
            const float* B = blurAt(qx, py);
            const float* P = &patch[cellOf(qx, py)];
            for (int c = 0; c < WD; ++c) T[c] = (B[c] * (1 - drag) + P[c] * drag) * (1 - q) + brushW[c] * q;
        }, regAt);
        for (int v = 0; v < N; ++v) for (int u = 0; u < N; ++u) {   // кисть набирает краску из-под себя
            int qx, py; cellCenter(u, v, qx, py);
            float* P = &patch[(size_t(v) * N + u) * WD];
            const float* B = blurAt(qx, py);
            for (int c = 0; c < WD; ++c) P[c] = P[c] * .8f + B[c] * .2f;
        }
    } else if (sb.kind == K_PAINT) {
        // Краска: кладёт свой цвет и смешивается с краской на холсте; кисть подхватывает краску холста.
        loadRegion(0);
        std::vector<double> acc(WD, 0.0);
        double ws = 0;
        int st = std::max(1, (int)(rad / 14));
        for (int py = y0; py < y1; py += st) for (int qx = x0; qx < x1; qx += st) {
            float m = maskAt(qx, py);
            if (m <= 0) continue;
            const float* R = regAt(qx, py);
            for (int c = 0; c < WD; ++c) acc[c] += R[c] * m;
            ws += m;
        }
        if (!hasCarried) { carriedW.assign(brushW, brushW + WD); hasCarried = true; }
        float pick = std::clamp(sb.mix, 0.f, 1.f) * .5f, refill = (1 - std::clamp(sb.persist, 0.f, .98f)) * .15f;
        if (ws > 0) for (int c = 0; c < WD; ++c) {
            carriedW[c] = carriedW[c] * (1 - pick) + (float)(acc[c] / ws) * pick;   // подхватили краску холста
            carriedW[c] = carriedW[c] * (1 - refill) + brushW[c] * refill;          // и немного своей из «запаса»
        }
        std::vector<float> T(carriedW);
        int ai = pigOn ? pig::N + 1 : 3;
        float full = pigOn ? 1.f : 255.f;
        if (T[ai] > 1e-4f && T[ai] < full) { float k = full / T[ai]; for (int c = 0; c < WD; ++c) T[c] *= k; }   // краска на кисти плотная
        applyAll(1, [&](int, int, float* o) { std::copy(T.begin(), T.end(), o); }, regAt);
    } else if (sb.kind == K_SMUDGE) {
        loadRegion(1);
        if (!hasCarried) {   // первый отпечаток только набирает краску
            for (int v = 0; v < N; ++v) for (int u = 0; u < N; ++u) {
                int qx, py; cellCenter(u, v, qx, py);
                std::copy(regAt(qx, py), regAt(qx, py) + WD, &patch[(size_t(v) * N + u) * WD]);
            }
            hasCarried = true;
            return;
        }
        float str = std::clamp(sb.mix, 0.f, 1.f), keep = std::clamp(sb.persist, 0.f, .98f);
        applyAll(str, [&](int qx, int py, float* T) { const float* P = &patch[cellOf(qx, py)]; std::copy(P, P + WD, T); }, regAt);
        for (int v = 0; v < N; ++v) for (int u = 0; u < N; ++u) {   // палец набирает то, что было под ним
            int qx, py; cellCenter(u, v, qx, py);
            float* P = &patch[(size_t(v) * N + u) * WD];
            const float* D = regAt(qx, py);
            for (int c = 0; c < WD; ++c) P[c] = P[c] * keep + D[c] * (1 - keep);
        }
    } else if (sb.kind == K_BLUR) {
        int rb = std::max(1, (int)(rad * (.08f + .3f * std::clamp(sb.mix, 0.f, 1.f))));
        loadRegion(rb);
        blurRegion(rb);
        applyAll(1, [&](int qx, int py, float* T) { std::copy(blurAt(qx, py), blurAt(qx, py) + WD, T); }, regAt);
    }
}

static std::vector<uint8_t> toBytes(const RawBuf<float>& f, int W, const Rect& r) {
    std::vector<uint8_t> o(size_t(r.w()) * r.h() * 4);
    for (int y = r.y0; y < r.y1; ++y) {
        const float* s = &f[(size_t(y) * W + r.x0) * 4];
        uint8_t* d = &o[size_t(y - r.y0) * r.w() * 4];
        for (int i = 0; i < r.w() * 4; ++i) d[i] = (uint8_t)std::lround(std::clamp(s[i], 0.f, 255.f));
    }
    return o;
}

// Пиксель-арт: линия по пикселям (Брезенхем), каждый пиксель — один раз.
void Canvas::pxPush(int x, int y, float pr) {
    if (!pxq.empty() && pxq.back().x == x && pxq.back().y == y) return;
    pxq.push_back({x, y, pr});
    size_t n = pxq.size();
    if (pxPerfect && n >= 3) {   // «уголок» из трёх пикселей: средний лишний — линия станет ровной
        const PxQ &a = pxq[n - 3], &b = pxq[n - 2], &c = pxq[n - 1];
        if ((c.x == b.x || c.y == b.y) && (b.x == a.x || b.y == a.y) && c.x != a.x && c.y != a.y) pxq.erase(pxq.begin() + (n - 2));
    }
    while (pxq.size() > 2) { pxEmit(pxq.front()); pxq.erase(pxq.begin()); }
}
void Canvas::pxEmit(const PxQ& q) {
    float pp = std::pow(std::clamp(q.p, 0.f, 1.f), std::clamp(sb.pcurve, .2f, 5.f));
    float a = std::clamp(sb.flow * (sb.po ? pp : 1.f), 0.f, 1.f);
    float n = std::max(1.f, std::round(dabSize(q.p)));
    if (a > 0) { for (int c = 0; c < 3; ++c) dcol[c] = scol[c]; emit(q.x + .5f, q.y + .5f, n, a, 0); }
}
void Canvas::pxFlush() { for (auto& q : pxq) pxEmit(q); pxq.clear(); }

void Canvas::seg(Pt to) {
    if (sb.pixel && !selStroke) {
        int x0 = (int)std::floor(last.x), y0 = (int)std::floor(last.y), x1 = (int)std::floor(to.x), y1 = (int)std::floor(to.y);
        int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
        int steps = std::max(dx, -dy), k = 0;
        for (int guard = 0; guard < 200000; ++guard) {
            pxPush(x0, y0, last.p + (to.p - last.p) * (steps ? (float)k / steps : 1.f));
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
            ++k;
        }
        last = to;
        return;
    }
    float dx = to.x - last.x, dy = to.y - last.y, d = std::hypot(dx, dy);
    if (d < 1e-4f) { last = to; return; }
    if (sb.single) { last = to; return; }
    dir = std::atan2(dy, dx);
    Pt a = last;
    float pos = 0;
    for (int guard = 0; guard < 100000; ++guard) {
        float pr = a.p + (to.p - a.p) * (pos / d);
        float spf = sd.any(DP_SPACING) ? dynEval(sd, DP_SPACING, dynIn(pr), [this] { return rnd(); }) : 1.f;
        float step = std::max(.3f, dabSize(pr) * sb.sp * spf * (sb.kind == K_NORMAL ? std::clamp(sb.ratio, .02f, 1.f) : 1.f));
        float need = step - acc;
        if (pos + need > d) { acc += d - pos; break; }
        pos += need; acc = 0;
        float f = pos / d;
        dab(a.x + dx * f, a.y + dy * f, a.p + (to.p - a.p) * f);
    }
    if (dualActive()) {   // вторая форма — свой шаг по тому же отрезку
        float p2 = 0;
        for (int guard = 0; guard < 100000; ++guard) {
            float pr = a.p + (to.p - a.p) * (p2 / d);
            float step = std::max(.3f, dabSize(pr) * std::clamp(sb.dualSize, .02f, 5.f) * std::max(.01f, sb.dualSp));
            float need = step - acc2;
            if (p2 + need > d) { acc2 += d - p2; break; }
            p2 += need; acc2 = 0;
            float f = p2 / d;
            dualDabs(a.x + dx * f, a.y + dy * f, a.p + (to.p - a.p) * f);
        }
    }
    last = to;
}

// Кисть выделения: отпечатки добавляют (или стирают) выделение.
void Canvas::selDab(float x, float y, float s, float a) {
    float rad = std::max(.75f, s * .5f);
    int x0 = std::max(0, (int)std::floor(x - rad)), x1 = std::min(w, (int)std::ceil(x + rad));
    int y0 = std::max(0, (int)std::floor(y - rad)), y1 = std::min(h, (int)std::ceil(y + rad));
    float hard = std::clamp(sb.hard, 0.f, .99f);
    bool add = sb.kind == K_SELPEN;
    for (int py = y0; py < y1; ++py) for (int px = x0; px < x1; ++px) {
        float d = std::hypot(px + .5f - x, py + .5f - y) / rad;
        if (d >= 1) continue;
        float m = d <= hard ? 1.f : 1 - [&] { float t = (d - hard) / (1 - hard); return t * t * (3 - 2 * t); }();
        m *= a;
        uint8_t& v = sel[size_t(py) * w + px];
        v = add ? (uint8_t)std::lround(v + (255 - v) * m) : (uint8_t)std::lround(v * (1 - m));
    }
}

// Залить «дыры»: всё невыделенное внутри рамки, до чего нельзя дойти от её края, — внутри замкнутого контура.
void Canvas::selFillHoles(const Rect& r0) {
    if (sel.empty() || r0.empty()) return;
    Rect r{std::max(0, r0.x0 - 1), std::max(0, r0.y0 - 1), std::min(w, r0.x1 + 1), std::min(h, r0.y1 + 1)};
    int bw = r.w(), bh = r.h();
    std::vector<uint8_t> seen(size_t(bw) * bh, 0);
    std::vector<int> st;
    auto in = [&](int x, int y) { return sel[size_t(y + r.y0) * w + x + r.x0] < 128; };
    auto push = [&](int x, int y) { size_t i = size_t(y) * bw + x; if (!seen[i] && in(x, y)) { seen[i] = 1; st.push_back((int)i); } };
    for (int x = 0; x < bw; ++x) { push(x, 0); push(x, bh - 1); }
    for (int y = 0; y < bh; ++y) { push(0, y); push(bw - 1, y); }
    while (!st.empty()) {
        int i = st.back(); st.pop_back();
        int x = i % bw, y = i / bw;
        if (x > 0) push(x - 1, y);
        if (x + 1 < bw) push(x + 1, y);
        if (y > 0) push(x, y - 1);
        if (y + 1 < bh) push(x, y + 1);
    }
    for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x)
        if (!seen[size_t(y) * bw + x]) { uint8_t& v = sel[size_t(y + r.y0) * w + x + r.x0]; v = 255; }
}

// Пересчитать рамку и границу выделения (во время мазка — не чаще пары раз в секунду).
void Canvas::selRefresh(bool full) {
    if (!full && SDL_GetTicks() - selSyncT < 120) return;
    selSyncT = SDL_GetTicks();
    std::vector<uint8_t> m = sel;
    setSel(std::move(m), 0, full);   // во время мазка — только рамка и граница, текстура уже обновлена
}

void Canvas::beginStroke(const Brush& b, Pt p, const float col[3], TipTex tipTex) {
    if (drawing) return;
    speedN = 0; lastT = evMs >= 0 ? evMs : nowMs();
    if (b.kind == K_SELPEN || b.kind == K_SELERASE) {   // кисть выделения: слой не трогаем
        sb = b; stip = TipTex{}; serase = false;
        sd = b.dyn.custom ? b.dyn : legacyDynamics(b); dabN = 0; strokeMs = SDL_GetTicks();
        selStroke = true;
        if (sel.empty()) sel.assign(size_t(w) * h, 0);
        if (!selTex.tex) { std::vector<uint8_t> rgba(size_t(w) * h * 4, 0); selTex = makeTex(w, h, false, rgba.data()); }
        selOrig = sel;
        last = sm = raw = p; acc = 0; box = FRect{}; upd = FRect{}; dir = 0; cpu = false;
        drawing = true;
        dab(p.x, p.y, p.p);
        return;
    }
    if (!canPaint(nullptr, true)) return;
    if (active().vec) { speedN = 0; vecBegin(b, p, col); return; }
    sb = b; serase = b.erase; stip = tipTex;
    if (sb.kind != K_NORMAL) { serase = false; stip = TipTex{}; sb.single = false; }
    std::memcpy(scol, col, sizeof scol);
    std::memcpy(scol2, bgColor, sizeof scol2);
    sd = b.dyn.custom ? b.dyn : legacyDynamics(b);
    dabN = 0; strokeMs = SDL_GetTicks();
    spat = 0;
    if (!b.tex.empty() && patternLoader) spat = patternLoader(b.tex, spatW, spatH);
    ctip.reset(); cpat.reset();
    if (b.kind != K_NORMAL) {   // смешивающие кисти считаются на процессоре — им нужна та же форма и тот же узор
        if (!b.tip.empty() && tipGrayLoader) ctip = tipGrayLoader(b.tip);
        if (ctip && ctip->lv.empty()) ctip.reset();
        if (!b.tex.empty() && patternGrayLoader) cpat = patternGrayLoader(b.tex);
        if (cpat && cpat->lv.empty()) cpat.reset();
    }
    pendingDual.clear(); acc2 = 0;
    if (b.dual && b.kind == K_NORMAL) {
        if (!dualTex.tex) dualTex = makeTex(w, h, false);
        target(dualTex); glDisable(GL_SCISSOR_TEST); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
        sdual = (!b.dualTip.empty() && tipLoader) ? tipLoader(b.dualTip) : TipTex{};
    }
    last = sm = raw = p; acc = 0; box = FRect{}; dir = 0;
    pxq.clear();
    target(stroke); glDisable(GL_SCISSOR_TEST); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    cpu = sb.kind != K_NORMAL;
    if (cpu) {
        // Слой не читается целиком: плитки 64×64 подгружаются по мере того, как кисть до них доходит
        // (полное чтение большого холста — заметная пауза в начале каждого мазка). Буферы переиспользуются.
        corig.resize(size_t(w) * h * 4);
        fbuf.resize(size_t(w) * h * 4);
        cTilesW = (w + kTile - 1) / kTile;
        cTileOk.assign(size_t(cTilesW) * ((h + kTile - 1) / kTile), 0);
        upd = FRect{};
        hasCarried = false;
        pigOn = sb.pigment && sb.kind != K_BLUR;
        wt.clear();
        patchN = std::clamp((int)std::ceil(sb.size), 4, 96);
        patch.assign(size_t(patchN) * patchN * (pigOn ? pig::W : 4), 0.f);
    }
    drawing = true;
    dab(p.x, p.y, p.p);
    if (dualActive()) dualDabs(p.x, p.y, p.p);
}

void Canvas::stabStep(float dt) {
    // постоянная времени: 7 мс на деление — при частоте пера ~200 Гц совпадает с прежним сглаживанием «по событиям»
    if (sb.stab > 0 && sb.stabMode == 1) {   // верёвка: точка тянется, только когда перо дальше длины верёвки
        float R = sb.stab * 3.f / std::max(.05f, viewScale);
        float dx = raw.x - sm.x, dy = raw.y - sm.y, d = std::hypot(dx, dy);
        if (d > R) { float k = (d - R) / d; sm.x += dx * k; sm.y += dy * k; }
    } else if (sb.stab > 0) {
        float k = 1.f - std::exp(-dt / (sb.stab * 7.f));
        sm.x += (raw.x - sm.x) * k; sm.y += (raw.y - sm.y) * k;
    } else { sm.x = raw.x; sm.y = raw.y; }
    float ps = sb.pstab >= 0 ? (float)sb.pstab : sb.stab * .5f;
    if (ps > 0) sm.p += (raw.p - sm.p) * (1.f - std::exp(-dt / (ps * 7.f)));
    else sm.p = raw.p;
}

void Canvas::moveStroke(Pt r) {
    if (!drawing) return;
    double t = evMs >= 0 ? evMs : nowMs();
    float dt = (float)std::clamp(t - lastT, .25, 100.0);
    lastT = std::max(lastT, t);
    {   // скорость пера в пикселях холста за миллисекунду, сглаженная
        float v = std::hypot(r.x - raw.x, r.y - raw.y) / dt;
        float vn = std::clamp(v / 3.f, 0.f, 1.f);
        speedN += (vn - speedN) * (1.f - std::exp(-dt / 16.f));   // ≈ прежние 0.3 на событие при 200 Гц, но не зависит от частоты
        if (speedOverride >= 0) speedN = speedOverride;
    }
    raw = r;
    Pt prev = sm;
    stabStep(dt);
    if (sb.stab > 0 && sm.x == prev.x && sm.y == prev.y) return;   // верёвка не натянута — линия стоит
    if (vdraw || verase) { vecAdd(sm); return; }
    seg(sm);
}

void Canvas::stabTick(double now) {
    if (!drawing || sb.stab <= 0 || sb.stabMode != 0) return;
    if (now - lastT < 30) return;   // перо ещё движется — догоняем по событиям
    float dt = (float)std::min(100.0, now - lastT);
    lastT = now;
    if (std::hypot(raw.x - sm.x, raw.y - sm.y) < .25f && std::fabs(raw.p - sm.p) < .002f) return;
    stabStep(dt);
    if (vdraw || verase) { vecAdd(sm); return; }
    seg(sm);
}

void Canvas::strokeLine(Pt a, Pt b) { strokePath({a, b}); }

void Canvas::strokePath(const std::vector<Pt>& pts) {
    if (!drawing || pts.empty()) return;
    if (vdraw || verase) { vecPath(pts); sm = raw = pts.back(); return; }
    if (selStroke) {   // выделение — как было до мазка
        if (box.set) {
            Rect r = clampR(box);
            for (int y = r.y0; y < r.y1; ++y) std::memcpy(&sel[size_t(y) * w + r.x0], &selOrig[size_t(y) * w + r.x0], r.w());
            upd.add(box.x0, box.y0, box.x1, box.y1);
        }
    } else if (cpu) {   // смешивающие кисти: возвращаем исходные пиксели и проводим заново
        if (box.set) {
            Rect r = clampR(box);
            cpuLoad(r.x0, r.y0, r.x1, r.y1);
            for (int y = r.y0; y < r.y1; ++y) for (int i = 0; i < r.w() * 4; ++i) fbuf[(size_t(y) * w + r.x0) * 4 + i] = corig[(size_t(y) * w + r.x0) * 4 + i];
            upd.add(box.x0, box.y0, box.x1, box.y1);
        }
        hasCarried = false;
        wt.clear();
    } else {
        pending.clear();
        target(stroke); glDisable(GL_SCISSOR_TEST); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
        if (dualActive()) { pendingDual.clear(); target(dualTex); glClear(GL_COLOR_BUFFER_BIT); }
    }
    if (box.set) dirty.add(box.x0, box.y0, box.x1, box.y1);
    box = FRect{};
    pxq.clear();
    last = pts[0]; acc = 0; acc2 = 0;
    dab(pts[0].x, pts[0].y, pts[0].p);
    if (dualActive()) dualDabs(pts[0].x, pts[0].y, pts[0].p);
    for (size_t i = 1; i < pts.size(); ++i) seg(pts[i]);
    sm = raw = pts.back();
}

void Canvas::flushDabs() {
    if (selStroke) {
        if (!upd.set) return;
        Rect r = clampR(upd);
        upd = FRect{};
        if (r.empty()) return;
        std::vector<uint8_t> rgba(size_t(r.w()) * r.h() * 4);
        for (int y = r.y0; y < r.y1; ++y) for (int x = r.x0; x < r.x1; ++x) {
            uint8_t v = sel[size_t(y) * w + x];
            uint8_t* o = &rgba[(size_t(y - r.y0) * r.w() + (x - r.x0)) * 4];
            o[0] = o[1] = o[2] = o[3] = v;
        }
        write(selTex, r, rgba);
        selRefresh(false);
        return;
    }
    if (cpu) {
        if (!upd.set) return;
        Rect r = clampR(upd);
        upd = FRect{};
        if (r.empty()) return;
        cpuLoad(r.x0, r.y0, r.x1, r.y1);   // прямоугольник обновления шире следа кисти: недостающие плитки — с видеокарты, как есть
        write(active().t, r, toBytes(fbuf, w, r));
        return;
    }
    if (!pendingDual.empty() && dualTex.tex) { target(dualTex); drawDabs(pendingDual, sdual, false); }
    pendingDual.clear();
    if (pending.empty()) return;
    target(stroke);
    drawDabs(pending, stip, true);
}

// Отпечатки в текущую цель: main — основная кисть (текстура, цвет, отражения); иначе — вторая форма, белая маска.
void Canvas::drawDabs(std::vector<Dab>& v, const TipTex& tip, bool main) {
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progDab);
    glUniform2f(glGetUniformLocation(progDab, "uSize"), (float)w, (float)h);
    glUniform1i(glGetUniformLocation(progDab, "uPix"), sb.pixel ? 1 : 0);
    glUniform1i(glGetUniformLocation(progDab, "uPixRound"), sb.pxRound ? 1 : 0);
    glUniform1i(glGetUniformLocation(progDab, "uTip"), tip.mask ? 1 : 0);
    glUniform1i(glGetUniformLocation(progDab, "uKeep"), (main && sb.keep && tip.mask && !serase) ? 1 : 0);
    {   // текстура кисти
        bool on = main && spat && !sb.tex.empty();
        glUniform1i(glGetUniformLocation(progDab, "uPatOn"), on ? 1 : 0);
        glUniform1i(glGetUniformLocation(progDab, "uPat"), 2);
        glUniform1i(glGetUniformLocation(progDab, "uPatMode"), sb.texMode);
        glUniform1i(glGetUniformLocation(progDab, "uPatInv"), sb.texInvert ? 1 : 0);
        glUniform2f(glGetUniformLocation(progDab, "uPatSize"), spatW * std::max(.05f, sb.texScale), spatH * std::max(.05f, sb.texScale));
        glUniform1f(glGetUniformLocation(progDab, "uPatBright"), sb.texBright);
        glUniform1f(glGetUniformLocation(progDab, "uPatContrast"), sb.texContrast);
        bindTex(2, on ? spat : 0);
        glActiveTexture(GL_TEXTURE0);
    }
    glUniform2f(glGetUniformLocation(progDab, "uFlip"), main && sb.flipX ? -1.f : 1.f, main && sb.flipY ? -1.f : 1.f);
    glUniform1i(glGetUniformLocation(progDab, "uTipTex"), 0);
    glUniform1i(glGetUniformLocation(progDab, "uTipCol"), 1);
    bindTex(0, tip.mask);
    bindTex(1, tip.color ? tip.color : tip.mask);   // у белой формы цвет — сама маска (белый с прозрачностью)
    glBindVertexArray(vaoDab);
    glBindBuffer(GL_ARRAY_BUFFER, vboDab);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Dab), v.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)v.size());
    glDisable(GL_BLEND);
    v.clear();
}

Rect Canvas::clampR(const FRect& f) const {
    if (!f.set) return {};
    Rect r{(int)std::floor(f.x0), (int)std::floor(f.y0), (int)std::ceil(f.x1), (int)std::ceil(f.y1)};
    r.x0 = std::clamp(r.x0, 0, w); r.x1 = std::clamp(r.x1, 0, w);
    r.y0 = std::clamp(r.y0, 0, h); r.y1 = std::clamp(r.y1, 0, h);
    return r;
}

static std::vector<uint8_t> subRect(const RawBuf<uint8_t>& full, int W, const Rect& r) {
    std::vector<uint8_t> o(size_t(r.w()) * r.h() * 4);
    for (int y = r.y0; y < r.y1; ++y) std::memcpy(&o[size_t(y - r.y0) * r.w() * 4], &full[(size_t(y) * W + r.x0) * 4], size_t(r.w()) * 4);
    return o;
}

void Canvas::endStroke() {
    if (!drawing) return;
    if (vdraw || verase) { if (sb.stab > 0) vecAdd(raw); vecEnd(false); return; }
    if (sb.stab > 0) seg(raw);
    if (sb.pixel) pxFlush();
    flushDabs();
    drawing = false;
    if (selStroke) {
        selStroke = false; selOrig.clear();
        if (sb.kind == K_SELPEN && selFillInside) selFillHoles(clampR(box));
        selRefresh(true);
        return;
    }
    Rect r = clampR(box);
    Layer& L = active();
    if (cpu) {
        cpu = false;
        if (!r.empty()) {
            UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = r; e.label = sb.name.empty() ? "Мазок" : sb.name;
            cpuLoad(r.x0, r.y0, r.x1, r.y1);
            e.b = subRect(corig, w, r); e.a = toBytes(fbuf, w, r);
            push(std::move(e));
            dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
            modified = true;
        }
        patch.clear(); wt.clear(); cTileOk.clear(); cTilesW = 0;   // fbuf и corig остаются выделенными до следующего мазка
        return;
    }
    if (r.empty()) return;
    UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = r; e.label = nextLabel.empty() ? (sb.name.empty() ? std::string("Мазок") : sb.name) : nextLabel;
    e.b = read(L.t, r);
    Tex& tmp = levelTex(0)[0];
    glDisable(GL_BLEND);
    scissor(r);
    layerPass(nullptr, L, tmp, true, nullptr, false, true);
    copyPass(tmp, L.t);
    glDisable(GL_SCISSOR_TEST);
    e.a = read(L.t, r);
    push(std::move(e));
    dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
    modified = true;
}

void Canvas::cancelStroke() {
    if (!drawing) return;
    if (vdraw || verase) { vecEnd(true); return; }
    pending.clear(); pxq.clear(); drawing = false;
    if (selStroke) { selStroke = false; sel = selOrig; selOrig.clear(); selRefresh(true); return; }
    if (cpu) {
        cpu = false;
        if (box.set) { Rect r = clampR(box); if (!r.empty()) { cpuLoad(r.x0, r.y0, r.x1, r.y1); write(active().t, r, subRect(corig, w, r)); } }   // только то, что успели изменить
        patch.clear(); wt.clear(); cTileOk.clear(); cTilesW = 0;
    }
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

void Canvas::layerPass(const Tex* back, const Layer& L, Tex& dst, bool withStroke, const Tex* clip, bool adjust, bool rawPass) {
    target(dst);
    GLuint p = progLayer;
    glUseProgram(p);
    auto U = [&](const char* n) { return glGetUniformLocation(p, n); };
    glUniform1i(U("uBack"), 0);
    glUniform1i(U("uLayer"), 1);
    glUniform1i(U("uStroke"), 2);
    glUniform1i(U("uClip"), 3);
    glUniform1i(U("uSel"), 4);
    glUniform1i(U("uHasBack"), back ? 1 : 0);
    glUniform1i(U("uUseStroke"), withStroke ? 1 : 0);
    glUniform1i(U("uErase"), serase ? 1 : 0);
    glUniform1i(U("uLockA"), L.lockA ? 1 : 0);
    glUniform1i(U("uMode"), rawPass ? 0 : L.blend);
    glUniform1i(U("uClipOn"), (clip && !rawPass) ? 1 : 0);
    glUniform1i(U("uAdjOn"), adjust ? 1 : 0);
    glUniform4f(U("uA1"), adj.hue, adj.sat, adj.light, adj.contrast);
    glUniform4f(U("uA2"), adj.black, adj.white, adj.gamma, adj.invert ? 1.f : 0.f);
    glUniform1f(U("uSOp"), sb.op);
    glUniform1i(U("uGrainTex"), 5);
    bool lutOn = adjust && !adj.lutId();
    if (lutOn && (!lutReady || std::memcmp(&lutFor, &adj, sizeof adj) != 0)) {   // таблица кривых и баланса: 256 значений на канал
        uint8_t lut[256 * 4];
        for (int i = 0; i < 256; ++i) {
            float v = i / 255.f;
            float ws = (1 - v) * (1 - v), wh = v * v, wm = 2 * v * (1 - v);   // доли теней, средних, светов
            for (int c = 0; c < 3; ++c) {
                float o = curveEval(adj.cx[c + 1], adj.cy[c + 1], adj.cn[c + 1], curveEval(adj.cx[0], adj.cy[0], adj.cn[0], v));
                o += (ws * adj.bal[0][c] + wm * adj.bal[1][c] + wh * adj.bal[2][c]) * .35f;
                lut[i * 4 + c] = (uint8_t)std::lround(std::clamp(o, 0.f, 1.f) * 255);
            }
            lut[i * 4 + 3] = 255;
        }
        if (!lutTex.tex) lutTex = makeTex(256, 1, false, lut);
        else { glBindTexture(GL_TEXTURE_2D, lutTex.tex); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, lut); }
        lutFor = adj; lutReady = true;
        target(dst);   // makeTex переключает буфер кадра — вернуть свой
    }
    glUniform1i(U("uLut"), 6);
    glUniform1i(U("uLutOn"), lutOn ? 1 : 0);
    bindTex(6, lutOn ? lutTex.tex : whiteTex);
    bool gmOn = adjust && adj.gm && adj.gn >= 2;
    if (gmOn && (!gmReady || std::memcmp(&gmFor, &adj, sizeof adj) != 0)) {   // полоса карты градиента: 256 цветов
        uint8_t g[256 * 4];
        for (int i = 0; i < 256; ++i) {
            float t = i / 255.f, c[3];
            adj.gmColor(adj.gmRev ? 1 - t : t, c);
            for (int k = 0; k < 3; ++k) g[i * 4 + k] = (uint8_t)std::lround(std::clamp(c[k], 0.f, 1.f) * 255);
            g[i * 4 + 3] = 255;
        }
        if (!gmTex.tex) gmTex = makeTex(256, 1, false, g);
        else { glBindTexture(GL_TEXTURE_2D, gmTex.tex); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, g); }
        gmFor = adj; gmReady = true;
        target(dst);   // makeTex переключает буфер кадра — вернуть свой
    }
    glUniform1i(U("uGm"), 7);
    glUniform1i(U("uGmOn"), gmOn ? 1 : 0);
    glUniform1f(U("uGmAmt"), std::clamp(adj.gmAmt, 0.f, 1.f));
    bindTex(7, gmOn ? gmTex.tex : whiteTex);
    glUniform1f(U("uGrain"), withStroke && sb.kind == K_NORMAL ? std::clamp(sb.grain, 0.f, 1.f) : 0.f);
    glUniform1f(U("uGrainScale"), std::clamp(sb.grainScale, .1f, 8.f));
    {
        bool dOn = withStroke && sb.dual && sb.kind == K_NORMAL && dualTex.tex;
        glUniform1i(U("uDual"), 8);
        glUniform1i(U("uDualOn"), dOn ? 1 : 0);
        glUniform1i(U("uDualMode"), sb.dualMode);
        bindTex(8, dOn ? dualTex.tex : whiteTex);
        glActiveTexture(GL_TEXTURE0);
    }
    glUniform1f(U("uWet"), withStroke && sb.wet && sb.kind == K_NORMAL ? std::clamp(sb.wetAmount, 0.f, 1.f) : 0.f);
    glUniform1f(U("uWetR"), std::clamp(sb.size * .3f, 2.f, 60.f));
    glUniform2f(U("uDocSize"), (float)w, (float)h);
    bindTex(5, grainTex);
    glUniform1f(U("uLOp"), rawPass ? 1.f : L.op);
    bindTex(0, back ? back->tex : whiteTex);
    bindTex(1, L.t.tex);
    bindTex(2, stroke.tex);
    bindTex(3, clip ? clip->tex : whiteTex);
    bindTex(4, sel.empty() ? whiteTex : selTex.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// Слои уровня depth в [lo, hi) — снизу вверх в dst. Папка сначала собирает своё содержимое в свою текстуру.
void Canvas::composeLevel(int lo, int hi, int depth, Tex& dst, const Rect& r) {
    std::vector<int> items;
    for (int i = lo; i < hi; ++i) if (layers[i]->depth == depth) items.push_back(i);
    struct It { int i, pos, base; };
    std::vector<It> list;
    int base = -1;
    for (int k = 0; k < (int)items.size(); ++k) {
        int i = items[k];
        const Layer& L = *layers[i];
        if (!L.clip) base = i;
        if (!L.vis) continue;
        if (L.clip) {
            if (base < 0 || !layers[base]->vis) continue;
            list.push_back({i, k, base});
        } else list.push_back({i, k, -1});
    }
    scissor(r);
    if (list.empty()) { target(dst); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST); return; }
    const Tex* src = nullptr;
    for (size_t k = 0; k < list.size(); ++k) {
        const It& it = list[k];
        Layer& L = *layers[it.i];
        if (L.folder) {
            int childLo = it.pos == 0 ? lo : items[it.pos - 1] + 1;
            composeLevel(childLo, it.i, depth + 1, L.t, r);
            scissor(r);
        }
        Tex* tmp = levelTex(depth);
        Tex& out = (k + 1 == list.size()) ? dst : tmp[k & 1];
        bool act = it.i == ai && !L.folder;
        layerPass(src, L, out, act && drawing && !cpu && !vdraw && !verase, it.base >= 0 ? &layers[it.base]->t : nullptr, act && adjPreview, false);
        src = &out;
    }
    glDisable(GL_SCISSOR_TEST);
}

void Canvas::update() {
    if (layers.empty()) return;
    flushDabs();
    glDisable(GL_BLEND);
    Rect r;
    if (fullDirty) r = Rect{0, 0, w, h};
    else if (dirty.set) r = clampR(dirty);
    fullDirty = false;
    dirty = FRect{};
    if (!r.empty()) {
        ++version;
        composeLevel(0, (int)layers.size(), 0, comp, r);
        if (!drawing) thumbsDirty = true;
    }
    if (thumbsDirty && !drawing) {
        thumbsDirty = false;
        glUseProgram(progThumb);
        glUniform1i(glGetUniformLocation(progThumb, "uSrc"), 0);
        glUniform2f(glGetUniformLocation(progThumb, "uStep"), 1.f / kThumbW, 1.f / kThumbH);
        glBindVertexArray(vaoQuad);
        for (auto& L : layers) { target(L->thumb); bindTex(0, L->t.tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
        glUniform2f(glGetUniformLocation(progThumb, "uStep"), 1.f / nav.w, 1.f / nav.h);
        target(nav); bindTex(0, comp.tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

std::vector<uint8_t> Canvas::smallRGBA(int maxSide, int& ow, int& oh) {
    update();
    float s = std::min(1.f, std::min((float)maxSide / w, (float)maxSide / h));
    ow = std::max(2, (int)std::lround(w * s) & ~1); oh = std::max(2, (int)std::lround(h * s) & ~1);
    if (tlTex.w != ow || tlTex.h != oh) { freeTex(tlTex); tlTex = makeTex(ow, oh, false); }
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    glUseProgram(progThumb);
    glUniform1i(glGetUniformLocation(progThumb, "uSrc"), 0);
    glUniform2f(glGetUniformLocation(progThumb, "uStep"), 1.f / ow, 1.f / oh);
    glBindVertexArray(vaoQuad);
    target(tlTex); bindTex(0, comp.tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    auto px = read(tlTex, Rect{0, 0, ow, oh});
    for (size_t i = 0; i < px.size(); i += 4) {   // premultiplied поверх белого
        unsigned a = px[i + 3];
        for (int k = 0; k < 3; ++k) px[i + k] = (uint8_t)std::min(255u, px[i + k] + (255 - a));
        px[i + 3] = 255;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return px;
}

void Canvas::drawView(const float m[9], int fbw, int fbh, float zoom, bool dark, bool gray, GLuint fbo) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, fbw, fbh);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progView);
    glUniformMatrix3fv(glGetUniformLocation(progView, "uM"), 1, 1, m);
    glUniform2f(glGetUniformLocation(progView, "uDoc"), (float)w, (float)h);
    glUniform1f(glGetUniformLocation(progView, "uMargin"), 40.f / zoom);
    glUniform1f(glGetUniformLocation(progView, "uZoom"), zoom);
    glUniform1i(glGetUniformLocation(progView, "uTaps"), std::clamp(viewTaps, 1, 6));
    glUniform1i(glGetUniformLocation(progView, "uDark"), dark ? 1 : 0);
    glUniform1i(glGetUniformLocation(progView, "uGray"), gray ? 1 : 0);
    glUniform1i(glGetUniformLocation(progView, "uComp"), 0);
    bool hatch = selHatch && !sel.empty() && selTex.tex;
    glUniform1i(glGetUniformLocation(progView, "uHatch"), hatch ? 1 : 0);
    glUniform1i(glGetUniformLocation(progView, "uSelV"), 1);
    bindTex(1, hatch ? selTex.tex : whiteTex);
    bindTex(0, comp.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, zoom >= (crisp ? 1.01f : 2.f) ? GL_NEAREST : GL_LINEAR);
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

// ---------------------------------------------------------------- заливка и волшебная палочка
// src: 0 — текущий слой, 1 — всё видимое
bool Canvas::flood(int sx, int sy, float tol, int srcMode, std::vector<uint8_t>& mask, Rect& bb, int gap) {
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return false;
    if (gap > 0) {   // закрытие зазоров: стены (линии) мысленно утолщаем на gap — заливка не протекает через дырки уже 2·gap,
                     // потом возвращаем ей эти gap пикселей у самых линий
        std::vector<uint8_t> open;
        Rect obb;
        if (!flood(sx, sy, tol, srcMode, open, obb, 0)) return false;   // без зазоров — чтобы узнать «свой» цвет
        update();
        Rect full{0, 0, w, h};
        std::vector<uint8_t> src = read(srcMode == 1 ? comp : active().t, full);
        const size_t N = size_t(w) * h;
        const uint8_t* seed = &src[(size_t(sy) * w + sx) * 4];
        int lim = (int)std::lround(std::clamp(tol, 0.f, 1.f) * 255);
        std::vector<uint8_t> isOpen(N);
        for (size_t i = 0; i < N; ++i) {
            const uint8_t* p = &src[i * 4];
            isOpen[i] = std::abs(p[0] - seed[0]) <= lim && std::abs(p[1] - seed[1]) <= lim && std::abs(p[2] - seed[2]) <= lim && std::abs(p[3] - seed[3]) <= lim;
        }
        // расстояние до ближайшей стены (фаска 3-4, в «шагах» ×3)
        const int INF = 1 << 28;
        std::vector<int> d(N);
        for (size_t i = 0; i < N; ++i) d[i] = isOpen[i] ? INF : 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int& v = d[size_t(y) * w + x];
            if (!v) continue;
            if (x > 0) v = std::min(v, d[size_t(y) * w + x - 1] + 3);
            if (y > 0) {
                v = std::min(v, d[size_t(y - 1) * w + x] + 3);
                if (x > 0) v = std::min(v, d[size_t(y - 1) * w + x - 1] + 4);
                if (x < w - 1) v = std::min(v, d[size_t(y - 1) * w + x + 1] + 4);
            }
        }
        for (int y = h - 1; y >= 0; --y) for (int x = w - 1; x >= 0; --x) {
            int& v = d[size_t(y) * w + x];
            if (!v) continue;
            if (x < w - 1) v = std::min(v, d[size_t(y) * w + x + 1] + 3);
            if (y < h - 1) {
                v = std::min(v, d[size_t(y + 1) * w + x] + 3);
                if (x < w - 1) v = std::min(v, d[size_t(y + 1) * w + x + 1] + 4);
                if (x > 0) v = std::min(v, d[size_t(y + 1) * w + x - 1] + 4);
            }
        }
        int lim3 = gap * 3;
        size_t s0 = size_t(sy) * w + sx;
        if (d[s0] <= lim3) {   // щёлкнули у самой линии — ищем рядом место посвободнее
            int best = -1; size_t bi = s0;
            for (int dy = -gap * 2; dy <= gap * 2; ++dy) for (int dx = -gap * 2; dx <= gap * 2; ++dx) {
                int x = sx + dx, y = sy + dy;
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                size_t i = size_t(y) * w + x;
                if (open[i] && d[i] > lim3 && (best < 0 || dx * dx + dy * dy < best)) { best = dx * dx + dy * dy; bi = i; }
            }
            if (best < 0) { mask.swap(open); bb = obb; return true; }   // места нет — обычная заливка
            s0 = bi;
        }
        // заливка по «утолщённым» стенам (4-связность)
        mask.assign(N, 0);
        std::vector<size_t> st{s0};
        mask[s0] = 255;
        while (!st.empty()) {
            size_t i = st.back(); st.pop_back();
            int x = int(i % w), y = int(i / w);
            auto go = [&](int nx, int ny) {
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) return;
                size_t j = size_t(ny) * w + nx;
                if (!mask[j] && d[j] > lim3) { mask[j] = 255; st.push_back(j); }
            };
            go(x - 1, y); go(x + 1, y); go(x, y - 1); go(x, y + 1);
        }
        // вернуть край: на gap шагов по своему цвету — заливка снова доходит до линий
        std::vector<size_t> front;
        for (size_t i = 0; i < N; ++i) if (mask[i]) front.push_back(i);
        for (int g = 0; g < gap + 1 && !front.empty(); ++g) {
            std::vector<size_t> nf;
            for (size_t i : front) {
                int x = int(i % w), y = int(i / w);
                for (int k = 0; k < 4; ++k) {
                    int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    size_t j = size_t(ny) * w + nx;
                    if (!mask[j] && isOpen[j]) { mask[j] = 255; nf.push_back(j); }
                }
            }
            front.swap(nf);
        }
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (mask[size_t(y) * w + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        if (x1 < 0) return false;
        bb = Rect{x0, y0, x1 + 1, y1 + 1};
        return true;
    }
    update();
    Rect full{0, 0, w, h};
    std::vector<uint8_t> src = read(srcMode == 1 ? comp : active().t, full);
    const size_t N = size_t(w) * h;
    auto px = [&](size_t i) { return &src[i * 4]; };
    const uint8_t* seed = px(size_t(sy) * w + sx);
    uint8_t s0 = seed[0], s1 = seed[1], s2 = seed[2], s3 = seed[3];
    int lim = (int)std::lround(std::clamp(tol, 0.f, 1.f) * 255);
    auto same = [&](size_t i) {
        const uint8_t* p = px(i);
        return std::abs(p[0] - s0) <= lim && std::abs(p[1] - s1) <= lim && std::abs(p[2] - s2) <= lim && std::abs(p[3] - s3) <= lim;
    };
    mask.assign(N, 0);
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
        for (int i = l; i <= r; ++i) mask[row + i] = 255;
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
    bb = Rect{x0, y0, x1 + 1, y1 + 1};
    return count > 0;
}

long Canvas::fill(float fx, float fy, const float rgb[3], float tol, int all, int grow, float opacity, int gap) {
    int sx = (int)std::floor(fx), sy = (int)std::floor(fy);
    if (drawing || !canPaint()) return 0;
    std::vector<uint8_t> mask;
    Rect bb;
    if (!flood(sx, sy, tol, all, mask, bb, gap)) return 0;
    int x0 = bb.x0, y0 = bb.y0, x1 = bb.x1 - 1, y1 = bb.y1 - 1;
    for (int g = 0; g < grow; ++g) {   // расширяем край, чтобы не было светлой каймы у сглаженных линий
        std::vector<uint8_t> m2 = mask;
        int gx0 = std::max(0, x0 - 1), gx1 = std::min(w - 1, x1 + 1), gy0 = std::max(0, y0 - 1), gy1 = std::min(h - 1, y1 + 1);
        for (int y = gy0; y <= gy1; ++y) for (int x = gx0; x <= gx1; ++x) {
            if (mask[size_t(y) * w + x]) continue;
            bool nb = (x > 0 && mask[size_t(y) * w + x - 1]) || (x < w - 1 && mask[size_t(y) * w + x + 1]) ||
                      (y > 0 && mask[size_t(y - 1) * w + x]) || (y < h - 1 && mask[size_t(y + 1) * w + x]);
            if (nb) m2[size_t(y) * w + x] = 255;
        }
        mask.swap(m2);
        x0 = gx0; x1 = gx1; y0 = gy0; y1 = gy1;
    }
    return applyFill(active(), mask, Rect{x0, y0, x1 + 1, y1 + 1}, rgb, opacity);
}

// Заливка лассо: многоугольник (x, y по очереди, координаты холста), 4×4 пробы на пиксель — сглаженный край.
long Canvas::fillPoly(const std::vector<float>& xy, const float rgb[3], float opacity) {
    if (drawing || !canPaint() || xy.size() < 6) return 0;
    size_t n = xy.size() / 2;
    float fx0 = 1e9f, fy0 = 1e9f, fx1 = -1e9f, fy1 = -1e9f;
    for (size_t i = 0; i < n; ++i) { fx0 = std::min(fx0, xy[i * 2]); fx1 = std::max(fx1, xy[i * 2]); fy0 = std::min(fy0, xy[i * 2 + 1]); fy1 = std::max(fy1, xy[i * 2 + 1]); }
    Rect r{std::max(0, (int)std::floor(fx0)), std::max(0, (int)std::floor(fy0)), std::min(w, (int)std::ceil(fx1) + 1), std::min(h, (int)std::ceil(fy1) + 1)};
    if (r.empty()) return 0;
    std::vector<uint8_t> mask(size_t(w) * h, 0);
    const int SS = 4;
    std::vector<float> xs;
    std::vector<int> cov(size_t(r.w()), 0);
    for (int y = r.y0; y < r.y1; ++y) {
        std::fill(cov.begin(), cov.end(), 0);
        for (int sy = 0; sy < SS; ++sy) {
            float py = y + (sy + .5f) / SS;
            xs.clear();
            for (size_t i = 0; i < n; ++i) {   // пересечения строки с рёбрами
                float ax = xy[i * 2], ay = xy[i * 2 + 1], bx = xy[((i + 1) % n) * 2], by = xy[((i + 1) % n) * 2 + 1];
                if ((ay <= py) != (by <= py)) xs.push_back(ax + (py - ay) * (bx - ax) / (by - ay));
            }
            std::sort(xs.begin(), xs.end());
            for (size_t k = 0; k + 1 < xs.size(); k += 2)   // чётно-нечётное правило: внутри между парами
                for (int sx = 0; sx < SS; ++sx) {
                    int xa = (int)std::ceil((xs[k] - r.x0) * SS - .5f), xb = (int)std::floor((xs[k + 1] - r.x0) * SS - .5f);
                    for (int q = std::max(0, xa); q <= std::min(r.w() * SS - 1, xb); ++q) if (q % SS == sx) cov[q / SS]++;
                }
        }
        for (int x = 0; x < r.w(); ++x) mask[size_t(y) * w + r.x0 + x] = (uint8_t)std::min(255, cov[x] * 255 / (SS * SS));
    }
    return applyFill(active(), mask, r, rgb, opacity);
}

long Canvas::applyFill(Layer& L, const std::vector<uint8_t>& mask, Rect r, const float rgb[3], float opacity) {
    int x0 = r.x0, y0 = r.y0, x1 = r.x1 - 1, y1 = r.y1 - 1;
    std::vector<uint8_t> before = read(L.t, r), out = before;
    float a = std::clamp(opacity, 0.f, 1.f);
    long count = 0;
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        size_t i = size_t(y) * w + x;
        if (!mask[i]) continue;
        float k = a * (mask[i] / 255.f) * (sel.empty() ? 1.f : sel[i] / 255.f);
        if (k <= 0) continue;
        ++count;
        uint8_t* d = &out[(size_t(y - y0) * r.w() + (x - x0)) * 4];
        float n[4] = {rgb[0] * 255 * k + d[0] * (1 - k), rgb[1] * 255 * k + d[1] * (1 - k), rgb[2] * 255 * k + d[2] * (1 - k), 255 * k + d[3] * (1 - k)};
        if (L.lockA) { float oa = d[3]; if (n[3] > .5f) { for (int c = 0; c < 3; ++c) n[c] *= oa / n[3]; n[3] = oa; } else n[0] = n[1] = n[2] = n[3] = 0; }
        for (int c = 0; c < 4; ++c) d[c] = (uint8_t)std::clamp(std::lround(n[c]), 0L, 255L);
    }
    if (!count) return 0;
    write(L.t, r, out);
    pushPixels(L, r, std::move(before), std::move(out));
    return count;
}

// ---------------------------------------------------------------- выделение
void Canvas::setSel(std::vector<uint8_t>&& m, int mode, bool makeTexture) {
    const size_t N = size_t(w) * h;
    if (mode != 0 && !sel.empty()) {
        for (size_t i = 0; i < N; ++i) {
            if (mode == 1) m[i] = std::max(m[i], sel[i]);
            else if (mode == 2) m[i] = (uint8_t)(sel[i] * (255 - m[i]) / 255);
            else m[i] = std::min(m[i], sel[i]);
        }
    } else if (mode == 2) m.assign(N, 0);   // вычитать не из чего
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = &m[size_t(y) * w];
        int a = 0;
        while (a < w && !row[a]) ++a;
        if (a == w) continue;
        int b = w - 1;
        while (!row[b]) --b;
        x0 = std::min(x0, a); x1 = std::max(x1, b); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    if (x1 < 0) {
        if (!makeTexture) { sel = std::move(m); selEdges.clear(); selBox = {}; return; }   // кисть выделения ещё рисует
        selNone(); return;
    }
    sel = std::move(m);
    selBox = Rect{x0, y0, x1 + 1, y1 + 1};
    if (makeTexture) {
        std::vector<uint8_t> rgba(N * 4);
        for (size_t i = 0; i < N; ++i) { uint8_t v = sel[i]; rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = rgba[i * 4 + 3] = v; }
        freeTex(selTex);
        selTex = makeTex(w, h, false, rgba.data());
    }
    // граница: отрезки между пикселями внутри и снаружи
    selEdges.clear();
    auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && sel[size_t(y) * w + x] >= 128; };
    for (int y = selBox.y0; y <= selBox.y1; ++y) {
        int run = -1;
        for (int x = selBox.x0; x <= selBox.x1; ++x) {
            bool e = x < selBox.x1 && in(x, y - 1) != in(x, y);
            if (e && run < 0) run = x;
            if (!e && run >= 0) { selEdges.insert(selEdges.end(), {(float)run, (float)y, (float)x, (float)y}); run = -1; }
        }
    }
    for (int x = selBox.x0; x <= selBox.x1; ++x) {
        int run = -1;
        for (int y = selBox.y0; y <= selBox.y1; ++y) {
            bool e = y < selBox.y1 && in(x - 1, y) != in(x, y);
            if (e && run < 0) run = y;
            if (!e && run >= 0) { selEdges.insert(selEdges.end(), {(float)x, (float)run, (float)x, (float)y}); run = -1; }
        }
    }
    fullDirty = true;
}

void Canvas::selShape(const std::vector<float>& xy, int mode) {
    size_t n = xy.size() / 2;
    std::vector<uint8_t> m(size_t(w) * h, 0);
    if (n >= 3) {
        float fy0 = 1e9f, fy1 = -1e9f;
        for (size_t i = 0; i < n; ++i) { fy0 = std::min(fy0, xy[i * 2 + 1]); fy1 = std::max(fy1, xy[i * 2 + 1]); }
        int y0 = std::max(0, (int)std::floor(fy0)), y1 = std::min(h, (int)std::ceil(fy1));
        std::vector<float> cov(w), xs;
        const int SUB = 4;
        for (int y = y0; y < y1; ++y) {
            std::fill(cov.begin(), cov.end(), 0.f);
            bool any = false;
            for (int s = 0; s < SUB; ++s) {
                float yy = y + (s + .5f) / SUB;
                xs.clear();
                for (size_t i = 0; i < n; ++i) {
                    float ax = xy[i * 2], ay = xy[i * 2 + 1], bx = xy[((i + 1) % n) * 2], by = xy[((i + 1) % n) * 2 + 1];
                    if ((ay <= yy && by > yy) || (by <= yy && ay > yy)) xs.push_back(ax + (yy - ay) * (bx - ax) / (by - ay));
                }
                std::sort(xs.begin(), xs.end());
                for (size_t k = 0; k + 1 < xs.size(); k += 2) {
                    float a = std::clamp(xs[k], 0.f, (float)w), b = std::clamp(xs[k + 1], 0.f, (float)w);
                    if (b <= a) continue;
                    any = true;
                    int ia = (int)a, ib = (int)b;
                    const float q = 1.f / SUB;
                    if (ia == ib) { if (ia < w) cov[ia] += (b - a) * q; continue; }
                    cov[ia] += (ia + 1 - a) * q;
                    for (int x = ia + 1; x < ib; ++x) cov[x] += q;
                    if (ib < w) cov[ib] += (b - ib) * q;
                }
            }
            if (any) for (int x = 0; x < w; ++x) m[size_t(y) * w + x] = (uint8_t)std::lround(std::clamp(cov[x], 0.f, 1.f) * 255);
        }
    }
    setSel(std::move(m), mode);
}

void Canvas::selRect(float x0, float y0, float x1, float y1, int mode, bool ellipse) {
    if (x1 < x0) std::swap(x0, x1);
    if (y1 < y0) std::swap(y0, y1);
    std::vector<float> xy;
    if (ellipse) {
        float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, rx = (x1 - x0) / 2, ry = (y1 - y0) / 2;
        for (int i = 0; i < 128; ++i) { float t = i * 6.2831853f / 128; xy.push_back(cx + std::cos(t) * rx); xy.push_back(cy + std::sin(t) * ry); }
    } else xy = {x0, y0, x1, y0, x1, y1, x0, y1};
    selShape(xy, mode);
}

long Canvas::selWand(float x, float y, float tol, bool all, int mode) {
    std::vector<uint8_t> mask;
    Rect bb;
    if (!flood((int)std::floor(x), (int)std::floor(y), tol, all, mask, bb)) return 0;
    long n = 0;
    for (uint8_t v : mask) n += v ? 1 : 0;
    setSel(std::move(mask), mode);
    return n;
}

// Точное евклидово расстояние (Felzenszwalb–Huttenlocher), одна строка
static void edt1(const float* f, float* d, int n, int* v, float* z) {
    int k = 0;
    v[0] = 0; z[0] = -1e30f; z[1] = 1e30f;
    auto sx = [&](int q, int p) { return (float)(((double)f[q] + (double)q * q - (double)f[p] - (double)p * p) / (2.0 * q - 2.0 * p)); };
    for (int q = 1; q < n; ++q) {
        float s = sx(q, v[k]);
        while (s <= z[k]) { --k; s = sx(q, v[k]); }
        ++k; v[k] = q; z[k] = s; z[k + 1] = 1e30f;
    }
    k = 0;
    for (int q = 0; q < n; ++q) { while (z[k + 1] < q) ++k; float dq = float(q - v[k]); d[q] = dq * dq + f[v[k]]; }
}
// квадрат расстояния до ближайшего пикселя, где inside(i) истинно
static std::vector<float> edt2(int w, int h, const std::function<bool(size_t)>& inside) {
    const float INF = 1e10f;
    std::vector<float> g(size_t(w) * h);
    for (size_t i = 0; i < g.size(); ++i) g[i] = inside(i) ? 0.f : INF;
    Pool::get().run(w, [&](int x0, int x1) {   // столбцы
        std::vector<float> f(h), d(h), z(h + 1); std::vector<int> v(h);
        for (int x = x0; x < x1; ++x) {
            for (int y = 0; y < h; ++y) f[y] = g[size_t(y) * w + x];
            edt1(f.data(), d.data(), h, v.data(), z.data());
            for (int y = 0; y < h; ++y) g[size_t(y) * w + x] = d[y];
        }
    });
    Pool::get().run(h, [&](int y0, int y1) {   // строки
        std::vector<float> f(w), d(w), z(w + 1); std::vector<int> v(w);
        for (int y = y0; y < y1; ++y) {
            std::memcpy(f.data(), &g[size_t(y) * w], w * sizeof(float));
            edt1(f.data(), d.data(), w, v.data(), z.data());
            std::memcpy(&g[size_t(y) * w], d.data(), w * sizeof(float));
        }
    });
    return g;
}

void Canvas::selGrow(float r) {
    if (sel.empty() || r == 0) return;
    std::vector<uint8_t> m(sel.size());
    if (r > 0) {
        auto d = edt2(w, h, [&](size_t i) { return sel[i] >= 128; });
        for (size_t i = 0; i < m.size(); ++i) {
            float v = std::clamp(r - std::sqrt(d[i]) + .5f, 0.f, 1.f) * 255;
            m[i] = (uint8_t)std::max<float>(sel[i], v);
        }
    } else {
        auto d = edt2(w, h, [&](size_t i) { return sel[i] < 128; });
        for (size_t i = 0; i < m.size(); ++i) {
            float v = std::clamp(std::sqrt(d[i]) + r + .5f, 0.f, 1.f) * 255;
            m[i] = (uint8_t)std::min<float>(sel[i], v);
        }
    }
    setSel(std::move(m), 0);
}

void Canvas::selFeather(float r) {
    if (sel.empty() || r < .5f) return;
    // гаусс ≈ три прохода прямоугольного размытия по строкам и столбцам
    std::vector<float> a(sel.begin(), sel.end()), b(a.size());
    int br = std::max(1, (int)std::lround(r * .58f));
    auto pass = [&](bool rows) {
        int n = rows ? h : w, len = rows ? w : h;
        Pool::get().run(n, [&](int i0, int i1) {
            std::vector<float> line(len), out(len);
            for (int i = i0; i < i1; ++i) {
                for (int k = 0; k < len; ++k) line[k] = rows ? a[size_t(i) * w + k] : a[size_t(k) * w + i];
                float acc = 0; int cnt = 0;
                for (int k = -br; k <= br; ++k) if (k >= 0 && k < len) { acc += line[k]; ++cnt; }
                for (int k = 0; k < len; ++k) {
                    out[k] = acc / std::max(1, cnt);
                    int add = k + br + 1, rem = k - br;
                    if (add < len) { acc += line[add]; ++cnt; }
                    if (rem >= 0) { acc -= line[rem]; --cnt; }
                }
                for (int k = 0; k < len; ++k) (rows ? b[size_t(i) * w + k] : b[size_t(k) * w + i]) = out[k];
            }
        });
        a.swap(b);
    };
    for (int it = 0; it < 3; ++it) { pass(true); pass(false); }
    std::vector<uint8_t> m(sel.size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = (uint8_t)std::clamp(a[i] + .5f, 0.f, 255.f);
    setSel(std::move(m), 0);
}

void Canvas::selAll() { setSel(std::vector<uint8_t>(size_t(w) * h, 255), 0); }
void Canvas::selNone() { sel.clear(); sel.shrink_to_fit(); selEdges.clear(); selBox = {}; freeTex(selTex); fullDirty = true; }
void Canvas::selInvert() {
    if (sel.empty()) { selAll(); return; }
    std::vector<uint8_t> m(sel.size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = 255 - sel[i];
    setSel(std::move(m), 0);
}

std::vector<uint8_t> Canvas::copySel(Rect& r) {
    Layer& L = active();
    update();
    r = sel.empty() ? contentBox(L) : selBox;
    if (r.empty()) return {};
    auto px = read(L.t, r);
    if (!sel.empty())
        for (int y = r.y0; y < r.y1; ++y) for (int x = r.x0; x < r.x1; ++x) {
            unsigned s = sel[size_t(y) * w + x];
            uint8_t* d = &px[(size_t(y - r.y0) * r.w() + (x - r.x0)) * 4];
            for (int c = 0; c < 4; ++c) d[c] = (uint8_t)((d[c] * s + 127) / 255);
        }
    unpremul(px);
    return px;
}

Rect Canvas::contentBox(const Layer& L) {
    auto px = read(L.t, Rect{0, 0, w, h});
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        if (px[(size_t(y) * w + x) * 4 + 3]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return {};
    return Rect{x0, y0, x1 + 1, y1 + 1};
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

void Canvas::pushPixels(Layer& L, const Rect& r, std::vector<uint8_t>&& before, std::vector<uint8_t>&& after) {
    UndoE e; e.t = UndoE::PX; e.id = L.id; e.r = r;
    e.b = std::move(before); e.a = std::move(after);
    push(std::move(e));
    dirty.add((float)r.x0, (float)r.y0, (float)r.x1, (float)r.y1);
    thumbsDirty = true;
    modified = true;
}

// ---------------------------------------------------------------- история
void Canvas::push(UndoE&& e) {
    ++editCount;
    if (e.label.empty()) {
        if (!nextLabel.empty()) e.label = nextLabel;
        else switch (e.t) {
            case UndoE::ADD: e.label = "Новый слой"; break;
            case UndoE::DEL: e.label = "Удалить слой"; break;
            case UndoE::MOVE: case UndoE::ORDER: e.label = "Порядок слоёв"; break;
            case UndoE::RESIZE: e.label = "Размер холста"; break;
            case UndoE::GROUP: e.label = "Изменение"; break;
            default: e.label = "Изменение слоя"; break;
        }
    }
    hist.push_back(std::move(e));
    for (auto& r : redoS) releaseEntry(r, layers);   // отменённое больше не вернуть
    redoS.clear();
    size_t total = 0;
    for (auto& x : hist) total += x.bytes();
    while (hist.size() > 1 && total > kUndoBudget) {
        total -= hist.front().bytes();
        UndoE gone = std::move(hist.front());
        hist.erase(hist.begin());
        histTrimmed = true;
        releaseEntry(gone, layers);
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
    case UndoE::PX: { auto L = byId(e.id); if (L) write(L->t, e.r, u ? e.b : e.a); break; }
    case UndoE::ADD: if (u) rmLayer(e.L); else insLayer(e.L, e.i); break;
    case UndoE::DEL: if (u) insLayer(e.L, e.i); else rmLayer(e.L); break;
    case UndoE::MOVE: {
        int a = u ? e.to : e.from, b = u ? e.from : e.to;
        auto L = layers[a]; layers.erase(layers.begin() + a); layers.insert(layers.begin() + b, L); ai = b; break;
    }
    case UndoE::ORDER: {
        const auto& v = u ? e.ob : e.oa;
        layers.clear();
        for (auto& p : v) { p.first->depth = p.second; layers.push_back(p.first); }
        ai = std::clamp(u ? e.aib : e.aia, 0, (int)layers.size() - 1);
        break;
    }
    case UndoE::RESIZE: {
        for (auto& p : e.texs) { auto L = byId(p.first); if (L) std::swap(L->t, p.second); }
        std::swap(w, e.w0); std::swap(h, e.h0);
        reallocBuffers();
        selNone();
        break;
    }
    case UndoE::VEC: {
        auto L = byId(e.id);
        if (!L) break;
        L->vec = u ? e.vecB : e.vecA;
        L->vs = u ? e.vb : e.va;
        if (L->vec) { if (e.r.empty()) vecRedrawAll(*L); else vecRedraw(*L, e.r); }
        break;
    }
    case UndoE::GROUP:
        if (u) for (auto it = e.items.rbegin(); it != e.items.rend(); ++it) apply(*it, true);
        else for (auto& x : e.items) apply(x, false);
        break;
    }
}

void Canvas::undo() {
    if (drawing) return;
    if (fltId) { liqFree(); filterCancel(); }   // незаконченный фильтр (размытие, градиент, пластика) сначала откатываем — иначе он затрёт отмену
    if (hist.empty()) return;
    UndoE e = std::move(hist.back());
    hist.pop_back();
    apply(e, true);
    redoS.push_back(std::move(e));
    touched();
}
void Canvas::redo() {
    if (drawing) return;
    if (fltId) { liqFree(); filterCancel(); }
    if (redoS.empty()) return;
    UndoE e = std::move(redoS.back());
    redoS.pop_back();
    apply(e, false);
    hist.push_back(std::move(e));
    touched();
}

// ---------------------------------------------------------------- слои
void Canvas::addLayer(LayerP L) {
    if (!L) L = makeLayer("Слой " + std::to_string(++layerN));
    int i = ai + 1;
    L->depth = layers.empty() ? 0 : (active().folder && active().open ? active().depth + 1 : active().depth);
    if (!layers.empty() && active().folder && active().open) i = ai;   // в открытую папку — наверх её содержимого
    insLayer(L, i);
    UndoE e; e.t = UndoE::ADD; e.L = L; e.i = i; push(std::move(e));
    touched();
}

void Canvas::addFolder() {
    UndoE e = orderSnapshot();
    int top = ai, lo = blockStart(ai);
    int d = layers[top]->depth;
    for (int i = lo; i <= top; ++i) layers[i]->depth++;
    auto F = makeLayer("Папка " + std::to_string(++folderN));
    F->folder = true; F->depth = d;
    layers.insert(layers.begin() + top + 1, F);
    ai = layers[top]->folder ? top + 1 : top;   // слой остаётся выбранным — можно сразу рисовать
    orderCommit(std::move(e));
}

void Canvas::outOfFolder() {
    int p = parentOf(ai);
    if (p < 0) return;
    UndoE e = orderSnapshot();
    int lo = blockStart(ai), top = ai;
    std::rotate(layers.begin() + lo, layers.begin() + top + 1, layers.begin() + p + 1);   // блок над папкой
    int n = top - lo + 1;
    for (int i = p - n + 1; i <= p; ++i) layers[i]->depth--;
    ai = p;
    orderCommit(std::move(e));
}

void Canvas::duplicateLayer() {
    UndoE e = orderSnapshot();
    int lo = blockStart(ai), top = ai;
    std::vector<LayerP> copies;
    for (int i = lo; i <= top; ++i) {
        Layer& s = *layers[i];
        auto L = makeLayer(s.name + (i == top ? " копия" : ""));
        copyPass(s.t, L->t); remip(L->t);
        L->op = s.op; L->blend = s.blend; L->vis = s.vis; L->lockA = s.lockA; L->clip = s.clip; L->locked = s.locked;
        L->folder = s.folder; L->open = s.open; L->depth = s.depth;
        L->vec = s.vec; L->vs = s.vs;
        copies.push_back(L);
    }
    layers.insert(layers.begin() + top + 1, copies.begin(), copies.end());
    ai = top + (int)copies.size();
    orderCommit(std::move(e));
}

void Canvas::deleteLayer() {
    int lo = blockStart(ai), top = ai;
    int rest = 0;
    for (int i = 0; i < (int)layers.size(); ++i) if ((i < lo || i > top) && !layers[i]->folder) ++rest;
    if (rest == 0) return;
    UndoE e = orderSnapshot();
    layers.erase(layers.begin() + lo, layers.begin() + top + 1);
    ai = std::clamp(lo - 1, 0, (int)layers.size() - 1);
    orderCommit(std::move(e));
}

void Canvas::moveLayer(int d) {
    int top = ai, lo = blockStart(ai), n = (int)layers.size();
    int dep = layers[top]->depth;
    UndoE e = orderSnapshot();
    auto shift = [&](int a, int b, int k) { for (int i = a; i <= b; ++i) layers[i]->depth += k; };
    if (d > 0) {
        int nx = top + 1;
        if (nx >= n) return;
        if (layers[nx]->depth < dep) {   // над нами наша папка — выходим из неё наверх
            std::rotate(layers.begin() + lo, layers.begin() + top + 1, layers.begin() + nx + 1);
            int len = top - lo + 1;
            shift(nx - len + 1, nx, -1);
            ai = nx;
        } else {
            int sib = nx;
            while (sib < n && layers[sib]->depth > dep) ++sib;   // верх соседнего блока
            if (sib >= n) return;
            if (layers[sib]->folder && layers[sib]->open) shift(lo, top, 1);   // входим в открытую папку снизу
            else { std::rotate(layers.begin() + lo, layers.begin() + top + 1, layers.begin() + sib + 1); ai = sib; }
        }
    } else {
        int pv = lo - 1;
        if (pv < 0 || layers[pv]->depth < dep) {   // мы внизу папки — выходим из неё
            if (dep == 0) return;
            shift(lo, top, -1);
        } else {
            Layer& P = *layers[pv];
            if (P.folder && P.open) {   // входим в открытую папку сверху
                std::rotate(layers.begin() + pv, layers.begin() + pv + 1, layers.begin() + top + 1);
                shift(pv, top - 1, 1);
                ai = top - 1;
            } else {
                int sbs = blockStart(pv);
                std::rotate(layers.begin() + sbs, layers.begin() + lo, layers.begin() + top + 1);
                ai = sbs + (top - lo);
            }
        }
    }
    orderCommit(std::move(e));
}

void Canvas::moveBlockTo(int T, int where) {
    int top = ai, lo = blockStart(ai), n = (int)layers.size();
    if (T < 0 || T >= n || (T >= lo && T <= top)) return;
    int ins, nd;
    if (where == 0) { ins = T + 1; nd = layers[T]->depth; }
    else if (where == 2 || (layers[T]->folder && layers[T]->open)) { ins = T; nd = layers[T]->depth + 1; }   // внутрь папки, наверх её содержимого
    else { ins = blockStart(T); nd = layers[T]->depth; }
    int dd = nd - layers[top]->depth;
    for (int i = lo; i <= top; ++i) if (layers[i]->depth + dd > 8) return;   // слишком глубокая вложенность
    UndoE e = orderSnapshot();
    std::vector<LayerP> blk;
    for (int i = lo; i <= top; ++i) blk.push_back(std::move(layers[i]));
    layers.erase(layers.begin() + lo, layers.begin() + top + 1);
    int len = top - lo + 1;
    if (ins > top) ins -= len;
    for (auto& L : blk) L->depth += dd;
    layers.insert(layers.begin() + ins, std::make_move_iterator(blk.begin()), std::make_move_iterator(blk.end()));
    ai = ins + len - 1;
    orderCommit(std::move(e));
}

void Canvas::mergeDown() {
    Layer& A = active();
    if (A.folder) {   // папку — в один слой
        update();
        UndoE e = orderSnapshot();
        int lo = blockStart(ai), top = ai;
        auto L = makeLayer(A.name);
        copyPass(A.t, L->t);
        L->op = A.op; L->blend = A.blend; L->vis = A.vis; L->depth = A.depth;
        layers.erase(layers.begin() + lo, layers.begin() + top + 1);
        layers.insert(layers.begin() + lo, L);
        ai = lo;
        orderCommit(std::move(e));
        return;
    }
    if (ai < 1) return;
    int i = ai;
    auto U = layers[i], D = layers[i - 1];
    if (D->folder || D->depth != U->depth || D->vec) return;   // в векторный нельзя — сначала растеризовать
    Rect all{0, 0, w, h};
    UndoE px; px.t = UndoE::PX; px.id = D->id; px.r = all; px.b = read(D->t, all);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    bool sd = drawing; drawing = false;
    Tex& tmp = levelTex(0)[0];
    layerPass(&D->t, *U, tmp, false, U->clip ? &D->t : nullptr, false, false);
    drawing = sd;
    copyPass(tmp, D->t); remip(D->t);
    px.a = read(D->t, all);
    rmLayer(U); ai = i - 1;
    UndoE del; del.t = UndoE::DEL; del.L = U; del.i = i;
    UndoE g; g.t = UndoE::GROUP; g.items.push_back(std::move(px)); g.items.push_back(std::move(del));
    push(std::move(g));
    touched();
}

void Canvas::clearLayer() {
    if (!layers.empty() && active().vec) { if (canPaint(nullptr, true)) vecClear(); return; }
    if (!canPaint()) return;
    Layer& L = active();
    Rect r = sel.empty() ? Rect{0, 0, w, h} : selBox;
    auto before = read(L.t, r);
    std::vector<uint8_t> after;
    if (sel.empty()) after.assign(before.size(), 0);
    else {
        after = before;
        for (int y = r.y0; y < r.y1; ++y) for (int x = r.x0; x < r.x1; ++x) {
            unsigned k = 255 - sel[size_t(y) * w + x];
            uint8_t* d = &after[(size_t(y - r.y0) * r.w() + (x - r.x0)) * 4];
            for (int c = 0; c < 4; ++c) d[c] = (uint8_t)((d[c] * k + 127) / 255);
        }
    }
    write(L.t, r, after);
    pushPixels(L, r, std::move(before), std::move(after));
}

void Canvas::flipLayer(bool horiz) {
    if (!layers.empty() && active().vec) { if (canPaint(nullptr, true)) vecFlip(horiz); return; }
    if (!canPaint()) return;
    Layer& L = active();
    Rect r{0, 0, w, h};
    auto before = read(L.t, r), after = before;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        int sx = horiz ? w - 1 - x : x, sy = horiz ? y : h - 1 - y;
        std::memcpy(&after[(size_t(y) * w + x) * 4], &before[(size_t(sy) * w + sx) * 4], 4);
    }
    write(L.t, r, after);
    pushPixels(L, r, std::move(before), std::move(after));
}

// ---------------------------------------------------------------- размер холста
void Canvas::resizeCanvas(int nw, int nh, int ox, int oy) {
    nw = std::clamp(nw, 16, maxTex); nh = std::clamp(nh, 16, maxTex);
    if (drawing) cancelStroke();
    UndoE e; e.t = UndoE::RESIZE; e.w0 = w; e.h0 = h;
    for (size_t li = 0; li < layers.size(); ++li) {
        auto& L = layers[li];
        Tex nt = makeTex(nw, nh, false);
        if (li == 0 && !L->folder) {   // белый фон остаётся белым и на новых полях
            auto c = read(L->t, Rect{0, 0, 1, 1});
            if (c[0] == 255 && c[1] == 255 && c[2] == 255 && c[3] == 255) { target(nt); glDisable(GL_SCISSOR_TEST); glClearColor(1, 1, 1, 1); glClear(GL_COLOR_BUFFER_BIT); }
        }
        Rect s{std::max(0, -ox), std::max(0, -oy), std::min(w, nw - ox), std::min(h, nh - oy)};
        if (!s.empty()) {
            auto px = read(L->t, s);
            write(nt, Rect{s.x0 + ox, s.y0 + oy, s.x1 + ox, s.y1 + oy}, px);
        }
        e.texs.push_back({L->id, L->t});
        L->t = nt;
    }
    w = nw; h = nh;
    reallocBuffers();
    selNone();
    push(std::move(e));
    touched();
}

void Canvas::scaleImage(int nw, int nh) {
    nw = std::clamp(nw, 16, maxTex); nh = std::clamp(nh, 16, maxTex);
    if (drawing) cancelStroke();
    UndoE e; e.t = UndoE::RESIZE; e.w0 = w; e.h0 = h;
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    for (auto& L : layers) {
        Tex nt = makeTex(nw, nh, false);
        glUseProgram(progThumb);
        glUniform1i(glGetUniformLocation(progThumb, "uSrc"), 0);
        glUniform2f(glGetUniformLocation(progThumb, "uStep"), 1.f / nw, 1.f / nh);
        glBindVertexArray(vaoQuad);
        target(nt); bindTex(0, L->t.tex); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        e.texs.push_back({L->id, L->t});
        L->t = nt;
    }
    w = nw; h = nh;
    reallocBuffers();
    selNone();
    push(std::move(e));
    touched();
}

bool Canvas::cropToSel() {
    if (sel.empty()) return false;
    Rect b = selBox;
    resizeCanvas(b.w(), b.h(), -b.x0, -b.y0);
    return true;
}

// ---------------------------------------------------------------- размытие слоя
static void boxPass(std::vector<float>& a, std::vector<float>& tmp, int W, int H, int r, bool horiz) {
    int n = horiz ? W : H, lines = horiz ? H : W;
    for (int l = 0; l < lines; ++l) {
        auto at = [&](int i) -> float* { return horiz ? &a[(size_t(l) * W + i) * 4] : &a[(size_t(i) * W + l) * 4]; };
        auto out = [&](int i) -> float* { return horiz ? &tmp[(size_t(l) * W + i) * 4] : &tmp[(size_t(i) * W + l) * 4]; };
        float sum[4] = {0, 0, 0, 0};
        int cnt = 0;
        for (int k = 0; k <= std::min(r, n - 1); ++k) { for (int c = 0; c < 4; ++c) sum[c] += at(k)[c]; ++cnt; }
        for (int i = 0; i < n; ++i) {
            for (int c = 0; c < 4; ++c) out(i)[c] = sum[c] / cnt;
            int add = i + r + 1, rem = i - r;
            if (add < n) { for (int c = 0; c < 4; ++c) sum[c] += at(add)[c]; ++cnt; }
            if (rem >= 0) { for (int c = 0; c < 4; ++c) sum[c] -= at(rem)[c]; --cnt; }
        }
    }
    a.swap(tmp);
}

bool Canvas::filterBegin() {
    if (fltId) return true;
    if (!canPaint()) return false;
    fltBefore = read(active().t, Rect{0, 0, w, h});
    fltId = active().id;
    return true;
}

// Гаусс через три прохода «коробкой» по premultiplied-пикселям; с выделением — только внутри.
void Canvas::blurPreview(float radius) {
    if (!fltId) return;
    LayerP L = byId(fltId);
    if (!L) { fltId = 0; return; }
    std::vector<uint8_t> out = fltBefore;
    int pad = (int)std::ceil(radius * 1.6f) + 2;
    Rect r = sel.empty() ? Rect{0, 0, w, h} : Rect{std::max(0, selBox.x0 - pad), std::max(0, selBox.y0 - pad), std::min(w, selBox.x1 + pad), std::min(h, selBox.y1 + pad)};
    if (radius >= .5f && !r.empty()) {
        int W = r.w(), H = r.h();
        std::vector<float> a(size_t(W) * H * 4), tmp(a.size());
        for (int y = 0; y < H; ++y) for (int x = 0; x < W * 4; ++x) a[size_t(y) * W * 4 + x] = fltBefore[(size_t(y + r.y0) * w + r.x0) * 4 + x];
        float sigma = radius / 2;   // радиус ≈ 2σ
        int bx = std::max(1, (int)std::lround(std::sqrt(12 * sigma * sigma / 3 + 1) / 2));
        for (int k = 0; k < 3; ++k) { boxPass(a, tmp, W, H, bx, true); boxPass(a, tmp, W, H, bx, false); }
        fltCommit(L, a, r);
        return;
    }
    write(L->t, Rect{0, 0, w, h}, out);
    fullDirty = true;
}

// Результат фильтра (premultiplied, float, по области r) смешивается со снимком слоя: с выделением и закреплённой прозрачностью.
void Canvas::fltCommit(LayerP L, const std::vector<float>& a, const Rect& r) {
    std::vector<uint8_t> out = fltBefore;
    int W = r.w(), H = r.h();
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        size_t gi = size_t(y + r.y0) * w + (x + r.x0);
        float k = sel.empty() ? 1.f : sel[gi] / 255.f;
        if (k <= 0) continue;
        uint8_t* d = &out[gi * 4];
        const float* b = &a[(size_t(y) * W + x) * 4];
        float n[4];
        for (int c = 0; c < 4; ++c) n[c] = d[c] * (1 - k) + b[c] * k;
        if (L->lockA) { float oa = d[3]; if (n[3] > .01f) { for (int c = 0; c < 3; ++c) n[c] *= oa / n[3]; n[3] = oa; } else n[0] = n[1] = n[2] = n[3] = 0; }
        n[3] = std::clamp(n[3], 0.f, 255.f);
        for (int c = 0; c < 3; ++c) n[c] = std::clamp(n[c], 0.f, n[3]);   // premultiplied: цвет не ярче своей непрозрачности
        for (int c = 0; c < 4; ++c) d[c] = (uint8_t)std::lround(n[c]);
    }
    write(L->t, Rect{0, 0, w, h}, out);
    fullDirty = true;
}

// Резкость — нерезкая маска: к пикселю добавляется его отличие от размытой копии. Прозрачность не трогаем — без ореолов по краю.
void Canvas::sharpenPreview(float radius, float amount) {
    if (!fltId) return;
    LayerP L = byId(fltId);
    if (!L) { fltId = 0; return; }
    int pad = (int)std::ceil(radius * 1.6f) + 2;
    Rect r = sel.empty() ? Rect{0, 0, w, h} : Rect{std::max(0, selBox.x0 - pad), std::max(0, selBox.y0 - pad), std::min(w, selBox.x1 + pad), std::min(h, selBox.y1 + pad)};
    if (r.empty()) return;
    int W = r.w(), H = r.h();
    std::vector<float> a(size_t(W) * H * 4), b, tmp(a.size());
    for (int y = 0; y < H; ++y) for (int x = 0; x < W * 4; ++x) a[size_t(y) * W * 4 + x] = fltBefore[(size_t(y + r.y0) * w + r.x0) * 4 + x];
    if (amount > 0 && radius >= .3f) {
        b = a;
        float sigma = std::max(.3f, radius / 2);
        int bx = std::max(1, (int)std::lround(std::sqrt(12 * sigma * sigma / 3 + 1) / 2));
        for (int k = 0; k < 3; ++k) { boxPass(b, tmp, W, H, bx, true); boxPass(b, tmp, W, H, bx, false); }
        for (size_t i = 0; i < a.size(); i += 4) {
            float al = a[i + 3], bl = b[i + 3];
            if (al <= 0) continue;
            for (int c = 0; c < 3; ++c) {   // сравниваем чистые цвета, чтобы прозрачный край не темнел
                float o = a[i + c] / al, bb = bl > 0 ? b[i + c] / bl : o;
                a[i + c] = std::clamp(o + amount * (o - bb), 0.f, 1.f) * al;
            }
        }
    }
    fltCommit(L, a, r);
}

// Шум: одинаковый при каждом просмотре (зерно от координат), только там, где есть краска.
void Canvas::noisePreview(float amount, bool mono) {
    if (!fltId) return;
    LayerP L = byId(fltId);
    if (!L) { fltId = 0; return; }
    Rect r = sel.empty() ? Rect{0, 0, w, h} : selBox;
    if (r.empty()) return;
    int W = r.w(), H = r.h();
    std::vector<float> a(size_t(W) * H * 4);
    auto hash = [](uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; };
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        size_t gi = size_t(y + r.y0) * w + (x + r.x0);
        const uint8_t* s0 = &fltBefore[gi * 4];
        float* d = &a[(size_t(y) * W + x) * 4];
        float al = s0[3];
        for (int c = 0; c < 4; ++c) d[c] = s0[c];
        if (al <= 0 || amount <= 0) continue;
        for (int c = 0; c < 3; ++c) {
            uint32_t h = hash((uint32_t)gi * 3 + (mono ? 0 : c) + 0x9e3779b9U);
            float n = ((h & 0xffff) + ((h >> 16) & 0xffff)) / 65535.f - 1;   // −1..1, ближе к нулю (сумма двух равномерных)
            d[c] = std::clamp(d[c] / al + n * amount * .5f, 0.f, 1.f) * al;
        }
    }
    fltCommit(L, a, r);
}

// Градиент поверх слоя (с выделением и закреплённой прозрачностью), считается из снимка слоя до начала.
// ── Пластика на видеокарте ──
// Поле смещений (RG16F) хранит для каждого пикселя, откуда брать краску в снимке слоя.
// Мазок меняет поле только в круге кисти, затем слой пересобирается из снимка — края не мылятся.
static const char* LIQD_FS = R"(#version 330 core
out vec4 o; uniform sampler2D uD; uniform vec2 uDoc, uC, uDelta; uniform float uR, uK; uniform int uMode;
void main(){
  vec2 p=gl_FragCoord.xy, e=p-uC;
  float d2=dot(e,e)/(uR*uR);
  vec2 old=texture(uD,p/uDoc).xy;
  if(d2>=1.0){ o=vec4(old,0.0,1.0); return; }
  float f=(1.0-d2)*(1.0-d2);
  vec2 q=p;
  if(uMode==0) q=p-f*uDelta;
  else if(uMode==1) q=uC+e*(1.0-f*uK);
  else if(uMode==2) q=uC+e*(1.0+f*uK);
  else { float an=f*uK, c=cos(an), s=sin(an); q=uC+vec2(e.x*c+e.y*s, -e.x*s+e.y*c); }
  vec2 dq=texture(uD,q/uDoc).xy;
  o=vec4(q+dq-p,0.0,1.0);
})";
static const char* LIQR_FS = R"(#version 330 core
out vec4 o; uniform sampler2D uSrc, uD, uSel; uniform vec2 uDoc; uniform int uHasSel;
void main(){
  vec2 p=gl_FragCoord.xy;
  vec2 D=texture(uD,p/uDoc).xy;
  vec4 s0=texture(uSrc,p/uDoc), s1=texture(uSrc,(p+D)/uDoc);
  float m = uHasSel==1 ? texture(uSel,p/uDoc).a : 1.0;
  o=mix(s0,s1,m);
})";

static Tex makeTexRG16F(int w, int h) {
    Tex t; t.w = w; t.h = h;
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, w, h, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    glDisable(GL_SCISSOR_TEST); glViewport(0, 0, w, h); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    return t;
}

void Canvas::liqFree() { freeTex(liqSrc); freeTex(liqDA); freeTex(liqDB); liqSrc = liqDA = liqDB = Tex{}; }

bool Canvas::liqBegin() {
    if (!filterBegin()) return false;
    LayerP L = byId(fltId);
    if (!L) { filterCancel(); return false; }
    if (!progLiqD) { progLiqD = makeProgram(QUAD_VS, LIQD_FS); progLiqR = makeProgram(QUAD_VS, LIQR_FS); }
    liqSrc = makeTex(w, h, false);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    copyPass(L->t, liqSrc);
    liqDA = makeTexRG16F(w, h);
    liqDB = makeTexRG16F(w, h);
    return true;
}

void Canvas::liqFlush() {}

void Canvas::liqEnd() {
    if (!liquifying()) return;
    liqFree();
    if (LayerP L = byId(fltId)) remip(L->t);
    filterApply();
}

void Canvas::liqCancel() {
    if (!liquifying()) return;
    liqFree();
    filterCancel();
}

void Canvas::liqDab(float cx, float cy, float r, int mode, float k, float dx, float dy) {
    if (!liquifying() || r < 1) return;
    LayerP L = byId(fltId);
    if (!L) return;
    Rect b{std::max(0, (int)std::floor(cx - r) - 2), std::max(0, (int)std::floor(cy - r) - 2), std::min(w, (int)std::ceil(cx + r) + 3), std::min(h, (int)std::ceil(cy + r) + 3)};
    if (b.empty()) return;
    glDisable(GL_BLEND);
    scissor(b);
    // 1) новое поле смещений в B (читая A), 2) B → A в той же рамке, 3) слой из снимка по полю
    target(liqDB);
    glUseProgram(progLiqD);
    auto U = [&](GLuint p, const char* n) { return glGetUniformLocation(p, n); };
    glUniform1i(U(progLiqD, "uD"), 0);
    glUniform2f(U(progLiqD, "uDoc"), (float)w, (float)h);
    glUniform2f(U(progLiqD, "uC"), cx, cy);
    glUniform2f(U(progLiqD, "uDelta"), dx, dy);
    glUniform1f(U(progLiqD, "uR"), r);
    glUniform1f(U(progLiqD, "uK"), k);
    glUniform1i(U(progLiqD, "uMode"), mode);
    bindTex(0, liqDA.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    copyPass(liqDB, liqDA);
    target(L->t);
    glUseProgram(progLiqR);
    glUniform1i(U(progLiqR, "uSrc"), 0);
    glUniform1i(U(progLiqR, "uD"), 1);
    glUniform1i(U(progLiqR, "uSel"), 2);
    glUniform2f(U(progLiqR, "uDoc"), (float)w, (float)h);
    glUniform1i(U(progLiqR, "uHasSel"), sel.empty() ? 0 : 1);
    bindTex(0, liqSrc.tex);
    bindTex(1, liqDA.tex);
    bindTex(2, sel.empty() ? whiteTex : selTex.tex);
    glBindVertexArray(vaoQuad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_SCISSOR_TEST);
    dirty.add((float)b.x0, (float)b.y0, (float)b.x1, (float)b.y1);
    modified = true;
}

void Canvas::gradPreview(const GradP& g) {
    if (!fltId) return;
    LayerP L = byId(fltId);
    if (!L) return;
    std::vector<uint8_t> out(fltBefore.size());
    float dx = g.x1 - g.x0, dy = g.y1 - g.y0, len2 = std::max(1e-3f, dx * dx + dy * dy), len = std::sqrt(len2);
    bool lockA = L->lockA;
    Pool::get().run(h, [&](int r0, int r1) {
        for (int y = r0; y < r1; ++y) for (int x = 0; x < w; ++x) {
            size_t i = size_t(y) * w + x;
            const uint8_t* d = &fltBefore[i * 4];
            uint8_t* o = &out[i * 4];
            float k = g.op * (sel.empty() ? 1.f : sel[i] / 255.f);
            if (k <= 0) { std::memcpy(o, d, 4); continue; }
            float px = x + .5f - g.x0, py = y + .5f - g.y0, t;
            if (g.mode == 1) t = std::sqrt(px * px + py * py) / len;
            else if (g.mode == 2) t = std::fabs((px * dx + py * dy) / len2);
            else t = (px * dx + py * dy) / len2;
            t = std::clamp(t, 0.f, 1.f);
            float c[4];
            for (int q = 0; q < 4; ++q) c[q] = g.c1[q] * (1 - t) + g.c2[q] * t;   // premultiplied 0..255
            float ca = c[3] / 255 * k, n[4];
            for (int q = 0; q < 4; ++q) n[q] = c[q] * k + d[q] * (1 - ca);
            if (lockA) { float oa = d[3]; if (n[3] > .5f) { for (int q = 0; q < 3; ++q) n[q] *= oa / n[3]; n[3] = oa; } else n[0] = n[1] = n[2] = n[3] = 0; }
            for (int q = 0; q < 4; ++q) o[q] = (uint8_t)std::clamp(std::lround(n[q]), 0L, 255L);
        }
    });
    write(L->t, Rect{0, 0, w, h}, out);
    fullDirty = true;
}

void Canvas::filterApply() {
    if (!fltId) return;
    LayerP L = byId(fltId);
    fltId = 0;
    if (!L) { fltBefore.clear(); return; }
    std::vector<uint8_t> after = read(L->t, Rect{0, 0, w, h});
    if (after != fltBefore) pushPixels(*L, Rect{0, 0, w, h}, std::move(fltBefore), std::move(after));
    fltBefore.clear();
}

void Canvas::filterCancel() {
    if (!fltId) return;
    if (LayerP L = byId(fltId)) write(L->t, Rect{0, 0, w, h}, fltBefore);
    fltId = 0;
    fltBefore.clear();
    fullDirty = true;
}

void Canvas::applyAdjust() {
    adjPreview = false;
    if (adj.identity() || !canPaint()) { adj = AdjP{}; markAll(); return; }
    Layer& L = active();
    Rect r = sel.empty() ? Rect{0, 0, w, h} : selBox;
    auto before = read(L.t, r);
    Tex& tmp = levelTex(0)[0];
    glDisable(GL_BLEND);
    scissor(r);
    layerPass(nullptr, L, tmp, false, nullptr, true, true);
    copyPass(tmp, L.t);
    glDisable(GL_SCISSOR_TEST);
    auto after = read(L.t, r);
    pushPixels(L, r, std::move(before), std::move(after));
    adj = AdjP{};
    markAll();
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

struct PRec { std::string name; bool vis; float op; int blend; bool clip; int sect; const std::vector<uint8_t>* px; };   // sect: 0 слой, 1/2 папка открыта/закрыта, 3 конец папки

static bool writePSD(const std::string& path, int w, int h, const std::vector<PRec>& recs, const std::vector<uint8_t>& merged) {
    static const char* keys[B_COUNT] = {"norm", "mul ", "scrn", "over", "sLit", "div ", "idiv", "lum "};
    const size_t plane = size_t(w) * h;
    BE o;
    o.str("8BPS", 4); o.u16(1); for (int i = 0; i < 6; ++i) o.u8(0);
    o.u16(4); o.u32(h); o.u32(w); o.u16(8); o.u16(3);
    o.u32(0);   // палитра
    o.u32(0);   // ресурсы
    size_t lmPos = o.v.size(); o.u32(0);   // длина секции слоёв и масок
    size_t liPos = o.v.size(); o.u32(0);   // длина информации о слоях
    o.u16((uint16_t)recs.size());
    for (size_t li = 0; li < recs.size(); ++li) {
        const PRec& L = recs[li];
        bool px = L.px != nullptr;
        if (px) { o.u32(0); o.u32(0); o.u32(h); o.u32(w); } else { o.u32(0); o.u32(0); o.u32(0); o.u32(0); }
        o.u16(4);
        const int16_t ids[4] = {-1, 0, 1, 2};
        for (int16_t id : ids) { o.u16((uint16_t)id); o.u32((uint32_t)(2 + (px ? plane : 0))); }
        o.str("8BIM", 4); o.str(keys[std::clamp(L.blend, 0, B_COUNT - 1)], 4);
        o.u8((uint8_t)std::lround(L.op * 255)); o.u8(L.clip ? 1 : 0); o.u8(L.vis ? 0 : 2); o.u8(0);
        size_t exPos = o.v.size(); o.u32(0);
        o.u32(0); o.u32(0);   // маска, диапазоны наложения
        std::string ascii;
        for (unsigned char ch : L.name) if (ch < 128) ascii += (char)ch;
        if (ascii.empty()) ascii = L.sect ? "Group" : "Layer " + std::to_string(li + 1);
        if (ascii.size() > 255) ascii.resize(255);
        o.u8((uint8_t)ascii.size()); o.str(ascii.data(), ascii.size());
        while ((ascii.size() + 1) % 4) { o.u8(0); ascii.push_back(0); }
        std::u16string u = utf16(L.name);
        o.str("8BIM", 4); o.str("luni", 4);
        uint32_t ulen = 4 + 2 * (uint32_t)u.size(); uint32_t upad = (4 - ulen % 4) % 4;
        o.u32(ulen + upad); o.u32((uint32_t)u.size()); for (char16_t ch : u) o.u16(ch); for (uint32_t i = 0; i < upad; ++i) o.u8(0);
        if (L.sect) { o.str("8BIM", 4); o.str("lsct", 4); o.u32(4); o.u32((uint32_t)L.sect); }
        o.at32(exPos, (uint32_t)(o.v.size() - exPos - 4));
    }
    for (size_t li = 0; li < recs.size(); ++li) {
        const int order[4] = {3, 0, 1, 2};
        for (int ch : order) {
            o.u16(0);
            if (const auto* p = recs[li].px) for (size_t i = 0; i < plane; ++i) o.u8((*p)[i * 4 + ch]);
        }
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
        std::vector<std::vector<uint8_t>> lp(layers.size());
        for (size_t i = 0; i < layers.size(); ++i) if (!layers[i]->folder) {
            lp[i] = read(layers[i]->t, Rect{0, 0, w, h});
            unpremul(lp[i]);
        }
        std::vector<PRec> recs;
        std::function<void(int, int, int)> emitLevel = [&](int lo, int hi, int depth) {
            std::vector<int> items;
            for (int i = lo; i < hi; ++i) if (layers[i]->depth == depth) items.push_back(i);
            for (size_t k = 0; k < items.size(); ++k) {
                int i = items[k];
                const Layer& L = *layers[i];
                if (L.folder) {
                    recs.push_back({"</Layer group>", true, 1.f, B_NORMAL, false, 3, nullptr});
                    emitLevel(k == 0 ? lo : items[k - 1] + 1, i, depth + 1);
                    recs.push_back({L.name, L.vis, L.op, L.blend, false, L.open ? 1 : 2, nullptr});
                } else recs.push_back({L.name, L.vis, L.op, L.blend, L.clip, 0, &lp[i]});
            }
        };
        emitLevel(0, (int)layers.size(), 0);
        if (whiteBg) flatten(px);
        return writePSD(path, w, h, recs, px);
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

std::shared_ptr<ProjectSnap> Canvas::snapshot(bool withTimelapse) {
    auto s = std::make_shared<ProjectSnap>();
    s->w = w; s->h = h; s->ai = ai;
    for (auto& L : layers) {
        ProjectSnap::L r;
        r.name = L->name; r.vis = L->vis; r.op = L->op; r.blend = L->blend;
        r.flags = (uint8_t)((L->lockA ? 1 : 0) | (L->clip ? 2 : 0) | (L->locked ? 4 : 0) | (L->folder ? 8 : 0) | (L->open ? 16 : 0));
        r.depth = (uint8_t)std::clamp(L->depth, 0, 255);
        if (!L->folder) r.px = read(L->t, Rect{0, 0, w, h});
        r.vec = L->vec; if (L->vec) r.vs = L->vs;
        s->layers.push_back(std::move(r));
    }
    if (withTimelapse) { std::lock_guard<std::mutex> lk(tlMx); s->tl = tl; }
    return s;
}

// Формат .molbert: «MOLBERT2», размер, слои (свойства + PNG), затем необязательные блоки (таймлапс).
bool Canvas::writeProject(const ProjectSnap& s, const std::string& path) {
    std::vector<uint8_t> o;
    const char magic[8] = {'M', 'O', 'L', 'B', 'E', 'R', 'T', '2'};
    o.insert(o.end(), magic, magic + 8);
    putv<int32_t>(o, s.w); putv<int32_t>(o, s.h); putv<int32_t>(o, (int32_t)s.layers.size()); putv<int32_t>(o, s.ai);
    for (auto& L : s.layers) {
        putv<int32_t>(o, (int32_t)L.name.size());
        o.insert(o.end(), L.name.begin(), L.name.end());
        putv<uint8_t>(o, L.vis); putv<float>(o, L.op); putv<int32_t>(o, L.blend);
        putv<uint8_t>(o, L.flags); putv<uint8_t>(o, L.depth);
        std::vector<uint8_t> png;
        if (!L.px.empty()) {
            std::vector<uint8_t> px = L.px;
            unpremul(px);
            stbi_write_png_to_func(toVec, &png, s.w, s.h, 4, px.data(), s.w * 4);
        }
        putv<uint32_t>(o, (uint32_t)png.size());
        o.insert(o.end(), png.begin(), png.end());
    }
    for (size_t li = 0; li < s.layers.size(); ++li) {   // линии векторных слоёв (пиксели слоя тоже записаны — старые версии откроют рисунок)
        auto& L = s.layers[li];
        if (!L.vec) continue;
        o.insert(o.end(), {'V', 'E', 'C', 'T'});
        putv<uint32_t>(o, (uint32_t)li); putv<uint32_t>(o, (uint32_t)L.vs.size());
        for (auto& st : L.vs) {
            for (float c : st.col) putv<float>(o, c);
            putv<float>(o, st.op); putv<float>(o, st.hard);
            putv<uint32_t>(o, (uint32_t)st.pts.size());
            for (auto& q : st.pts) { putv<float>(o, q.x); putv<float>(o, q.y); putv<float>(o, q.r); }
        }
    }
    if (!s.tl.empty()) {
        o.insert(o.end(), {'T', 'L', 'P', 'S'});
        putv<uint32_t>(o, (uint32_t)s.tl.size());
        for (auto& f : s.tl) { putv<uint32_t>(o, (uint32_t)f.size()); o.insert(o.end(), f.begin(), f.end()); }
    }
    std::string tmp = path + ".tmp";   // сначала во временный файл: при сбое старый файл цел
    if (!SDL_SaveFile(tmp.c_str(), o.data(), o.size())) return false;
    if (!SDL_RenamePath(tmp.c_str(), path.c_str())) { SDL_RemovePath(path.c_str()); if (!SDL_RenamePath(tmp.c_str(), path.c_str())) return false; }
    return true;
}

bool Canvas::saveProject(const std::string& path) {
    stbi_write_png_compression_level = 4;
    if (!writeProject(*snapshot(true), path)) return false;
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
    int ver = 0;
    if (ok && std::memcmp(magic, "MOLBERT1", 8) == 0) ver = 1;
    if (ok && std::memcmp(magic, "MOLBERT2", 8) == 0) ver = 2;
    if (!ver) { SDL_free(data); return false; }
    int32_t W, H, N, A; get(&W, 4); get(&H, 4); get(&N, 4); get(&A, 4);
    if (!ok || W < 1 || H < 1 || W > maxTex || H > maxTex || N < 1 || N > 1000) { SDL_free(data); return false; }
    newDoc(W, H);
    for (auto& L : layers) freeLayerTex(*L);
    layers.clear();
    for (int i = 0; i < N && ok; ++i) {
        int32_t nl; get(&nl, 4);
        if (!ok || nl < 0 || nl > 4096 || p + nl > n) { ok = false; break; }
        std::string name((char*)data + p, nl); p += nl;
        uint8_t vis, flags = 16, depth = 0; float op; int32_t bl; uint32_t ps;
        get(&vis, 1); get(&op, 4); get(&bl, 4);
        if (ver >= 2) { get(&flags, 1); get(&depth, 1); }
        get(&ps, 4);
        if (!ok || p + ps > n) { ok = false; break; }
        int iw = 0, ih = 0, ic;
        uint8_t* img = ps ? stbi_load_from_memory(data + p, (int)ps, &iw, &ih, &ic, 4) : nullptr;
        p += ps;
        auto L = std::make_shared<Layer>();
        L->id = ++uid; L->name = name; L->vis = vis; L->op = std::clamp(op, 0.f, 1.f); L->blend = std::clamp<int>(bl, 0, B_COUNT - 1);
        L->lockA = flags & 1; L->clip = flags & 2; L->locked = flags & 4; L->folder = flags & 8; L->open = flags & 16; L->depth = depth;
        if (img && iw == W && ih == H) {
            std::vector<uint8_t> px(img, img + size_t(W) * H * 4);
            premul(px);
            L->t = makeTex(W, H, false, px.data());
        } else L->t = makeTex(W, H, false);
        L->thumb = makeTex(kThumbW, kThumbH, false);
        if (img) stbi_image_free(img);
        if (L->folder) ++folderN;
        layers.push_back(L);
    }
    while (ok && p + 8 <= n) {   // необязательные блоки
        char tag[4]; get(tag, 4);
        if (std::memcmp(tag, "TLPS", 4) == 0) {
            uint32_t cnt; get(&cnt, 4);
            std::vector<std::vector<uint8_t>> frames;
            for (uint32_t k = 0; k < cnt && ok; ++k) {
                uint32_t sz; get(&sz, 4);
                if (!ok || p + sz > n) { ok = false; break; }
                frames.emplace_back(data + p, data + p + sz); p += sz;
            }
            std::lock_guard<std::mutex> lk(tlMx);
            tl = std::move(frames);
        } else if (std::memcmp(tag, "VECT", 4) == 0) {
            uint32_t li = 0, cnt = 0; get(&li, 4); get(&cnt, 4);
            std::vector<VStroke> vs;
            for (uint32_t k = 0; k < cnt && ok; ++k) {
                VStroke st; uint32_t np = 0;
                get(st.col, 12); get(&st.op, 4); get(&st.hard, 4); get(&np, 4);
                if (!ok || np > 1000000 || p + size_t(np) * 12 > n) { ok = false; break; }
                st.pts.resize(np);
                for (auto& q : st.pts) { get(&q.x, 4); get(&q.y, 4); get(&q.r, 4); }
                vs.push_back(std::move(st));
            }
            if (ok && li < layers.size() && !layers[li]->folder) { layers[li]->vec = true; layers[li]->vs = std::move(vs); }
        } else if (std::memcmp(tag, "MASK", 4) == 0) {   // из версии с масками слоёв
            uint32_t li, sz; get(&li, 4); get(&sz, 4);
            if (!ok || p + sz > n) { ok = false; break; }
            int iw = 0, ih = 0, ic;
            uint8_t* img = stbi_load_from_memory(data + p, (int)sz, &iw, &ih, &ic, 1);
            p += sz;
            if (img && iw == W && ih == H && li < layers.size() && !layers[li]->folder) {
                // маски слоёв больше нет: старая маска впечатывается в слой, чтобы рисунок выглядел как прежде
                Rect full{0, 0, W, H};
                std::vector<uint8_t> px = read(layers[li]->t, full);
                for (size_t k = 0; k < size_t(W) * H; ++k) { float f = 1 - img[k] / 255.f; for (int c = 0; c < 4; ++c) px[k * 4 + c] = (uint8_t)std::lround(px[k * 4 + c] * f); }
                write(layers[li]->t, full, px);
            }
            if (img) stbi_image_free(img);
        } else break;
    }
    SDL_free(data);
    if (layers.empty()) { newDoc(W, H); return false; }
    for (auto& L : layers) if (L->depth > 15) L->depth = 15;
    layerN = (int)layers.size();
    ai = std::clamp<int>(A, 0, (int)layers.size() - 1);
    hist.clear(); redoS.clear(); histTrimmed = false;
    fullDirty = true; modified = false;
    return true;
}

bool Canvas::openImageAsDoc(const std::string& path) {
    size_t n = 0;
    void* d = SDL_LoadFile(path.c_str(), &n);
    if (!d) return false;
    int iw, ih, c;
    uint8_t* img = stbi_load_from_memory((uint8_t*)d, (int)n, &iw, &ih, &c, 4);
    SDL_free(d);
    if (!img) return false;
    if (iw > maxTex || ih > maxTex || iw < 1 || ih < 1) { stbi_image_free(img); return false; }
    std::vector<uint8_t> px(img, img + size_t(iw) * ih * 4);
    stbi_image_free(img);
    premul(px);
    newDoc(iw, ih);
    for (auto& L : layers) freeLayerTex(*L);
    layers.clear(); uid = 0;
    layers.push_back(makeLayer("Фон", true));
    const char* slash = std::max(std::strrchr(path.c_str(), '/'), std::strrchr(path.c_str(), '\\'));
    std::string name = slash ? slash + 1 : path;
    auto dot = name.rfind('.'); if (dot != std::string::npos) name.resize(dot);
    auto L = makeLayer(name.empty() ? "Картинка" : name);
    write(L->t, Rect{0, 0, iw, ih}, px);
    layers.push_back(L);
    ai = 1;
    hist.clear(); redoS.clear(); histTrimmed = false; modified = false; fullDirty = true;
    return true;
}
