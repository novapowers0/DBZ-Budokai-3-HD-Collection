// Included by escena_b1_1910.inl. Private PAL viewport and depth buffer;
// the immediate drawer composites only the finished RGBA image.
namespace raster {
constexpr int W=640, H=448;
constexpr float Cerca=.1f, Lejos=65535.f;
struct Material {
  uint32_t flags=0;
  uint64_t alpha=0x44;
  uint32_t clamp=0;   // CLAMP_1: WMS/WMT (1 y 2 sujetan, 0 y 3 repiten)
  bool cola() const { return flags>>31; }
  bool mezcla() const { return flags&0x800; }
  bool prueba() const { return flags&0x1000; }
};
// GS ALPHA: (A - B) * C / 128 + D. The decoded AMT alpha is expanded
// from 0..128 to 0..255, so as is converted back before alpha test/blend.
inline bool SinMezclaJuez() { static const bool v=[]{ const char* e=std::getenv("DBZ3_B1_JUEZ_SIN_MEZCLA"); return e && *e && *e!='0'; }(); return v; }
inline int Mezclar(uint64_t alpha, int src, int dst, int as) {
  const int rgb[]={src,dst,0,0};
  const int coef[]={as,128,int(alpha>>32&255),0}; // output surface stays opaque (Ad=0x80)
  return std::clamp(((rgb[alpha&3]-rgb[alpha>>2&3])*coef[alpha>>4&3] >> 7)+rgb[alpha>>6&3],0,255);
}
struct Parte {
  size_t primero, fin;
  float z;
  int pase; // fondo, opaco y cola (respectivamente 0, 1, 2)
};
inline void Ordenar(std::vector<Parte>& orden) {
  std::stable_sort(orden.begin(),orden.end(),[](const Parte& a,const Parte& b) {
    if (a.pase!=b.pase) return a.pase<b.pase;
    return a.pase==2 && a.z>b.z;
  });
}
struct Vert {
  float x,y,d,u,v;
  std::array<float,4> rgba;
};
struct Tri {
  Vert v[3];
  const Imagen* imagen=nullptr;
  Material mat;
  bool niebla=false;
  bool hl2=false;   // GS TFX=3 HIGHLIGHT2: rgb = tex*vertice + Af, alfa = la de la textura (rgba[3] lleva Af)
};
// highlight2 (vtype&0x4000 sin 0x2000 y con 9): b1.elf tabla 0x3358D0[7] +0x90, variante 4 luces 0xED (tools/vu_dis.py):
// Af = min(A_mat * (sum luma(Ci) * max(0,-Li.N))^(2^(k+1)), 255), k = (vtype>>16)&7 (FUN_00145c60 -> qw53.x).
// w del color de luz = 0.299R+0.587G+0.114B (FUN_00148530); dir.w y ambiente.w = 0 (FUN_00148180). fabrica/VU1/INFORME.md
inline bool Highlight2(uint32_t f) { return (f&0x4000) && !(f&0x2000) && (f&9)==9; }
inline float Prof(const ps2::Camara& c,const ps2::V3& p) {
  return -(c.m[2]*p.x+c.m[6]*p.y+c.m[10]*p.z+c.m[14]);
}
struct Superficie {
  int W=raster::W;   // ancho del buffer: 640 (PAL) o mas en panoramico (TRG1-F2-PANO: mismo foco por pixel, mas campo horizontal)
  std::vector<Parte> orden;
  float desp_u=0, desp_v=0;   // desplazamiento de UV del actor (partes con vtype&0x400000)
  std::vector<Tri> tris;
  std::vector<uint32_t> rgba=std::vector<uint32_t>(W*H);
  std::vector<float> profundidad=std::vector<float>(W*H);
  std::vector<uint8_t> cubierto=std::vector<uint8_t>(W*H);   // pixel escrito por algun triangulo (huecos de escenario en los bordes)

  void Empezar(int ancho=raster::W) {
    W=ancho;
    orden.clear(); tris.clear();
    rgba.assign(size_t(W)*H,IM_COL32_BLACK);
    profundidad.assign(size_t(W)*H,0.f);
    cubierto.assign(size_t(W)*H,0);
  }

  void Poner(const ps2::Camara& c,const ps2::Malla& m,const std::vector<Imagen>& imgs,
             const ps2::Escena::Entorno& e,bool hd=false) {
    const float fy=c.Foco(), fx=fy*c.foco_x/c.foco_y;
    size_t j=0;
    while(j<m.tris.size()) {
      const size_t primero=tris.size(), a=j;
      const auto& parte=m.tris[a];
      Material mat{parte.b1_flags,parte.b1_alpha,parte.b1_clamp};
      if (mat.mezcla() && std::getenv("DBZ3_B1_MATLOG")) std::fprintf(stderr,"MEZCLA f=%08x a=%llx n=%d\n",mat.flags,(unsigned long long)mat.alpha,int(parte.parte));   // diagnostico del juez
      if (SinMezclaJuez() && mat.mezcla()) {   // juez: sin partes con mezcla GS (B1MAT-2): el Blender no mezcla ni respeta partes sin luz
        do ++j; while(j<m.tris.size() && m.tris[j].parte==parte.parte && m.tris[j].b1_flags==mat.flags);
        continue;
      }
      float zmax=-Lejos;
      do {
        const auto& t=m.tris[j++];
        Tri tr;
        tr.mat=mat;
        tr.niebla=e.niebla && !e.fondo && (hd || (mat.flags&0x80));
        if (t.tex>=0 && size_t(t.tex)<imgs.size() && imgs[t.tex]) tr.imagen=&imgs[t.tex];
        bool finitos=true;
        for(int k=0;k<3;++k) {
          const auto& p=t.p[k]; const auto& n=t.n[k];
          const float d=Prof(c,p);
          zmax=std::max(zmax,d);
          auto& v=tr.v[k];
          const bool desp=mat.flags&0x400000;
          ImVec2 uv=t.uv[k];
          // vtype&0x41: UV de entorno (b1.elf 0x3358D0[7] variante +0x18, p. ej. 0x75): uv = (qw40..42 . N).xy * k + k (k = qw155.w),
          // escrita sobre la UV guardada. ponytail: matriz = rotacion de la vista y k = 0,5, como B2 (pasarela_b2_shenron.inl).
          if ((mat.flags&0x41)==0x41 && (n.x||n.y||n.z))
            uv={.5f+.5f*(c.m[0]*n.x+c.m[4]*n.y+c.m[8]*n.z),.5f-.5f*(c.m[1]*n.x+c.m[5]*n.y+c.m[9]*n.z)};
          v={c.m[0]*p.x+c.m[4]*p.y+c.m[8]*p.z+c.m[12],
             c.m[1]*p.x+c.m[5]*p.y+c.m[9]*p.z+c.m[13],d,uv.x+(desp?desp_u:0.f),uv.y+(desp?desp_v:0.f),{}};
          finitos &= std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(d)&&std::isfinite(v.u)&&std::isfinite(v.v);
          const auto col=t.con_color?t.col[k]:IM_COL32_WHITE;
          std::array<float,3> luz{1,1,1};
          float brillo=0;
          if (!e.sin_luz && (n.x||n.y||n.z) && (!mat.flags || (mat.flags&8))) {   // B1: solo vtype&8 recibe luz (las normales de 0x40 son para la UV)
            luz=e.ambiente;
            for(int l=0;l<2;++l) {
              const auto& dr=e.dir[l];
              const float f=std::max(0.f,-(dr[0]*n.x+dr[1]*n.y+dr[2]*n.z));
              for(int ch=0;ch<3;++ch) luz[ch]+=e.luz[l][ch]*f;
              brillo+=(.299f*e.luz[l][0]+.587f*e.luz[l][1]+.114f*e.luz[l][2])*f;
            }
          }
          for(int ch=0;ch<3;++ch) v.rgba[ch]=std::clamp(luz[ch]*float(col>>(8*ch)&255),0.f,255.f);
          v.rgba[3]=float(col>>24);
          if (Highlight2(mat.flags) && tr.imagen) {
            tr.hl2=true;
            v.rgba[3]=std::min(v.rgba[3]*std::pow(std::max(brillo,0.f),float(2<<(mat.flags>>16&7))),255.f);
          }
        }
        if (!finitos) continue;
        Recortar(tr,fx,fy);
      } while(j<m.tris.size() && m.tris[j].parte==parte.parte && m.tris[j].b1_flags==mat.flags);
      if (primero!=tris.size()) {
        // FUN_00145a20 stores (part sphere center.z + radius) * 1000.
        const float z=Prof(c,parte.b1_centro)+parte.b1_radio;
        orden.push_back({primero,tris.size(),std::isfinite(z)?z:zmax,e.fondo&&!mat.cola()?0:mat.cola()?2:1});
      }
    }
  }

  void Recortar(Tri tr,float fx,float fy) {
    const float sx=fx/(W*.5f), sy=fy/(H*.5f);
    auto dist=[&](const Vert& v,int i) {
      switch(i) {
        case 0:return v.d-Cerca; case 1:return Lejos-v.d;
        case 2:return v.d+sx*v.x; case 3:return v.d-sx*v.x;
        case 4:return v.d+sy*v.y; default:return v.d-sy*v.y;
      }
    };
    std::array<Vert,12> a{},b{};
    std::copy_n(tr.v,3,a.begin());
    int n=3;
    for(int i=0;i<6 && n>=3;++i) {
      int count=0;
      for(int j=0;j<n;++j) {
        const auto& p=a[j]; const auto& q=a[(j+1)%n];
        const float d=dist(p,i), e=dist(q,i);
        if(d>=0) b[count++]=p;
        if ((d<0 && e>0)||(d>0 && e<0)) {
          const float k=d/(d-e);
          auto l=[&](float x,float y) { return std::lerp(x,y,k); };
          auto& v=b[count++]; v={l(p.x,q.x),l(p.y,q.y),l(p.d,q.d),l(p.u,q.u),l(p.v,q.v),{}};
          for(int ch=0;ch<4;++ch) v.rgba[ch]=l(p.rgba[ch],q.rgba[ch]);
        }
      }
      n=count; a.swap(b);
    }
    for(int i=0;i<n;++i) {
      auto& v=a[i];
      v.d=1.f/std::max(v.d,Cerca);
      v.x=W*.5f+v.x*fx*v.d;
      v.y=H*.5f-v.y*fy*v.d;
      v.u*=v.d; v.v*=v.d;
    }
    for(int i=1;i+1<n;++i) {
      tr.v[0]=a[0]; tr.v[1]=a[i]; tr.v[2]=a[i+1]; tris.push_back(tr);
    }
  }

  void Pintar(const ps2::Escena::Entorno& e) {
    Ordenar(orden);
    bool fondo=false;
    for (const auto& p:orden) {
      if (p.pase!=0 && fondo) {
        std::fill(profundidad.begin(),profundidad.end(),0.f);
        fondo=false;
      }
      fondo |= p.pase==0;
      for (size_t i=p.primero;i<p.fin;++i) Dibujar(tris[i],p.pase,e);
    }
  }

  void Dibujar(const Tri& tr,int pase,const ps2::Escena::Entorno& e) {
    auto a=tr.v[0], b=tr.v[1], c=tr.v[2];
    auto borde=[](const Vert& a,const Vert& b,float x,float y) { return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x); };
    auto incluye=[](const Vert& a,const Vert& b) { return b.y<a.y || (b.y==a.y && b.x>a.x); };
    float area=borde(a,b,c.x,c.y);
    if (area<0) { std::swap(b,c); area=-area; }
    if (!(area>1e-6f)) return;
    const float inv=1.f/area;
    const int x0=std::max(0,int(std::floor(std::min({a.x,b.x,c.x})))), x1=std::min(W,int(std::ceil(std::max({a.x,b.x,c.x}))));
    const int y0=std::max(0,int(std::floor(std::min({a.y,b.y,c.y})))), y1=std::min(H,int(std::ceil(std::max({a.y,b.y,c.y}))));
    const bool ia=incluye(b,c), ib=incluye(c,a), ic=incluye(a,b);
    const float da=b.y-c.y, db=c.y-a.y, dc=a.y-b.y;
    for (int y=y0;y<y1;++y) {
      float ea=borde(b,c,x0+.5f,y+.5f), eb=borde(c,a,x0+.5f,y+.5f), ec=borde(a,b,x0+.5f,y+.5f);
      for(int x=x0;x<x1;++x,ea+=da,eb+=db,ec+=dc) {
      if(ea<0 || (!ia && ea==0) || eb<0 || (!ib && eb==0) || ec<0 || (!ic && ec==0)) continue;
      const float wa=ea*inv, wb=eb*inv, wc=ec*inv;
      const float d=wa*a.d+wb*b.d+wc*c.d;
      const size_t off=y*W+x;
      if(d<profundidad[off]) continue;
      std::array<float,4> s;
      for(int ch=0;ch<4;++ch) s[ch]=wa*a.rgba[ch]+wb*b.rgba[ch]+wc*c.rgba[ch];
      if (tr.imagen) {
        const auto& im=*tr.imagen;
        float u=(wa*a.u+wb*b.u+wc*c.u)/d, v=(wa*a.v+wb*b.v+wc*c.v)/d;
        if (tr.mat.flags) {   // GS CLAMP_1 (b1.c FUN_00145c60): REPEAT salvo WMS/WMT = 1 o 2
          const uint32_t ms=tr.mat.clamp&3, mt=tr.mat.clamp>>2&3;
          if (ms==1||ms==2) u=std::clamp(u,0.f,1.f); else u-=std::floor(u);
          if (mt==1||mt==2) v=std::clamp(v,0.f,1.f); else v-=std::floor(v);
        }
        const int ix=std::clamp(int(std::clamp(u,0.f,1.f)*im.w),0,im.w-1);
        const int iy=std::clamp(int(std::clamp(v,0.f,1.f)*im.h),0,im.h-1);
        const auto* tx=im.rgba.data()+4*(iy*im.w+ix);
        const float af=s[3];
        for(int ch=0;ch<4;++ch) s[ch]*=float(tx[ch])/255.f;
        if (tr.hl2) { for(int ch=0;ch<3;++ch) s[ch]+=af; s[3]=tx[3]; }
      }
      const int as=int(std::clamp(s[3]*(128.f/255),0.f,128.f)+.5f);
      // TEST: scene baseline AREF=1, ATST=GEQUAL, AFAIL=KEEP (0x3001b).
      // B3 stand-ins do not carry GS headers; alpha zero is a cutout there.
      if ((tr.mat.prueba() || !tr.mat.flags) && as<1) continue;
      if (tr.niebla && e.distancia[1]>e.distancia[0]) {
        const float f=std::clamp((1.f/d-e.distancia[0])/(e.distancia[1]-e.distancia[0]),0.f,1.f);
        const float t=std::lerp(e.densidad[0],e.densidad[1],f)/255.f;
        for(int ch=0;ch<3;++ch) s[ch]=std::lerp(s[ch],255*e.color[ch],t);
      }
      auto ch=[&](int k) {
        const int src=int(std::clamp(s[k],0.f,255.f)+.5f);
        return tr.mat.mezcla()?Mezclar(tr.mat.alpha,src,int(rgba[off]>>(8*k)&255),as):src;
      };
      rgba[off]=IM_COL32(ch(0),ch(1),ch(2),255);
      cubierto[off]=1;
      // ZMSK=1 only for the sorted queue. Sky depth was cleared between passes.
      if(pase!=2) profundidad[off]=d;
      }
    }
  }
};
} // namespace raster
