// Observa el par240 del robot con DBZ3_TEST_B2_ROBOT_CONSTANTES=1.
// Son argumentos/constantes CPU observados, no una captura del shader ejecutado.
// Ablacion separada y optativa del brillo HD; no se usa para aceptar escenas.
// B2-26: constante PS para marcar un dibujo al SDK (c240.w: 4242 toon por
// multiplicacion, 4343 sonda de Z). Envoltorio 823958A4 = el de 82097290.
static void B2ConstantePS(PPCContext& ctx,uint8_t* base,uint32_t sp,uint32_t indice,float x,float y,float z,float w);
// GS de Ciudad: A940 (404 triángulos), B260 (12) y el tramo central
// de B280 (100) identificados por ST/Q, nombre de grupo e IB. Los demás
// usos de 13/17/27/28, incluidos los recortes de SC6/8, quedan intactos.
static constexpr uint32_t B2CiudadTex0(std::string_view nombre, uint32_t tex, uint32_t tris) {
  if (nombre == "BBTWNB01_SC7") {
    if (tex == 27 && tris == 12) return 0xB260;
    if (tex == 28 && tris == 100) return 0xB280;
  }
  if (tex != 9 || !nombre.starts_with("BBTWNB02_HBILL")) return 0;
  constexpr std::string_view sufijos[]{"7","8","9","10","11","12","13","14","15","16","17"};
  constexpr uint32_t n[]{128,22,22,34,12,34,54,36,10,16,36};
  for (size_t i=0; i<std::size(n); ++i)
    if (tris == n[i] && nombre.substr(14) == sufijos[i]) return 0xA940;
  return 0;
}
static uint32_t B2CiudadMaterial(uint8_t* base, uint32_t g, uint32_t parte) {
  if (g<0x10000000u || g>0xeff80000u || parte<g+64 || parte>g+397540-96 ||
      REX_LOAD_U32(parte+28)!=44 || REX_LOAD_U32(parte+32)!=4) return 0;
  const uint32_t i=REX_LOAD_U16(parte+20), n=REX_LOAD_U32(g+36);
  const bool cartel=n==2 && REX_LOAD_U32(g+16)==14 && REX_LOAD_U32(g+44)==67804 &&
                    REX_LOAD_U32(g+48)==g+72172 && parte<=g+4368-96;
  const bool calle=n==32 && REX_LOAD_U32(g+16)==27 && REX_LOAD_U32(g+44)==380996 &&
                   REX_LOAD_U32(g+48)==g+397540 && parte<=g+16544-96;
  if ((!cartel && !calle) || i>=n || REX_LOAD_U32(g+32)!=g+(cartel?512:928)) return 0;
  const uint32_t mt=REX_LOAD_U32(g+32)+80*i, tex=REX_LOAD_U32(mt+48);
  if (REX_LOAD_U32(mt+56)!=0xb6 || REX_LOAD_U32(mt+60)!=0xb6 ||
      REX_LOAD_U32(mt+64)!=0x44 || (tex==9)!=cartel) return 0;
  const auto* s=reinterpret_cast<const char*>(base+parte+57);
  return B2CiudadTex0({s,size_t(std::find(s,s+32,'\0')-s)},tex,REX_LOAD_U32(parte+52));
}
static thread_local uint32_t g_ciudad_material=0;
// Partes del robot sin rampa: PAL 1397C0 las ilumina por vertice (Ka*ambiente + Kd*luz*max(0,N.L)).
// El VS HD saca color de vertice * c14 (= Kd) y ninguna luz, asi que el cociente va en el color del vertice.
// Los vertices viven en el VB que subio 82080DA8: objeto = [grupo+40], VB = [objeto+28], +4 abre y +8 cierra.
static void B2RobotLuz(PPCContext& ctx,uint8_t* base,uint32_t parte,uint32_t material,uint32_t luz) {
  struct Pieza { uint32_t parte,vb,dir; std::array<uint32_t,3> pos; std::vector<std::array<float,3>> normal; std::vector<uint32_t> color; };
  static std::vector<Pieza> piezas;
  auto vale=[](uint32_t p){return p>=0x10000000u&&p<0xefffff00u;};
  auto fl=[&](uint32_t q){return dbz3::b2vm::Float(REX_LOAD_U32(q));};
  auto metodo=[&](uint32_t objeto,uint32_t desplaz)->uint32_t {
    PPCContext c=ctx;c.r1.u64=ctx.r1.u32-0x200;c.r3.u64=objeto;
    const uint32_t fn=REX_LOAD_U32(REX_LOAD_U32(objeto)+desplaz);
    [&](PPCContext& ctx){REX_CALL_INDIRECT_FUNC(fn);}(c);
    return c.r3.u32;
  };
  const uint32_t disp=REX_LOAD_U32(0x823958A4),objeto=REX_LOAD_U32(ctx.r4.u32+40),vb=vale(objeto)?REX_LOAD_U32(objeto+28):0;
  const uint32_t primero=REX_LOAD_U32(parte+40),n=REX_LOAD_U32(parte+44);
  auto falta=[&](const char* que,uint32_t v){static uint32_t avisos=0;if(++avisos<=4)REXLOG_WARN("dbz3 B2 robot luz PAL: sin {} ({:08X}) parte={:08X}",que,v,parte);};
  if(!vale(disp)||!vale(vb)||!n||n>2048||primero>65535||REX_LOAD_U32(parte+28)!=44)return falta("vertices",vb);
  auto p=std::find_if(piezas.begin(),piezas.end(),[&](const Pieza& x){return x.parte==parte&&x.vb==vb;});
  auto igual=[&]{for(uint32_t i=0;i<3;++i)if(REX_LOAD_U32(p->dir+4*i)!=p->pos[i])return false;return p->normal.size()==n;};
  if(p==piezas.end()||!igual()) {
    const uint32_t datos=metodo(vb,4);
    metodo(vb,8);
    if(datos<0x10000000u||datos>0xfff00000u)return falta("datos",datos);   // vista fisica: llega hasta 0xFFFFFFFF
    if(p==piezas.end()){if(piezas.size()>=64)piezas.clear();piezas.emplace_back();p=piezas.end()-1;}
    *p={parte,vb,datos+44*primero,{},{},std::vector<uint32_t>(n,0xFFFFFFFFu)};
    for(uint32_t i=0;i<3;++i)p->pos[i]=REX_LOAD_U32(p->dir+4*i);
    for(uint32_t i=0;i<n;++i){const uint32_t v=p->dir+44*i+20;p->normal.push_back({fl(v),fl(v+4),fl(v+8)});}
  }
  const uint32_t mundo=metodo(disp,48);   // el mismo que usa 82097290 (44 lo pone, 48 lo da)
  if(!vale(mundo))return falta("mundo",mundo);
  float m[9];
  for(uint32_t i=0;i<9;++i)m[i]=fl(mundo+16*(i/3)+4*(i%3));
  float sombra[3],directa[3];
  for(uint32_t k=0;k<3;++k) {
    const float kd=std::max(fl(material+4*k),1e-4f);
    sombra[k]=fl(luz+144-32+4*k)*fl(material+16+4*k)/kd;
    directa[k]=fl(luz+96-32+4*k);
  }
  uint32_t cambiados=0;
  for(uint32_t i=0;i<n;++i) {
    const auto& a=p->normal[i];float r[3],nl=0,mod=0;
    for(uint32_t k=0;k<3;++k){r[k]=a[0]*m[k]+a[1]*m[3+k]+a[2]*m[6+k];mod+=r[k]*r[k];nl+=r[k]*fl(luz+4*k);}
    nl=mod>0?std::max(0.f,nl/std::sqrt(mod)):0.f;
    uint32_t c=0xFF;
    for(uint32_t k=0;k<3;++k)c=c<<8|uint32_t(std::clamp(sombra[k]+directa[k]*nl,0.f,1.f)*255.f+.5f);
    if(c!=p->color[i]){p->color[i]=c;REX_STORE_U32(p->dir+44*i+32,c);++cambiados;}
  }
  static uint32_t veces=0;
  if(++veces<=20||veces%4000==0)
    REXLOG_INFO("dbz3 B2 robot luz PAL: parte={:08X} vertices={} cambiados={} L=({:.3f},{:.3f},{:.3f}) luz={:.3f} ambiente={:.3f} primero={:08X}",
        parte,n,cambiados,fl(luz),fl(luz+4),fl(luz+8),directa[0],fl(luz+112),p->color[0]);
}
REX_HOOK_RAW(sub_82097290) {
  auto& f=dbz3::escenarios::g_b2_motor.fondo;
  const uint32_t anterior=f.robot_dentro_material;
  f.robot_dentro_material=f.robot_medir_constantes&&f.robot_pasada&&++f.robot_material<=64?f.robot_material:0;
  const uint32_t parte=ctx.r5.u32;
  const bool parte_valida=parte>=0x10000000u&&parte<0xefffff00u;
  // B2-26 Base: PAL mezcla un segundo pase negro con el alfa de la rampa,
  // D*(1-As/128), solo en las partes 0x29BD (bit 0x800, rampa propia); el PS
  // toon HD la resta. Marca esas partes de la pasada 1 para la variante del SDK.
  bool mul=false;uint32_t material=0;
  static const bool sin_mul=[] {const char* v=std::getenv("DBZ3_TEST_B2_ROBOT_SIN_MUL");return v&&std::strcmp(v,"1")==0;}();
  using namespace dbz3::escenarios;
  const bool agua=parte_valida&&g_b2_motor.activo&&f.grupo_fx==2&&!dbz3::g_guest_eu&&
     REXCVAR_GET(dbz3_b2_transicion_kami)&&REXCVAR_GET(dbz3_b2_kami_agua_pal)&&
     f.zdd&&f.zdd==REX_LOAD_U32(kG+32)&&g_b2_motor.agua.EsAgua(base,ctx.r4.u32,parte);
  if(f.robot_pasada==1&&parte_valida&&!sin_mul&&REXCVAR_GET(dbz3_b2_transicion_base)) {
    const uint32_t mats=REX_LOAD_U32(ctx.r4.u32+32);
    if(mats>=0x10000000u&&mats<0xefffff00u) {
      const uint32_t m=mats+80*REX_LOAD_U16(parte+20);
      // +0x44 conserva ALPHA_2 del #AMG convertido (amo2awo.py).
      // La variante del SDK implementa 0x44 con una rampa negra; no vale para los otros modos.
      mul=REX_LOAD_U32(m+52)!=0xFFFFFFFFu&&(REX_LOAD_U32(m+60)&0x800)&&REX_LOAD_U32(m+0x44)==0x44;
      material=m;
      // Metal, botas y tubos: con normal y sin rampa (el bit 0x100 pone c14 = Kd).
      if(REXCVAR_GET(dbz3_b2_robot_rgbaq_pal)&&REX_LOAD_U32(m+52)==0xFFFFFFFFu&&(REX_LOAD_U32(m+60)&~0x24u)==0x199u)
        B2RobotLuz(ctx,base,parte,m,f.robot_mem+32);
    }
  }
  const uint32_t sp=ctx.r1.u32;
  if(mul) {
    static uint32_t marcadas=0;
    if(++marcadas==1||marcadas%2000==0)REXLOG_INFO("dbz3 B2 robot toon mul: partes marcadas={} parte={:08X}",marcadas,parte);
    B2ConstantePS(ctx,base,sp,240,15.f/16.f,0,0,4242.f);
    // Toma GS PAL 17890: el color de vertice del primer pase es el material de la parte
    // (cuerpo 108/87/43 = 0,85/0,70/0,35; casco 128/128/115 = 1/1/0,9), luz saturada a 1.
    // RGBAQ del primer pase tiene 7 bits fraccionarios. El SDK ya hace
    // tex0 * c241 * (1 - 15/16 * tex1.a) por pixel en el programa 23.
    // No cambiar el alfa DXT3 ni reemplazar tex0 por un promedio del casco.
    const bool gs=REXCVAR_GET(dbz3_b2_robot_rgbaq_pal);
    auto fl=[&](uint32_t q){
      const float f32=dbz3::b2vm::Float(REX_LOAD_U32(q));
      return gs?std::trunc(std::clamp(f32*128.f,0.f,255.f))/128.f:f32;
    };
    if(gs&&marcadas==1)REXLOG_INFO("dbz3 B2 robot RGBAQ PAL: c241={}/{}/{}",fl(material),fl(material+4),fl(material+8));
    B2ConstantePS(ctx,base,sp,241,fl(material),fl(material+4),fl(material+8),1.f);
  }
  const bool quitar_brillo=f.robot_pasada==1&&f.robot_sin_brillo&&parte_valida;
  const uint16_t borde=parte_valida&&(quitar_brillo||f.robot_dentro_material)?REX_LOAD_U16(parte+22):0;
  // 97290/82097978: parte+22==0 publica c39.x=1; distinto de0 publica0.
  // Usar la rama nativa y restaurar el descriptor, sin cambiar luz ni textura.
  if(quitar_brillo)REX_STORE_U16(parte+22,1);
  static const bool zdiag=std::getenv("DBZ3_TEST_B2_ZDIAG")!=nullptr;
  const uint32_t previo_ciudad=g_ciudad_material;
  g_ciudad_material=0;
  if (parte_valida && f.grupo_fx==8 && g_b2_motor.activo && g_b2_motor.escena &&
      !dbz3::g_guest_eu && REXCVAR_GET(dbz3_b2_transicion_ciudad) && REXCVAR_GET(dbz3_b2_ciudad_avance_pal) &&
      (zdiag || REXCVAR_GET(dbz3_b2_ciudad_ace29_z_pal)) && f.zdd && f.zdd==REX_LOAD_U32(kG+32))
    g_ciudad_material=B2CiudadMaterial(base,ctx.r4.u32,parte);
  // Sonda (DBZ3_TEST_B2_ZDIAG): material de cada parte en el cuadro 120.
  if(zdiag && parte_valida && f.grupo_fx!=8) {
    const auto& mo=dbz3::escenarios::g_b2_motor;static int n=0;
    const uint32_t mats=REX_LOAD_U32(ctx.r4.u32+32);
    if(mo.activo&&mo.escena&&mo.escena->reloj.cuadro==120.f&&n<600&&mats>=0x10000000u&&mats<0xefffff00u) {
      const uint32_t mt=mats+80*REX_LOAD_U16(parte+20);
      REXLOG_INFO("dbz3 B2 zparte: n={} modelo={:08X} grupo={:08X} vtype={:08X} vflags={:08X} alfa={:08X} ZMSK={}",n++,
          ctx.r3.u32,ctx.r4.u32,REX_LOAD_U32(mt+56),REX_LOAD_U32(mt+60),REX_LOAD_U32(mt+68),REX_LOAD_U32(0x82389414));
    }
  }
  if(f.robot_dentro_material)
    REXLOG_INFO("dbz3 B2 robot material: pasada={} dibujo={} modelo={:08X} grupo={:08X} parte={:08X} sin_brillo_hd={} borde_anterior={}",
        f.robot_pasada,f.robot_dentro_material,ctx.r3.u32,ctx.r4.u32,parte,quitar_brillo,borde);
  if(agua) {
    // Solo este dibujo: 82094788 lee las dos tablas US en el canal 1.
    constexpr uint32_t u=0x824E6540+4, v=0x824E6500+4;
    const uint32_t u0=REX_LOAD_U32(u),v0=REX_LOAD_U32(v);
    REX_STORE_U32(u,0);REX_STORE_U32(v,dbz3::b2vm::Bits(g_b2_motor.agua.fase));
    __imp__sub_82097290(ctx,base);
    REX_STORE_U32(u,u0);REX_STORE_U32(v,v0);
  } else __imp__sub_82097290(ctx,base);
  if(mul)B2ConstantePS(ctx,base,sp,240,0,0,0,0);
  if(quitar_brillo)REX_STORE_U16(parte+22,borde);
  g_ciudad_material=previo_ciudad;
  f.robot_dentro_material=anterior;
}
REX_HOOK_RAW(sub_820955C8) {
  // 82097290 -> 820955C8 -> 82094788 usa TEST y ZMSK para construir el
  // descriptor del dibujo. Restituir ambos antes de la siguiente parte.
  const bool ciudad=g_ciudad_material && uint32_t(ctx.lr)==0x820972DCu;
  const bool pal=ciudad && REXCVAR_GET(dbz3_b2_ciudad_ace29_z_pal);
  constexpr uint32_t test=0x82310688, zmsk=0x82389414;
  const uint32_t t=ciudad?REX_LOAD_U32(test):0, z=ciudad?REX_LOAD_U32(zmsk):0;
  auto poner=[&](uint32_t a,uint32_t v) {
    *reinterpret_cast<volatile uint32_t*>(REX_RAW_ADDR(a))=__builtin_bswap32(v);
  };
  if (pal) {
    poner(test,(t & ~0x7FFFFu) | 0x5040Au);
    poner(zmsk,0);
  }
  __imp__sub_820955C8(ctx,base);
  if (pal) { poner(test,t); poner(zmsk,z); }
  auto& f=dbz3::escenarios::g_b2_motor.fondo;
  const uint32_t p=ctx.r3.u32;
  if (ciudad && p>=0x10000000u && p<0xefffff00u && std::getenv("DBZ3_TEST_B2_ZDIAG")) {
    const auto& mo=dbz3::escenarios::g_b2_motor;
    const float cuadro=mo.escena?mo.escena->reloj.cuadro:-1.f;
    if (cuadro==120 || cuadro==300 || cuadro==308)
      REXLOG_INFO("dbz3 B2 Ciudad Z material: cuadro={:.0f} TEX0={:04X} antes={:08X}/{} pal={} ZTE={} ZTST={} escritura={}",
                  cuadro,g_ciudad_material,t,z,pal,REX_LOAD_U8(p+44),REX_LOAD_U32(p+48),REX_LOAD_U8(p+52));
  }
  if(f.robot_dentro_material&&p>=0x10000000u&&p<0xefffff00u)
    REXLOG_INFO("dbz3 B2 robot estado: pasada={} dibujo={} descriptor={:08X} flags={:08X} contorno={} otro54={} otro55={} luz92={} textura112={}",
        f.robot_pasada,f.robot_dentro_material,p,REX_LOAD_U32(p),REX_LOAD_U8(p+53),
        REX_LOAD_U8(p+54),REX_LOAD_U8(p+55),REX_LOAD_U8(p+92),REX_LOAD_U8(p+112));
}
REX_HOOK_RAW(sub_820A57D8) {
  auto& f=dbz3::escenarios::g_b2_motor.fondo;
  const uint32_t p=ctx.r6.u32;
  if(f.robot_dentro_material&&ctx.r5.u32&&p>=0x10000000u&&p<0xefffff00u) {
    auto fl=[&](uint32_t q){return dbz3::b2vm::Float(REX_LOAD_U32(q));};
    REXLOG_INFO("dbz3 B2 robot constante: pasada={} dibujo={} funcion=820A57D8 indice={} cantidad={} datos=({:.9f},{:.9f},{:.9f},{:.9f}) lr={:08X}",
        f.robot_pasada,f.robot_dentro_material,ctx.r4.u32,ctx.r5.u32,
        fl(p),fl(p+4),fl(p+8),fl(p+12),uint32_t(ctx.lr));
  }
  // OPUS-B2T3 (solo pruebas): PS c0-c7 distintos que escribe el juego durante la transicion B2 (luz/salida del escenario).
  static const bool ps_log=std::getenv("DBZ3_TEST_B2_PS_CONST")!=nullptr;
  if(ps_log&&dbz3::escenarios::g_b2_motor.activo&&ctx.r4.u32<8&&ctx.r5.u32&&p>=0x10000000u&&p<0xefffff00u) {
    static std::vector<std::array<uint32_t,6>> vistos;
    for(uint32_t i=0;i<std::min<uint32_t>(ctx.r5.u32,8);++i) {
      const uint32_t q=p+16*i;
      const std::array<uint32_t,6> k{ctx.r4.u32+i,uint32_t(ctx.lr),REX_LOAD_U32(q),REX_LOAD_U32(q+4),REX_LOAD_U32(q+8),REX_LOAD_U32(q+12)};
      if(vistos.size()<200&&std::find(vistos.begin(),vistos.end(),k)==vistos.end()&&(vistos.push_back(k),true))
        REXLOG_INFO("dbz3 B2 ps const: c{} = ({:.6f},{:.6f},{:.6f},{:.6f}) lr={:08X} cuadro={:.0f}",ctx.r4.u32+i,
            dbz3::b2vm::Float(REX_LOAD_U32(q)),dbz3::b2vm::Float(REX_LOAD_U32(q+4)),dbz3::b2vm::Float(REX_LOAD_U32(q+8)),
            dbz3::b2vm::Float(REX_LOAD_U32(q+12)),uint32_t(ctx.lr),
            dbz3::escenarios::g_b2_motor.escena?dbz3::escenarios::g_b2_motor.escena->reloj.cuadro:-1.f);
    }
  }
  __imp__sub_820A57D8(ctx,base);
}
static void B2ConstantePS(PPCContext& ctx,uint8_t* base,uint32_t sp,uint32_t indice,float x,float y,float z,float w) {
  const uint32_t envoltorio=REX_LOAD_U32(0x823958A4);
  if(envoltorio<0x10000000u||envoltorio>=0xf0000000u)return;
  // Datos por encima del marco del llamado (sp-0x200), debajo del de quien llama.
  const uint32_t datos=sp-0x100;
  const float v[4]={x,y,z,w};
  for(unsigned i=0;i<4;++i)REX_STORE_U32(datos+4*i,dbz3::b2vm::Bits(v[i]));
  PPCContext c=ctx;
  c.r1.u64=sp-0x200;c.r3.u64=envoltorio;c.r4.u64=indice;c.r5.u64=1;c.r6.u64=datos;
  __imp__sub_820A57D8(c,base);
}
REX_HOOK_RAW(sub_820A5798) {
  auto& f=dbz3::escenarios::g_b2_motor.fondo;
  const uint32_t p=ctx.r6.u32,n=ctx.r5.u32;
  // OPUS-B2T5 (solo pruebas): VS c12-c15 distintas durante la transicion B2 (c14 multiplica el color de vertice del escenario).
  static const bool vs_log=std::getenv("DBZ3_TEST_B2_PS_CONST")!=nullptr;
  if(vs_log&&dbz3::escenarios::g_b2_motor.activo&&n&&n<=16&&p>=0x10000000u&&p<0xefffff00u) {
    static std::vector<std::array<uint32_t,6>> vistos;
    if(static bool luz_dicha=false;!luz_dicha) {
      luz_dicha=true;
      const uint32_t id=REX_LOAD_U32(0x823A3D80),var=REX_LOAD_U32(0x823A3D80+64);
      if(id<17&&var<=1) {
        const uint32_t li=REX_LOAD_U32(0x82323760+id*92+0x1C+var*32),luz=0x823232A0u-0x780u+li*80;
        std::string sl;
        for(uint32_t i=0;i<20;++i){char t[24];std::snprintf(t,sizeof t," %.3f",dbz3::b2vm::Float(REX_LOAD_U32(luz+4*i)));sl+=t;}
        REXLOG_INFO("dbz3 B2 luz escenario: registro {} var {} perfil {} |{} | ambiente RAM ({:.3f},{:.3f},{:.3f},{:.3f})",id,var,li,sl,
            dbz3::b2vm::Float(REX_LOAD_U32(0x8238A4B0)),dbz3::b2vm::Float(REX_LOAD_U32(0x8238A4B4)),
            dbz3::b2vm::Float(REX_LOAD_U32(0x8238A4B8)),dbz3::b2vm::Float(REX_LOAD_U32(0x8238A4BC)));
      }
    }
    for(uint32_t i=0;i<n;++i) {
      const uint32_t c=ctx.r4.u32+i,q=p+16*i;
      if(c<12||c>15)continue;
      const std::array<uint32_t,6> k{c,uint32_t(ctx.lr),REX_LOAD_U32(q),REX_LOAD_U32(q+4),REX_LOAD_U32(q+8),REX_LOAD_U32(q+12)};
      if(vistos.size()<200&&std::find(vistos.begin(),vistos.end(),k)==vistos.end()&&(vistos.push_back(k),true))
        REXLOG_INFO("dbz3 B2 vs const: c{} = ({:.6f},{:.6f},{:.6f},{:.6f}) lr={:08X} robot={}",c,
            dbz3::b2vm::Float(k[2]),dbz3::b2vm::Float(k[3]),dbz3::b2vm::Float(k[4]),dbz3::b2vm::Float(k[5]),k[1],f.robot_pasada);
    }
  }
  if(f.robot_dentro_material&&n&&n<=16&&p>=0x10000000u&&p<0xefffff00u) {
    auto fl=[&](uint32_t q){return dbz3::b2vm::Float(REX_LOAD_U32(q));};
    for(uint32_t i=0;i<n;++i) {
      const uint32_t q=p+16*i;
      REXLOG_INFO("dbz3 B2 robot constante: pasada={} dibujo={} funcion=820A5798 indice={} cantidad={} fila={} datos=({:.9f},{:.9f},{:.9f},{:.9f}) lr={:08X}",
          f.robot_pasada,f.robot_dentro_material,ctx.r4.u32,n,i,
          fl(q),fl(q+4),fl(q+8),fl(q+12),uint32_t(ctx.lr));
    }
  }
  __imp__sub_820A5798(ctx,base);
}
REX_HOOK_RAW(sub_820A6148) {
  auto& f=dbz3::escenarios::g_b2_motor.fondo;
  const uint32_t p=ctx.r3.u32;
  if(f.robot_dentro_material&&p>=0x10000000u&&p<0xefffff00u) {
    const uint32_t v=REX_LOAD_U32(p);
    const uint32_t destino=v>=0x10000000u&&v<0xefffff00u?REX_LOAD_U32(v+168):0;
    REXLOG_INFO("dbz3 B2 robot programa: pasada={} dibujo={} arg4={} arg5={} arg6={} constantes168={:08X}",
        f.robot_pasada,f.robot_dentro_material,ctx.r4.u32,ctx.r5.u32,ctx.r6.u32,destino);
  }
  __imp__sub_820A6148(ctx,base);
}
